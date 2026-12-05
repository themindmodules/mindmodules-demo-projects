/* 1 bit framebuffer for a 128 x 64 SSD1306 panel, plus the partial update planner.
   Pure C, no HAL. Everything here can be compiled and checked on a PC.

   Memory layout matches the panel RAM: 8 pages of 128 bytes. Byte buf[page * 128 + x]
   holds the 8 pixels x, page*8 .. page*8+7, with bit 0 at the top. */
#ifndef GFX_H_INCLUDED
#define GFX_H_INCLUDED
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define GFX_W      128
#define GFX_H      64
#define GFX_PAGES  (GFX_H / 8)
#define GFX_BYTES  (GFX_W * GFX_PAGES)

/* Bytes of command overhead per span: page address, column low, column high. */
#define GFX_SPAN_CMD_BYTES 3u
/* Two changed runs on one page are merged if the gap between them is this many bytes or less.
   Sending the gap is cheaper than a new span (3 command bytes plus the DMA restart). */
#define GFX_MERGE_GAP 6u
/* Most spans the planner will hand out per page. Extra runs are merged into the last one. */
#define GFX_SPANS_PER_PAGE 4u
#define GFX_MAX_SPANS (GFX_PAGES * GFX_SPANS_PER_PAGE)

typedef struct {
    uint8_t buf[GFX_BYTES];
} gfx_fb_t;

typedef struct {
    uint8_t page; /* 0..7 */
    uint8_t x0;   /* first column */
    uint8_t len;  /* number of data bytes, 1..128 */
} gfx_span_t;

/* drawing; all coordinates are clipped, so drawing off screen is safe */
void gfx_clear(gfx_fb_t *fb);
void gfx_pixel(gfx_fb_t *fb, int x, int y, bool on);
bool gfx_get(const gfx_fb_t *fb, int x, int y);
void gfx_hline(gfx_fb_t *fb, int x, int y, int w, bool on);
void gfx_vline(gfx_fb_t *fb, int x, int y, int h, bool on);
void gfx_rect(gfx_fb_t *fb, int x, int y, int w, int h, bool on);
void gfx_fill(gfx_fb_t *fb, int x, int y, int w, int h, bool on);
void gfx_invert(gfx_fb_t *fb, int x, int y, int w, int h);
void gfx_line(gfx_fb_t *fb, int x0, int y0, int x1, int y1, bool on);

/* text: 5x7 glyphs on a 6 pixel pitch, scale 1 or more. Returns the x after the last glyph. */
int gfx_char(gfx_fb_t *fb, int x, int y, char c, int scale, bool on);
int gfx_text(gfx_fb_t *fb, int x, int y, const char *s, int scale, bool on);
int gfx_text_width(const char *s, int scale);
int gfx_text_right(gfx_fb_t *fb, int x_right, int y, const char *s, int scale, bool on);

/* widgets */
void gfx_bar(gfx_fb_t *fb, int x, int y, int w, int h, int32_t value, int32_t full);
void gfx_spark(gfx_fb_t *fb, int x, int y, int w, int h,
               const int16_t *v, size_t n, int16_t lo, int16_t hi);

/* Partial update planner.
   Compares the frame just drawn with the copy of what the panel shows, builds the list of spans
   that must be sent, and copies the changed bytes into `shown`. The DMA then sends from `shown`,
   so the application can keep drawing into `draw` while the transfer runs.
   Returns the number of spans written to `spans` (0 means the panel is already up to date). */
size_t gfx_plan(const gfx_fb_t *draw, gfx_fb_t *shown, gfx_span_t *spans, size_t max_spans);

/* Bytes on the wire for a plan, commands included. */
uint32_t gfx_plan_bytes(const gfx_span_t *spans, size_t n);

/* Make the next plan resend every byte (used for a periodic full refresh). */
void gfx_invalidate(gfx_fb_t *shown, const gfx_fb_t *draw);

#endif
