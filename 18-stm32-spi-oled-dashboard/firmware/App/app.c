/* Application glue for the NUCLEO-F411RE.

   Every 10 ms   sample the user button (B1, PC13, active low)
   Every 100 ms  read VREFINT and the die temperature sensor, start the next ADC scan
   Every 50 ms   draw the current screen and start a partial flush (20 frames per second)
   Every 1 s     push a history point, update the statistics, print one CSV row
   Every 60 s    resend the whole frame, in case the panel lost a pixel to noise

   All of it runs from app_poll() in the main loop. Only the SPI DMA chain runs in interrupts. */
#include "app.h"
#include "dash.h"
#include "gfx.h"
#include "oled.h"
#include <string.h>

/* Factory calibration in system memory, STM32F411 (check the datasheet for other parts).
   Taken at VDDA = 3.3 V; TS_CAL1 at 30 degC, TS_CAL2 at 110 degC. */
#define VREFINT_CAL (*(const volatile uint16_t *)0x1FFF7A2Au)
#define TS_CAL1     (*(const volatile uint16_t *)0x1FFF7A2Cu)
#define TS_CAL2     (*(const volatile uint16_t *)0x1FFF7A2Eu)

#define FRAME_MS        50u
#define ADC_MS          100u
#define BUTTON_MS       10u
#define FULL_REFRESH_S  60u

static SPI_HandleTypeDef *spi;
static ADC_HandleTypeDef *adc;
static UART_HandleTypeDef *uart;

static gfx_fb_t frame;
static dash_hist_t hist;
static dash_ema_t temp_filter;
static dash_btn_t button;
static dash_stats_t stats;
static dash_view_t view;

static volatile uint16_t adc_buf[2]; /* rank 1 VREFINT, rank 2 temperature sensor */
static volatile bool adc_done;

static uint32_t t_frame, t_adc, t_button, t_second;
static uint32_t frames_this_sec, flushes_this_sec, bytes_at_sec_start;
static uint32_t uptime_s;

static void uart_line(const char *s)
{
    (void)HAL_UART_Transmit(uart, (uint8_t *)s, (uint16_t)strlen(s), 20u);
}

static void adc_start(void)
{
    adc_done = false;
    (void)HAL_ADC_Start_DMA(adc, (uint32_t *)adc_buf, 2u);
}

void HAL_ADC_ConvCpltCallback(ADC_HandleTypeDef *hadc)
{
    if (hadc == adc) {
        adc_done = true;
    }
}

void HAL_SPI_TxCpltCallback(SPI_HandleTypeDef *hspi)
{
    oled_spi_done(hspi);
}

void app_init(SPI_HandleTypeDef *hspi, ADC_HandleTypeDef *hadc, UART_HandleTypeDef *huart)
{
    spi = hspi;
    adc = hadc;
    uart = huart;

    view.hist = &hist;
    view.stats = &stats;
    view.temp_c10 = INT32_MIN;
    view.vdda_mv = INT32_MIN;

    oled_init(spi);
    uart_line("\r\nSPI OLED dashboard\r\n");
    uart_line("t_s,temp_c,vdda_mv,frames,flushes,bytes,last_bytes,last_spans,flush_us,errors\r\n");

    adc_start();
    uint32_t now = HAL_GetTick();
    t_frame = t_adc = t_button = t_second = now;
}

static void read_adc(void)
{
    if (!adc_done) {
        return; /* previous scan not finished, keep the old values */
    }
    uint16_t vref = adc_buf[0];
    uint16_t ts = adc_buf[1];
    view.vdda_mv = dash_vdda_mv(vref, VREFINT_CAL);
    int32_t t = dash_temp_c10(ts, vref, TS_CAL1, TS_CAL2, VREFINT_CAL);
    if (t != INT32_MIN) {
        view.temp_c10 = dash_ema(&temp_filter, t);
    }
    adc_start();
}

static void report(void)
{
    const oled_stats_t *o = oled_stats();
    char line[112];
    char *p = line;
    const uint32_t f[] = { o->bytes - bytes_at_sec_start, o->last_bytes, o->last_spans, o->last_us, o->errors };

    dash_fmt_u32(p, uptime_s);
    p += strlen(p);
    *p++ = ',';
    dash_fmt_fixed(p, view.temp_c10, 1);
    p += strlen(p);
    *p++ = ',';
    dash_fmt_fixed(p, view.vdda_mv, 0);
    p += strlen(p);
    *p++ = ',';
    dash_fmt_u32(p, frames_this_sec);
    p += strlen(p);
    *p++ = ',';
    dash_fmt_u32(p, flushes_this_sec);
    p += strlen(p);
    for (size_t i = 0; i < sizeof f / sizeof f[0]; i++) {
        *p++ = ',';
        dash_fmt_u32(p, f[i]);
        p += strlen(p);
    }
    strcpy(p, "\r\n");
    uart_line(line);
}

static void every_second(void)
{
    const oled_stats_t *o = oled_stats();
    uptime_s++;
    if (view.temp_c10 != INT32_MIN) {
        dash_hist_push(&hist, (int16_t)view.temp_c10);
    }
    stats.frames = frames_this_sec;
    stats.flushes = flushes_this_sec;
    stats.bytes_sec = o->bytes - bytes_at_sec_start;
    stats.bytes_last = o->last_bytes;
    stats.spans = o->last_spans;
    stats.flush_us = o->last_us;
    report();
    frames_this_sec = 0u;
    flushes_this_sec = 0u;
    bytes_at_sec_start = o->bytes;
    if (uptime_s % FULL_REFRESH_S == 0u) {
        oled_full_refresh();
    }
}

void app_poll(void)
{
    uint32_t now = HAL_GetTick();

    if (now - t_button >= BUTTON_MS) {
        t_button += BUTTON_MS;
        bool pressed = HAL_GPIO_ReadPin(B1_GPIO_Port, B1_Pin) == GPIO_PIN_RESET;
        if (dash_btn(&button, pressed)) {
            view.page = (uint8_t)((view.page + 1u) % DASH_PAGES);
        }
    }

    if (now - t_adc >= ADC_MS) {
        t_adc += ADC_MS;
        read_adc();
    }

    if (now - t_second >= 1000u) {
        t_second += 1000u;
        every_second();
    }

    /* Draw only when the last flush is done. Drawing during a flush would be safe (the DMA
       reads `shown`, not `frame`), but the result could not be sent yet anyway. */
    if (now - t_frame >= FRAME_MS && !oled_busy()) {
        t_frame = now;
        view.uptime_s = uptime_s;
        dash_render(&frame, &view);
        frames_this_sec++;
        if (oled_flush(&frame) > 0u) {
            flushes_this_sec++;
        }
    }
}
