# PlotPulse: a hackathon starter kit (low-cost crop moisture network)

A complete 24-hour hackathon package: problem statement, solution design, working demo (field and
sensor simulator, sensor health rules, morning watering advice, dashboard), a self-test, pitch
script, judge Q&A, team roles, an hour-by-hour plan and an optional low-voltage hardware plan.

**Idea in one line:** cheap soil probes get pulled up, drift and die, and one bad probe makes a plain
average worse than no sensor at all. PlotPulse puts three probes in each plot, stops trusting the
one that disagrees, and tells the farmer each morning how much to water each plot, or not to.

> **Status:** the software demo runs end to end on synthetic data. `sim.py`, `analyze.py` and
> `check_rules.py` were run with Python 3 and the output below is copied from that run. The self-test
> passes 22 checks: hand-made cases for every health rule and the advice, plus 20 random simulated
> seasons. The dashboard script was syntax checked and its data file was loaded outside a browser,
> but the page was not reviewed visually in a browser for this release. No real farm, crop, weather
> record or probe was used. Soil and crop numbers are typical textbook values, and the hardware plan
> in `docs/HARDWARE_PLAN.md` was not built.

## Run the demo (needs only Python 3, no packages)

```sh
cd simulator
python sim.py readings.csv truth.json               # one 30-day season, seed 17
python analyze.py readings.csv ../dashboard/data.js truth.json
python check_rules.py                               # rule tests plus 20 random seasons
```

Then open `dashboard/index.html` in a browser. Output of `sim.py` and `analyze.py` on the bundled seed:

```
PlotPulse season: 30 days, 4 plots, 12 sensors, 8125 messages (seed 17)
  rain 147 mm on 8 days, mean ET0 4.7 mm/day
  planted PULLED-UP on P1-N2 from day 8 14:00
  planted DRIFT     on P2-N1 from day 5 11:00
  planted STUCK     on P4-N3 from day 11 02:00
  planted BATTERY   on P3-N2 from day 13 04:00
wrote readings.csv and truth.json
PlotPulse: 720 hours of readings from 12 sensors
flags:
  day 8 19:00  OUTLIER   P1-N2  reads -0.14 against its neighbours for 6 h (looks out of the soil) (until end of data)
  day 11 13:00 STUCK     P4-N3  same reading (2099) 12 times in a row (until end of data)
  day 11 16:00 DRIFT     P2-N1  creeping: averages +0.027 against its neighbours over 48 h (until day 13 21:00)
  day 15 01:00 DRIFT     P2-N1  creeping: averages +0.026 against its neighbours over 48 h (until day 21 13:00)
  day 19 04:00 LOW-BATT  P3-N2  battery 3.45 V, swap it soon (until day 21 11:00)
  day 21 11:00 OFFLINE   P3-N2  no message for more than 4 h (until end of data)
  day 21 13:00 OUTLIER   P2-N1  reads +0.07 against its neighbours for 6 h (until end of data)
advice for the next morning (day 31, no forecast in the data, assumed ET0 5.0 mm, rain 0 mm):
  P1 North strip  tomato    water 8 mm (4000 litres on this plot) this morning  now 0.138
  P2 Middle field maize     no water today, about 2.3 days before the crop feels it  now 0.264
  P3 River side   chilli    water 17 mm (8500 litres on this plot) this morning  now 0.295
  P4 South corner okra      water 24 mm (12000 litres on this plot) this morning  now 0.241
planted faults:
  PULLED-UP P1-N2 from day 8 14:00  found day 8 19:00 by OUTLIER, 5 h later
  DRIFT     P2-N1 from day 5 11:00  found day 11 16:00 by DRIFT, 149 h later
  STUCK     P4-N3 from day 11 02:00  found day 11 13:00 by STUCK, 11 h later
  BATTERY   P3-N2 from day 13 04:00  found day 19 04:00 by LOW-BATT, 144 h later
flags on healthy sensors: 0
moisture estimate against the true soil water (mean error, m3/m3):
  plot  plain average   PlotPulse   (share of hours with an estimate)
  P1     0.037          0.005       (100%)
  P2     0.010          0.008       (100%)
  P3     0.004          0.007       (100%)
  P4     0.015          0.014       (100%)
season compared, same weather and same broken sensors (seed 17):
  strategy  water m3  waterings  lost below roots mm  crop water use  stress hours
  fixed       400.0         40                  659          100.0%             5
  raw         317.5         37                  525          100.0%             0
  rules       215.0         27                  344          100.0%             0
  oracle      207.5         26                  343          100.0%             8
replay matches the live run: yes
wrote ../dashboard/data.js
```

All four planted faults are caught and no healthy probe is flagged. The low battery warning comes
55 h before the node goes quiet. The drifting probe P2-N1 is flagged after 149 h, drops off the list
for about a day during the wet spell, and is then caught for good. On P3, where the only fault is a
node that went quiet, the plain average is a little closer to the truth than PlotPulse (0.004
against 0.007): when every probe is healthy, a median of three throws away more than a mean does. In this season the plain average pumps 48% more water than PlotPulse, almost all of it on P1
where the pulled-up probe makes the plot look dry. On this seed nothing caused much stress, and the
"perfect knowledge" run had 8 stress hours because it waters only when the soil reaches the stress
line. Over 20 random seasons PlotPulse uses 237 m3 a season against 366 m3 for the fixed schedule and
485 m3 for the plain average, with 24 stress hours against 11 and 75. `docs/SOLUTION.md` has the
full table and the trade-offs, including where the fixed schedule does better.

## What is in the box

| File | Use |
|---|---|
| `simulator/farm.py` | Settings, soils, crops, weather, the hourly water balance and the probe model |
| `simulator/advisor.py` | The five health rules, the trusted median per plot and the morning advice |
| `simulator/sim.py` | A 30-day season under four watering strategies, four planted faults, writes `readings.csv` and `truth.json` |
| `simulator/analyze.py` | Replays the CSV, prints flags and advice, scores against the truth, writes `data.js` |
| `simulator/check_rules.py` | Self-test: cases for every rule and the advice, plus 20 random seasons |
| `dashboard/index.html` | Zero-dependency page: advice cards with a day slider, season chart per plot, score, flags |
| `docs/PROBLEM.md` | Problem statement and who has it |
| `docs/SOLUTION.md` | Architecture, the rules, the advice maths, their limits and the measured trade-offs |
| `docs/PITCH.md` | 3-minute pitch, slide by slide |
| `docs/JUDGE_QA.md` | Hard questions judges ask, with honest answers |
| `docs/TIMELINE_24H.md` | Hour-by-hour plan for a 24 h hackathon |
| `docs/TEAM_ROLES.md` | Roles for a team of 3 or 4 |
| `docs/HARDWARE_PLAN.md` | Optional battery probe nodes and a USB gateway, low voltage only |
| `docs/bom.csv` | Parts list for the optional pilot (6 nodes, 1 gateway) |

## How to adapt it

Edit `SOILS` and `PLOTS` in `farm.py` for your own field (field capacity and wilting point per soil,
a crop factor per crop). The analyzer reads a plain CSV with the columns `t_h,node,raw,batt_v`.
Point real probe nodes or a gateway at a small script that appends rows in that format, run
`analyze.py` each morning after 05:00, and send the advice lines to the farmer. Calibrate one probe
per soil type (`docs/HARDWARE_PLAN.md`) and tune the thresholds at the top of `farm.py` once you have
a few weeks of real readings.

## License

Personal and educational use for MindModules Inner Circle subscribers. See `LICENSE.md`.
