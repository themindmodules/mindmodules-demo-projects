/* Dashboard logic and screens. See dash.h. */
#include "dash.h"
#include "font5x7.h"
#include <string.h>

#define DASH_INVALID INT32_MIN

static int32_t div_round(int32_t n, int32_t d)
{
    /* d > 0; rounds half away from zero */
    return n >= 0 ? (n + d / 2) / d : -((-n + d / 2) / d);
}

static int32_t floor_div(int32_t n, int32_t d)
{
    int32_t q = n / d;
    return (n % d != 0 && n < 0) ? q - 1 : q;
}

int32_t dash_vdda_mv(uint16_t vref_raw, uint16_t vref_cal)
{
    if (vref_raw == 0u) {
        return DASH_INVALID;
    }
    return div_round(3300 * (int32_t)vref_cal, (int32_t)vref_raw);
}

int32_t dash_temp_c10(uint16_t ts_raw, uint16_t vref_raw,
                      uint16_t ts_cal1, uint16_t ts_cal2, uint16_t vref_cal)
{
    if (vref_raw == 0u || ts_cal2 <= ts_cal1) {
        return DASH_INVALID;
    }
    /* The calibration points were taken at VDDA = 3.3 V. Scale the reading to what it would be
       at 3.3 V using VREFINT, keeping one extra decimal. */
    int32_t ts_x10 = div_round((int32_t)ts_raw * (int32_t)vref_cal * 10, (int32_t)vref_raw);
    int32_t num = (ts_x10 - (int32_t)ts_cal1 * 10) * 800; /* 80 degC between the two points, in 0.1 degC */
    int32_t den = ((int32_t)ts_cal2 - (int32_t)ts_cal1) * 10;
    return 300 + div_round(num, den);
}

int32_t dash_ema(dash_ema_t *f, int32_t x)
{
    if (!f->primed) {
        f->acc = x * 16;
        f->primed = true;
    } else {
        f->acc += div_round(x * 16 - f->acc, 8);
    }
    return div_round(f->acc, 16);
}

void dash_hist_push(dash_hist_t *h, int16_t v)
{
    h->v[h->head] = v;
    h->head = (uint16_t)((h->head + 1u) % DASH_HIST);
    if (h->count < DASH_HIST) {
        h->count++;
    }
}

uint16_t dash_hist_linear(const dash_hist_t *h, int16_t *out)
{
    uint16_t start = (uint16_t)((h->head + DASH_HIST - h->count) % DASH_HIST);
    for (uint16_t i = 0; i < h->count; i++) {
        out[i] = h->v[(start + i) % DASH_HIST];
    }
    return h->count;
}

static void hist_minmax(const dash_hist_t *h, int16_t *mn, int16_t *mx)
{
    *mn = INT16_MAX;
    *mx = INT16_MIN;
    for (uint16_t i = 0; i < h->count; i++) {
        int16_t v = h->v[i]; /* order does not matter for min and max */
        if (v < *mn) {
            *mn = v;
        }
        if (v > *mx) {
            *mx = v;
        }
    }
}

void dash_hist_range(const dash_hist_t *h, int16_t *lo, int16_t *hi)
{
    if (h->count == 0u) {
        *lo = 200;
        *hi = 300;
        return;
    }
    int16_t mn, mx;
    hist_minmax(h, &mn, &mx);
    int32_t l = floor_div(mn, 5) * 5;  /* round out to 0.5 degC */
    int32_t u = -floor_div(-(int32_t)mx, 5) * 5;
    while (u - l < 10) {               /* at least 1.0 degC tall */
        u += 5;
        if (u - l < 10) {
            l -= 5;
        }
    }
    *lo = (int16_t)l;
    *hi = (int16_t)u;
}

bool dash_btn(dash_btn_t *b, bool raw_pressed)
{
    if (raw_pressed) {
        if (b->level < DASH_BTN_MAX) {
            b->level++;
        }
    } else if (b->level > 0u) {
        b->level--;
    }
    if (b->level == DASH_BTN_MAX && !b->state) {
        b->state = true;
        return true;
    }
    if (b->level == 0u) {
        b->state = false;
    }
    return false;
}

static char *put_u32(char *p, uint32_t v, int min_digits)
{
    char tmp[10];
    int n = 0;
    do {
        tmp[n++] = (char)('0' + (char)(v % 10u));
        v /= 10u;
    } while (v != 0u);
    while (n < min_digits) {
        tmp[n++] = '0';
    }
    while (n > 0) {
        *p++ = tmp[--n];
    }
    *p = '\0';
    return p;
}

void dash_fmt_u32(char *out, uint32_t v) { (void)put_u32(out, v, 1); }

void dash_fmt_fixed(char *out, int32_t v, uint8_t decimals)
{
    if (v == DASH_INVALID) {
        strcpy(out, decimals ? "--.-" : "--");
        return;
    }
    uint32_t div = 1u;
    for (uint8_t i = 0; i < decimals; i++) {
        div *= 10u;
    }
    char *p = out;
    uint32_t mag = v < 0 ? (uint32_t)(-(v + 1)) + 1u : (uint32_t)v;
    if (v < 0) {
        *p++ = '-';
    }
    p = put_u32(p, mag / div, 1);
    if (decimals) {
        *p++ = '.';
        (void)put_u32(p, mag % div, decimals);
    }
}

void dash_fmt_hms(char *out, uint32_t s)
{
    uint32_t h = s / 3600u;
    char *p = out;
    if (h >= 1000u) { /* over 41 days: show days and hours */
        p = put_u32(p, h / 24u, 1);
        *p++ = 'D';
        *p++ = ' ';
        p = put_u32(p, h % 24u, 2);
        *p++ = 'H';
        *p = '\0';
        return;
    }
    p = put_u32(p, h, 2);
    *p++ = ':';
    p = put_u32(p, (s / 60u) % 60u, 2);
    *p++ = ':';
    (void)put_u32(p, s % 60u, 2);
}

static void header(gfx_fb_t *fb, const char *title, uint32_t uptime_s)
{
    char t[12];
    gfx_fill(fb, 0, 0, GFX_W, 9, true);
    gfx_text(fb, 2, 1, title, 1, false);
    dash_fmt_hms(t, uptime_s);
    gfx_text_right(fb, GFX_W - 3, 1, t, 1, false);
}

static void render_overview(gfx_fb_t *fb, const dash_view_t *v)
{
    char t[16];
    header(fb, "DASH", v->uptime_s);

    /* big temperature, then a small degree sign and C */
    dash_fmt_fixed(t, v->temp_c10, 1);
    int x = gfx_text(fb, 2, 13, t, 2, true);
    const char unit[3] = { (char)FONT_DEGREE, 'C', '\0' };
    gfx_text(fb, x, 13, unit, 1, true);

    /* supply voltage on the right */
    gfx_text_right(fb, GFX_W - 3, 13, "VDDA", 1, true);
    dash_fmt_fixed(t, v->vdda_mv == DASH_INVALID ? DASH_INVALID : v->vdda_mv / 10, 2);
    size_t n = strlen(t);
    t[n] = 'V';
    t[n + 1u] = '\0';
    gfx_text_right(fb, GFX_W - 3, 22, t, 1, true);

    /* low and high of the graph window */
    const dash_hist_t *h = v->hist;
    if (h->count > 0u) {
        int16_t mn, mx;
        hist_minmax(h, &mn, &mx);
        x = gfx_text(fb, 2, 31, "LO ", 1, true);
        dash_fmt_fixed(t, mn, 1);
        x = gfx_text(fb, x, 31, t, 1, true);
        x = gfx_text(fb, x + 6, 31, "HI ", 1, true);
        dash_fmt_fixed(t, mx, 1);
        gfx_text(fb, x, 31, t, 1, true);
    } else {
        gfx_text(fb, 2, 31, "WAITING", 1, true);
    }

    /* history graph: one column per second */
    gfx_rect(fb, 0, 40, GFX_W, 24, true);
    int16_t lin[DASH_HIST], lo, hi;
    uint16_t cnt = dash_hist_linear(h, lin);
    dash_hist_range(h, &lo, &hi);
    gfx_spark(fb, 1, 41, GFX_W - 2, 22, lin, cnt, lo, hi);
}

static void stat_row(gfx_fb_t *fb, int y, const char *label, uint32_t value)
{
    char t[12];
    gfx_text(fb, 2, y, label, 1, true);
    dash_fmt_u32(t, value);
    gfx_text_right(fb, GFX_W - 3, y, t, 1, true);
}

static void render_stats(gfx_fb_t *fb, const dash_view_t *v)
{
    const dash_stats_t *s = v->stats;
    header(fb, "SPI", v->uptime_s);
    stat_row(fb, 11, "FRAMES/S", s->frames);
    stat_row(fb, 19, "FLUSHES/S", s->flushes);
    stat_row(fb, 27, "BYTES/S", s->bytes_sec);
    stat_row(fb, 35, "LAST BYTES", s->bytes_last);
    stat_row(fb, 43, "FLUSH US", s->flush_us);

    /* share of bytes saved against sending the full frame every time */
    uint32_t full = s->frames * DASH_FULL_FRAME_BYTES;
    uint32_t saved = 0u;
    if (full > 0u && s->bytes_sec <= full) {
        saved = 100u - (uint32_t)(((uint64_t)s->bytes_sec * 100u + full - 1u) / full);
    }
    char t[8];
    dash_fmt_u32(t, saved);
    size_t n = strlen(t);
    t[n] = '%';
    t[n + 1u] = '\0';
    gfx_text(fb, 2, 54, "SAVED", 1, true);
    gfx_bar(fb, 36, 53, 60, 9, (int32_t)saved, 100);
    gfx_text_right(fb, GFX_W - 3, 54, t, 1, true);
}

void dash_render(gfx_fb_t *fb, const dash_view_t *view)
{
    gfx_clear(fb);
    if (view->page == 1u) {
        render_stats(fb, view);
    } else {
        render_overview(fb, view);
    }
}
