/* Frequency and duty meter: pure logic, no HAL.
   Everything in here can be built and tested on a PC.

   Units used everywhere:
     frequency  milli-hertz (mHz) in a uint64_t, so 1 kHz = 1000000
     duty       0.01 percent steps, so 25.00 % = 2500
     ticks      timer clock periods (10 ns at 100 MHz) */
#ifndef FREQ_METER_H
#define FREQ_METER_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/* ---- counter arithmetic and overflow handling ---- */

/* Edges or ticks between two reads of a free running counter that is
   'bits' wide (16 or 32). Correct across one wrap of the counter. */
uint32_t cnt_diff(uint32_t now, uint32_t prev, unsigned bits);

/* Extends a 16 or 32 bit capture value to 64 bits using an overflow
   count kept by the update interrupt. 'ovf_pending' is the update flag
   as read in the capture interrupt, before the overflow is counted.
   See docs/overflow.md for why the half range test is needed. */
typedef struct {
    uint32_t hi;    /* overflows counted so far */
} ext_t;

void ext_on_overflow(ext_t *e);
uint64_t ext_capture(const ext_t *e, uint32_t ccr, bool ovf_pending, unsigned bits);

/* ---- reciprocal method: sum of captured periods ---- */

#define CAP_MIN_TICKS 2u    /* shorter captures are treated as glitches */

typedef struct {
    uint32_t n;             /* periods added */
    uint64_t sum_period;    /* ticks */
    uint64_t sum_high;      /* ticks */
} cap_acc_t;

void cap_acc_clear(cap_acc_t *a);
/* Returns false and ignores the sample if it cannot be a real period. */
bool cap_acc_add(cap_acc_t *a, uint32_t period, uint32_t high);

/* f = n x tclk / sum, rounded, in mHz. 0 if there is nothing to divide. */
uint64_t recip_freq_mhz(uint32_t n, uint64_t sum_ticks, uint32_t tclk_hz);

/* high / period in 0.01 % steps, rounded, clamped to 0..10000. */
uint32_t duty_x100(uint64_t high, uint64_t period);

/* ---- counting method: edges in a fixed gate ---- */

uint64_t count_freq_mhz(uint32_t counts, uint32_t gate_ms);

/* ---- calibration ---- */

/* ppm = how fast the timer clock really is compared with nominal.
   Positive if the clock runs fast. Both methods scale the same way. */
uint64_t apply_ppm(uint64_t f_mhz, int32_t ppm);

/* ---- range selection with hysteresis ---- */

typedef enum { RANGE_LOW = 0, RANGE_HIGH = 1 } range_t;

#define RANGE_UP_MHZ    40000000ull    /* above 40 kHz go to counting */
#define RANGE_DOWN_MHZ  30000000ull    /* below 30 kHz go back to capture */

range_t range_next(range_t cur, uint64_t f_mhz);

/* ---- test signal generator on a 16 bit timer ---- */

typedef struct {
    uint32_t psc;
    uint32_t arr;
    uint32_t ccr;
} gen_cfg_t;

/* Picks the smallest prescaler that fits a 16 bit ARR, so the duty has
   the finest steps possible. Returns false if f or duty is out of range. */
bool gen_compute(uint32_t f_hz, uint32_t duty_x100_in, uint32_t tclk_hz, gen_cfg_t *g);
uint64_t gen_actual_mhz(uint32_t tclk_hz, const gen_cfg_t *g);

/* ---- text output, no printf needed ---- */

size_t fmt_u64(char *buf, size_t n, uint64_t v);
size_t fmt_i32(char *buf, size_t n, int32_t v);
size_t fmt_hz(char *buf, size_t n, uint64_t f_mhz);     /* "1000.000" */
size_t fmt_freq(char *buf, size_t n, uint64_t f_mhz);   /* "1.000000 kHz" */
size_t fmt_duty(char *buf, size_t n, uint32_t d);       /* "25.00" */

/* ---- serial commands ---- */

typedef enum {
    CMD_NONE = 0,
    CMD_BAD,
    CMD_HELP,
    CMD_STATUS,
    CMD_GATE,       /* a = gate in ms */
    CMD_CAL,        /* a = ppm */
    CMD_GEN,        /* a = Hz, b = duty percent */
    CMD_GEN_OFF,
    CMD_LOG,        /* a = 1 on, 0 off */
    CMD_RANGE       /* a = 0 auto, 1 low, 2 high */
} cmd_type_t;

typedef struct {
    cmd_type_t type;
    int32_t a;
    int32_t b;
} cmd_t;

#define GATE_MIN_MS   100
#define GATE_MAX_MS   10000
#define CAL_MAX_PPM   1000
#define GEN_MAX_HZ    1000000

cmd_t cmd_parse(const char *line);

#endif
