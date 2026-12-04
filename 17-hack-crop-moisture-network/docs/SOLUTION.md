# Solution: PlotPulse

```
3 probes per plot --LoRa--> gateway --> laptop or small server:
 (battery nodes,            (USB 5 V)     range check -> health rules -> trusted median per plot
  one report an hour)                                                        |
                                  05:00 morning advice per plot  <-----------+---- weather forecast
                                  maintenance list <-- health flags
```

Each node wakes once an hour, reads its probe and its battery, sends one short message and sleeps.
The ADC count is turned into water content with one generic straight-line calibration
(`raw_to_vwc` in `farm.py`). Everything clever happens on the server, so the node stays cheap.

## 1. Health rules

Three probes per plot is the key design choice. With three, the system can tell which one is wrong:
if one probe disagrees with two probes that agree with each other, the odd one out is not trusted.
With two, it can only say "these two disagree".

The first 48 hours are a learning period: the server records the normal difference between every
pair of probes in a plot (soil is never the same from one metre to the next). After that, every
comparison uses the change from that normal difference.

| Rule | Fires when | What it catches | Over 20 simulated seasons |
|---|---|---|---|
| OFFLINE | no message for 4 h | flat battery, radio out of range | always after LOW-BATT here |
| LOW-BATT | battery under 3.45 V | a node about to die (warning only, still trusted) | 54 to 56 h before it went quiet |
| STUCK | 12 reports in a row inside 2 ADC counts | frozen ADC or firmware hang | 11 to 12 h after the fault |
| OUTLIER | 6 reports in a row more than 0.06 away from every trusted neighbour, same direction, while those neighbours agree | probe pulled up or knocked loose | 5 to 6 h after the fault |
| DRIFT | 48 h average more than 0.025 away from every trusted neighbour, same direction, while those neighbours agree, and no sudden jump | water creeping into a probe | 141 to 328 h, median 184 h |

Water contents are volumetric (0.30 means 30% of the soil volume is water). A flagged probe is left
out of the plot estimate until the rule clears: OFFLINE on the next message, STUCK when the number
moves, OUTLIER once it agrees again within 0.03, DRIFT once its average is back within 0.0125.
LOW-BATT never removes trust.

The plot estimate is the **median of the trusted probes**. If no probe in a plot is trusted, the
advice for that plot is "check the soil by hand", never a guess.

### Limits we know about

- **DRIFT is slow.** It waits until the creep is bigger than normal probe-to-probe differences. A
  probe drifting 0.004 a day is found after about a week. Lowering the limit finds it sooner but
  flags healthy probes after heavy rain, when probes wet up at different speeds. Settings tried on
  20 seasons (seeds 300 to 319):

  | DRIFT limit | Window | Median delay | Flags on healthy probes (20 seasons) | Stress hours per season |
  |---|---|---|---|---|
  | 0.030 | 48 h | 211 h | 1 | 24.4 |
  | **0.025** | **48 h** | **184 h** | **5** | **24.6** |
  | 0.020 | 48 h | 149 h | 7 | 23.1 |
  | 0.020 | 24 h | 137 h | 16 | 22.2 |
  | 0.015 | 48 h | 120 h | 16 | 21.5 |
  | 0.010 | 48 h | 86 h | 30 | 21.5 |

  The crop barely notices the difference, so we chose few false alarms. A farmer who is sent to
  dig up a healthy probe twice will stop trusting the list. The self-test uses different seeds
  (100 to 119) and gives similar numbers: 2 false DRIFT flags in 20 seasons.
- **All probes drifting together is invisible.** The rules compare neighbours. If every probe in a
  plot is wrong the same way (for example the generic calibration is wrong for this soil), nothing
  fires. A one-time calibration against a soil sample per plot fixes most of that.
- **Two broken probes in one plot** leave one trusted probe, and the rules cannot check it any more.
  The simulator plants one fault per plot. A real field will not be so polite.
- **The learning period must be healthy.** A probe that is broken in the first 48 hours teaches the
  server a wrong "normal" difference.
- **STUCK depends on noise.** A real probe that is perfectly stable for 12 hours would be flagged.
  Cheap probes and ADCs are never that quiet, but check yours.

## 2. Morning advice

At 05:00 for every plot, using the trusted estimate and the free weather forecast:

```
need      = crop factor x forecast ET0                    mm the crop will use today
stress    = field capacity - 0.5 x (field capacity - wilting point)
if estimate - need / root depth  >= stress : "no water today" (with days left before stress)
net       = (target - estimate) x root depth              target = field capacity - 10% of the available water
if 0.8 x forecast rain >= 0.7 x net         : "wait, rain is forecast"
gross     = (net - 0.5 x 0.8 x forecast rain) / 0.85     the pump puts on more than the roots get
```

Root depth is 300 mm for every plot in the demo. Soil and crop numbers are typical textbook values
(`SOILS` and `PLOTS` in `farm.py`), not measurements. ET0 is the reference crop water use for the
day, which most free weather services give.

## 3. The field model

`farm.py` is a one-bucket water balance per plot, run hour by hour: rain and irrigation in, crop
water use out (cut back once the soil passes the stress line), drainage when the soil is wetter
than field capacity, runoff when it is saturated. The weather has a dry spell (days 1 to 10), a wet
spell (11 to 18) and mixed days after that. Forecasts miss 15% of rain days and invent rain on 10%
of dry days.

Each probe reads the plot value plus its own fixed offset, a little extra wetting and drying of its
own, a calibration error, a temperature effect, noise, and 3% lost messages. This is enough to make
the rules work for their living. It is not a real soil.

## 4. Results over 20 simulated seasons (seeds 100 to 119)

All four strategies see the same weather and the same broken probes in each season.

| Strategy | Water per season | Lost below roots | Crop water use | Stress hours |
|---|---|---|---|---|
| Fixed schedule (20 mm every third day) | 366 m3 | 309 mm | 99.9% | 11 |
| Plain average of all probes | 485 m3 | 522 mm | 99.4% | 75 |
| **PlotPulse** | **237 m3** | **100 mm** | **99.9%** | **24** |
| Perfect knowledge of the soil | 230 m3 | 92 mm | 99.9% | 12 |

Read this honestly:

- **PlotPulse uses about 35% less water than the fixed schedule** and loses about a third as much
  below the roots, for the same crop water use.
- **The fixed schedule causes fewer stress hours** (11 against 24). It over-waters, so the crop is
  rarely short. PlotPulse waters when the soil reaches the stress line, so it spends a few hours a
  season just past it. Raise the target or lower `P_STRESS` if your crop cannot take any stress.
- **The plain average is worse than no sensors at all.** One probe out of the soil makes a plot look
  dry, so it waters every day. One drifting probe makes a plot look wet, so the crop gets stressed.
  This is the main point of the project.
- **Crop water use** (actual over potential) is a rough stand-in for yield, not a yield prediction.

## 5. Making it live

The analyzer reads a CSV with the columns `t_h,node,raw,batt_v`. A gateway that appends one row per
message, plus a daily cron job that runs `analyze.py` after 05:00, is all it takes. Send the
"advice for the next morning" lines by SMS or a chat message. Replace the soil and crop table in
`farm.py` with your own, and calibrate one probe per soil type against a dried soil sample.
