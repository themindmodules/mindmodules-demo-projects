"""Frequency response of the two stage RC low-pass board. Plain Python 3, no packages.

  python rc_response.py                 print the tables
  python rc_response.py --svg out.svg   also draw a Bode plot (gain in dB against frequency)

The response is worked out two ways and the script stops if they disagree:
  1. the closed form transfer function of two cascaded RC sections (written out in docs/design-notes.md)
  2. a nodal analysis of the actual circuit, solved with complex numbers
Method 2 can also include the generator resistance and the load on the output.
"""
import cmath
import math
import sys

R1, C1 = 1.5e3, 100e-9      # stage 1
R2, C2 = 15e3, 10e-9        # stage 2


def h_closed(f, r1=R1, c1=C1, r2=R2, c2=C2):
    """Unloaded two stage output: 1 / (s^2 R1C1R2C2 + s(R1C1 + R2C2 + R1C2) + 1)."""
    s = 2j * math.pi * f
    return 1 / (s * s * r1 * c1 * r2 * c2 + s * (r1 * c1 + r2 * c2 + r1 * c2) + 1)


def solve2(a, b):
    """Solve a 2x2 complex linear system a x = b."""
    det = a[0][0] * a[1][1] - a[0][1] * a[1][0]
    return [(b[0] * a[1][1] - a[0][1] * b[1]) / det, (a[0][0] * b[1] - b[0] * a[1][0]) / det]


def nodes(f, rs=0.0, rload=None, tap=2):
    """Nodal analysis. Source 1 V behind rs. tap=1: output taken from node N1, tap=2: from N2.
    rload (ohm) sits on whichever node is the output. Returns (V_N1, V_N2, V_out)."""
    s = 2j * math.pi * f
    g1, g2 = 1 / (R1 + rs), 1 / R2
    y1, y2 = s * C1, s * C2
    gl = 0 if rload is None else 1 / rload
    a = [[g1 + g2 + y1 + (gl if tap == 1 else 0), -g2],
         [-g2, g2 + y2 + (gl if tap == 2 else 0)]]
    v1, v2 = solve2(a, [g1 * 1.0, 0])
    return v1, v2, (v1 if tap == 1 else v2)


def db(h):
    return 20 * math.log10(abs(h))


def deg(h):
    return math.degrees(cmath.phase(h))


def find_3db(fn, lo=1.0, hi=1e6):
    """Bisection on log frequency for the point 3.01 dB below the DC gain."""
    target = db(fn(0.01)) + 20 * math.log10(1 / math.sqrt(2))
    for _ in range(80):
        mid = math.sqrt(lo * hi)
        if db(fn(mid)) > target:
            lo = mid
        else:
            hi = mid
    return math.sqrt(lo * hi)


def check_methods():
    worst = 0.0
    f = 1.0
    while f <= 1e6:
        a = h_closed(f)
        b = nodes(f)[2]
        worst = max(worst, abs(a - b) / abs(a))
        f *= 1.2
    if worst > 1e-9:
        sys.exit("closed form and nodal analysis disagree (relative error %.2e)" % worst)
    return worst


CASES = [
    ("2 stage, ideal source, no load", lambda f: nodes(f, 0, None, 2)[2]),
    ("2 stage, 50 ohm source, 1M scope", lambda f: nodes(f, 50, 1e6, 2)[2]),
    ("1 stage tap (N1), ideal source", lambda f: nodes(f, 0, None, 1)[2]),
    ("1 stage tap (N1), 50 ohm, 1M scope", lambda f: nodes(f, 50, 1e6, 1)[2]),
    ("2 stage, 100k load", lambda f: nodes(f, 0, 1e5, 2)[2]),
    ("2 stage, 10k load", lambda f: nodes(f, 0, 1e4, 2)[2]),
]


def single_stage(f):
    """Stage 1 on its own with stage 2 removed, for comparison."""
    s = 2j * math.pi * f
    return 1 / (1 + s * R1 * C1)


def report():
    err = check_methods()
    fc1 = 1 / (2 * math.pi * R1 * C1)
    fc2 = 1 / (2 * math.pi * R2 * C2)
    print("Stage corner frequencies: fc1 = %.1f Hz, fc2 = %.1f Hz" % (fc1, fc2))
    print("Closed form and nodal analysis agree (worst relative error %.1e)\n" % err)
    print("%-38s %9s %10s" % ("case", "DC gain", "-3 dB at"))
    print("%-38s %6.2f dB %7.0f Hz" % ("stage 1 alone (stage 2 removed)", db(single_stage(0.01)), find_3db(single_stage)))
    for name, fn in CASES:
        print("%-38s %6.2f dB %7.0f Hz" % (name, db(fn(0.01)), find_3db(fn)))
    print()
    freqs = [10, 100, 300, 500, 1000, 2000, 5000, 10000, 20000, 50000, 100000]
    print("%8s | %16s | %16s" % ("f (Hz)", "1 stage tap", "2 stage out"))
    print("%8s | %7s %8s | %7s %8s" % ("", "dB", "deg", "dB", "deg"))
    for f in freqs:
        a = nodes(f, 0, None, 1)[2]
        b = nodes(f, 0, None, 2)[2]
        print("%8d | %7.2f %8.1f | %7.2f %8.1f" % (f, db(a), deg(a), db(b), deg(b)))
    print()
    # slope well above the corner
    for name, fn in (("1 stage", lambda f: nodes(f, 0, None, 1)[2]), ("2 stage", lambda f: nodes(f, 0, None, 2)[2])):
        print("%s slope 10 kHz to 100 kHz: %.1f dB per decade" % (name, db(fn(1e5)) - db(fn(1e4))))
    # attenuation of a 31.4 kHz PWM ripple (Arduino pins 3 and 11 at default prescale use 490 Hz; 31.4 kHz after a timer change)
    for f in (490, 980, 31372):
        print("ripple at %6d Hz: 1 stage %6.1f dB, 2 stage %6.1f dB"
              % (f, db(nodes(f, 0, None, 1)[2]), db(nodes(f, 0, None, 2)[2])))
    # step response time constants from the poles
    a = R1 * C1 * R2 * C2
    b = R1 * C1 + R2 * C2 + R1 * C2
    disc = math.sqrt(b * b - 4 * a)
    p1, p2 = (-b + disc) / (2 * a), (-b - disc) / (2 * a)
    print("\npoles: %.0f and %.0f rad/s (time constants %.1f us and %.1f us)" % (p1, p2, -1e6 / p1, -1e6 / p2))
    print("output impedance at DC: 1 stage tap %.0f ohm, 2 stage %.0f ohm" % (R1, R1 + R2))
    # step response of the 2 stage output: y(t) = 1 + k1 e^(p1 t) + k2 e^(p2 t), y(0) = 0, y'(0) = 0
    k1 = p2 / (p1 - p2)
    k2 = -p1 / (p1 - p2)

    def step(t):
        return 1 + k1 * math.exp(p1 * t) + k2 * math.exp(p2 * t)

    def cross(level):
        lo, hi = 0.0, 0.1
        for _ in range(80):
            mid = (lo + hi) / 2
            lo, hi = (mid, hi) if step(mid) < level else (lo, mid)
        return lo
    print("2 stage step: 10-90 %% rise %.0f us, within 1 %% after %.2f ms (1 stage tap alone: rise %.0f us)"
          % ((cross(0.9) - cross(0.1)) * 1e6, cross(0.99) * 1e3, 2.197 * R1 * C1 * 1e6))
    # ripple left on a 5 V, 50 % duty PWM square wave (odd harmonics summed up to the 199th)
    print()
    for f in (490, 980, 31372):
        for tap in (1, 2):
            pts = 400
            wave = [0.0] * pts
            for n in range(1, 200, 2):
                hn = nodes(n * f, 0, None, tap)[2]
                a_n = (2 * 5.0 / (math.pi * n)) * abs(hn)
                ph = cmath.phase(hn)
                for i in range(pts):
                    wave[i] += a_n * math.sin(n * 2 * math.pi * i / pts + ph)
            amp = max(wave) - min(wave)
            print("5 V 50 %% PWM at %5d Hz, %d stage output: ripple about %.3f V p-p around 2.5 V" % (f, tap, amp))


def svg(path):
    w, h, ml, mr, mt, mb = 720, 420, 60, 20, 30, 50
    fmin, fmax, dmin, dmax = 10, 1e6, -100, 5

    def X(f):
        return ml + (math.log10(f) - math.log10(fmin)) / (math.log10(fmax) - math.log10(fmin)) * (w - ml - mr)

    def Y(d):
        return mt + (dmax - d) / (dmax - dmin) * (h - mt - mb)

    out = ['<svg xmlns="http://www.w3.org/2000/svg" width="%d" height="%d" viewBox="0 0 %d %d" '
           'font-family="Arial, sans-serif" font-size="12">' % (w, h, w, h),
           '<rect width="100%" height="100%" fill="#ffffff"/>']
    for k in range(1, 7):
        for m in range(1, 10):
            f = m * 10 ** k
            if fmin <= f <= fmax:
                x = X(f)
                out.append('<line x1="%.1f" y1="%d" x2="%.1f" y2="%d" stroke="%s"/>'
                           % (x, mt, x, h - mb, "#bbbbbb" if m == 1 else "#eeeeee"))
        if fmin <= 10 ** k <= fmax:
            lab = {1: "10", 2: "100", 3: "1k", 4: "10k", 5: "100k", 6: "1M"}[k]
            out.append('<text x="%.1f" y="%d" text-anchor="middle">%s</text>' % (X(10 ** k), h - mb + 16, lab))
    for d in range(-100, 1, 20):
        out.append('<line x1="%d" y1="%.1f" x2="%d" y2="%.1f" stroke="#dddddd"/>' % (ml, Y(d), w - mr, Y(d)))
        out.append('<text x="%d" y="%.1f" text-anchor="end">%d</text>' % (ml - 6, Y(d) + 4, d))
    out.append('<line x1="%d" y1="%.1f" x2="%d" y2="%.1f" stroke="#999999" stroke-dasharray="4 3"/>'
               % (ml, Y(-3), w - mr, Y(-3)))
    out.append('<text x="%d" y="%.1f" fill="#666666">-3 dB</text>' % (w - mr - 40, Y(-3) - 4))
    series = [("1 stage tap (N1)", "#1f77b4", lambda f: nodes(f, 0, None, 1)[2]),
              ("2 stage output (N2)", "#d62728", lambda f: nodes(f, 0, None, 2)[2])]
    for i, (name, col, fn) in enumerate(series):
        pts = []
        f = fmin
        while f <= fmax * 1.0001:
            pts.append("%.1f,%.1f" % (X(f), Y(max(dmin, db(fn(f))))))
            f *= 10 ** 0.02
        out.append('<polyline fill="none" stroke="%s" stroke-width="2" points="%s"/>' % (col, " ".join(pts)))
        out.append('<line x1="%d" y1="%d" x2="%d" y2="%d" stroke="%s" stroke-width="3"/>'
                   % (ml + 20, mt + 18 + 18 * i, ml + 44, mt + 18 + 18 * i, col))
        out.append('<text x="%d" y="%d">%s</text>' % (ml + 50, mt + 22 + 18 * i, name))
    out.append('<rect x="%d" y="%d" width="%d" height="%d" fill="none" stroke="#333333"/>'
               % (ml, mt, w - ml - mr, h - mt - mb))
    out.append('<text x="%d" y="18" font-size="14" font-weight="bold">RC low-pass board: gain against frequency '
               '(ideal source, no load)</text>' % ml)
    out.append('<text x="%.1f" y="%d" text-anchor="middle">frequency (Hz)</text>' % ((ml + w - mr) / 2, h - 10))
    out.append('<text x="16" y="%.1f" transform="rotate(-90 16 %.1f)" text-anchor="middle">gain (dB)</text>'
               % ((mt + h - mb) / 2, (mt + h - mb) / 2))
    out.append("</svg>")
    with open(path, "w", encoding="utf-8") as fh:
        fh.write("\n".join(out) + "\n")
    print("wrote", path)


if __name__ == "__main__":
    report()
    if "--svg" in sys.argv:
        svg(sys.argv[sys.argv.index("--svg") + 1])
