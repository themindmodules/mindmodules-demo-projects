/* Host tests for gfx.c and dash.c. Expected values come from tools/oled_model.py --vectors.
   Build on a PC:  gcc -std=c11 -Wall -I../App test_gfx.c ../App/gfx.c ../App/dash.c -o t && ./t
   check_build.sh only compiles this file for the target; it does not run it. */
#include "dash.h"
#include "gfx.h"
#include <stdio.h>
#include <string.h>

static int fails;
#define CHECK(c) do { if (!(c)) { printf("FAIL line %d: %s\n", __LINE__, #c); fails++; } } while (0)

static void test_maths(void)
{
    CHECK(dash_vdda_mv(1652, 1652) == 3300);
    CHECK(dash_vdda_mv(1500, 1652) == 3634);
    CHECK(dash_temp_c10(943, 1652, 943, 1209, 1652) == 300);
    CHECK(dash_temp_c10(1209, 1652, 943, 1209, 1652) == 1100);
    CHECK(dash_temp_c10(900, 1500, 943, 1209, 1652) == 445);
    CHECK(dash_temp_c10(900, 0, 943, 1209, 1652) == INT32_MIN);

    dash_ema_t e = { 0, false };
    CHECK(dash_ema(&e, 250) == 250);
    CHECK(dash_ema(&e, 330) == 260);
    CHECK(dash_ema(&e, 330) == 269);
    CHECK(dash_ema(&e, 330) == 276);
}

static void test_hist(void)
{
    dash_hist_t h;
    memset(&h, 0, sizeof h);
    int16_t lo, hi;
    dash_hist_push(&h, 271);
    dash_hist_push(&h, 272);
    dash_hist_range(&h, &lo, &hi);
    CHECK(lo == 270 && hi == 280);

    memset(&h, 0, sizeof h);
    dash_hist_push(&h, -12);
    dash_hist_push(&h, 3);
    dash_hist_range(&h, &lo, &hi);
    CHECK(lo == -15 && hi == 5);

    memset(&h, 0, sizeof h);
    for (int i = 0; i < 200; i++) {
        dash_hist_push(&h, (int16_t)i);
    }
    int16_t lin[DASH_HIST];
    CHECK(dash_hist_linear(&h, lin) == DASH_HIST);
    CHECK(lin[0] == 200 - (int)DASH_HIST && lin[DASH_HIST - 1u] == 199);
}

static void test_format(void)
{
    char t[16];
    dash_fmt_fixed(t, 274, 1);   CHECK(strcmp(t, "27.4") == 0);
    dash_fmt_fixed(t, -5, 1);    CHECK(strcmp(t, "-0.5") == 0);
    dash_fmt_fixed(t, 3287, 0);  CHECK(strcmp(t, "3287") == 0);
    dash_fmt_fixed(t, 329, 2);   CHECK(strcmp(t, "3.29") == 0);
    dash_fmt_fixed(t, 0, 1);     CHECK(strcmp(t, "0.0") == 0);
    dash_fmt_hms(t, 0);          CHECK(strcmp(t, "00:00:00") == 0);
    dash_fmt_hms(t, 3661);       CHECK(strcmp(t, "01:01:01") == 0);
    dash_fmt_hms(t, 359999);     CHECK(strcmp(t, "99:59:59") == 0);
    dash_fmt_hms(t, 3600005u);   CHECK(strcmp(t, "41D 16H") == 0);
    CHECK(gfx_text_width("27.4", 2) == 46);
    CHECK(gfx_text_width("VDDA", 1) == 23);
}

static void test_button(void)
{
    dash_btn_t b = { 0, false };
    CHECK(!dash_btn(&b, true));
    CHECK(!dash_btn(&b, false)); /* bounce */
    CHECK(!dash_btn(&b, true));
    CHECK(!dash_btn(&b, true));
    CHECK(dash_btn(&b, true));   /* third press sample in a row */
    CHECK(!dash_btn(&b, true));  /* held: no repeat */
}

static void test_draw(void)
{
    static gfx_fb_t fb;
    gfx_clear(&fb);
    gfx_pixel(&fb, 5, 10, true);
    CHECK(fb.buf[1 * GFX_W + 5] == 0x04);
    CHECK(gfx_get(&fb, 5, 10));
    gfx_pixel(&fb, -1, 0, true);    /* clipped, must not crash */
    gfx_pixel(&fb, 128, 64, true);
    gfx_fill(&fb, 0, 0, 3, 8, true);
    CHECK(fb.buf[0] == 0xFF && fb.buf[2] == 0xFF && fb.buf[3] == 0x00);
    gfx_char(&fb, 10, 0, '1', 1, true);
    CHECK(fb.buf[10] == 0x00 && fb.buf[11] == 0x42 && fb.buf[12] == 0x7F); /* glyph '1' */
}

static void test_plan(void)
{
    static gfx_fb_t a, b;
    gfx_span_t s[GFX_MAX_SPANS];
    gfx_clear(&a);
    gfx_clear(&b);
    CHECK(gfx_plan(&a, &b, s, GFX_MAX_SPANS) == 0u);

    a.buf[3] = 0xFF;
    a.buf[9] = 0x01;
    a.buf[20] = 0x80;
    a.buf[2 * GFX_W + 127] = 0x10;
    size_t n = gfx_plan(&a, &b, s, GFX_MAX_SPANS);
    CHECK(n == 3u);
    CHECK(s[0].page == 0 && s[0].x0 == 3 && s[0].len == 7);   /* gap of 5 merged */
    CHECK(s[1].page == 0 && s[1].x0 == 20 && s[1].len == 1);  /* gap of 10 split */
    CHECK(s[2].page == 2 && s[2].x0 == 127 && s[2].len == 1);
    CHECK(gfx_plan_bytes(s, n) == 18u);
    CHECK(memcmp(a.buf, b.buf, GFX_BYTES) == 0);
    CHECK(gfx_plan(&a, &b, s, GFX_MAX_SPANS) == 0u);

    gfx_clear(&a);
    gfx_clear(&b);
    for (int x = 0; x < 128; x += 16) {
        a.buf[x] = 1;
    }
    n = gfx_plan(&a, &b, s, GFX_MAX_SPANS);
    CHECK(n == 4u);
    CHECK(s[3].x0 == 48 && s[3].len == 65); /* runs 5 to 8 folded into the 4th span */

    gfx_invalidate(&b, &a);
    n = gfx_plan(&a, &b, s, GFX_MAX_SPANS);
    CHECK(n == 8u && gfx_plan_bytes(s, n) == DASH_FULL_FRAME_BYTES);
}

int main(void)
{
    test_maths();
    test_hist();
    test_format();
    test_button();
    test_draw();
    test_plan();
    if (fails) {
        printf("%d checks failed\n", fails);
        return 1;
    }
    printf("all checks passed\n");
    return 0;
}
