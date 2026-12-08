"""Summarise a capacity tester log and draw the discharge curve as SVG.

Save the serial monitor output to a text file (115200 baud), then:

  python log_report.py my_cell.csv
  python log_report.py my_cell.csv --svg my_cell.svg

Lines starting with '#' and the header line are skipped. Plain Python 3.
"""
import argparse
import sys


def read_log(path):
    rows, summary = [], {}
    with open(path, encoding="utf-8", errors="replace") as f:
        for line in f:
            line = line.strip()
            if line.startswith("# end"):
                for part in line[5:].split():
                    if "=" in part:
                        k, v = part.split("=", 1)
                        summary[k] = v
                continue
            if not line or line.startswith("#") or line.startswith("t_s"):
                continue
            try:
                t, mv, ma, mah, mwh, temp = (int(x) for x in line.split(","))
            except ValueError:
                continue
            rows.append((t, mv, ma, mah, mwh, temp))
    return rows, summary


def svg_curve(rows, title):
    w, h, ml, mr, mt, mb = 640, 360, 60, 20, 40, 50
    pw, ph = w - ml - mr, h - mt - mb
    max_mah = max(r[3] for r in rows) or 1
    x_max = ((max_mah // 500) + 1) * 500
    v_lo, v_hi = 2.6, 4.4

    def x(mah):
        return ml + pw * mah / x_max

    def y(mv):
        return mt + ph * (1 - (mv / 1000.0 - v_lo) / (v_hi - v_lo))

    out = ['<svg xmlns="http://www.w3.org/2000/svg" width="%d" height="%d" viewBox="0 0 %d %d" '
           'font-family="Arial, sans-serif" font-size="12">' % (w, h, w, h),
           '<rect width="100%" height="100%" fill="#ffffff"/>',
           '<text x="%d" y="22" font-size="15" font-weight="bold">%s</text>' % (ml, title)]
    v = 2.8
    while v <= 4.21:
        yy = y(v * 1000)
        out.append('<line x1="%d" y1="%.1f" x2="%d" y2="%.1f" stroke="#e3e3e3"/>' % (ml, yy, ml + pw, yy))
        out.append('<text x="%d" y="%.1f" text-anchor="end">%.1f V</text>' % (ml - 6, yy + 4, v))
        v += 0.2
    step = 500
    m = 0
    while m <= x_max:
        xx = x(m)
        out.append('<line x1="%.1f" y1="%d" x2="%.1f" y2="%d" stroke="#e3e3e3"/>' % (xx, mt, xx, mt + ph))
        out.append('<text x="%.1f" y="%d" text-anchor="middle">%d</text>' % (xx, mt + ph + 18, m))
        m += step
    out.append('<text x="%d" y="%d" text-anchor="middle">capacity (mAh)</text>' % (ml + pw // 2, h - 10))
    out.append('<rect x="%d" y="%d" width="%d" height="%d" fill="none" stroke="#555"/>' % (ml, mt, pw, ph))
    pts = " ".join("%.1f,%.1f" % (x(r[3]), y(r[1])) for r in rows)
    out.append('<polyline points="%s" fill="none" stroke="#1f6fb2" stroke-width="2"/>' % pts)
    out.append("</svg>")
    return "\n".join(out) + "\n"


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("log")
    ap.add_argument("--svg")
    ap.add_argument("--title", default="Discharge curve")
    a = ap.parse_args()
    rows, summary = read_log(a.log)
    if len(rows) < 2:
        print("not enough data rows in", a.log)
        sys.exit(1)
    last = rows[-1]
    hours = last[0] / 3600.0
    avg_mv = sum(r[1] for r in rows) / len(rows)
    avg_ma = sum(r[2] for r in rows[1:]) / (len(rows) - 1)
    print("rows:            %d" % len(rows))
    print("run time:        %.2f h" % hours)
    print("capacity:        %d mAh" % last[3])
    print("energy:          %.2f Wh" % (last[4] / 1000.0))
    print("average voltage: %.3f V" % (avg_mv / 1000.0))
    print("average current: %.0f mA" % avg_ma)
    print("max temperature: %d C" % max(r[5] for r in rows))
    if summary:
        print("end reason:      %s" % summary.get("reason", "?"))
        print("internal res.:   %s mOhm (at %s mA)" % (summary.get("rint_mohm", "?"), summary.get("target_ma", "?")))
    if a.svg:
        with open(a.svg, "w", encoding="utf-8", newline="\n") as f:
            f.write(svg_curve(rows, a.title))
        print("wrote", a.svg)


if __name__ == "__main__":
    main()
