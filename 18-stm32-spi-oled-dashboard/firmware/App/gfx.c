/* Framebuffer drawing and partial update planner. See gfx.h. */
#include "gfx.h"
#include "font5x7.h"
#include <string.h>

static int clampi(int v, int lo, int hi) { return v < lo ? lo : (v > hi ? hi : v); }

void gfx_clear(gfx_fb_t *fb) { memset(fb->buf, 0, sizeof fb->buf); }

void gfx_pixel(gfx_fb_t *fb, int x, int y, bool on)
{
    if (x < 0 || x >= GFX_W || y < 0 || y >= GFX_H) {
        return;
    }
    size_t i = (size_t)(y >> 3) * GFX_W + (size_t)x;
    uint8_t mask = (uint8_t)(1u << (y & 7));
    if (on) {
        fb->buf[i] = (uint8_t)(fb->buf[i] | mask);
    } else {
        fb->buf[i] = (uint8_t)(fb->buf[i] & (uint8_t)~mask);
    }
}

bool gfx_get(const gfx_fb_t *fb, int x, int y)
{
    if (x < 0 || x >= GFX_W || y < 0 || y >= GFX_H) {
        return false;
    }
    return (fb->buf[(size_t)(y >> 3) * GFX_W + (size_t)x] >> (y & 7)) & 1u;
}

void gfx_fill(gfx_fb_t *fb, int x, int y, int w, int h, bool on)
{
    int x0 = clampi(x, 0, GFX_W), x1 = clampi(x + w, 0, GFX_W);
    int y0 = clampi(y, 0, GFX_H), y1 = clampi(y + h, 0, GFX_H);
    for (int yy = y0; yy < y1; yy++) {
        for (int xx = x0; xx < x1; xx++) {
            gfx_pixel(fb, xx, yy, on);
        }
    }
}

void gfx_hline(gfx_fb_t *fb, int x, int y, int w, bool on) { gfx_fill(fb, x, y, w, 1, on); }
void gfx_vline(gfx_fb_t *fb, int x, int y, int h, bool on) { gfx_fill(fb, x, y, 1, h, on); }

void gfx_rect(gfx_fb_t *fb, int x, int y, int w, int h, bool on)
{
    if (w <= 0 || h <= 0) {
        return;
    }
    gfx_hline(fb, x, y, w, on);
    gfx_hline(fb, x, y + h - 1, w, on);
    gfx_vline(fb, x, y, h, on);
    gfx_vline(fb, x + w - 1, y, h, on);
}

void gfx_invert(gfx_fb_t *fb, int x, int y, int w, int h)
{
    int x0 = clampi(x, 0, GFX_W), x1 = clampi(x + w, 0, GFX_W);
    int y0 = clampi(y, 0, GFX_H), y1 = clampi(y + h, 0, GFX_H);
    for (int yy = y0; yy < y1; yy++) {
        for (int xx = x0; xx < x1; xx++) {
            gfx_pixel(fb, xx, yy, !gfx_get(fb, xx, yy));
        }
    }
}

void gfx_line(gfx_fb_t *fb, int x0, int y0, int x1, int y1, bool on)
{
    /* Bresenham, all octants */
    int dx = x1 > x0 ? x1 - x0 : x0 - x1;
    int dy = y1 > y0 ? y0 - y1 : y1 - y0;
    int sx = x0 < x1 ? 1 : -1;
    int sy = y0 < y1 ? 1 : -1;
    int err = dx + dy;
    for (;;) {
        gfx_pixel(fb, x0, y0, on);
        if (x0 == x1 && y0 == y1) {
            break;
        }
        int e2 = 2 * err;
        if (e2 >= dy) {
            err += dy;
            x0 += sx;
        }
        if (e2 <= dx) {
            err += dx;
            y0 += sy;
        }
    }
}

int gfx_char(gfx_fb_t *fb, int x, int y, char c, int scale, bool on)
{
    unsigned code = (unsigned char)c;
    if (code >= 0x61u && code <= 0x7Au) {
        code -= 0x20u; /* lower case drawn as upper case */
    }
    if (code < FONT_FIRST || code > FONT_LAST) {
        code = '?';
    }
    if (scale < 1) {
        scale = 1;
    }
    const uint8_t *g = font5x7[code - FONT_FIRST];
    for (int col = 0; col < (int)FONT_W; col++) {
        for (int row = 0; row < (int)FONT_H; row++) {
            if ((g[col] >> row) & 1u) {
                gfx_fill(fb, x + col * scale, y + row * scale, scale, scale, on);
            }
        }
    }
    return x + ((int)FONT_W + 1) * scale;
}

int gfx_text(gfx_fb_t *fb, int x, int y, const char *s, int scale, bool on)
{
    while (*s != '\0') {
        x = gfx_char(fb, x, y, *s++, scale, on);
    }
    return x;
}

int gfx_text_width(const char *s, int scale)
{
    size_t n = strlen(s);
    if (n == 0u) {
        return 0;
    }
    if (scale < 1) {
        scale = 1;
    }
    /* last glyph has no trailing gap column */
    return (int)n * ((int)FONT_W + 1) * scale - scale;
}

int gfx_text_right(gfx_fb_t *fb, int x_right, int y, const char *s, int scale, bool on)
{
    int x = x_right - gfx_text_width(s, scale) + 1;
    gfx_text(fb, x, y, s, scale, on);
    return x;
}

void gfx_bar(gfx_fb_t *fb, int x, int y, int w, int h, int32_t value, int32_t full)
{
    gfx_rect(fb, x, y, w, h, true);
    if (full <= 0 || w < 3 || h < 3) {
        return;
    }
    if (value < 0) {
        value = 0;
    }
    if (value > full) {
        value = full;
    }
    int inner = w - 2;
    int fill = (int)(((int32_t)inner * value + full / 2) / full);
    gfx_fill(fb, x + 1, y + 1, fill, h - 2, true);
}

static int spark_y(int y, int h, int16_t v, int16_t lo, int16_t hi)
{
    if (v < lo) {
        v = lo;
    }
    if (v > hi) {
        v = hi;
    }
    int span = (int)hi - (int)lo;
    if (span <= 0) {
        return y + h / 2;
    }
    /* round to nearest row; hi maps to the top row, lo to the bottom row */
    int off = (((int)v - (int)lo) * (h - 1) + span / 2) / span;
    return y + (h - 1) - off;
}

void gfx_spark(gfx_fb_t *fb, int x, int y, int w, int h,
               const int16_t *v, size_t n, int16_t lo, int16_t hi)
{
    if (w <= 0 || h <= 0 || n == 0u) {
        return;
    }
    size_t first = 0u;
    if (n > (size_t)w) {
        first = n - (size_t)w; /* only the newest w samples fit */
    }
    int count = (int)(n - first);
    int px = x + w - count; /* newest sample sits on the right edge */
    int prev_y = spark_y(y, h, v[first], lo, hi);
    gfx_pixel(fb, px, prev_y, true);
    for (int i = 1; i < count; i++) {
        int cy = spark_y(y, h, v[first + (size_t)i], lo, hi);
        gfx_line(fb, px + i - 1, prev_y, px + i, cy, true);
        prev_y = cy;
    }
}

size_t gfx_plan(const gfx_fb_t *draw, gfx_fb_t *shown, gfx_span_t *spans, size_t max_spans)
{
    size_t n = 0u;
    for (int page = 0; page < GFX_PAGES; page++) {
        const uint8_t *d = &draw->buf[(size_t)page * GFX_W];
        uint8_t *s = &shown->buf[(size_t)page * GFX_W];
        size_t page_first = n;
        int x = 0;
        while (x < GFX_W) {
            if (d[x] == s[x]) {
                x++;
                continue;
            }
            int start = x, end = x, gap = 0, y = x + 1;
            for (; y < GFX_W; y++) {
                if (d[y] != s[y]) {
                    end = y;
                    gap = 0;
                } else if (++gap > (int)GFX_MERGE_GAP) {
                    break;
                }
            }
            if (n - page_first >= GFX_SPANS_PER_PAGE) {
                /* too many runs on this page: stretch the last span over this one */
                gfx_span_t *last = &spans[n - 1u];
                last->len = (uint8_t)(end - (int)last->x0 + 1);
            } else if (n < max_spans) {
                spans[n].page = (uint8_t)page;
                spans[n].x0 = (uint8_t)start;
                spans[n].len = (uint8_t)(end - start + 1);
                n++;
            } else {
                /* out of room: whatever is left stays different and goes in the next plan */
                break;
            }
            x = y;
        }
        /* the panel will hold these bytes once the DMA is done */
        for (size_t i = page_first; i < n; i++) {
            memcpy(&s[spans[i].x0], &d[spans[i].x0], spans[i].len);
        }
        if (n >= max_spans) {
            break;
        }
    }
    return n;
}

uint32_t gfx_plan_bytes(const gfx_span_t *spans, size_t n)
{
    uint32_t total = 0u;
    for (size_t i = 0; i < n; i++) {
        total += GFX_SPAN_CMD_BYTES + spans[i].len;
    }
    return total;
}

void gfx_invalidate(gfx_fb_t *shown, const gfx_fb_t *draw)
{
    for (size_t i = 0; i < GFX_BYTES; i++) {
        shown->buf[i] = (uint8_t)~draw->buf[i];
    }
}
