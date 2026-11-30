"""Turn raw slot sensor messages into a trusted lot view, flag bad sensors, score the advice.

    python analyze.py events.csv [../dashboard/data.js] [truth.json]

Steps:
  1. debounce each sensor (a reading must hold DEBOUNCE_S before it is believed)
  2. four health rules: OFFLINE, FLAPPING, STUCK-OCC, PASSED-OVER
  3. a minute-by-minute view: F free, O taken, X hidden because the sensor is not trusted
  4. if truth.json is given, compare raw, debounced and full views with what really happened
"""
import csv
import json
import sys

from campus import (DAY_S, DEBOUNCE_S, FLAP_CALM_S, FLAP_N, FLAP_WIN_S, OFFLINE_S,
                    PASSED_CARS, PASSED_MIN_S, STUCK_OCC_S, clock, collapse, neighbours,
                    parse, rankings, recommend)

MINUTES = DAY_S // 60
EXPECTED_RULE = {"STUCK-FREE": "PASSED-OVER", "STUCK-OCC": "STUCK-OCC",
                 "FLAPPING": "FLAPPING", "OFFLINE": "OFFLINE"}


def load(path):
    with open(path, newline="") as f:
        return [(int(r["t_s"]), r["slot"], int(r["state"]), r["kind"]) for r in csv.DictReader(f)]


def debounce(msgs):
    """msgs = [(t, state)] in time order. Returns (accepted changes, raw changes)."""
    raw = collapse(msgs)
    acc, cur = [], None
    for k, (t, s) in enumerate(raw):
        nxt = raw[k + 1][0] if k + 1 < len(raw) else float("inf")
        if nxt - t >= DEBOUNCE_S and s != cur:
            acc.append((t + DEBOUNCE_S if cur is not None else t, s))
            cur = s
    return acc, raw


def offline_spans(msgs):
    times = [t for t, _ in msgs] + [DAY_S]
    return [(a + OFFLINE_S, b) for a, b in zip(times, times[1:]) if b - a > OFFLINE_S]


def flap_spans(acc):
    times = [t for t, _ in acc[1:]]
    spans, start, last = [], None, None
    for k, t in enumerate(times):
        if start is not None and t - last > FLAP_CALM_S:
            spans.append((start, last + FLAP_CALM_S))
            start = None
        if start is None and sum(1 for x in times[:k + 1] if x > t - FLAP_WIN_S) >= FLAP_N:
            start = t
        last = t
    if start is not None:
        spans.append((start, min(last + FLAP_CALM_S, DAY_S)))
    return spans


def stuck_spans(acc):
    spans = []
    for k, (t, s) in enumerate(acc):
        end = acc[k + 1][0] if k + 1 < len(acc) else DAY_S
        if s == 1 and end - t >= STUCK_OCC_S:
            spans.append((t + STUCK_OCC_S, end))
    return spans


def per_minute(changes):
    """State at every whole minute (t = 60 * m)."""
    out, k, st = [], 0, changes[0][1]
    for m in range(MINUTES):
        while k < len(changes) and changes[k][0] <= m * 60:
            st = changes[k][1]
            k += 1
        out.append(st)
    return out


def span_minutes(spans):
    mask = [False] * MINUTES
    for a, b in spans:
        for m in range(max(0, -(-a // 60)), min(MINUTES, -(-b // 60))):
            mask[m] = True
    return mask


def run(rows, truth=None):
    slots, gates, doors = parse()
    rank = rankings(slots, gates, doors)
    ids = [s["id"] for s in slots]
    by_slot = {i: [] for i in ids}
    for t, sid, st, _ in rows:
        by_slot[sid].append((t, st))

    acc, raw, spans = {}, {}, {}
    for sid in ids:
        msgs = by_slot[sid] or [(0, 0)]
        acc[sid], raw[sid] = debounce(msgs)
        off = offline_spans(msgs)
        stuck = [(a, b) for a, b in stuck_spans(acc[sid])     # a silent node keeps its last
                 if not any(x <= a for x, _ in off)]           # reading; OFFLINE covers that
        spans[sid] = {"OFFLINE": off, "FLAPPING": flap_spans(acc[sid]), "STUCK-OCC": stuck}
    acc_m = {sid: per_minute(acc[sid]) for sid in ids}
    raw_m = {sid: per_minute(raw[sid]) for sid in ids}
    bad1 = {}
    for sid in ids:
        masks = [span_minutes(v) for v in spans[sid].values()]
        bad1[sid] = [any(mk[m] for mk in masks) for m in range(MINUTES)]

    # zone fullness among sensors that pass the first three rules
    zones = sorted({s["zone"] for s in slots})
    zone_ratio = {}
    for z in zones:
        zs = [s["id"] for s in slots if s["zone"] == z]
        series = []
        for m in range(MINUTES):
            good = [sid for sid in zs if not bad1[sid][m]]
            series.append(sum(acc_m[sid][m] for sid in good) / len(good) if good else 0.0)
        zone_ratio[z] = series

    # PASSED-OVER: shown free, yet drivers keep parking right next to it and never in it
    near = neighbours(slots)
    parks = {sid: [t for t, st in acc[sid][1:] if st == 1] for sid in ids}
    for i, s in enumerate(slots):
        sid, po = s["id"], []
        for k, (t, st) in enumerate(acc[sid]):
            if st != 0:
                continue
            end = acc[sid][k + 1][0] if k + 1 < len(acc[sid]) else DAY_S
            for m in range(-(-(t + PASSED_MIN_S) // 60), min(MINUTES, -(-end // 60))):
                if bad1[sid][m]:
                    continue
                cars = sum(1 for j in near[i] for x in parks[ids[j]] if t <= x <= m * 60)
                full = all(acc_m[ids[j]][m] == 1 for j in near[i] if not bad1[ids[j]][m])
                if cars >= PASSED_CARS and full:
                    po.append((m * 60, end))
                    break
        spans[sid]["PASSED-OVER"] = po

    flags, bad = [], {}
    for s in slots:
        sid = s["id"]
        for rule, sp in spans[sid].items():
            for a, b in sp:
                if a >= DAY_S:
                    continue
                if rule == "OFFLINE":
                    detail = "no message since %s" % clock(a - OFFLINE_S)
                elif rule == "FLAPPING":
                    n = sum(1 for t, _ in acc[sid][1:] if a - FLAP_WIN_S < t <= a)
                    detail = "%d changes in 15 min" % n
                elif rule == "STUCK-OCC":
                    detail = "taken since %s with no change" % clock(a - STUCK_OCC_S)
                else:
                    free_from = max(t for t, st in acc[sid] if t <= a and st == 0)
                    i = ids.index(sid)
                    cars = sum(1 for j in near[i] for x in parks[ids[j]] if free_from <= x <= a)
                    detail = "shown free since %s while %d cars parked next to it" % (clock(free_from), cars)
                flags.append({"t": a, "time": clock(a), "rule": rule, "slot": sid,
                              "until": clock(min(b, DAY_S)) if b < DAY_S else "end of day",
                              "detail": detail})
        masks = [span_minutes(v) for v in spans[sid].values()]
        bad[sid] = [any(mk[m] for mk in masks) for m in range(MINUTES)]
    flags.sort(key=lambda f: (f["t"], f["slot"]))

    views = {
        "raw": ["".join("FO"[raw_m[sid][m]] for sid in ids) for m in range(MINUTES)],
        "debounced": ["".join("FO"[acc_m[sid][m]] for sid in ids) for m in range(MINUTES)],
        "full": ["".join("X" if bad[sid][m] else "FO"[acc_m[sid][m]] for sid in ids)
                 for m in range(MINUTES)],
    }
    res = {"slots": slots, "gates": gates, "doors": doors, "rank": rank, "ids": ids,
           "messages": len(rows), "flags": flags, "views": views, "zone_ratio": zone_ratio}
    if truth:
        res["eval"] = evaluate(res, truth)
    return res


def truly_taken(iv, t):
    return any(a <= t < b for a, b in iv)


def evaluate(res, truth):
    ids, views = res["ids"], res["views"]
    iv = truth["intervals"]
    truth_m = ["".join("O" if truly_taken(iv[sid], m * 60) else "F" for sid in ids)
               for m in range(MINUTES)]
    acc = {}
    for name, view in views.items():
        shown = right = hidden = 0
        for m in range(MINUTES):
            for v, tr in zip(view[m], truth_m[m]):
                if v == "X":
                    hidden += 1
                    continue
                shown += 1
                right += v == tr
        acc[name] = {"correct": right / shown, "hidden": hidden / (shown + hidden)}

    advice = {}
    for name, view in views.items():
        good = said_full_ok = wrong = total = 0
        for a in truth["arrivals"]:
            t = a["t"]
            now = view[min(t // 60, MINUTES - 1)]          # page refreshed once a minute
            pick = recommend(now, res["rank"][a["gate"] + "-" + a["dest"]])
            any_free = any(not truly_taken(iv[sid], t - 0.5) for sid in ids)
            total += 1
            if pick is None:
                if any_free:
                    wrong += 1
                else:
                    said_full_ok += 1
            elif truly_taken(iv[ids[pick]], t - 0.5):
                wrong += 1
            else:
                good += 1
        advice[name] = {"good": good, "full_ok": said_full_ok, "wrong": wrong, "total": total}

    found, flagged_slots = [], set()
    for f in truth["faults"]:
        want = EXPECTED_RULE[f["type"]]
        hits = [x for x in res["flags"] if x["slot"] == f["slot"] and x["rule"] == want
                and x["t"] >= f["start"]]
        if hits:
            flagged_slots.add((f["slot"], want))
        found.append({"slot": f["slot"], "type": f["type"], "start": clock(f["start"]),
                      "rule": want, "found": hits[0]["time"] if hits else None,
                      "delay_min": round((hits[0]["t"] - f["start"]) / 60) if hits else None})
    fault_slots = {f["slot"] for f in truth["faults"]}
    false = [x for x in res["flags"] if x["slot"] not in fault_slots]
    parked = sum(1 for a in truth["arrivals"] if a["slot"])
    return {"accuracy": acc, "advice": advice, "faults": found, "false_flags": false,
            "drivers": len(truth["arrivals"]), "parked": parked, "truth_m": truth_m,
            "seed": truth.get("seed")}


def pct(x):
    return "%.1f%%" % (100 * x)


def report(res):
    ev = res.get("eval")
    head = "SlotSense day: %d slots in 3 zones, %d sensor messages" % (len(res["ids"]), res["messages"])
    print(head + (" (seed %s)" % ev["seed"] if ev else ""))
    if ev:
        print("  drivers %d, parked %d, turned away %d because the lot was full"
              % (ev["drivers"], ev["parked"], ev["drivers"] - ev["parked"]))
    print("flags:")
    for f in res["flags"]:
        print("  %s  %-12s %s  %s (until %s)" % (f["time"], f["rule"], f["slot"], f["detail"], f["until"]))
    if not ev:
        return
    print("planted faults:")
    for f in ev["faults"]:
        got = "found %s by %s, %d min later" % (f["found"], f["rule"], f["delay_min"]) if f["found"] else "MISSED"
        print("  %-10s %s from %s  %s" % (f["type"], f["slot"], f["start"], got))
    print("flags on healthy sensors: %d" % len(ev["false_flags"]))
    print("slot state shown vs real state, every slot every minute:")
    for name, label in (("raw", "raw readings    "), ("debounced", "debounced       "),
                        ("full", "with health rules")):
        a = ev["accuracy"][name]
        extra = ", %s of slot-minutes hidden as untrusted" % pct(a["hidden"]) if a["hidden"] else ""
        print("  %s %s correct%s" % (label, pct(a["correct"]), extra))
    print("advice at each arrival (%d drivers):" % ev["drivers"])
    for name, label in (("raw", "raw readings    "), ("debounced", "debounced       "),
                        ("full", "with health rules")):
        a = ev["advice"][name]
        print("  %s %d sent to a free slot, %d told 'full' correctly, %d wrong (%s good)"
              % (label, a["good"], a["full_ok"], a["wrong"], pct((a["good"] + a["full_ok"]) / a["total"])))


def write_js(res, path):
    ev = res.get("eval")
    step = 5
    data = {
        "map": __import__("campus").MAP,
        "slots": [{"id": s["id"], "zone": s["zone"], "r": s["r"], "c": s["c"]} for s in res["slots"]],
        "gates": res["gates"], "doors": res["doors"], "rank": res["rank"], "step_min": step,
        "snaps": res["views"]["full"][::step],
        "flags": [{k: f[k] for k in ("time", "rule", "slot", "detail", "until")} for f in res["flags"]],
        "zone_ratio": {z: [round(v, 3) for v in s[::step]] for z, s in res["zone_ratio"].items()},
    }
    if ev:
        data["truth"] = ev["truth_m"][::step]
        data["eval"] = {"accuracy": ev["accuracy"], "advice": ev["advice"], "faults": ev["faults"],
                        "false_flags": len(ev["false_flags"]), "drivers": ev["drivers"], "parked": ev["parked"]}
    with open(path, "w") as f:
        f.write("window.SLOTSENSE = " + json.dumps(data, separators=(",", ":")) + ";\n")


def main():
    rows = load(sys.argv[1] if len(sys.argv) > 1 else "events.csv")
    truth = None
    if len(sys.argv) > 3:
        with open(sys.argv[3]) as f:
            truth = json.load(f)
    res = run(rows, truth)
    report(res)
    if len(sys.argv) > 2:
        write_js(res, sys.argv[2])


if __name__ == "__main__":
    main()
