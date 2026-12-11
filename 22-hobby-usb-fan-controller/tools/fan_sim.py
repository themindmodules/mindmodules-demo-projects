"""Python port of firmware/fan_controller/fan_logic.h, with a self test and a simple thermal model.

  python fan_sim.py --selftest          run the same checks as firmware/test/logic_check.cpp
  python fan_sim.py --auto out.csv      simulate AUTO mode in a warm box for 40 minutes, write a CSV
  python fan_sim.py --svg out.csv out.svg   plot a CSV from --auto as an SVG

Keep this file in step with fan_logic.h. Integer maths matches the C++ (truncating division).
No third-party packages.
"""
import math
import sys

TICK_MS = 20
KICK_TICKS = 25
DEBOUNCE_TICKS = 3
BLINK_TICKS = 12
DUTY_MAX = 1000
DUTY_MIN = 300
RAMP_UP = 20
RAMP_DOWN = 10
POT_OFF_BELOW = 40
POT_ON_ABOVE = 60
ADC_MAX = 1023
NTC_R25 = 10000.0
NTC_BETA = 3950.0
PULLUP_R = 10000.0
NTC_OPEN_ADC = 1010
NTC_SHORT_ADC = 15
TEMP_FAULT = -32000
T_ON_C10 = 280
T_OFF_C10 = 260
T_FULL_C10 = 400
MANUAL, AUTO = 0, 1


def cdiv(a, b):
    """C style integer division (truncates towards zero)."""
    q = abs(a) // abs(b)
    return q if (a >= 0) == (b >= 0) else -q


class Controller:
    def __init__(self, mode=MANUAL):
        self.mode = AUTO if mode == AUTO else MANUAL
        self.pot_filt = 0
        self.pot_on = False
        self.auto_on = False
        self.out = 0
        self.kick = 0
        self.btn_stable = False
        self.btn_count = 0
        self.blink = 0
        self.led_phase = False
        self.fault = False
        self.last_temp = TEMP_FAULT
        self.last_target = 0

    def filter_pot(self, adc):
        adc = min(adc, ADC_MAX)
        target = adc * 4
        diff = target - self.pot_filt
        self.pot_filt += cdiv(diff, 4)
        if diff != 0 and cdiv(diff, 4) == 0:
            self.pot_filt = target
        return self.pot_filt // 4

    def pot_to_duty(self, pot):
        if self.pot_on and pot < POT_OFF_BELOW:
            self.pot_on = False
        elif not self.pot_on and pot > POT_ON_ABOVE:
            self.pot_on = True
        if not self.pot_on:
            return 0
        if pot <= POT_ON_ABOVE:
            return DUTY_MIN
        return DUTY_MIN + (pot - POT_ON_ABOVE) * (DUTY_MAX - DUTY_MIN) // (ADC_MAX - POT_ON_ABOVE)

    def temp_to_duty(self, t10):
        if t10 == TEMP_FAULT:
            self.fault = True
            self.auto_on = True
            return DUTY_MAX
        self.fault = False
        if self.auto_on and t10 < T_OFF_C10:
            self.auto_on = False
        elif not self.auto_on and t10 >= T_ON_C10:
            self.auto_on = True
        if not self.auto_on:
            return 0
        if t10 <= T_ON_C10:
            return DUTY_MIN
        if t10 >= T_FULL_C10:
            return DUTY_MAX
        return DUTY_MIN + (t10 - T_ON_C10) * (DUTY_MAX - DUTY_MIN) // (T_FULL_C10 - T_ON_C10)

    def step_output(self, target):
        if target == 0:
            self.out = 0
            self.kick = 0
            return 0
        if self.out == 0:
            self.kick = KICK_TICKS
            self.out = DUTY_MAX
            return self.out
        if self.kick > 0:
            self.kick -= 1
            return self.out
        if target > self.out:
            self.out += min(RAMP_UP, target - self.out)
        elif target < self.out:
            self.out -= min(RAMP_DOWN, self.out - target)
        return self.out

    def button_pressed(self, raw):
        if raw == self.btn_stable:
            self.btn_count = 0
            return False
        self.btn_count += 1
        if self.btn_count < DEBOUNCE_TICKS:
            return False
        self.btn_count = 0
        self.btn_stable = raw
        return raw

    def led_on(self):
        if self.mode == MANUAL:
            return False
        if not self.fault:
            return True
        self.blink += 1
        if self.blink >= BLINK_TICKS:
            self.blink = 0
            self.led_phase = not self.led_phase
        return self.led_phase

    def tick(self, pot_adc, ntc_adc, btn):
        changed = False
        if self.button_pressed(btn):
            self.mode = AUTO if self.mode == MANUAL else MANUAL
            changed = True
        pot = self.filter_pot(pot_adc)
        self.last_temp = adc_to_temp_c10(ntc_adc)
        pot_duty = self.pot_to_duty(pot)
        auto_duty = self.temp_to_duty(self.last_temp)
        self.last_target = auto_duty if self.mode == AUTO else pot_duty
        return self.step_output(self.last_target), changed


def adc_to_temp_c10(adc):
    if adc > NTC_OPEN_ADC or adc < NTC_SHORT_ADC:
        return TEMP_FAULT
    r = PULLUP_R * adc / (ADC_MAX - adc)
    inv_t = 1.0 / 298.15 + math.log(r / NTC_R25) / NTC_BETA
    return int(round((1.0 / inv_t - 273.15) * 10.0))


def temp_to_adc(t_c):
    """Ideal ADC reading for a temperature (used by the model and the tests)."""
    r = NTC_R25 * math.exp(NTC_BETA * (1.0 / (t_c + 273.15) - 1.0 / 298.15))
    return int(round(ADC_MAX * r / (r + PULLUP_R)))


def duty_to_compare(duty, top):
    if duty >= DUTY_MAX:
        return top
    return (duty * top + DUTY_MAX // 2) // DUTY_MAX


# ---------- self test (same checks as logic_check.cpp) ----------
def selftest():
    fails = []

    def check(cond, what):
        if not cond:
            fails.append(what)

    check(abs(adc_to_temp_c10(512) - 250) <= 3, "ntc 25C")
    check(abs(adc_to_temp_c10(478) - 280) <= 3, "ntc 28C")
    check(abs(adc_to_temp_c10(355) - 400) <= 3, "ntc 40C")
    check(adc_to_temp_c10(1023) == TEMP_FAULT, "ntc open")
    check(adc_to_temp_c10(0) == TEMP_FAULT, "ntc short")
    check(adc_to_temp_c10(1010) != TEMP_FAULT, "ntc edge high")
    check(adc_to_temp_c10(15) != TEMP_FAULT, "ntc edge low")

    c = Controller(MANUAL)
    check(c.pot_to_duty(0) == 0, "pot 0")
    check(c.pot_to_duty(50) == 0, "pot band off")
    check(c.pot_to_duty(61) == DUTY_MIN, "pot on")
    check(c.pot_to_duty(50) == DUTY_MIN, "pot band on")
    check(c.pot_to_duty(39) == 0, "pot off")
    check(c.pot_to_duty(1023) == DUTY_MAX, "pot max")
    check(abs(c.pot_to_duty(542) - 650) <= 2, "pot mid")

    c = Controller(AUTO)
    check(c.temp_to_duty(270) == 0, "auto below")
    check(c.temp_to_duty(280) == DUTY_MIN, "auto start")
    check(c.temp_to_duty(265) == DUTY_MIN, "auto hysteresis")
    check(c.temp_to_duty(259) == 0, "auto stop")
    check(c.temp_to_duty(340) == 650, "auto mid")
    check(c.temp_to_duty(450) == DUTY_MAX, "auto max")
    check(not c.fault, "no fault")
    check(c.temp_to_duty(TEMP_FAULT) == DUTY_MAX and c.fault, "fault fail safe")

    c = Controller(MANUAL)
    check(c.step_output(400) == DUTY_MAX, "kick")
    check(all(c.step_output(400) == DUTY_MAX for _ in range(KICK_TICKS)), "kick hold")
    check(c.step_output(400) == DUTY_MAX - RAMP_DOWN, "ramp down")
    for _ in range(200):
        c.step_output(400)
    check(c.out == 400, "settle")
    check(c.step_output(1000) == 400 + RAMP_UP, "ramp up")
    check(c.step_output(0) == 0, "stop")
    check(c.step_output(300) == DUTY_MAX, "kick again")

    c = Controller(MANUAL)
    check(not c.button_pressed(True), "btn 1")
    check(not c.button_pressed(False), "btn glitch")
    edges = sum(1 for _ in range(10) if c.button_pressed(True))
    check(edges == 1, "btn press")
    edges += sum(1 for _ in range(10) if c.button_pressed(False))
    check(edges == 1, "btn release")

    c = Controller(MANUAL)
    for _ in range(50):
        c.tick(20, 512, False)
    check(c.out == 0 and not c.led_on(), "idle")
    for _ in range(5):
        c.tick(20, 512, True)
    check(c.mode == AUTO and c.led_on(), "mode switch")
    for _ in range(5):
        c.tick(20, 1023, False)
    check(c.fault and c.out == DUTY_MAX, "fault run")
    prev, toggles = c.led_on(), 0
    for _ in range(100):
        now = c.led_on()
        toggles += now != prev
        prev = now
    check(7 <= toggles <= 9, "blink")

    check(duty_to_compare(0, 320) == 0, "ocr 0")
    check(duty_to_compare(500, 320) == 160, "ocr 50")
    check(duty_to_compare(1000, 320) == 320, "ocr 100")
    check(duty_to_compare(300, 320) == 96, "ocr 30")

    # round trip of the NTC maths over the useful range
    for t in range(0, 81, 5):
        check(abs(adc_to_temp_c10(temp_to_adc(t)) - t * 10) <= 3, "roundtrip %d" % t)

    if fails:
        print("selftest FAILED:", ", ".join(fails))
        return 1
    print("selftest passed")
    return 0


# ---------- thermal model ----------
# A small closed box (for example a router or a Raspberry Pi case) with a heat source inside.
# dT/dt = (P - G(duty) * (T - Tamb)) / Cth
# G with the fan off is natural convection only; the fan adds airflow roughly in proportion to its speed.
# The numbers are a rough model, picked so a 5 V 40 mm fan can hold the box around 30 to 35 C. They are not measured.
AMBIENT_C = 24.0
CTH_J_PER_K = 400.0
G_STILL = 0.35       # W/K with the fan stopped
G_FAN = 1.6          # extra W/K at full speed
FAN_STALL_PM = 200   # the model fan does not turn below 20 percent


def heat_w(t_s):
    """Heat load profile: idle 3 W, busy 8 W from minute 5 to 25, then idle again."""
    return 8.0 if 300 <= t_s < 1500 else 3.0


def run_auto(minutes=40):
    c = Controller(AUTO)
    temp = 27.0
    rows = []
    ticks = int(minutes * 60 * 1000 / TICK_MS)
    for i in range(ticks):
        t_s = i * TICK_MS / 1000.0
        duty, _ = c.tick(512, temp_to_adc(temp), False)
        speed = duty / 1000.0 if duty >= FAN_STALL_PM else 0.0
        g = G_STILL + G_FAN * speed
        temp += (heat_w(t_s) - g * (temp - AMBIENT_C)) / CTH_J_PER_K * (TICK_MS / 1000.0)
        if i % (1000 // TICK_MS * 10) == 0:   # every 10 s
            rows.append((int(t_s), round(temp, 2), c.last_target, duty, heat_w(t_s)))
    return rows


def write_csv(rows, path):
    with open(path, "w", encoding="utf-8", newline="\n") as f:
        f.write("t_s,temp_c,target_pm,duty_pm,heat_w\n")
        for r in rows:
            f.write("%d,%.2f,%d,%d,%.1f\n" % r)


def summary(rows):
    def window(a, b):
        sel = [r for r in rows if a <= r[0] < b]
        return (min(r[1] for r in sel), max(r[1] for r in sel),
                min(r[3] for r in sel), max(r[3] for r in sel))
    out = []
    for name, a, b in [("idle 0-5 min", 0, 300), ("busy 5-25 min", 300, 1500), ("busy, last 5 min", 1200, 1500),
                       ("idle 25-40 min", 1500, 2400), ("idle, last 5 min", 2100, 2400)]:
        tmin, tmax, dmin, dmax = window(a, b)
        out.append("%-18s temp %.1f to %.1f C, duty %d to %d permille" % (name, tmin, tmax, dmin, dmax))
    return "\n".join(out)


def read_csv(path):
    rows = []
    with open(path, encoding="utf-8") as f:
        next(f)
        for line in f:
            p = line.strip().split(",")
            rows.append((int(p[0]), float(p[1]), int(p[2]), int(p[3]), float(p[4])))
    return rows


def write_svg(rows, path):
    w, h, left, right, top, bottom = 760, 360, 60, 60, 30, 50
    pw, ph = w - left - right, h - top - bottom
    t_end = rows[-1][0] or 1
    tmin, tmax = 20.0, 45.0

    def x(t):
        return left + pw * t / t_end

    def yt(c):
        return top + ph * (1 - (c - tmin) / (tmax - tmin))

    def yd(d):
        return top + ph * (1 - d / 1000.0)

    temp_pts = " ".join("%.1f,%.1f" % (x(r[0]), yt(r[1])) for r in rows)
    duty_pts = " ".join("%.1f,%.1f" % (x(r[0]), yd(r[3])) for r in rows)
    s = ['<svg xmlns="http://www.w3.org/2000/svg" width="%d" height="%d" viewBox="0 0 %d %d" font-family="sans-serif" font-size="12">' % (w, h, w, h),
         '<rect width="100%" height="100%" fill="white"/>',
         '<text x="%d" y="18" font-size="14">Simulated AUTO mode: box temperature and fan duty (model, not measured)</text>' % left]
    for c in range(20, 46, 5):
        s.append('<line x1="%d" y1="%.1f" x2="%d" y2="%.1f" stroke="#ddd"/>' % (left, yt(c), left + pw, yt(c)))
        s.append('<text x="%d" y="%.1f" text-anchor="end" fill="#c0392b">%d C</text>' % (left - 6, yt(c) + 4, c))
    for d in range(0, 101, 20):
        s.append('<text x="%d" y="%.1f" fill="#2471a3">%d%%</text>' % (left + pw + 6, yd(d * 10) + 4, d))
    for m in range(0, int(t_end / 60) + 1, 5):
        s.append('<text x="%.1f" y="%d" text-anchor="middle">%d</text>' % (x(m * 60), top + ph + 18, m))
    s.append('<text x="%d" y="%d" text-anchor="middle">minutes</text>' % (left + pw // 2, h - 8))
    s.append('<rect x="%.1f" y="%d" width="%.1f" height="%d" fill="#f5b041" opacity="0.15"/>' % (x(300), top, x(1500) - x(300), ph))
    s.append('<text x="%.1f" y="%d" fill="#b9770e">8 W load</text>' % (x(300) + 4, top + 14))
    s.append('<rect x="%d" y="%d" width="%d" height="%d" fill="none" stroke="#333"/>' % (left, top, pw, ph))
    s.append('<polyline fill="none" stroke="#2471a3" stroke-width="1.5" points="%s"/>' % duty_pts)
    s.append('<polyline fill="none" stroke="#c0392b" stroke-width="2" points="%s"/>' % temp_pts)
    s.append('<text x="%d" y="%d" fill="#c0392b">temperature</text>' % (left + 8, top + ph - 24))
    s.append('<text x="%d" y="%d" fill="#2471a3">fan duty</text>' % (left + 8, top + ph - 8))
    s.append('</svg>')
    with open(path, "w", encoding="utf-8", newline="\n") as f:
        f.write("\n".join(s) + "\n")


def main():
    a = sys.argv[1:]
    if not a or a[0] == "--selftest":
        sys.exit(selftest())
    if a[0] == "--auto" and len(a) == 2:
        rows = run_auto()
        write_csv(rows, a[1])
        print(summary(rows))
        return
    if a[0] == "--svg" and len(a) == 3:
        write_svg(read_csv(a[1]), a[2])
        print("wrote", a[2])
        return
    print(__doc__)
    sys.exit(2)


if __name__ == "__main__":
    main()
