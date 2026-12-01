"""Model of the frequency meter maths, in plain Python (no packages needed).

  python tools/meter_model.py            accuracy table for both methods
  python tools/meter_model.py --ovf      random test of the 16 bit overflow extension
  python tools/meter_model.py --vectors  expected values used in test_freq_meter.c

The functions at the top are line by line copies of freq_meter.c using integer
maths, so the numbers printed here are the numbers the firmware should give.
The signal model is ideal: perfect edges, no noise, no jitter, an exact clock.
"""
import random
import sys

TCLK = 100_000_000
RANGE_UP = 40_000_000      # mHz
RANGE_DOWN = 30_000_000


# ---- copies of freq_meter.c ----

def cnt_diff(now, prev, bits):
    mask = 0xFFFFFFFF if bits >= 32 else (1 << bits) - 1
    return (now - prev) & mask


def ext_capture(hi, ccr, ovf_pending, bits):
    half = 1 << (bits - 1)
    if ovf_pending and ccr < half:
        hi += 1
    return (hi << bits) | ccr


def recip_freq_mhz(n, sum_ticks, tclk):
    if n == 0 or sum_ticks == 0:
        return 0
    return (n * tclk * 1000 + sum_ticks // 2) // sum_ticks


def duty_x100(high, period):
    if period == 0:
        return 0
    if high >= period:
        return 10000
    return (high * 10000 + period // 2) // period


def count_freq_mhz(counts, gate_ms):
    if gate_ms == 0:
        return 0
    return (counts * 1_000_000 + gate_ms // 2) // gate_ms


def apply_ppm(f, ppm):
    k = 1_000_000 + ppm
    if k <= 0:
        return 0
    return (f * k + 500_000) // 1_000_000


def range_next(cur, f):
    if cur == 0 and f > RANGE_UP:
        return 1
    if cur == 1 and f < RANGE_DOWN:
        return 0
    return cur


def gen_compute(f_hz, d, tclk):
    if f_hz == 0 or f_hz > tclk // 2 or d > 10000:
        return None
    total = (tclk + f_hz // 2) // f_hz
    div = (total + 65535) // 65536
    if div == 0 or div > 65536:
        return None
    top = (total + div // 2) // div
    if top < 2:
        return None
    return div - 1, top - 1, (top * d + 5000) // 10000


def gen_actual_mhz(tclk, psc, arr):
    den = (psc + 1) * (arr + 1)
    return (tclk * 1000 + den // 2) // den


def fmt_freq(f):
    if f < 1_000_000:
        return "%d.%03d Hz" % (f // 1000, f % 1000)
    if f < 1_000_000_000:
        return "%d.%06d kHz" % (f // 1_000_000, f % 1_000_000)
    hz = (f + 500) // 1000
    return "%d.%06d MHz" % (hz // 1_000_000, hz % 1_000_000)


# ---- ideal signal through both methods ----

def simulate(f_true, duty, gate_ms, rng):
    """One window of each method for a square wave with a random phase.
    Returns (capture mHz, capture duty, periods, count mHz, edges)."""
    period_s = 1.0 / f_true
    phase = rng.random() * period_s
    t0 = 0.0
    t1 = gate_ms / 1000.0
    # the firmware keeps a capture window open until one full period has ended
    t1_cap = max(t1, phase + 1.0001 * period_s)

    # TIM5: timestamps of rising edges quantised to the timer clock.
    # In PWM input mode CCR1 is the tick count between two rising edges.
    k0 = 0
    rises = []
    k = k0
    while True:
        t = phase + k * period_s
        if t > t1_cap:
            break
        rises.append(int(t * TCLK))
        k += 1
    n = 0
    s_per = 0
    s_high = 0
    for i in range(1, len(rises)):
        per = rises[i] - rises[i - 1]
        fall = int((phase + (i - 1) * period_s + duty * period_s) * TCLK)
        high = fall - rises[i - 1]
        if per >= 2 and high <= per:
            n += 1
            s_per += per
            s_high += high
    f_cap = recip_freq_mhz(n, s_per, TCLK)
    d_cap = duty_x100(s_high, s_per)

    # TIM2: rising edges inside [t0, t1)
    edges = 0
    i = 0
    while phase + i * period_s < t1:
        if phase + i * period_s >= t0:
            edges += 1
        i += 1
    f_cnt = count_freq_mhz(edges, gate_ms)
    return f_cap, d_cap, n, f_cnt, edges


def accuracy_table():
    rng = random.Random(15)
    gate = 1000
    print("Gate %d ms, timer clock %d MHz, ideal 25 %% duty signal, worst of 20 random phases" % (gate, TCLK // 1_000_000))
    print("%-12s %-8s %14s %14s %10s  %s" % ("f_true", "method", "worst err ppm", "periods/edges", "duty err", "auto range uses"))
    for f_true in [1.00031, 7.3127, 50.0021, 999.9713, 12_345.67, 39_001.3, 41_001.7, 100_003.1, 500_011.3, 999_983.7]:
        f_mhz_true = f_true * 1000.0
        worst_cap = 0.0
        worst_cnt = 0.0
        worst_duty = 0.0
        n_last = 0
        e_last = 0
        for _ in range(20):
            if f_true > 60_000:
                # capture would flood the interrupt; only check counting
                n = 0
                f_cap = 0
                d_cap = 0
                _, _, _, f_cnt, e = simulate_count_only(f_true, gate, rng)
            else:
                f_cap, d_cap, n, f_cnt, e = simulate(f_true, 0.25, gate, rng)
            if n:
                worst_cap = max(worst_cap, abs(f_cap - f_mhz_true) / f_mhz_true * 1e6)
                worst_duty = max(worst_duty, abs(d_cap - 2500) / 100.0)
            worst_cnt = max(worst_cnt, abs(f_cnt - f_mhz_true) / f_mhz_true * 1e6)
            n_last, e_last = n, e
        uses = "count" if f_true * 1000 > RANGE_UP else "capture"
        if n_last:
            print("%-12s %-8s %14.3f %14d %9.3f%%  %s" % (f_true, "capture", worst_cap, n_last, worst_duty, uses))
        print("%-12s %-8s %14.1f %14d %10s  %s" % (f_true, "count", worst_cnt, e_last, "", uses))
    print()
    print("Capture: the timer gives about 1 tick in the whole window (0.01 ppm at a 1 s gate).")
    print("Below about 100 Hz the error you see is the 1 mHz output unit, not the timer.")
    print("Count: up to 1 edge per window, so it is large at low frequency and only small")
    print("above about 100 kHz. That is why the meter switches methods at 40 kHz.")


def simulate_count_only(f_true, gate_ms, rng):
    period_s = 1.0 / f_true
    phase = rng.random() * period_s
    t1 = gate_ms / 1000.0
    edges = int((t1 - phase) / period_s) + 1 if phase < t1 else 0
    return 0, 0, 0, count_freq_mhz(edges, gate_ms), edges


def overflow_test():
    """Random test of ext_capture for a 16 bit timer.

    A capture happens at true tick time tc. The interrupt starts L ticks later.
    Overflows at or before tc - L2 were already counted by earlier interrupts.
    An overflow in (tc - L2, tc + L] is still pending when the capture is read.
    L2 <= L is how long the overflow had to wait because the interrupt was busy.
    """
    bits = 16
    rng = random.Random(1)
    for max_lat, label in [(30_000, "latency up to 30000 ticks"), (40_000, "latency up to 40000 ticks")]:
        bad = 0
        trials = 200_000
        for _ in range(trials):
            tc = rng.randrange(1 << 16, 1 << 40)
            lat = rng.randrange(0, max_lat + 1)
            lat2 = rng.randrange(0, lat + 1)
            te = tc + lat
            counted = (tc - lat2) >> bits          # wraps at or before tc - lat2
            pending = (te >> bits) > counted       # a wrap in (tc - lat2, te]
            got = ext_capture(counted, tc & 0xFFFF, pending, bits)
            if got != tc:
                bad += 1
        print("%-28s %d of %d wrong" % (label, bad, trials))
    print("The half range rule is exact while the interrupt delay stays under half the")
    print("counter range (32768 ticks for 16 bits). Above that it can pick the wrong side.")

    # wrap safe difference
    assert cnt_diff(5, 65530, 16) == 11
    assert cnt_diff(5, 0xFFFFFFFA, 32) == 11
    print("cnt_diff across a wrap: ok")


def vectors():
    print("recip 1 kHz: 1000 periods of 100000 ticks ->", recip_freq_mhz(1000, 100_000_000, TCLK))
    print("recip 1 Hz: 1 period of 100000000 ticks ->", recip_freq_mhz(1, 100_000_000, TCLK))
    print("recip 12345.6 Hz sum for 12345 periods ->", recip_freq_mhz(12345, 99_995_139, TCLK))
    print("recip 3 periods of 33333334 ticks ->", recip_freq_mhz(3, 100_000_002, TCLK))
    print("duty 25000/100000 ->", duty_x100(25000, 100000))
    print("duty 1/3 ->", duty_x100(1, 3), " 2/3 ->", duty_x100(2, 3))
    print("count 1000000 edges in 1000 ms ->", count_freq_mhz(1_000_000, 1000))
    print("count 12346 edges in 1000 ms ->", count_freq_mhz(12346, 1000))
    print("count 1 edge in 300 ms ->", count_freq_mhz(1, 300))
    print("ppm +50 on 1 kHz ->", apply_ppm(1_000_000, 50))
    print("ppm -20 on 1 MHz ->", apply_ppm(1_000_000_000, -20))
    print("ppm +1 on 7 mHz ->", apply_ppm(7, 1))
    for f, d in [(1000, 2500), (1, 5000), (1_000_000, 5000), (50_000, 3300), (7, 5000)]:
        g = gen_compute(f, d, TCLK)
        print("gen", f, d, "->", g, "actual", gen_actual_mhz(TCLK, g[0], g[1]))
    print("gen 50000001 ->", gen_compute(50_000_001, 5000, TCLK))
    for f in [999, 1_000_000, 12_345_678, 999_999_999, 1_000_000_000, 1_234_567_890, 1_000_000_499]:
        print("fmt_freq", f, "->", fmt_freq(f))
    print("ext16 hi=3 ccr=100 pending ->", ext_capture(3, 100, True, 16))
    print("ext16 hi=3 ccr=65000 pending ->", ext_capture(3, 65000, True, 16))
    print("ext16 hi=3 ccr=100 not pending ->", ext_capture(3, 100, False, 16))
    print("ext32 hi=1 ccr=5 pending ->", ext_capture(1, 5, True, 32))


if __name__ == "__main__":
    if "--ovf" in sys.argv:
        overflow_test()
    elif "--vectors" in sys.argv:
        vectors()
    else:
        accuracy_table()
