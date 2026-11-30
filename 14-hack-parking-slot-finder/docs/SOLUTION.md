# Solution: SlotSense

```
slot sensor nodes --radio--> gateway --> server: debounce -> health rules -> lot view
   (one per slot)            (LoRa or                                        |
                              Wi-Fi)          gate sign  <-- next best free slot --+--> phone page
                                              maintenance list <-- health flags
```

Each node sends a message when its reading changes and a heartbeat every 5 minutes with the current
reading. The server does four things.

## 1. Debounce

A reading is believed only after it has held for 15 s (`DEBOUNCE_S`). This removes bounce while a
car settles and the 2 to 6 s blips from passing cars. On the minute-by-minute view it barely changes
accuracy (98.5% raw against 98.4% debounced over 30 simulated days). It matters for the health
rules: without it, every passing car would count as a car parking next door.

## 2. Health rules

| Rule | Fires when | What it catches | Delay over 30 simulated days |
|---|---|---|---|
| OFFLINE | no message for 11 min (two missed heartbeats plus a minute) | dead battery, radio out of range | 6 to 11 min |
| FLAPPING | 5 believed changes inside 15 min | loose wire, faulty sensor | 3 to 5 min |
| STUCK-OCC | believed "taken" for 9 h without one change | leaf or dirt on the sensor | about 9 h |
| PASSED-OVER | shown free for 15 min while 5 or more cars parked right next to it, and all its trusted neighbours are taken | a sensor that never sees a car | 48 to 158 min, median 87 |

"Right next to it" means up to two places away in the same row, or the slot facing it across the
aisle and that slot's two neighbours. A flagged slot is hidden from advice (amber on the map) until
the rule clears: OFFLINE on the next message, FLAPPING after 30 quiet minutes, PASSED-OVER when a car
is seen in the slot, STUCK-OCC when the reading changes.

### Limits we know about

- **STUCK-OCC is slow.** Nine hours is longer than the longest normal stay in the simulator. A
  sensor stuck on "taken" only costs one slot, so we accept the delay. Lower it if your car park has
  no all-day parkers.
- **PASSED-OVER raises false alarms.** About 2.7 a day on 96 slots over 30 simulated days. These are
  real free slots at the end of a row that drivers skip. The cost is one free slot hidden until a car
  parks there, and a short check by the maintenance team. Settings tried on 30 days (seeds 100 to 129):

  | Shown free for | Cars next to it | Faults missed | Median delay | False flags per day | Good advice |
  |---|---|---|---|---|---|
  | 10 min | 3 | 0 | 78 min | 7.3 | 84.4% |
  | 15 min | 4 | 0 | 78 min | 6.2 | 84.4% |
  | **15 min** | **5** | **0** | **78 min** | **3.0** | **83.8%** |
  | 15 min | 6 | 0 | 91 min | 2.7 | 78.5% |
  | 15 min | 7 | 0 | 116 min | 1.7 | 72.6% |

  The self-test uses different seeds (200 to 229) and gives similar numbers.
- **We tried a zone rule first.** "Free for 15 min while its zone is over 85% full" missed the
  stuck sensor on 3 of 40 simulated days and flagged around 10 healthy slots a day, because far-end
  slots stay free in a busy zone. The neighbour rule replaced it.
- **PASSED-OVER needs traffic.** On an empty lot at 07:00 nobody parks near the broken sensor, so it
  is caught during the morning rush. That is when it starts to hurt, but drivers early in the rush
  still get some wrong advice.
- **Two broken sensors side by side** may hide each other. Nothing checks for that.

## 3. Next best free slot

The map is a character grid in `campus.py`: aisles, slots, two gates and three building doors. Each
slot gets a score for every gate and door pair:

```
score = steps driven from the gate + 2 x steps walked to the door
```

Walking counts double because people mind walking more than driving. The ranking is computed once.
Advice is "the first slot in the ranking that is trusted and shown free". If there is none, the gate
sign shows LOT FULL.

## 4. Self-scoring

The simulator knows what really happened. `analyze.py` compares three views with the truth: raw
readings, debounced readings, and debounced readings with the health rules. Over 30 days (seeds 200
to 229):

| View | Slot state correct | Advice good |
|---|---|---|
| Raw readings | 98.5% | 56.4% |
| Debounced | 98.4% | 54.4% |
| With health rules | 99.6% (2.0% of slot-minutes hidden) | 83.4% |

"Advice good" means the slot we sent the driver to was really free when they came in, or we said
LOT FULL and it really was full. The page refreshes once a minute, so two drivers in the same minute
can be sent to the same slot. That is part of the remaining 16.6%. The big jump comes almost entirely
from catching the stuck-free sensor in a popular slot.

## What is simulated

Arrivals (morning peak 08:45, lunch peak 13:15), stays (drop-in, a few lectures, all day), gate and
destination choice, sensor bounce and blips, and four planted faults per day. Drivers in the
simulator already know where the free slots are and take one of the best three. Real drivers do not,
so a real car park would fill in a different pattern. Treat every number here as a property of the
simulator, not of any real car park.
