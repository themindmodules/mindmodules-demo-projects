/* Tests for freq_meter.c. Build and run on a PC:
     gcc -std=c11 -Wall -I../App test_freq_meter.c ../App/freq_meter.c -o t && ./t
   Expected values come from tools/meter_model.py --vectors, which uses the
   same integer maths. */
#include "freq_meter.h"
#include <stdio.h>
#include <string.h>

static int fails;
static int checks;

#define CHECK(cond) do { checks++; if (!(cond)) { fails++; \
    printf("FAIL line %d: %s\n", __LINE__, #cond); } } while (0)

static void test_counters(void)
{
    ext_t e = { 3u };

    CHECK(cnt_diff(5u, 65530u, 16u) == 11u);
    CHECK(cnt_diff(5u, 0xFFFFFFFAu, 32u) == 11u);
    CHECK(cnt_diff(1000u, 400u, 32u) == 600u);

    /* overflow pending, capture in the lower half: after the wrap */
    CHECK(ext_capture(&e, 100u, true, 16u) == 262244ull);
    /* overflow pending, capture in the upper half: before the wrap */
    CHECK(ext_capture(&e, 65000u, true, 16u) == 261608ull);
    CHECK(ext_capture(&e, 100u, false, 16u) == 196708ull);
    e.hi = 1u;
    CHECK(ext_capture(&e, 5u, true, 32u) == 8589934597ull);
    ext_on_overflow(&e);
    CHECK(e.hi == 2u);
}

static void test_capture(void)
{
    cap_acc_t a;

    cap_acc_clear(&a);
    CHECK(cap_acc_add(&a, 100000u, 25000u));
    CHECK(!cap_acc_add(&a, 1u, 0u));            /* glitch */
    CHECK(!cap_acc_add(&a, 1000u, 1001u));      /* high longer than period */
    CHECK(cap_acc_add(&a, 100000u, 25000u));
    CHECK(a.n == 2u && a.sum_period == 200000u && a.sum_high == 50000u);

    CHECK(recip_freq_mhz(1000u, 100000000ull, 100000000u) == 1000000ull);
    CHECK(recip_freq_mhz(1u, 100000000ull, 100000000u) == 1000ull);
    CHECK(recip_freq_mhz(12345u, 99995139ull, 100000000u) == 12345600ull);
    CHECK(recip_freq_mhz(3u, 100000002ull, 100000000u) == 3000ull);
    CHECK(recip_freq_mhz(0u, 100ull, 100000000u) == 0ull);

    CHECK(duty_x100(25000u, 100000u) == 2500u);
    CHECK(duty_x100(1u, 3u) == 3333u);
    CHECK(duty_x100(2u, 3u) == 6667u);
    CHECK(duty_x100(5u, 5u) == 10000u);
    CHECK(duty_x100(5u, 0u) == 0u);
}

static void test_count_cal_range(void)
{
    CHECK(count_freq_mhz(1000000u, 1000u) == 1000000000ull);
    CHECK(count_freq_mhz(12346u, 1000u) == 12346000ull);
    CHECK(count_freq_mhz(1u, 300u) == 3333ull);
    CHECK(count_freq_mhz(1u, 0u) == 0ull);

    CHECK(apply_ppm(1000000ull, 50) == 1000050ull);
    CHECK(apply_ppm(1000000000ull, -20) == 999980000ull);
    CHECK(apply_ppm(7ull, 1) == 7ull);

    CHECK(range_next(RANGE_LOW, 39000000ull) == RANGE_LOW);
    CHECK(range_next(RANGE_LOW, 40000001ull) == RANGE_HIGH);
    CHECK(range_next(RANGE_HIGH, 35000000ull) == RANGE_HIGH);   /* hysteresis */
    CHECK(range_next(RANGE_HIGH, 29999999ull) == RANGE_LOW);
}

static void test_gen(void)
{
    gen_cfg_t g;

    CHECK(gen_compute(1000u, 2500u, 100000000u, &g));
    CHECK(g.psc == 1u && g.arr == 49999u && g.ccr == 12500u);
    CHECK(gen_actual_mhz(100000000u, &g) == 1000000ull);

    CHECK(gen_compute(1u, 5000u, 100000000u, &g));
    CHECK(g.psc == 1525u && g.arr == 65530u && g.ccr == 32766u);
    CHECK(gen_actual_mhz(100000000u, &g) == 1000ull);

    CHECK(gen_compute(1000000u, 5000u, 100000000u, &g));
    CHECK(g.psc == 0u && g.arr == 99u && g.ccr == 50u);

    CHECK(gen_compute(50000u, 3300u, 100000000u, &g));
    CHECK(g.psc == 0u && g.arr == 1999u && g.ccr == 660u);

    CHECK(gen_compute(7u, 5000u, 100000000u, &g));
    CHECK(g.psc == 217u && g.arr == 65530u && g.ccr == 32766u);

    CHECK(!gen_compute(50000001u, 5000u, 100000000u, &g));
    CHECK(!gen_compute(0u, 5000u, 100000000u, &g));
}

static void test_format(void)
{
    char b[32];

    fmt_freq(b, sizeof b, 999u);
    CHECK(strcmp(b, "0.999 Hz") == 0);
    fmt_freq(b, sizeof b, 1000000u);
    CHECK(strcmp(b, "1.000000 kHz") == 0);
    fmt_freq(b, sizeof b, 12345678u);
    CHECK(strcmp(b, "12.345678 kHz") == 0);
    fmt_freq(b, sizeof b, 999999999u);
    CHECK(strcmp(b, "999.999999 kHz") == 0);
    fmt_freq(b, sizeof b, 1000000000u);
    CHECK(strcmp(b, "1.000000 MHz") == 0);
    fmt_freq(b, sizeof b, 1234567890u);
    CHECK(strcmp(b, "1.234568 MHz") == 0);

    fmt_hz(b, sizeof b, 1000050u);
    CHECK(strcmp(b, "1000.050") == 0);
    fmt_duty(b, sizeof b, 2500u);
    CHECK(strcmp(b, "25.00") == 0);
    fmt_duty(b, sizeof b, 7u);
    CHECK(strcmp(b, "0.07") == 0);
    fmt_i32(b, sizeof b, -20);
    CHECK(strcmp(b, "-20") == 0);
    fmt_u64(b, sizeof b, 18446744073709551615ull);
    CHECK(strcmp(b, "18446744073709551615") == 0);

    /* a short buffer is cut, never overrun */
    fmt_freq(b, 5u, 1234567890u);
    CHECK(strcmp(b, "1.23") == 0);
}

static void test_commands(void)
{
    cmd_t c;

    CHECK(cmd_parse("").type == CMD_NONE);
    CHECK(cmd_parse("   ").type == CMD_NONE);
    CHECK(cmd_parse("status").type == CMD_STATUS);
    CHECK(cmd_parse("help").type == CMD_HELP);
    CHECK(cmd_parse("statusx").type == CMD_BAD);

    c = cmd_parse("gate 100");
    CHECK(c.type == CMD_GATE && c.a == 100);
    CHECK(cmd_parse("gate 150").type == CMD_BAD);
    CHECK(cmd_parse("gate 20000").type == CMD_BAD);
    CHECK(cmd_parse("gate").type == CMD_BAD);

    c = cmd_parse("cal -35");
    CHECK(c.type == CMD_CAL && c.a == -35);
    CHECK(cmd_parse("cal 5000").type == CMD_BAD);

    c = cmd_parse("gen 1000");
    CHECK(c.type == CMD_GEN && c.a == 1000 && c.b == 50);
    c = cmd_parse("gen 1000 25");
    CHECK(c.type == CMD_GEN && c.a == 1000 && c.b == 25);
    CHECK(cmd_parse("gen 1000 100").type == CMD_BAD);
    CHECK(cmd_parse("gen 2000000").type == CMD_BAD);
    CHECK(cmd_parse("gen off").type == CMD_GEN_OFF);
    CHECK(cmd_parse("gen 10x").type == CMD_BAD);

    c = cmd_parse("log off");
    CHECK(c.type == CMD_LOG && c.a == 0);
    c = cmd_parse("range high");
    CHECK(c.type == CMD_RANGE && c.a == 2);
    CHECK(cmd_parse("range fast").type == CMD_BAD);
    CHECK(cmd_parse("hello").type == CMD_BAD);
}

int main(void)
{
    test_counters();
    test_capture();
    test_count_cal_range();
    test_gen();
    test_format();
    test_commands();
    printf("%d checks, %d failed\n", checks, fails);
    return fails != 0;
}
