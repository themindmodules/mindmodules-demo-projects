"""Synthetic campus parking day with known drivers and four planted sensor faults.

    python sim.py [events.csv] [truth.json] [seed]

events.csv is what the slot sensors would send: t_s,slot,state,kind
  t_s    seconds since 07:00
  state  1 = car detected, 0 = empty
  kind   C = change report, H = heartbeat (sent every 5 min with the current reading)
truth.json holds what really happened, so analyze.py can score itself.
"""
import csv
import json
import math
import random
import sys

from campus import DAY_S, HEARTBEAT_S, collapse, parse, rankings, state_at

GATE_W = {"G1": 0.6, "G2": 0.4}
DEST_W = {"L": 0.4, "E": 0.4, "H": 0.2}


def arrival_rate(t_min):
    """Expected arrivals per minute, t_min counted from 07:00."""
    morning = 1.25 * math.exp(-((t_min - 105) / 40.0) ** 2 / 2)   # peak 08:45
    lunch = 0.45 * math.exp(-((t_min - 375) / 30.0) ** 2 / 2)     # peak 13:15
    return 0.05 + morning + lunch


def poisson(rng, lam):
    limit, k, p = math.exp(-lam), 0, 1.0
    while True:
        p *= rng.random()
        if p < limit:
            return k
        k += 1


def stay_s(rng):
    u = rng.random()
    if u < 0.35:
        return rng.uniform(5, 8) * 3600      # staff and full-day labs
    if u < 0.80:
        return rng.uniform(1.5, 4) * 3600    # a few lectures
    return rng.uniform(15, 60) * 60          # drop-ins


def pick(rng, weights):
    u, acc = rng.random(), 0.0
    for k, w in weights.items():
        acc += w
        if u < acc:
            return k
    return k


def true_changes(iv):
    ch = [(0, 0)]
    for s, e in iv:
        if s == 0:
            ch[0] = (0, 1)
        else:
            ch.append((s, 1))
        if e < DAY_S:
            ch.append((e, 0))
    return ch


def noisy(rng, ch):
    """What a cheap ultrasonic or IR slot sensor reports for the true changes ch."""
    out = list(ch)
    for t, s in ch[1:]:
        if rng.random() < 0.4:                       # contact bounce while the car settles
            st = s
            for x in sorted(rng.sample(range(1, 6), rng.choice([2, 4]))):
                st = 1 - st
                out.append((t + x, st))
    for k, (t, s) in enumerate(ch):                  # cars passing close to an empty slot
        if s != 0:
            continue
        end = ch[k + 1][0] if k + 1 < len(ch) else DAY_S
        x = t + 10 + rng.expovariate(1 / 2400)
        while x + 16 < end:
            d = rng.randint(2, 6)
            out.append((round(x), 1))
            out.append((round(x) + d, 0))
            x += d + 1 + rng.expovariate(1 / 2400)
    return collapse(sorted(out))


def apply_fault(rng, ch, fault):
    kind, a, b = fault
    before = [x for x in ch if x[0] < a]
    after = [x for x in ch if x[0] >= b]
    if kind == "STUCK-FREE":          # dirty or knocked sensor: never sees a car
        return [(0, 0)]
    if kind == "STUCK-OCC":           # leaf or debris on the sensor: always sees a car
        return collapse(before + [(a, 1)])
    if kind == "FLAPPING":            # loose wire: random toggles for an hour
        mid, t, st = [], a, state_at(ch, a)
        while t < b:
            st = 1 - st
            mid.append((t, st))
            t += rng.randint(20, 90)
        mid.append((b, state_at(ch, b)))
        return collapse(before + mid + after)
    return ch                         # OFFLINE is applied when messages are written


def simulate(seed=14):
    rng = random.Random(seed)
    slots, gates, doors = parse()
    rank = rankings(slots, gates, doors)
    n = len(slots)
    free_at = [0] * n
    intervals = [[] for _ in range(n)]
    for i in rng.sample(range(n), 6):                # hostel cars parked overnight
        end = round(rng.uniform(0.5, 3) * 3600)
        intervals[i].append([0, end])
        free_at[i] = end + 30

    times = []
    for m in range(DAY_S // 60):
        for _ in range(poisson(rng, arrival_rate(m))):
            times.append(round(m * 60 + rng.uniform(0, 59)))
    arrivals = []
    for t in sorted(times):
        g, d = pick(rng, GATE_W), pick(rng, DEST_W)
        free = [i for i in rank[g + "-" + d] if free_at[i] <= t]
        slot = None
        if free:                                     # drivers who know the lot take a good slot
            u = rng.random()
            slot = free[min(0 if u < 0.7 else 1 if u < 0.9 else 2, len(free) - 1)]
            end = min(round(t + stay_s(rng)), DAY_S)
            intervals[slot].append([t, end])
            free_at[slot] = end + 30 if end < DAY_S else DAY_S + 1
        arrivals.append({"t": t, "gate": g, "dest": d,
                         "slot": slots[slot]["id"] if slot is not None else None})

    stuck_free = rng.choice(rank["G1-L"][:10])       # a popular slot, so the fault matters
    stuck_occ, flapping, offline = rng.sample([i for i in range(n) if i != stuck_free], 3)
    flap_a = rng.randint(150, 450) * 60
    faults = {
        stuck_free: ("STUCK-FREE", 0, DAY_S),
        stuck_occ: ("STUCK-OCC", rng.randint(30, 60) * 60, DAY_S),
        flapping: ("FLAPPING", flap_a, flap_a + 3600),
        offline: ("OFFLINE", rng.randint(120, 540) * 60, DAY_S),
    }

    rows = []
    for i, s in enumerate(slots):
        ch = noisy(rng, true_changes(intervals[i]))
        if i in faults:
            ch = apply_fault(rng, ch, faults[i])
        mine = [(0, s["id"], ch[0][1], "H")]         # boot report at 07:00
        mine += [(t, s["id"], st, "C") for t, st in ch[1:] if t < DAY_S]
        phase = rng.randint(1, HEARTBEAT_S - 1)
        mine += [(t, s["id"], state_at(ch, t), "H") for t in range(phase, DAY_S, HEARTBEAT_S)]
        if i in faults and faults[i][0] == "OFFLINE":
            mine = [r for r in mine if r[0] < faults[i][1]]
        rows += mine
    rows.sort()

    truth = {
        "seed": seed,
        "intervals": {s["id"]: intervals[i] for i, s in enumerate(slots)},
        "faults": [{"slot": slots[i]["id"], "type": f[0], "start": f[1], "end": f[2]}
                   for i, f in sorted(faults.items(), key=lambda kv: kv[1][1])],
        "arrivals": arrivals,
    }
    return rows, truth


def main():
    out_csv = sys.argv[1] if len(sys.argv) > 1 else "events.csv"
    out_truth = sys.argv[2] if len(sys.argv) > 2 else "truth.json"
    seed = int(sys.argv[3]) if len(sys.argv) > 3 else 14
    rows, truth = simulate(seed)
    with open(out_csv, "w", newline="") as f:
        w = csv.writer(f)
        w.writerow(["t_s", "slot", "state", "kind"])
        w.writerows(rows)
    with open(out_truth, "w") as f:
        json.dump(truth, f, separators=(",", ":"))
    parked = sum(1 for a in truth["arrivals"] if a["slot"])
    print("wrote %s (%d messages) and %s: %d drivers, %d parked, seed %d"
          % (out_csv, len(rows), out_truth, len(truth["arrivals"]), parked, seed))


if __name__ == "__main__":
    main()
