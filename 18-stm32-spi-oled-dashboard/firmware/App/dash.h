/* Dashboard logic: sensor maths, history, number formatting, button debounce and the two screens.
   Pure C, no HAL. */
#ifndef DASH_H
#define DASH_H
#include "gfx.h"
#include <stdbool.h>
#include <stdint.h>

/* one sample per second, one pixel column per sample inside the graph box */
#define DASH_HIST 126u

typedef struct {
    int16_t v[DASH_HIST]; /* temperature in 0.1 degC */
    uint16_t head;        /* next write position */
    uint16_t count;
} dash_hist_t;

typedef struct {
    int32_t acc; /* filter state, value x 16 */
    bool primed;
} dash_ema_t;

typedef struct {
    uint8_t level; /* 0..DASH_BTN_MAX integrator */
    bool state;    /* debounced: true = pressed */
} dash_btn_t;
#define DASH_BTN_MAX 3u

typedef struct {
    uint32_t frames;      /* frames drawn in the last second */
    uint32_t flushes;     /* frames that needed a transfer */
    uint32_t spans;       /* spans in the last flush */
    uint32_t bytes_last;  /* bytes in the last flush */
    uint32_t bytes_sec;   /* bytes sent in the last second */
    uint32_t flush_us;    /* time of the last flush, start to DMA done */
} dash_stats_t;

typedef struct {
    uint32_t uptime_s;
    int32_t temp_c10;   /* filtered die temperature, 0.1 degC */
    int32_t vdda_mv;
    const dash_hist_t *hist;
    const dash_stats_t *stats;
    uint8_t page;       /* 0 = overview, 1 = SPI statistics */
} dash_view_t;

#define DASH_PAGES 2u
/* bytes for a full frame with page addressing: 8 x (3 command + 128 data) */
#define DASH_FULL_FRAME_BYTES (GFX_PAGES * (GFX_SPAN_CMD_BYTES + GFX_W))

/* ADC maths. Calibration values are read from system memory by the caller. */
int32_t dash_vdda_mv(uint16_t vref_raw, uint16_t vref_cal);
int32_t dash_temp_c10(uint16_t ts_raw, uint16_t vref_raw,
                      uint16_t ts_cal1, uint16_t ts_cal2, uint16_t vref_cal);

/* exponential average, new = old + (x - old) / 8 */
int32_t dash_ema(dash_ema_t *f, int32_t x);

void dash_hist_push(dash_hist_t *h, int16_t v);
/* copy oldest first into out[], returns the number of samples */
uint16_t dash_hist_linear(const dash_hist_t *h, int16_t *out);
/* graph limits: min and max of the history, widened to at least 1.0 degC and rounded out */
void dash_hist_range(const dash_hist_t *h, int16_t *lo, int16_t *hi);

/* call every 10 ms with the raw pin state; returns true once per press */
bool dash_btn(dash_btn_t *b, bool raw_pressed);

/* text helpers; out must hold at least 12 characters */
void dash_fmt_fixed(char *out, int32_t v, uint8_t decimals);
void dash_fmt_hms(char *out, uint32_t seconds);
void dash_fmt_u32(char *out, uint32_t v);

/* draw one complete screen into fb (it clears fb first) */
void dash_render(gfx_fb_t *fb, const dash_view_t *view);

#endif
