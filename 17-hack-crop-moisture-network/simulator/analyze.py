"""Replay a readings CSV through the PlotPulse health rules, print the flags and tomorrow's advice,
score everything against truth.json, compare the four watering strategies, and write the dashboard data.

    python analyze.py readings.csv [../dashboard/data.js] [truth.json]

The CSV needs the columns t_h,node,raw,batt_v (hour since the start, node id, ADC count, battery volts).
Without truth.json it still prints the flags and the advice, which is all a real farm would need.
"""
import csv
import json
import sys
from collections import defaultdict

from advisor import Health, advise, thresholds
from farm import PLOTS, clock, node_ids
from sim import STRATEGIES, run_season, summary

EXPECTED_RULE = {"PULLED-UP": "OUTLIER", "DRIFT": "DRIFT", "STUCK": "STUCK", "BATTERY": "LOW-BATT"}


def load(path):
    by_hour = defaultdict(list)
    with open(path, newline="") as f:
        for r in csv.DictReader(f):
            by_hour[int(r["t_h"])].append((r["node"], int(r["raw"]), float(r["batt_v"])))
    return by_hour


def replay(by_hour, hours):
    """Run the health rules hour by hour. Returns the Health object and hourly estimates."""
    h_ = Health()
    est = {p["id"]: [] for p in PLOTS}
    raw = {p["id"]: [] for p in PLOTS}
    for h in range(hours):
        for n, r, b in by_hour.get(h, []):
            h_.ingest(h, n, r, b)
        h_.evaluate(h)
        for p in PLOTS:
            est[p["id"]].append(h_.estimate(p["id"], h))
            raw[p["id"]].append(h_.raw_estimate(p["id"], h))
    return h_, est, raw


def detections(flags, faults):
    """For each planted fault: the first flag on that node at or after the fault started."""
    out = []
    for f in faults:
        hits = [x for x in flags if x["node"] == f["node"] and x["start"] >= f["start_h"]]
        first = min(hits, key=lambda x: x["start"]) if hits else None
        out.append({"kind": f["kind"], "node": f["node"], "start": f["start_h"],
                    "found": first["start"] if first else None, "rule": first["rule"] if first else None})
    return out


def false_flags(flags, faults):
    bad = {f["node"] for f in faults}
    return [x for x in flags if x["node"] not in bad]


def mae(series, truth):
    pairs = [(a, b) for a, b in zip(series, truth) if a is not None]
    return (sum(abs(a - b) for a, b in pairs) / len(pairs), len(pairs) / len(truth)) if pairs else (None, 0)


def pack(xs, k=1000):
    return [None if x is None else int(round(x * k)) for x in xs]


def main():
    csv_path = sys.argv[1] if len(sys.argv) > 1 else "readings.csv"
    js_path = sys.argv[2] if len(sys.argv) > 2 else "../dashboard/data.js"
    truth_path = sys.argv[3] if len(sys.argv) > 3 else "truth.json"
    by_hour = load(csv_path)
    hours = max(by_hour) + 1 if by_hour else 0
    health, est, raw = replay(by_hour, hours)
    try:
        with open(truth_path) as f:
            truth = json.load(f)
    except OSError:
        truth = None

    print("PlotPulse: %d hours of readings from %d sensors" % (hours, len(node_ids())))
    print("flags:")
    for x in sorted(health.log, key=lambda x: x["start"]):
        end = clock(x["end"]) if x["end"] is not None else "end of data"
        print("  %-12s %-9s %s  %s (until %s)" % (clock(x["start"]), x["rule"], x["node"], x["text"], end))

    last_day = hours // 24
    advice_today = []
    if truth and last_day < len(truth["weather"]):
        wd, note = truth["weather"][last_day], "forecast"
    else:
        wd, note = {"fc_et0": 5.0, "fc_rain": 0.0}, "no forecast in the data, assumed"
    print("advice for the next morning (day %d, %s ET0 %.1f mm, rain %.0f mm):"
          % (last_day + 1, note, wd["fc_et0"], wd["fc_rain"]))
    for p in PLOTS:
        e = est[p["id"]][-1] if hours else None
        a = advise(e, p, wd)
        advice_today.append(dict(a, plot=p["id"]))
        print("  %s %-12s %-9s %s  now %s" % (p["id"], p["name"], p["crop"], a["text"],
                                             "?" if e is None else "%.3f" % e))
    if not truth:
        return

    det = detections(health.log, truth["faults"])
    print("planted faults:")
    for d in det:
        when = "found %s by %s, %d h later" % (clock(d["found"]), d["rule"], d["found"] - d["start"]) if d["found"] is not None else "NOT FOUND"
        print("  %-9s %s from %s  %s" % (d["kind"], d["node"], clock(d["start"]), when))
    ff = false_flags(health.log, truth["faults"])
    print("flags on healthy sensors: %d" % len(ff))

    print("moisture estimate against the true soil water (mean error, m3/m3):")
    print("  plot  plain average   PlotPulse   (share of hours with an estimate)")
    errs = {}
    for p in PLOTS:
        pid = p["id"]
        a, ca = mae(raw[pid], truth["theta"][pid][:hours])
        b, cb = mae(est[pid], truth["theta"][pid][:hours])
        errs[pid] = {"raw": round(a, 4), "rules": round(b, 4), "cover": round(cb, 3)}
        print("  %s     %.3f          %.3f       (%.0f%%)" % (pid, a, b, 100 * cb))

    print("season compared, same weather and same broken sensors (seed %d):" % truth["seed"])
    print("  strategy  water m3  waterings  lost below roots mm  crop water use  stress hours")
    runs, table = {}, {}
    for s in STRATEGIES:
        r = run_season(truth["seed"], s)
        runs[s] = r
        table[s] = summary(r)
        t = table[s]
        print("  %-8s  %7.1f  %9d  %19.0f  %13.1f%%  %12d" % (s, t["pumped_m3"], t["waterings"], t["drain_mm"], t["et_ratio"], t["stress_h"]))
    same = [x["start"] for x in runs["rules"]["flags"]] == [x["start"] for x in health.log]
    print("replay matches the live run: %s" % ("yes" if same else "NO"))

    data = {  # compact on purpose: water contents are stored as integers in thousandths
        "seed": truth["seed"], "hours": hours,
        "plots": [dict(p, **{k: round(v, 3) for k, v in thresholds(p["id"]).items()}) for p in PLOTS],
        "nodes": node_ids(),
        "weather": truth["weather"],
        "readings": {n: [] for n in node_ids()},
        "flags": sorted(health.log, key=lambda x: x["start"]),
        "detections": det, "errors": errs, "table": table, "today": advice_today,
        "runs": {s: {"theta": {k: pack(v) for k, v in runs[s]["theta"].items()},
                     "est": {k: pack(v) for k, v in runs[s]["est"].items()},
                     "irrigation": runs[s]["irrigation"],
                     "advice": [{k: a[k] for k in ("day", "plot", "action", "gross_mm", "text")} for a in runs[s]["advice"]]}
                 for s in STRATEGIES},
    }
    for h in range(hours):
        for n, r, b in by_hour.get(h, []):
            data["readings"][n].append([h, r])
    with open(js_path, "w") as f:
        f.write("window.PLOTPULSE = ")
        json.dump(data, f, separators=(",", ":"))
        f.write(";\n")
    print("wrote %s" % js_path)


if __name__ == "__main__":
    main()
