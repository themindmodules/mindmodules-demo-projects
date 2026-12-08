"""Discharge simulator for the 18650 capacity tester.

It contains a line by line Python port of firmware/capacity_tester/capacity_logic.h
(same integer maths) and drives it with a simple cell model, the PWM setpoint path,
ADC quantisation and a heatsink model. It writes a log in the same CSV format the
sketch prints on the serial port.

  python capacity_sim.py --selftest
  python capacity_sim.py --ma 500 --cutoff 3000 --capacity 2500 --out sample/sim_500ma.csv

Plain Python 3, no packages needed.
"""
import argparse
import math
import sys

# ---------------- port of capacity_logic.h ----------------
OVERSAMPLE = 16
ADC_SUM_FULL = 1023 * OVERSAMPLE
DIV_TOP, DIV_BOT = 100000, 27000
NTC_SERIES, NTC_R25, NTC_BETA, RAIL_MV = 100000, 10000, 3950.0, 5000
SET_TOP, SET_BOT = 10000, 2700
NO_CELL_MV, MIN_START_MV, MAX_START_MV = 500, 2500, 4350
HOT_C10, LOW_SAMPLES, RINT_AT_MS, CURRENT_CHECK_MS = 700, 3, 2000, 3000
MAX_RUN_MS = 16 * 3600 * 1000
KI = 16
CURRENTS = [250, 500, 1000]
CUTOFFS = [2800, 3000, 3200]
IDLE, RUNNING, DONE, FAULT = range(4)
REASONS = ["", "cutoff", "stopped", "timeout", "too hot", "no cell", "over 4.35V", "under 2.5V", "no current"]
R_NONE, R_CUTOFF, R_USER, R_TIMEOUT, R_HOT, R_NO_CELL, R_OVERVOLT, R_TOO_LOW, R_NO_CURRENT = range(9)


def sum_to_pin_mv(s, vref):
    return (s * vref + ADC_SUM_FULL // 2) // ADC_SUM_FULL


def sum_to_battery_mv(s, vref):
    num = (s * vref) // 16 * ((DIV_TOP + DIV_BOT) // 1000)
    den = (ADC_SUM_FULL // 16) * (DIV_BOT // 1000)
    return (num + den // 2) // den


def sum_to_load_ma(s, vref, shunt_mohm):
    return (sum_to_pin_mv(s, vref) * 1000 + shunt_mohm // 2) // shunt_mohm


def sum_to_temp_c10(s, vref):
    mv = sum_to_pin_mv(s, vref)
    if s >= ADC_SUM_FULL - OVERSAMPLE or mv >= RAIL_MV:
        return -999
    if mv == 0:
        return 1500
    r = NTC_SERIES * mv / (RAIL_MV - mv)
    c = 1.0 / (1.0 / 298.15 + math.log(r / NTC_R25) / NTC_BETA) - 273.15
    c = min(c, 150.0)
    return int(c * 10 + (0.5 if c >= 0 else -0.5))


def feed_forward_duty(ma, shunt_mohm):
    mv = ma * shunt_mohm // 1000
    d = (mv * 255 * (SET_TOP + SET_BOT) + RAIL_MV * SET_BOT // 2) // (RAIL_MV * SET_BOT)
    return min(d, 255)


class Tester:
    def __init__(self):
        self.state, self.reason = IDLE, R_NONE
        self.cur_idx, self.cut_idx = 1, 1
        self.elapsed = 0
        self.uah = self.rem_mams = self.uwh = self.rem_mwms = 0
        self.open_mv = self.rint = 0
        self.rint_done = False
        self.low = 0
        self.pwm_acc = 0
        self.last = (0, 0, 0)

    target = property(lambda self: CURRENTS[self.cur_idx])
    cutoff = property(lambda self: CUTOFFS[self.cut_idx])

    def stop(self, why):
        self.reason = why
        self.state = DONE if why in (R_CUTOFF, R_USER, R_TIMEOUT) else FAULT
        self.pwm_acc = 0

    def start(self, mv, shunt):
        if self.state == RUNNING:
            return R_NONE
        bad = R_NO_CELL if mv < NO_CELL_MV else R_OVERVOLT if mv > MAX_START_MV else R_TOO_LOW if mv < MIN_START_MV else R_NONE
        if bad:
            self.stop(bad)
            return bad
        self.state, self.reason, self.elapsed = RUNNING, R_NONE, 0
        self.uah = self.rem_mams = self.uwh = self.rem_mwms = 0
        self.open_mv, self.rint, self.rint_done, self.low = mv, 0, False, 0
        self.pwm_acc = feed_forward_duty(self.target, shunt) << 8
        return R_NONE

    def step(self, mv, ma, t10, dt):
        self.last = (mv, ma, t10)
        if self.state != RUNNING:
            return 0
        self.rem_mams += ma * dt
        self.uah += self.rem_mams // 3600
        self.rem_mams %= 3600
        self.rem_mwms += (mv * ma // 1000) * dt
        self.uwh += self.rem_mwms // 3600
        self.rem_mwms %= 3600
        self.elapsed += dt
        if not self.rint_done and self.elapsed >= RINT_AT_MS:
            self.rint_done = True
            if ma > 50 and self.open_mv > mv:
                self.rint = (self.open_mv - mv) * 1000 // ma
        if t10 >= HOT_C10:
            self.stop(R_HOT); return 0
        if mv < NO_CELL_MV:
            self.stop(R_NO_CELL); return 0
        if self.elapsed >= CURRENT_CHECK_MS and ma < self.target // 2:
            self.stop(R_NO_CURRENT); return 0
        if mv < self.cutoff:
            self.low += 1
            if self.low >= LOW_SAMPLES:
                self.stop(R_CUTOFF); return 0
        else:
            self.low = 0
        if self.elapsed >= MAX_RUN_MS:
            self.stop(R_TIMEOUT); return 0
        self.pwm_acc += (self.target - ma) * KI
        self.pwm_acc = max(0, min(self.pwm_acc, 255 << 8))
        return min((self.pwm_acc + 128) >> 8, 255)


# ---------------- models ----------------
# Open circuit voltage of a typical NMC 18650 against state of charge (rough, from public datasheet curves)
OCV = [(0.00, 2.75), (0.02, 3.10), (0.05, 3.30), (0.10, 3.45), (0.20, 3.55), (0.30, 3.61), (0.40, 3.66),
       (0.50, 3.72), (0.60, 3.80), (0.70, 3.88), (0.80, 3.96), (0.90, 4.05), (1.00, 4.18)]


def ocv(soc):
    soc = max(0.0, min(1.0, soc))
    for (s0, v0), (s1, v1) in zip(OCV, OCV[1:]):
        if soc <= s1:
            return v0 + (v1 - v0) * (soc - s0) / (s1 - s0)
    return OCV[-1][1]


def adc_sum(volts, vref_true_mv):
    """16 ADC reads of a pin voltage with the real reference."""
    code = int(volts * 1000.0 / vref_true_mv * 1023 + 0.5)
    return max(0, min(1023, code)) * OVERSAMPLE


def simulate(ma, cutoff, capacity_mah, rint_ohm=0.08, rail_v=4.92, vref_true=1085, vref_cfg=1100,
             shunt_true=1.0, rth=9.0, tau_s=300.0, ambient=25.0, out=None):
    t = Tester()
    t.cur_idx = CURRENTS.index(ma)
    t.cut_idx = CUTOFFS.index(cutoff)
    charge_used = 0.0
    temp = ambient
    rows = []

    def measure(i_load):
        v_cell = ocv(1.0 - charge_used / capacity_mah) - i_load * rint_ohm
        mv = sum_to_battery_mv(adc_sum(v_cell * DIV_BOT / (DIV_TOP + DIV_BOT), vref_true), vref_cfg)
        mA = sum_to_load_ma(adc_sum(i_load * shunt_true, vref_true), vref_cfg, 1000)
        r_ntc = NTC_R25 * math.exp(NTC_BETA * (1.0 / (temp + 273.15) - 1.0 / 298.15))
        t10 = sum_to_temp_c10(adc_sum(rail_v * r_ntc / (r_ntc + NTC_SERIES), vref_true), vref_cfg)
        return mv, mA, t10, v_cell

    mv, _, _, _ = measure(0.0)
    if t.start(mv, 1000) != R_NONE:
        return t, rows
    duty = t.pwm_acc >> 8
    dt = 250
    true_mah = 0.0
    while t.state == RUNNING:
        # load current set by the PWM path: rail * duty, divided, across the true shunt
        i_load = rail_v * duty / 255.0 * SET_BOT / (SET_TOP + SET_BOT) / shunt_true
        charge_used += i_load * 1000.0 * dt / 3.6e6
        true_mah += i_load * 1000.0 * dt / 3.6e6
        mv, mA, t10, v_cell = measure(i_load)
        p_fet = max(0.0, (v_cell - 0.4 - i_load * shunt_true - i_load * 0.05) * i_load)  # 0.4 V across D1
        temp += (ambient + p_fet * rth - temp) * (dt / 1000.0) / tau_s
        duty = t.step(mv, mA, t10, dt)
        if t.elapsed % 10000 == 0 or t.state != RUNNING:
            rows.append((t.elapsed // 1000, mv, mA, t.uah // 1000, t.uwh // 1000, t10 // 10))
    if out:
        with open(out, "w", encoding="utf-8", newline="\n") as f:
            f.write("# simulated run: %d mA, cut-off %d mV, model cell %d mAh, Rint %.0f mOhm\n"
                    % (ma, cutoff, capacity_mah, rint_ohm * 1000))
            f.write("t_s,mv,ma,mah,mwh,temp_c\n")
            for r in rows:
                f.write(",".join(str(x) for x in r) + "\n")
            f.write("# end reason=%s mah=%d mwh=%d open_mv=%d rint_mohm=%d target_ma=%d cutoff_mv=%d\n"
                    % (REASONS[t.reason], t.uah // 1000, t.uwh // 1000, t.open_mv, t.rint, ma, cutoff))
    t.true_mah = true_mah
    t.peak_temp = max(r[5] for r in rows) if rows else 0
    return t, rows


# ---------------- self test (same cases as firmware/test/logic_check.cpp) ----------------
def selftest():
    fails = []

    def check(cond, name):
        if not cond:
            fails.append(name)

    check(abs(sum_to_battery_mv(13286, 1100) - 4200) <= 3, "battery 4.2 V")
    check(abs(sum_to_battery_mv(9490, 1100) - 3000) <= 3, "battery 3.0 V")
    check(abs(sum_to_load_ma(7440, 1100, 1000) - 500) <= 1, "500 mA")
    check(abs(sum_to_load_ma(7440, 1100, 1020) - 490) <= 1, "shunt 1.02")
    check(abs(sum_to_temp_c10(6763, 1100) - 250) <= 5, "25 C")
    check(abs(sum_to_temp_c10(1287, 1100) - 700) <= 10, "70 C")
    check(sum_to_temp_c10(ADC_SUM_FULL, 1100) == -999, "NTC open")
    check(sum_to_temp_c10(0, 1100) >= HOT_C10, "NTC short")
    for ma, d in ((1000, 240), (500, 120), (250, 60)):
        check(abs(feed_forward_duty(ma, 1000) - d) <= 1, "feed forward %d" % ma)

    for mv, why in ((200, R_NO_CELL), (4400, R_OVERVOLT), (2300, R_TOO_LOW)):
        t = Tester()
        check(t.start(mv, 1000) == why and t.state == FAULT, "refuse %d" % mv)

    t = Tester(); t.start(3800, 1000)
    for _ in range(14400):
        t.step(3700, 500, 300, 250)
    check(t.uah == 500000 and t.uwh == 1850000 and t.state == RUNNING, "one hour count")

    t = Tester(); t.start(4100, 1000)
    for _ in range(8):
        t.step(4060, 500, 250, 250)
    check(t.rint == 80, "rint 80 mOhm")

    t = Tester(); t.start(3500, 1000)
    for _ in range(20):
        t.step(3400, 500, 300, 250)
    for mv in (2990, 2990, 3010, 2990, 2990):
        t.step(mv, 500, 300, 250)
    check(t.state == RUNNING, "cut-off needs 3 in a row")
    check(t.step(2990, 500, 300, 250) == 0 and t.state == DONE and t.reason == R_CUTOFF, "cut-off stops")

    t = Tester(); t.start(4000, 1000); t.step(3900, 500, 705, 250)
    check(t.reason == R_HOT, "hot")
    t = Tester(); t.start(4000, 1000)
    for _ in range(11):
        t.step(4000, 0, 300, 250)
    check(t.state == RUNNING, "no current grace")
    t.step(4000, 0, 300, 250)
    check(t.reason == R_NO_CURRENT, "no current")

    t = Tester(); t.start(4000, 1000)
    d0 = t.pwm_acc >> 8
    d1 = t.step(4000, 450, 300, 250)
    d2 = t.step(4000, 560, 300, 250)
    check(d1 > d0 and d2 < d1, "regulator direction")

    if fails:
        print("selftest FAILED:", ", ".join(fails))
        return 1
    print("selftest passed (%s)" % "port of capacity_logic.h")
    return 0


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--selftest", action="store_true")
    ap.add_argument("--ma", type=int, default=500, choices=CURRENTS)
    ap.add_argument("--cutoff", type=int, default=3000, choices=CUTOFFS)
    ap.add_argument("--capacity", type=float, default=2500.0, help="model cell capacity in mAh")
    ap.add_argument("--vref-true", type=int, default=1085, help="real internal reference of the modelled chip, mV")
    ap.add_argument("--vref-cfg", type=int, default=1100, help="VREF_MV value set in the sketch, mV")
    ap.add_argument("--out")
    a = ap.parse_args()
    if a.selftest:
        sys.exit(selftest())
    t, rows = simulate(a.ma, a.cutoff, a.capacity, vref_true=a.vref_true, vref_cfg=a.vref_cfg, out=a.out)
    print("end: %s after %.2f h" % (REASONS[t.reason], t.elapsed / 3.6e6))
    print("tester counted: %d mAh, %d mWh, Rint %d mOhm, open %d mV"
          % (t.uah // 1000, t.uwh // 1000, t.rint, t.open_mv))
    print("true charge drawn in the model: %.0f mAh (error %.1f %%)"
          % (t.true_mah, 100.0 * (t.uah / 1000.0 - t.true_mah) / t.true_mah))
    avg_ma = sum(r[2] for r in rows[1:]) / max(1, len(rows) - 1)
    print("average logged current: %.0f mA, peak heatsink temp: %d C" % (avg_ma, t.peak_temp))


if __name__ == "__main__":
    main()
