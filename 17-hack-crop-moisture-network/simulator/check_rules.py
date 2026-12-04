"""Self-test for PlotPulse: hand-made cases for every health rule and the advice, then 20 random seasons.

    python check_rules.py [--seasons N]

Exit code 0 means every check passed.
"""
import sys
from statistics import median

import farm
from advisor import Health, advise, thresholds
from analyze import detections, false_flags
from sim import STRATEGIES, run_season, summary

checks = {"pass": 0, "fail": 0}


def check(cond, msg):
    if cond:
        checks["pass"] += 1
    else:
        checks["fail"] += 1
        print("FAIL:", msg)


def raw_for(vwc, k=0):
    """A healthy-looking raw count for a water content, with a little made-up noise."""
    return int(farm.RAW_AIR - farm.RAW_PER_VWC * vwc + ((k * 7) % 11) - 5)


def feed(h_, hours, plot_vwc, override=None, skip=None, batt=None):
    """Feed every node of P1 (and the other plots at a steady value) for a number of hours."""
    for h in range(hours):
        for n in h_.nodes:
            if skip and skip(n, h):
                continue
            v = plot_vwc(h) if n.startswith("P1") else 0.25
            raw = raw_for(v, h + len(n) + int(n[-1]) * 3)
            if override:
                raw = override(n, h, raw)
            h_.ingest(h, n, raw, batt(n, h) if batt else 4.0)
        h_.evaluate(h)
    return h_


def rules_on(h_, node):
    return {x["rule"] for x in h_.log if x["node"] == node}


def unit_cases():
    # healthy sensors: no flags at all
    h_ = feed(Health(), 200, lambda h: 0.15 - 0.0002 * h)
    check(h_.log == [], "healthy sensors raised flags: %s" % h_.log[:3])
    check(abs(h_.estimate("P1", 199) - (0.15 - 0.0002 * 199)) < 0.01, "estimate off for healthy plot")

    # OFFLINE after OFFLINE_H silent hours, clears on the next message
    h_ = feed(Health(), 120, lambda h: 0.15, skip=lambda n, h: n == "P1-N3" and 60 <= h < 70)
    f = [x for x in h_.log if x["node"] == "P1-N3" and x["rule"] == "OFFLINE"]
    check(len(f) == 1 and f[0]["start"] == 60 + farm.OFFLINE_H and f[0]["end"] == 70, "OFFLINE timing: %s" % f)

    # LOW-BATT warns but the node stays trusted
    h_ = feed(Health(), 80, lambda h: 0.15, batt=lambda n, h: 3.40 if n == "P1-N1" and h >= 50 else 4.0)
    check("LOW-BATT" in rules_on(h_, "P1-N1") and h_.trusted("P1-N1"), "LOW-BATT should warn and keep trust")

    # STUCK after STUCK_N identical readings, clears when the number moves
    h_ = feed(Health(), 140, lambda h: 0.15 - 0.0003 * h,
              override=lambda n, h, r: 2500 if n == "P1-N2" and 60 <= h < 100 else r)
    f = [x for x in h_.log if x["node"] == "P1-N2" and x["rule"] == "STUCK"]
    check(len(f) == 1 and f[0]["start"] == 60 + farm.STUCK_N - 1 and f[0]["end"] == 100, "STUCK timing: %s" % f)

    # OUTLIER: a probe pulled out of the soil reads near air
    h_ = feed(Health(), 120, lambda h: 0.15, override=lambda n, h, r: 2880 if n == "P1-N1" and h >= 70 else r)
    f = [x for x in h_.log if x["node"] == "P1-N1" and x["rule"] == "OUTLIER"]
    check(len(f) == 1 and f[0]["start"] == 70 + farm.OUTLIER_N - 1, "OUTLIER timing: %s" % f)
    check(abs(h_.estimate("P1", 119) - 0.15) < 0.005, "estimate should ignore the pulled-up probe")
    check(not rules_on(h_, "P1-N2") and not rules_on(h_, "P1-N3"), "good neighbours of an outlier got flagged")

    # DRIFT: slow wet creep, flagged once the window average passes DRIFT_VWC
    rate = 0.005 / 24
    h_ = feed(Health(), 400, lambda h: 0.15,
              override=lambda n, h, r: r - int(farm.RAW_PER_VWC * rate * (h - 60)) if n == "P1-N3" and h >= 60 else r)
    f = [x for x in h_.log if x["node"] == "P1-N3" and x["rule"] == "DRIFT"]
    check(len(f) >= 1, "DRIFT not found")
    if f:
        bias = rate * (f[0]["start"] - 60)
        check(farm.DRIFT_VWC < bias < farm.DRIFT_VWC + 0.02, "DRIFT fired at bias %.3f" % bias)

    # only two nodes left: a disagreement cannot be blamed on either one
    h_ = feed(Health(), 150, lambda h: 0.15,
              skip=lambda n, h: n == "P1-N3" and h >= 50,
              override=lambda n, h, r: 2880 if n == "P1-N1" and h >= 80 else r)
    check("OUTLIER" not in rules_on(h_, "P1-N1"), "OUTLIER with only one trusted neighbour")

    # out of range readings are rejected
    h_ = Health()
    h_.ingest(0, "P1-N1", 4000, 4.0)
    check(h_.last["P1-N1"] is None and h_.rejected["P1-N1"] == 1, "range check")

    # advice
    p = farm.PLOTS[1]
    t = thresholds(p["id"])
    a = advise(t["fc"] - 0.01, p, {"fc_et0": 5, "fc_rain": 0})
    check(a["action"] == "OK", "wet soil should need no water: %s" % a)
    a = advise(t["stress"] + 0.005, p, {"fc_et0": 5, "fc_rain": 0})
    want = round((t["target"] - (t["stress"] + 0.005)) * farm.ROOT_MM / farm.EFFICIENCY)
    check(a["action"] == "WATER" and a["gross_mm"] == want, "dry soil: want %d mm, got %s" % (want, a))
    a = advise(t["stress"] + 0.005, p, {"fc_et0": 5, "fc_rain": 40})
    check(a["action"] == "WAIT", "dry soil with big rain forecast should wait: %s" % a)
    a = advise(None, p, {"fc_et0": 5, "fc_rain": 0})
    check(a["action"] == "CHECK", "no trusted sensor should ask for a hand check")


def seasons(n, first=100):
    delays = {k: [] for k in ("PULLED-UP", "DRIFT", "STUCK", "BATTERY")}
    missed, wrong_rule, false_n = 0, 0, 0
    sums = {s: {"pumped_m3": 0, "drain_mm": 0, "et_ratio": 0, "stress_h": 0} for s in STRATEGIES}
    worse = 0
    for seed in range(first, first + n):
        runs = {s: run_season(seed, s) for s in STRATEGIES}
        res = runs["rules"]
        for d in detections(res["flags"], res["faults"]):
            if d["found"] is None:
                missed += 1
                print("  seed %d: %s on %s not found" % (seed, d["kind"], d["node"]))
                continue
            delays[d["kind"]].append(d["found"] - d["start"])
            if d["rule"] != {"PULLED-UP": "OUTLIER", "DRIFT": "DRIFT", "STUCK": "STUCK", "BATTERY": "LOW-BATT"}[d["kind"]]:
                wrong_rule += 1
        false_n += len(false_flags(res["flags"], res["faults"]))
        for s in STRATEGIES:
            t = summary(runs[s])
            for k in sums[s]:
                sums[s][k] += t[k]
        if summary(runs["rules"])["stress_h"] > summary(runs["raw"])["stress_h"] and \
                summary(runs["rules"])["pumped_m3"] > summary(runs["raw"])["pumped_m3"]:
            worse += 1
    print("%d random seasons (seeds %d to %d):" % (n, first, first + n - 1))
    for k, v in delays.items():
        if v:
            print("  %-9s caught %2d/%d, delay median %3d h, worst %3d h" % (k, len(v), n, median(v), max(v)))
    print("  faults missed %d, caught first by an unexpected rule %d, flags on healthy sensors %d (%.2f per season)"
          % (missed, wrong_rule, false_n, false_n / n))
    print("  average per season:   water m3  lost below roots mm  crop water use  stress hours")
    for s in STRATEGIES:
        a = {k: v / n for k, v in sums[s].items()}
        print("    %-8s           %7.1f  %19.0f  %13.1f%%  %12.0f" % (s, a["pumped_m3"], a["drain_mm"], a["et_ratio"], a["stress_h"]))
    check(missed == 0, "every planted fault must be caught")
    check(false_n <= n // 2, "no more than one false flag per two seasons")
    check(worse == 0, "PlotPulse used more water AND caused more stress than the plain average in %d seasons" % worse)
    check(sums["rules"]["stress_h"] < sums["raw"]["stress_h"], "PlotPulse should cause less stress than the plain average")
    check(sums["rules"]["pumped_m3"] < sums["fixed"]["pumped_m3"], "PlotPulse should pump less than the fixed schedule")
    check(sums["rules"]["drain_mm"] < sums["raw"]["drain_mm"], "PlotPulse should waste less than the plain average")


if __name__ == "__main__":
    n = int(sys.argv[sys.argv.index("--seasons") + 1]) if "--seasons" in sys.argv else 20
    unit_cases()
    seasons(n)
    print("%d checks passed, %d failed" % (checks["pass"], checks["fail"]))
    sys.exit(1 if checks["fail"] else 0)
