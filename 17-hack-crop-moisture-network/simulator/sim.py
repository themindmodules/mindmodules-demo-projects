"""Simulate a 30-day season on a small farm with 4 plots and 12 cheap soil moisture sensors.

    python sim.py [readings.csv] [truth.json] [--seed N]

The farm is watered every morning by one of four strategies, all on the same weather and the same
broken sensors, so they can be compared fairly:

  fixed    20 mm every third morning, skipped if more than 10 mm fell the day before (a common habit)
  raw      the advice rule fed with the plain average of every sensor (no health rules)
  rules    the advice rule fed with PlotPulse: health rules plus the trusted median
  oracle   the advice rule fed with the true soil water (impossible in real life, a reference)

Four faults are planted, one per plot: a probe pulled out of the soil, a slow wet drift,
a frozen reading and a dying battery. The 'rules' run is written to readings.csv as the demo stream,
with the true soil water and the planted faults in truth.json.
"""
import csv
import json
import sys

from advisor import Health, advise
from farm import (CHECK_HOUR, DAYS, EFFICIENCY, HOURS, IRRIGATE_HOUR, PLOT_M2, PLOTS, SOILS,
                  hourly_et0, hourly_rain, make_nodes, make_weather, new_rng, node_ids, plant_faults,
                  plot_of, sensor_reading, step_plot)

STRATEGIES = ["fixed", "raw", "rules", "oracle"]
DEFAULT_SEED = 17


def run_season(seed, strategy, record=False):
    rng = new_rng(seed)
    weather = make_weather(rng)
    nodes = make_nodes(rng)
    faults = plant_faults(rng)
    fby = {f["node"]: f for f in faults}
    srng = new_rng(seed * 7919 + 1)          # sensor noise: same stream whatever the strategy does
    state = {}
    health = Health()
    theta = {p["id"]: SOILS[p["soil"]]["fc"] - 0.3 * (SOILS[p["soil"]]["fc"] - SOILS[p["soil"]]["wp"]) for p in PLOTS}
    pending = {p["id"]: 0.0 for p in PLOTS}
    out = {"seed": seed, "strategy": strategy, "weather": weather, "faults": faults,
           "theta": {p["id"]: [] for p in PLOTS}, "est": {p["id"]: [] for p in PLOTS},
           "irrigation": [], "advice": [], "rows": [],
           "totals": {p["id"]: {"pumped": 0.0, "et": 0.0, "et_pot": 0.0, "drain": 0.0, "runoff": 0.0,
                                "stress_h": 0} for p in PLOTS}}
    for h in range(HOURS):
        d, hr = divmod(h, 24)
        wd = weather[d]
        # 1. sensors report the soil as it is at the start of this hour
        for n in node_ids():
            r = sensor_reading(n, nodes[n], theta[plot_of(n)], h, fby, state, srng)
            if r is None:
                continue
            health.ingest(h, n, r[0], r[1])
            if record:
                out["rows"].append((h, n, r[0], r[1]))
        health.evaluate(h)
        for p in PLOTS:
            pid = p["id"]
            if strategy == "rules":
                e = health.estimate(pid, h)
            elif strategy == "raw":
                e = health.raw_estimate(pid, h)
            elif strategy == "oracle":
                e = theta[pid]
            else:
                e = None
            out["est"][pid].append(None if e is None else round(e, 4))
        # 2. morning decision
        if hr == CHECK_HOUR:
            for p in PLOTS:
                pid = p["id"]
                if strategy == "fixed":
                    rained = weather[d - 1]["rain"] if d > 0 else 0
                    gross = 20 if d % 3 == 0 and rained <= 10 else 0
                    adv = {"action": "WATER" if gross else "OK", "gross_mm": gross, "days_left": None,
                           "text": "fixed schedule"}
                else:
                    adv = advise(out["est"][pid][-1], p, wd)
                out["advice"].append(dict(adv, day=d + 1, plot=pid,
                                          est=out["est"][pid][-1], true=round(theta[pid], 4)))
                pending[pid] = adv["gross_mm"]
        # 3. the hour of weather, water and crop use
        for p in PLOTS:
            pid = p["id"]
            soil = SOILS[p["soil"]]
            irr = 0.0
            if hr == IRRIGATE_HOUR and pending[pid] > 0:
                irr = pending[pid]
                out["irrigation"].append({"h": h, "plot": pid, "mm": irr})
                out["totals"][pid]["pumped"] += irr
                pending[pid] = 0.0
            et0 = hourly_et0(wd, hr)
            new, et, drain, runoff = step_plot(theta[pid], soil, p["kc"], et0, hourly_rain(wd, hr), irr * EFFICIENCY)
            t = out["totals"][pid]
            t["et"] += et
            t["et_pot"] += p["kc"] * et0
            t["drain"] += drain
            t["runoff"] += runoff
            if et0 > 0 and et < p["kc"] * et0 * 0.999:
                t["stress_h"] += 1
            out["theta"][pid].append(round(theta[pid], 4))
            theta[pid] = new
    out["flags"] = health.log
    return out


def summary(res):
    """Farm totals for one season: pumped m3, drained mm, ET ratio %, stress hours."""
    tot = res["totals"].values()
    pumped_mm = sum(t["pumped"] for t in tot)
    return {"pumped_m3": round(pumped_mm * PLOT_M2 / 1000, 1),
            "pumped_mm": round(pumped_mm, 1),
            "drain_mm": round(sum(t["drain"] + t["runoff"] for t in tot), 1),
            "et_ratio": round(100 * sum(t["et"] for t in tot) / sum(t["et_pot"] for t in tot), 1),
            "stress_h": sum(t["stress_h"] for t in tot),
            "waterings": len(res["irrigation"])}


def write_outputs(res, csv_path, truth_path):
    with open(csv_path, "w", newline="") as f:
        w = csv.writer(f)
        w.writerow(["t_h", "node", "raw", "batt_v"])
        w.writerows(res["rows"])
    truth = {k: res[k] for k in ("seed", "strategy", "weather", "faults", "theta", "irrigation")}
    with open(truth_path, "w") as f:
        json.dump(truth, f, separators=(",", ":"))


def main():
    args = [a for a in sys.argv[1:] if not a.startswith("--")]
    seed = DEFAULT_SEED
    if "--seed" in sys.argv:
        seed = int(sys.argv[sys.argv.index("--seed") + 1])
        args = [a for a in args if a != str(seed)]
    csv_path = args[0] if args else "readings.csv"
    truth_path = args[1] if len(args) > 1 else "truth.json"
    res = run_season(seed, "rules", record=True)
    write_outputs(res, csv_path, truth_path)
    rain = sum(w["rain"] for w in res["weather"])
    print("PlotPulse season: %d days, %d plots, %d sensors, %d messages (seed %d)"
          % (DAYS, len(PLOTS), len(node_ids()), len(res["rows"]), seed))
    print("  rain %.0f mm on %d days, mean ET0 %.1f mm/day"
          % (rain, sum(1 for w in res["weather"] if w["rain"] > 0), sum(w["et0"] for w in res["weather"]) / DAYS))
    for f in res["faults"]:
        print("  planted %-9s on %s from day %d %02d:00" % (f["kind"], f["node"], f["start_h"] // 24 + 1, f["start_h"] % 24))
    print("wrote %s and %s" % (csv_path, truth_path))


if __name__ == "__main__":
    main()
