# SlotSense: a hackathon starter kit (campus parking slot finder)

A complete 24-hour hackathon package: problem statement, solution design, working demo (car park
simulator + sensor health rules + next-free-slot advice + dashboard), a self-test, pitch script,
judge Q&A, team roles, an hour-by-hour plan and an optional low-voltage hardware plan.

**Idea in one line:** a sensor on every parking slot sounds like the answer, but cheap sensors
bounce, die and get stuck. SlotSense cleans up their readings, stops trusting the broken ones, and
tells each driver at the gate which slot to drive to.

> **Status:** the software demo runs end to end on synthetic data. `sim.py`, `analyze.py` and
> `check_rules.py` were run with Python 3 and the output below is copied from that run. The self-test
> passes 228 checks: hand-made cases for every rule plus 30 random simulated days. The dashboard
> script was syntax checked and run against its data file outside a browser, but the page was not
> reviewed visually in a browser for this release. No real car park, drivers or sensors were used,
> and the hardware plan in `docs/HARDWARE_PLAN.md` was not built.

## Run the demo (needs only Python 3, no packages)

```sh
cd simulator
python sim.py events.csv truth.json          # one campus day, 07:00 to 19:00, seed 14
python analyze.py events.csv ../dashboard/data.js truth.json
python check_rules.py                        # rule tests plus 30 random days
```

Then open `dashboard/index.html` in a browser. Expected output on the bundled seed:

```
SlotSense day: 96 slots in 3 zones, 16153 sensor messages (seed 14)
  drivers 197, parked 186, turned away 11 because the lot was full
flags:
  08:58  PASSED-OVER  B21  shown free since 07:00 while 7 cars parked next to it (until 08:59)
  09:14  PASSED-OVER  B09  shown free since 07:00 while 5 cars parked next to it (until end of day)
  10:06  FLAPPING     A23  5 changes in 15 min (until 11:32)
  10:55  PASSED-OVER  A21  shown free since 10:39 while 9 cars parked next to it (until end of day)
  11:36  OFFLINE      A05  no message since 11:25 (until end of day)
  16:49  STUCK-OCC    C19  taken since 07:49 with no change (until end of day)
planted faults:
  STUCK-FREE B09 from 07:00  found 09:14 by PASSED-OVER, 134 min later
  STUCK-OCC  C19 from 07:49  found 16:49 by STUCK-OCC, 540 min later
  FLAPPING   A23 from 10:03  found 10:06 by FLAPPING, 4 min later
  OFFLINE    A05 from 11:30  found 11:36 by OFFLINE, 6 min later
flags on healthy sensors: 2
slot state shown vs real state, every slot every minute:
  raw readings     98.3% correct
  debounced        98.2% correct
  with health rules 99.4% correct, 2.5% of slot-minutes hidden as untrusted
advice at each arrival (197 drivers):
  raw readings     111 sent to a free slot, 0 told 'full' correctly, 86 wrong (56.3% good)
  debounced        108 sent to a free slot, 0 told 'full' correctly, 89 wrong (54.8% good)
  with health rules 136 sent to a free slot, 4 told 'full' correctly, 57 wrong (71.1% good)
```

All four planted faults are caught. B21 and A21 are false alarms on healthy sensors: real free
slots that drivers skipped. Seed 14 is a slow day for catching the stuck B09 sensor (134 min). Over
30 random days the median is 87 min and good advice averages 83.4% with the rules against 54.4%
without them. `docs/SOLUTION.md` has the 30-day numbers and the trade-offs.

## What is in the box

| File | Use |
|---|---|
| `simulator/campus.py` | Settings, the lot map, path search and slot ranking |
| `simulator/sim.py` | Synthetic day with known drivers, sensor noise and four planted faults, writes `truth.json` |
| `simulator/analyze.py` | Debounce, four health rules, next-free-slot advice, self-scoring, writes `data.js` |
| `simulator/check_rules.py` | Self-test: cases for every rule plus 30 random days |
| `dashboard/index.html` | Zero-dependency page: lot map with time slider, route to the suggested slot, zone chart, flags |
| `docs/PROBLEM.md` | Problem statement and who has it |
| `docs/SOLUTION.md` | Architecture, the rules, their limits and the measured trade-offs |
| `docs/PITCH.md` | 3-minute pitch, slide by slide |
| `docs/JUDGE_QA.md` | Hard questions judges ask, with honest answers |
| `docs/TIMELINE_24H.md` | Hour-by-hour plan for a 24 h hackathon |
| `docs/TEAM_ROLES.md` | Roles for a team of 3 or 4 |
| `docs/HARDWARE_PLAN.md` | Optional battery sensor nodes and a USB gateway, low voltage only |

## How to adapt it

Draw your own car park in the `MAP` grid in `campus.py` (`S` slot, `.` aisle, `G` gate, a letter
for each building door). The analyzer reads a plain CSV with the columns `t_s,slot,state,kind`.
Point real sensor nodes or a gateway at a small script that appends rows in that format, keep
`analyze.py` and the dashboard as they are, and the demo becomes live. Tune the thresholds at the
top of `campus.py` once you have a week of real readings.

## License

Personal and educational use for MindModules Inner Circle subscribers. See `LICENSE.md`.
