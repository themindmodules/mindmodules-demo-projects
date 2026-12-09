# Design notes

All numbers here come from `tools/rc_response.py` or from the hand formulas shown next to them.
The script solves the circuit as a closed form transfer function and again by nodal analysis,
and stops if the two disagree (they agree to about 1e-15). Nothing here was simulated in SPICE
or measured on a built board.

## The circuit

```
 IN ---[R1 1k5]---+---[R2 15k]---+
                  |              |
                N1|            N2|
                 [C1 100n]      [C2 10n]
                  |              |
 GND -------------+--------------+------- GND

 JP1:  N1 (1) --- OUT (2) --- N2 (3)     jumper 1-2 = 1 stage, 2-3 = 2 stages
```

## One RC section

A resistor in series and a capacitor to ground form a voltage divider whose bottom half gets
smaller as the frequency rises.

| Item | Formula | Stage 1 (1k5, 100 nF) |
|---|---|---|
| Time constant | tau = R x C | 150 us |
| Corner frequency | fc = 1 / (2 x pi x R x C) | **1061 Hz** |
| Gain | H = 1 / (1 + j x f / fc) | -3.01 dB and -45 degrees at fc |
| Above the corner | gain halves for each doubling of f | -6 dB per octave, -20 dB per decade |

Stage 2 uses 15k and 10 nF. That is also 150 us, so it has the same 1061 Hz corner on its own.

## Two sections in series, and why stage 2 is 10 times the impedance

If the second section did not load the first (for example with a buffer amplifier between them),
the two gains would just multiply: H = 1 / (1 + s x tau)^2. The -3 dB point would then be
fc x sqrt(sqrt(2) - 1) = 0.644 x fc = **683 Hz**.

Without a buffer, stage 2 draws current from node N1, so the stages interact. Solving the two node
equations gives:

```
            1
H(s) = -----------------------------------------------------
        s^2 x R1C1 x R2C2  +  s x (R1C1 + R2C2 + R1C2)  +  1
```

The R1C2 term is the loading. Its size depends on the impedance ratio between the stages:

| Stage 2 values | R1C2 term | -3 dB point (2 stages) |
|---|---|---|
| Buffered (no loading) | 0 | 683 Hz |
| R2 = 10 x R1, C2 = C1 / 10 (this board) | 15 us (0.1 tau) | **637 Hz** |
| Same as stage 1 (1k5 and 100 nF again) | 150 us (1 tau) | 397 Hz |

So making stage 2 ten times the impedance keeps the result within about 7 percent of the ideal
buffered filter, with no active parts. Going to 100 times would get closer, but R2 would be 150k
and the output would be too weak to drive anything.

The poles of the 2 stage filter are at -4866 and -9134 rad/s (time constants 205 us and 110 us).
Both are real, so the filter never overshoots on a step.

## The 1 stage tap

With the jumper on 1-2, the output is node N1. Stage 2 is still fitted, so it still loads N1 a little:

```
V_N1 / V_IN = (1 + s x R2C2) / (same denominator as above)
```

That moves the 1 stage corner from 1061 Hz down to **958 Hz**. It is a real effect you will see on
the scope, so the measurement guide uses 958 Hz, not 1061 Hz.

## Response table (ideal source, no load)

| f | 1 stage tap | | 2 stage output | |
|---|---|---|---|---|
| | gain | phase | gain | phase |
| 100 Hz | -0.05 dB | -6 deg | -0.09 dB | -11 deg |
| 500 Hz | -1.13 dB | -27 deg | -2.00 dB | -52 deg |
| 1 kHz | -3.18 dB | -44 deg | -5.94 dB | -87 deg |
| 2 kHz | -6.88 dB | -61 deg | -13.5 dB | -123 deg |
| 5 kHz | -13.7 dB | -77 deg | -27.4 dB | -155 deg |
| 10 kHz | -19.6 dB | -83 deg | -39.1 dB | -167 deg |
| 100 kHz | -39.5 dB | -89 deg | -79.0 dB | -179 deg |

Between 10 kHz and 100 kHz the script measures -19.9 and -39.9 dB per decade, matching the
-20 and -40 dB per decade the theory gives for one and two poles.

## Step response

A sudden change at the input (for example switching from 0 V to 5 V) reaches the output as a
smooth rise with no overshoot.

| Output | 10 to 90 percent rise | Settled within 1 percent |
|---|---|---|
| 1 stage tap | about 330 us (2.2 x tau, single RC estimate) | about 0.7 ms (4.6 x tau, single RC estimate) |
| 2 stage output | 541 us | 1.10 ms |

This is the price of smoothing: the slower the corner, the slower the output follows real changes.

## Smoothing PWM into a DC voltage

A PWM pin switching between 0 and 5 V at 50 percent duty should give 2.5 V after filtering.
The script sums the odd harmonics of the square wave (up to the 199th) to find what ripple is left:

| PWM frequency | 1 stage ripple | 2 stage ripple |
|---|---|---|
| 490 Hz (Arduino Uno pins 3, 9, 10, 11 by default) | 4.96 V p-p | 4.85 V p-p |
| 980 Hz (Arduino Uno pins 5, 6) | 4.51 V p-p | 3.51 V p-p |
| 31.4 kHz (Uno pins 9 and 10 with Timer 1 prescaler set to 1) | 0.27 V p-p | 0.007 V p-p |

The lesson: a filter only works on frequencies well above its corner. 490 Hz is below the 637 Hz
corner, so it passes almost untouched. At 31.4 kHz the PWM sits about 50 times above the corner and
two stages bring the ripple down to a few millivolts. A quick hand check of the 1 stage figure:
ripple is about V x T / (4 x R x C) = 5 x 31.9 us / (4 x 150 us) = 0.27 V p-p.

## Loading the output

The output is not a stiff source. At DC it looks like 1.5 kohm (1 stage) or 16.5 kohm (2 stages).
Whatever you connect forms a divider with that and also moves the corner.

| Load on the 2 stage output | Gain at DC | -3 dB point (relative to DC gain) |
|---|---|---|
| None | 0 dB | 637 Hz |
| 1 Mohm scope, 50 ohm generator | -0.14 dB | 632 Hz |
| 100 kohm | -1.33 dB | 695 Hz |
| 10 kohm | -8.46 dB | 965 Hz |

So drive a scope, an op amp input or a high impedance ADC input. For anything heavier, add a
voltage follower after the board (any rail to rail op amp, for example an MCP6002 on the same supply).

**ADC tip.** An Arduino or STM32 ADC prefers a source under about 10 kohm. This board is 16.5 kohm,
but C2 (10 nF) acts as a reservoir: the ADC sample capacitor is around 14 pF, so connecting it
only pulls the node by about 0.14 percent, and C2 recovers before the next sample when you read
a few hundred times a second or slower. For fast sampling, use the 1 stage tap or add a buffer.

## Other cutoff frequencies

Keep the same pattern (R2 = 10 x R1, C2 = C1 / 10) and every result above simply scales.
The 2 stage -3 dB point is always 0.600 x fc and the 1 stage tap is 0.903 x fc.

| R1 | C1 | R2 | C2 | fc per stage | 1 stage tap -3 dB | 2 stage -3 dB |
|---|---|---|---|---|---|---|
| 10k | 100 nF | 100k | 10 nF | 159 Hz | 144 Hz | 96 Hz |
| 4k7 | 100 nF | 47k | 10 nF | 339 Hz | 306 Hz | 203 Hz |
| **1k5** | **100 nF** | **15k** | **10 nF** | **1061 Hz** | **958 Hz** | **637 Hz** |
| 4k7 | 10 nF | 47k | 1 nF | 3.39 kHz | 3.06 kHz | 2.03 kHz |
| 1k5 | 10 nF | 15k | 1 nF | 10.6 kHz | 9.58 kHz | 6.37 kHz |

Higher resistor values mean a weaker output, so keep R1 + R2 well below the load you plan to drive.

## Part choices

**Capacitors: film (polyester or polypropylene), 5 mm pitch, 5 percent.** Film capacitors hold
their value with voltage and temperature. A cheap X7R or Y5V ceramic can lose a large part of its
value with DC bias and heat, which would move the corner. C0G ceramics are also fine if you can
find them in 100 nF. Do not use electrolytics: wide tolerance and leakage.

**Resistors: 1 percent metal film, 0.25 W.** Worst case for power is a 24 V square wave at high
frequency: C1 sits at 12 V and R1 sees plus and minus 12 V, so 12^2 / 1500 = 96 mW. A single
0 to 24 V step charges C1 through R1 with 16 mA peak, but the energy is only C x V^2 / 2 = 29 uJ.

**Tolerance.** With 1 percent resistors and 5 percent capacitors, every corner of the tolerance
range lands the 2 stage -3 dB point between 601 Hz and 678 Hz (the script tried all 16 combinations).

**Voltage.** Film capacitors are usually rated 63 V or 100 V. The board is still limited to
**24 V DC** because this series is for low voltage projects only. Never connect it to mains or to
anything derived from mains without isolation.

## Board layout

- Signal flows left to right: J1, R1, C1, R2, C2, JP1, J2.
- The bottom layer is mostly a ground pour, with a few short signal tracks. Each capacitor returns to ground right at its pad.
- The probe header sits at the bottom edge, so scope clips do not get in the way of the terminals.
- All parts are through-hole with standard footprints, so the board is easy to hand solder.
