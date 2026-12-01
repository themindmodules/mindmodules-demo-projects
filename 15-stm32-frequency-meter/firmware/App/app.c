/* Frequency and duty meter: HAL glue.

   Two timers watch the same input all the time:
     TIM5 (32 bit) in PWM input mode latches the period and the high time of
          every cycle. Used below 40 kHz, one interrupt per cycle.
     TIM2 (32 bit) counts rising edges from its ETR pin. Costs no CPU at all.
          Used above 40 kHz, where one interrupt per cycle would be too many.
   TIM11 ticks at 10 Hz and closes the measurement windows.
   The interrupts of TIM5 and TIM11 must have the same priority, so they never
   interrupt each other and can share the window state without locks.
   All the arithmetic is in freq_meter.c. */
#include "app.h"
#include "freq_meter.h"
#include <string.h>

/* ---- settings ---- */
#define TCLK_HZ          100000000u  /* TIM2, TIM3, TIM5 and TIM11 clock */
#define TICK_MS          100u        /* TIM11 period */
#define GATE_MS_DEFAULT  1000u
#define TIMEOUT_TICKS    30u         /* 3 s without a full period: no signal */
#define FLOOD_PER_TICK   5000u       /* 50 kHz worth of captures in one tick */

typedef enum {
    METHOD_NONE = 0,    /* no signal */
    METHOD_CAPTURE = 1, /* reciprocal, TIM5 */
    METHOD_COUNT = 2,   /* gated count, TIM2 */
    METHOD_OVER = 3     /* range forced low but the signal is too fast */
} method_t;

typedef struct {
    uint64_t f_mhz;     /* calibrated */
    uint32_t duty;      /* 0.01 % steps */
    uint32_t periods;   /* periods averaged (capture only) */
    uint32_t edges;     /* edges counted in the window */
    uint32_t ms;        /* window length */
    method_t method;
} meas_t;

static TIM_HandleTypeDef *s_cap;
static TIM_HandleTypeDef *s_cnt;
static TIM_HandleTypeDef *s_tick;
static TIM_HandleTypeDef *s_gen;
static UART_HandleTypeDef *s_uart;

/* ---- interrupt side (TIM5 and TIM11, same priority) ---- */
static cap_acc_t s_acc;
static uint32_t s_isr_hits;
static bool s_skip_next;
static bool s_flood;
static range_t s_range = RANGE_LOW;
static uint32_t s_cnt_prev;
static uint32_t s_win_ticks;
static uint32_t s_win_edges;

/* ---- written by the main loop, read by the tick ---- */
static volatile uint8_t s_range_mode;        /* 0 auto, 1 low, 2 high */
static volatile uint32_t s_gate_ticks = GATE_MS_DEFAULT / TICK_MS;
static volatile int32_t s_cal_ppm;
static volatile bool s_restart = true;

/* ---- result, written by the tick, read by the main loop ---- */
static meas_t s_meas;
static volatile bool s_meas_new;

/* ---- main loop only ---- */
static bool s_log_on = true;
static uint32_t s_gen_hz;
static uint32_t s_gen_duty;

/* serial receive, one byte at a time by interrupt */
static uint8_t s_rx_byte;
static char s_rx_buf[40];
static uint8_t s_rx_len;
static char s_line[40];
static volatile bool s_line_ready;

/* ---- output ---- */

static void put(const char *s)
{
    HAL_UART_Transmit(s_uart, (uint8_t *)s, (uint16_t)strlen(s), 50u);
}

static void put_u64(uint64_t v)
{
    char b[24];
    fmt_u64(b, sizeof b, v);
    put(b);
}

static void put_i32(int32_t v)
{
    char b[16];
    fmt_i32(b, sizeof b, v);
    put(b);
}

static const char *method_name(method_t m)
{
    switch (m) {
    case METHOD_CAPTURE: return "capture";
    case METHOD_COUNT:   return "count";
    case METHOD_OVER:    return "over";
    default:             return "none";
    }
}

/* ---- measurement windows, runs in the TIM11 interrupt ---- */

static void publish(uint64_t f_mhz, uint32_t duty, uint32_t periods, method_t m)
{
    s_meas.f_mhz = apply_ppm(f_mhz, s_cal_ppm);
    s_meas.duty = duty;
    s_meas.periods = periods;
    s_meas.edges = s_win_edges;
    s_meas.ms = s_win_ticks * TICK_MS;
    s_meas.method = m;
    s_meas_new = true;
}

static void restart_window(void)
{
    s_win_ticks = 0u;
    s_win_edges = 0u;
    cap_acc_clear(&s_acc);
}

static void set_range(range_t r)
{
    s_range = r;
    if (r == RANGE_LOW) {
        s_flood = false;
        s_isr_hits = 0u;
        __HAL_TIM_CLEAR_FLAG(s_cap, TIM_FLAG_CC1);   /* drop a stale capture */
        __HAL_TIM_ENABLE_IT(s_cap, TIM_IT_CC1);
    } else {
        __HAL_TIM_DISABLE_IT(s_cap, TIM_IT_CC1);
    }
    restart_window();
}

static void tick(void)
{
    uint32_t now = __HAL_TIM_GET_COUNTER(s_cnt);
    uint32_t edges = cnt_diff(now, s_cnt_prev, 32u);
    uint8_t mode = s_range_mode;

    s_cnt_prev = now;
    s_isr_hits = 0u;

    if (s_restart) {
        s_restart = false;
        set_range(mode == 2u ? RANGE_HIGH : RANGE_LOW);
        return;
    }

    s_win_ticks++;
    s_win_edges += edges;

    if (s_range == RANGE_LOW && s_flood) {
        /* too many captures for the interrupt to keep up with */
        if (mode == 0u) {
            set_range(RANGE_HIGH);
        } else {
            publish(0u, 0u, 0u, METHOD_OVER);
            set_range(RANGE_LOW);
        }
        return;
    }

    if (s_win_ticks < s_gate_ticks) {
        return;
    }

    if (s_range == RANGE_HIGH) {
        uint64_t f = count_freq_mhz(s_win_edges, s_win_ticks * TICK_MS);
        /* PWM input mode keeps latching period and high time in hardware,
           so the duty of the latest cycle is there without an interrupt */
        uint32_t high = HAL_TIM_ReadCapturedValue(s_cap, TIM_CHANNEL_2);
        uint32_t per = HAL_TIM_ReadCapturedValue(s_cap, TIM_CHANNEL_1);
        range_t next = (mode == 0u) ? range_next(RANGE_HIGH, f) : RANGE_HIGH;

        if (s_win_edges == 0u) {
            publish(0u, 0u, 0u, METHOD_NONE);
        } else {
            publish(f, duty_x100(high, per), 0u, METHOD_COUNT);
        }
        if (next != s_range) {
            set_range(next);
        } else {
            restart_window();
        }
        return;
    }

    /* low range */
    if (s_acc.n > 0u) {
        uint64_t f = recip_freq_mhz(s_acc.n, s_acc.sum_period, TCLK_HZ);
        range_t next = (mode == 0u) ? range_next(RANGE_LOW, f) : RANGE_LOW;

        publish(f, duty_x100(s_acc.sum_high, s_acc.sum_period), s_acc.n, METHOD_CAPTURE);
        if (next != s_range) {
            set_range(next);
        } else {
            restart_window();
        }
    } else if (s_win_ticks >= TIMEOUT_TICKS) {
        publish(0u, 0u, 0u, METHOD_NONE);
        restart_window();
    }
    /* otherwise a slow signal: keep the window open until a period ends */
}

/* ---- interrupt callbacks ---- */

void HAL_TIM_IC_CaptureCallback(TIM_HandleTypeDef *htim)
{
    uint32_t period;
    uint32_t high;

    if (htim != s_cap || htim->Channel != HAL_TIM_ACTIVE_CHANNEL_1) {
        return;
    }
    period = HAL_TIM_ReadCapturedValue(htim, TIM_CHANNEL_1);
    high = HAL_TIM_ReadCapturedValue(htim, TIM_CHANNEL_2);

    if (__HAL_TIM_GET_FLAG(htim, TIM_FLAG_UPDATE) != RESET) {
        /* The counter wrapped before this edge, so this period was longer
           than ARR and the value is wrong. The edge has reset the counter,
           so the next capture is good again. Clear the flag here so the
           update callback does not also mark the next one as bad. */
        __HAL_TIM_CLEAR_FLAG(htim, TIM_FLAG_UPDATE);
        s_skip_next = false;
        return;
    }
    if (s_skip_next) {
        s_skip_next = false;    /* first edge after a wrap: time since the wrap */
        return;
    }
    if (++s_isr_hits > FLOOD_PER_TICK) {
        __HAL_TIM_DISABLE_IT(htim, TIM_IT_CC1);
        s_flood = true;
        return;
    }
    (void)cap_acc_add(&s_acc, period, high);
}

void HAL_TIM_PeriodElapsedCallback(TIM_HandleTypeDef *htim)
{
    if (htim == s_tick) {
        tick();
    } else if (htim == s_cap) {
        /* TIM5 reached ARR with no rising edge. With URS set this is the
           only thing that raises its update flag (the reset from the slave
           controller does not). The next capture will be wrong. */
        s_skip_next = true;
    }
}

void HAL_UART_RxCpltCallback(UART_HandleTypeDef *huart)
{
    char c;

    if (huart != s_uart) {
        return;
    }
    c = (char)s_rx_byte;
    if (c == '\r' || c == '\n') {
        if (s_rx_len > 0u && !s_line_ready) {
            memcpy(s_line, s_rx_buf, s_rx_len);
            s_line[s_rx_len] = '\0';
            s_line_ready = true;
        }
        s_rx_len = 0u;
    } else if (c == 0x08 || c == 0x7F) {
        if (s_rx_len > 0u) {
            s_rx_len--;
        }
    } else if (s_rx_len < sizeof s_rx_buf - 1u) {
        s_rx_buf[s_rx_len++] = c;
    }
    HAL_UART_Receive_IT(s_uart, &s_rx_byte, 1u);
}

/* ---- test signal on PA6 ---- */

static bool gen_start(uint32_t hz, uint32_t duty_pct)
{
    gen_cfg_t g;
    char b[32];

    if (!gen_compute(hz, duty_pct * 100u, TCLK_HZ, &g)) {
        return false;
    }
    HAL_TIM_PWM_Stop(s_gen, TIM_CHANNEL_1);
    __HAL_TIM_SET_PRESCALER(s_gen, g.psc);
    __HAL_TIM_SET_AUTORELOAD(s_gen, g.arr);
    __HAL_TIM_SET_COMPARE(s_gen, TIM_CHANNEL_1, g.ccr);
    __HAL_TIM_SET_COUNTER(s_gen, 0u);
    s_gen->Instance->EGR = TIM_EGR_UG;      /* load PSC and ARR now */
    HAL_TIM_PWM_Start(s_gen, TIM_CHANNEL_1);

    s_gen_hz = hz;
    s_gen_duty = duty_pct;
    fmt_freq(b, sizeof b, gen_actual_mhz(TCLK_HZ, &g));
    put("# gen ");
    put(b);
    put(" psc ");
    put_u64(g.psc);
    put(" arr ");
    put_u64(g.arr);
    put(" ccr ");
    put_u64(g.ccr);
    put("\r\n");
    return true;
}

static void gen_stop(void)
{
    HAL_TIM_PWM_Stop(s_gen, TIM_CHANNEL_1);
    s_gen_hz = 0u;
}

/* ---- commands ---- */

static void print_help(void)
{
    put("commands:\r\n"
        "  status           last result and settings\r\n"
        "  gate <ms>        window length, 100 to 10000 in steps of 100\r\n"
        "  range auto|low|high\r\n"
        "  cal <ppm>        timer clock error, -1000 to 1000\r\n"
        "  gen <hz> [duty]  test signal on PA6, 1 Hz to 1 MHz, duty 1 to 99 %\r\n"
        "  gen off\r\n"
        "  log on|off       one CSV row per result\r\n");
}

static void print_status(void)
{
    static const char *modes[] = { "auto", "low", "high" };
    meas_t m;
    char b[32];

    __disable_irq();
    m = s_meas;
    __enable_irq();

    fmt_freq(b, sizeof b, m.f_mhz);
    put("# ");
    put(m.method == METHOD_NONE ? "no signal" : b);
    put("  duty ");
    fmt_duty(b, sizeof b, m.duty);
    put(b);
    put(" %  ");
    put(method_name(m.method));
    put("  periods ");
    put_u64(m.periods);
    put("  edges ");
    put_u64(m.edges);
    put("\r\n# gate ");
    put_u64(s_gate_ticks * TICK_MS);
    put(" ms  range ");
    put(modes[s_range_mode]);
    put("  cal ");
    put_i32(s_cal_ppm);
    put(" ppm  gen ");
    if (s_gen_hz == 0u) {
        put("off");
    } else {
        put_u64(s_gen_hz);
        put(" Hz ");
        put_u64(s_gen_duty);
        put(" %");
    }
    put("\r\n");
}

static void handle_line(const char *line)
{
    cmd_t c = cmd_parse(line);

    switch (c.type) {
    case CMD_NONE:
        return;
    case CMD_HELP:
        print_help();
        return;
    case CMD_GATE:
        __disable_irq();
        s_gate_ticks = (uint32_t)c.a / TICK_MS;
        s_restart = true;
        __enable_irq();
        break;
    case CMD_RANGE:
        __disable_irq();
        s_range_mode = (uint8_t)c.a;
        s_restart = true;
        __enable_irq();
        break;
    case CMD_CAL:
        s_cal_ppm = c.a;
        break;
    case CMD_GEN:
        if (!gen_start((uint32_t)c.a, (uint32_t)c.b)) {
            put("# cannot make that frequency\r\n");
            return;
        }
        break;
    case CMD_GEN_OFF:
        gen_stop();
        break;
    case CMD_LOG:
        s_log_on = (c.a != 0);
        break;
    case CMD_STATUS:
        break;
    default:
        put("# unknown command, type help\r\n");
        return;
    }
    print_status();
}

/* ---- public ---- */

void app_init(TIM_HandleTypeDef *cap, TIM_HandleTypeDef *cnt, TIM_HandleTypeDef *tick_tim,
              TIM_HandleTypeDef *gen, UART_HandleTypeDef *uart)
{
    s_cap = cap;
    s_cnt = cnt;
    s_tick = tick_tim;
    s_gen = gen;
    s_uart = uart;
    cap_acc_clear(&s_acc);

    /* Only a real counter overflow may set the TIM5 update flag. Without
       URS every slave mode reset (every rising edge) would set it too. */
    __HAL_TIM_URS_ENABLE(s_cap);
    __HAL_TIM_CLEAR_FLAG(s_cap, TIM_FLAG_UPDATE);
    __HAL_TIM_ENABLE_IT(s_cap, TIM_IT_UPDATE);
    HAL_TIM_IC_Start(s_cap, TIM_CHANNEL_2);
    HAL_TIM_IC_Start_IT(s_cap, TIM_CHANNEL_1);
    s_skip_next = true;     /* the first capture has no start edge */

    HAL_TIM_Base_Start(s_cnt);
    s_cnt_prev = __HAL_TIM_GET_COUNTER(s_cnt);

    HAL_UART_Receive_IT(s_uart, &s_rx_byte, 1u);
    HAL_TIM_Base_Start_IT(s_tick);

    put("\r\n# frequency and duty meter, input PA0 and PA15, timer clock ");
    put_u64(TCLK_HZ / 1000000u);
    put(" MHz\r\n# type help for commands\r\n");
    put("ms,freq_hz,duty_pct,method,periods,edges,window_ms\r\n");
}

void app_poll(void)
{
    if (s_line_ready) {
        char line[sizeof s_line];
        memcpy(line, s_line, sizeof line);
        s_line_ready = false;
        handle_line(line);
    }

    if (s_meas_new) {
        meas_t m;
        char b[32];

        __disable_irq();
        m = s_meas;
        s_meas_new = false;
        __enable_irq();

        if (s_log_on) {
            put_u64(HAL_GetTick());
            put(",");
            fmt_hz(b, sizeof b, m.f_mhz);
            put(b);
            put(",");
            fmt_duty(b, sizeof b, m.duty);
            put(b);
            put(",");
            put(method_name(m.method));
            put(",");
            put_u64(m.periods);
            put(",");
            put_u64(m.edges);
            put(",");
            put_u64(m.ms);
            put("\r\n");
        }
    }
}
