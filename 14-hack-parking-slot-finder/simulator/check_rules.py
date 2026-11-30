"""Self-test: hand-made cases for each rule, then 30 random simulated days.

    python check_rules.py
"""
import analyze as A
import sim
from campus import (DAY_S, DEBOUNCE_S, OFFLINE_S, STUCK_OCC_S, bfs, neighbours, parse,
                    rankings, recommend, slot_cost)

passed = failed = 0


def check(name, cond):
    global passed, failed
    if cond:
        passed += 1
    else:
        failed += 1
        print("FAIL:", name)


# debounce: bounces and passing cars are ignored, a real change is accepted after DEBOUNCE_S
acc, _ = A.debounce([(0, 0), (100, 1), (101, 0), (103, 1), (5000, 0)])
check("bounce gives one accepted change", acc == [(0, 0), (103 + DEBOUNCE_S, 1), (5000 + DEBOUNCE_S, 0)])
acc, _ = A.debounce([(0, 0), (200, 1), (204, 0), (300, 0)])
check("4 s passing car is ignored", acc == [(0, 0)])
acc, _ = A.debounce([(0, 1), (300, 1), (600, 1)])
check("heartbeats with the same state change nothing", acc == [(0, 1)])

# OFFLINE
check("silence longer than OFFLINE_S flagged",
      A.offline_spans([(0, 0), (300, 0), (600, 0)]) == [(600 + OFFLINE_S, DAY_S)])
check("normal heartbeats not flagged",
      A.offline_spans([(t, 0) for t in range(0, DAY_S, 300)]) == [])

# FLAPPING
flap = [(0, 0)] + [(1000 + 40 * k, (k + 1) % 2) for k in range(20)]
sp = A.flap_spans(flap)
check("toggles every 40 s flagged as flapping", len(sp) == 1 and sp[0][0] == 1000 + 40 * 4)
check("an arrival and a departure are not flapping", A.flap_spans([(0, 0), (1000, 1), (1600, 0)]) == [])

# STUCK-OCC
check("taken 10 h without change flagged", A.stuck_spans([(0, 0), (600, 1)]) == [(600 + STUCK_OCC_S, DAY_S)])
check("taken 8 h is a long stay, not a fault", A.stuck_spans([(0, 0), (600, 1), (600 + 8 * 3600, 0)]) == [])

# map, path search and ranking
slots, gates, doors = parse()
rank = rankings(slots, gates, doors)
check("96 slots in three zones of 32", len(slots) == 96 and
      all(sum(1 for s in slots if s["zone"] == z) == 32 for z in "ABC"))
dg = bfs(gates["G1"])
check("every slot reachable from both gates",
      all(slot_cost(bfs(g), s) is not None for g in gates.values() for s in slots))
check("aisle next to gate G1 is one step away", dg[(gates["G1"][0], gates["G1"][1] + 1)] == 1)
best = slots[rank["G1-L"][0]]
check("best slot for G1 to Library is beside the library aisle", best["zone"] == "A" and best["c"] == 8)
near = neighbours(slots)
check("neighbour lists are symmetric", all(i in near[j] for i in range(96) for j in near[i]))
view = "O" * 96
check("full lot gives no advice", recommend(view, rank["G1-L"]) is None)
view = "X" + "O" * 94 + "F"
check("untrusted and taken slots are skipped", recommend(view, rank["G1-L"]) == 95)

# 30 random days: every planted fault found, hard rules never fire on healthy sensors
worse = 0
false_review = 0
for seed in range(200, 230):
    rows, truth = sim.simulate(seed)
    ev = A.run(rows, truth)["eval"]
    for f in ev["faults"]:
        check("seed %d: %s on %s found" % (seed, f["type"], f["slot"]), f["found"] is not None)
        if f["type"] in ("OFFLINE", "FLAPPING") and f["found"]:
            check("seed %d: %s found within 15 min" % (seed, f["type"]), f["delay_min"] <= 15)
    hard = [x for x in ev["false_flags"] if x["rule"] != "PASSED-OVER"]
    check("seed %d: no OFFLINE, FLAPPING or STUCK-OCC on healthy sensors" % seed, not hard)
    false_review += len(ev["false_flags"]) - len(hard)
    a, d = ev["advice"]["full"], ev["advice"]["debounced"]
    if a["good"] + a["full_ok"] < d["good"] + d["full_ok"]:
        worse += 1
check("health rules never make the advice worse than plain debouncing", worse == 0)
check("PASSED-OVER review flags on healthy sensors average 4 or fewer per day", false_review / 30 <= 4)

print("rule cases and 30 simulated days: %d passed, %d failed" % (passed, failed))
print("PASSED-OVER review flags on healthy sensors: %.1f per day on average" % (false_review / 30))
raise SystemExit(1 if failed else 0)
