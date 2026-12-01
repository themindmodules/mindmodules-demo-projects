/* Frequency and duty meter: pure logic. See freq_meter.h for units. */
#include "freq_meter.h"

/* ---- counter arithmetic ---- */

uint32_t cnt_diff(uint32_t now, uint32_t prev, unsigned bits)
{
    uint32_t mask = (bits >= 32u) ? 0xFFFFFFFFu : ((1u << bits) - 1u);
    return (now - prev) & mask;
}

void ext_on_overflow(ext_t *e)
{
    e->hi++;
}

uint64_t ext_capture(const ext_t *e, uint32_t ccr, bool ovf_pending, unsigned bits)
{
    uint64_t hi = e->hi;
    uint32_t half = (bits >= 32u) ? 0x80000000u : (1u << (bits - 1u));

    /* An overflow is waiting to be counted. If the captured value is in the
       lower half, the capture came after the wrap, so it belongs to the next
       overflow period. If it is in the upper half, it came just before. */
    if (ovf_pending && ccr < half) {
        hi++;
    }
    return (hi << bits) | (uint64_t)ccr;
}

/* ---- reciprocal method ---- */

void cap_acc_clear(cap_acc_t *a)
{
    a->n = 0u;
    a->sum_period = 0u;
    a->sum_high = 0u;
}

bool cap_acc_add(cap_acc_t *a, uint32_t period, uint32_t high)
{
    if (period < CAP_MIN_TICKS || high > period) {
        return false;
    }
    a->n++;
    a->sum_period += period;
    a->sum_high += high;
    return true;
}

uint64_t recip_freq_mhz(uint32_t n, uint64_t sum_ticks, uint32_t tclk_hz)
{
    uint64_t num;

    if (n == 0u || sum_ticks == 0u) {
        return 0u;
    }
    num = (uint64_t)n * (uint64_t)tclk_hz * 1000u;
    return (num + sum_ticks / 2u) / sum_ticks;
}

uint32_t duty_x100(uint64_t high, uint64_t period)
{
    if (period == 0u) {
        return 0u;
    }
    if (high >= period) {
        return 10000u;
    }
    return (uint32_t)((high * 10000u + period / 2u) / period);
}

/* ---- counting method ---- */

uint64_t count_freq_mhz(uint32_t counts, uint32_t gate_ms)
{
    if (gate_ms == 0u) {
        return 0u;
    }
    return ((uint64_t)counts * 1000000u + gate_ms / 2u) / gate_ms;
}

/* ---- calibration ---- */

uint64_t apply_ppm(uint64_t f_mhz, int32_t ppm)
{
    int64_t k = 1000000 + (int64_t)ppm;

    if (k <= 0) {
        return 0u;
    }
    return (f_mhz * (uint64_t)k + 500000u) / 1000000u;
}

/* ---- range ---- */

range_t range_next(range_t cur, uint64_t f_mhz)
{
    if (cur == RANGE_LOW && f_mhz > RANGE_UP_MHZ) {
        return RANGE_HIGH;
    }
    if (cur == RANGE_HIGH && f_mhz < RANGE_DOWN_MHZ) {
        return RANGE_LOW;
    }
    return cur;
}

/* ---- generator ---- */

bool gen_compute(uint32_t f_hz, uint32_t duty_x100_in, uint32_t tclk_hz, gen_cfg_t *g)
{
    uint32_t total;
    uint32_t div;
    uint32_t top;

    if (f_hz == 0u || f_hz > tclk_hz / 2u || duty_x100_in > 10000u) {
        return false;
    }
    total = (tclk_hz + f_hz / 2u) / f_hz;     /* ticks per output period */
    div = (total + 65535u) / 65536u;          /* smallest prescaler that fits */
    if (div == 0u || div > 65536u) {
        return false;
    }
    top = (total + div / 2u) / div;           /* ARR + 1, at most 65536 */
    if (top < 2u) {
        return false;
    }
    g->psc = div - 1u;
    g->arr = top - 1u;
    g->ccr = (uint32_t)(((uint64_t)top * duty_x100_in + 5000u) / 10000u);
    return true;
}

uint64_t gen_actual_mhz(uint32_t tclk_hz, const gen_cfg_t *g)
{
    uint64_t den = (uint64_t)(g->psc + 1u) * (uint64_t)(g->arr + 1u);
    return ((uint64_t)tclk_hz * 1000u + den / 2u) / den;
}

/* ---- text output ---- */

typedef struct {
    char *b;
    size_t n;
    size_t len;
} sb_t;

static void sb_init(sb_t *s, char *buf, size_t n)
{
    s->b = buf;
    s->n = n;
    s->len = 0u;
    if (n > 0u) {
        buf[0] = '\0';
    }
}

static void sb_ch(sb_t *s, char c)
{
    if (s->len + 1u < s->n) {
        s->b[s->len++] = c;
        s->b[s->len] = '\0';
    }
}

static void sb_str(sb_t *s, const char *t)
{
    while (*t != '\0') {
        sb_ch(s, *t++);
    }
}

static void sb_u64(sb_t *s, uint64_t v, unsigned min_digits)
{
    char t[21];
    unsigned k = 0u;

    do {
        t[k++] = (char)('0' + (int)(v % 10u));
        v /= 10u;
    } while (v != 0u && k < 20u);
    while (k < min_digits && k < 20u) {
        t[k++] = '0';
    }
    while (k > 0u) {
        sb_ch(s, t[--k]);
    }
}

size_t fmt_u64(char *buf, size_t n, uint64_t v)
{
    sb_t s;
    sb_init(&s, buf, n);
    sb_u64(&s, v, 1u);
    return s.len;
}

size_t fmt_i32(char *buf, size_t n, int32_t v)
{
    sb_t s;
    uint64_t mag;

    sb_init(&s, buf, n);
    if (v < 0) {
        sb_ch(&s, '-');
        mag = (uint64_t)(-(int64_t)v);
    } else {
        mag = (uint64_t)v;
    }
    sb_u64(&s, mag, 1u);
    return s.len;
}

size_t fmt_hz(char *buf, size_t n, uint64_t f_mhz)
{
    sb_t s;
    sb_init(&s, buf, n);
    sb_u64(&s, f_mhz / 1000u, 1u);
    sb_ch(&s, '.');
    sb_u64(&s, f_mhz % 1000u, 3u);
    return s.len;
}

size_t fmt_freq(char *buf, size_t n, uint64_t f_mhz)
{
    sb_t s;
    sb_init(&s, buf, n);

    if (f_mhz < 1000000u) {                       /* below 1 kHz */
        sb_u64(&s, f_mhz / 1000u, 1u);
        sb_ch(&s, '.');
        sb_u64(&s, f_mhz % 1000u, 3u);
        sb_str(&s, " Hz");
    } else if (f_mhz < 1000000000u) {             /* below 1 MHz */
        sb_u64(&s, f_mhz / 1000000u, 1u);
        sb_ch(&s, '.');
        sb_u64(&s, f_mhz % 1000000u, 6u);
        sb_str(&s, " kHz");
    } else {
        uint64_t hz = (f_mhz + 500u) / 1000u;     /* round to 1 Hz */
        sb_u64(&s, hz / 1000000u, 1u);
        sb_ch(&s, '.');
        sb_u64(&s, hz % 1000000u, 6u);
        sb_str(&s, " MHz");
    }
    return s.len;
}

size_t fmt_duty(char *buf, size_t n, uint32_t d)
{
    sb_t s;
    sb_init(&s, buf, n);
    sb_u64(&s, d / 100u, 1u);
    sb_ch(&s, '.');
    sb_u64(&s, d % 100u, 2u);
    return s.len;
}

/* ---- commands ---- */

static const char *skip_sp(const char *p)
{
    while (*p == ' ' || *p == '\t') {
        p++;
    }
    return p;
}

/* Matches a whole word and moves past it. */
static bool word(const char **pp, const char *w)
{
    const char *p = *pp;
    while (*w != '\0') {
        if (*p != *w) {
            return false;
        }
        p++;
        w++;
    }
    if (*p != '\0' && *p != ' ' && *p != '\t') {
        return false;
    }
    *pp = skip_sp(p);
    return true;
}

static bool parse_int(const char **pp, int32_t *out)
{
    const char *p = *pp;
    bool neg = false;
    int32_t v = 0;
    unsigned digits = 0u;

    if (*p == '-' || *p == '+') {
        neg = (*p == '-');
        p++;
    }
    while (*p >= '0' && *p <= '9') {
        if (digits >= 9u) {
            return false;               /* keeps v well inside int32 */
        }
        v = v * 10 + (int32_t)(*p - '0');
        digits++;
        p++;
    }
    if (digits == 0u || (*p != '\0' && *p != ' ' && *p != '\t')) {
        return false;
    }
    *out = neg ? -v : v;
    *pp = skip_sp(p);
    return true;
}

cmd_t cmd_parse(const char *line)
{
    cmd_t c = { CMD_BAD, 0, 0 };
    const char *p = skip_sp(line);
    int32_t v;

    if (*p == '\0') {
        c.type = CMD_NONE;
    } else if (word(&p, "help")) {
        c.type = (*p == '\0') ? CMD_HELP : CMD_BAD;
    } else if (word(&p, "status")) {
        c.type = (*p == '\0') ? CMD_STATUS : CMD_BAD;
    } else if (word(&p, "gate")) {
        if (parse_int(&p, &v) && *p == '\0' && v >= GATE_MIN_MS &&
            v <= GATE_MAX_MS && (v % 100) == 0) {
            c.type = CMD_GATE;
            c.a = v;
        }
    } else if (word(&p, "cal")) {
        if (parse_int(&p, &v) && *p == '\0' && v >= -CAL_MAX_PPM && v <= CAL_MAX_PPM) {
            c.type = CMD_CAL;
            c.a = v;
        }
    } else if (word(&p, "gen")) {
        if (word(&p, "off")) {
            c.type = (*p == '\0') ? CMD_GEN_OFF : CMD_BAD;
        } else if (parse_int(&p, &v) && v >= 1 && v <= GEN_MAX_HZ) {
            int32_t d = 50;
            if (*p == '\0' || (parse_int(&p, &d) && *p == '\0' && d >= 1 && d <= 99)) {
                c.type = CMD_GEN;
                c.a = v;
                c.b = d;
            }
        }
    } else if (word(&p, "log")) {
        if (word(&p, "on") && *p == '\0') {
            c.type = CMD_LOG;
            c.a = 1;
        } else if (word(&p, "off") && *p == '\0') {
            c.type = CMD_LOG;
            c.a = 0;
        }
    } else if (word(&p, "range")) {
        if (word(&p, "auto") && *p == '\0') {
            c.type = CMD_RANGE;
            c.a = 0;
        } else if (word(&p, "low") && *p == '\0') {
            c.type = CMD_RANGE;
            c.a = 1;
        } else if (word(&p, "high") && *p == '\0') {
            c.type = CMD_RANGE;
            c.a = 2;
        }
    }
    return c;
}
