# Architecture and timing maths

## Signal path

```
input 0..5 V --R1 1k--+-- U1 74LVC1G17 (3.3 V) --+--> PA0  TIM5_CH1  period and high time
                      |                          |
                    R2 100k                      +--> PA15 TIM2_ETR  edge counter
                      |
                     GND                PA6 TIM3_CH1 --> test signal, jumper to the input
```

U1 is a single Schmitt trigger buffer. Its input accepts up to 5.5 V even with a 3.3 V supply, so
5 V logic is fine, and the hysteresis stops slow or noisy edges from being counted twice. R1 limits
the current if the input goes a little below ground. R2 holds the input low when nothing is
connected, so an open input reads "no signal" instead of noise.

## Two ways to measure a frequency

**Counting.** Count the rising edges in a fixed window T. Then f = N / T. The error is up to one
edge, because the window starts and ends at random points in the signal. The relative error is
1 / N, so it is bad at low frequency:

| f | edges in 1 s | worst error |
|---|---|---|
| 10 Hz | 10 | 10 percent |
| 1 kHz | 1000 | 0.1 percent |
| 1 MHz | 1000000 | 1 ppm |

**Reciprocal.** Measure how long whole periods take, with a fast clock, and divide. With n
periods adding up to S ticks of a clock fc, f = n x fc / S. The error is about one tick of the
clock over the whole time, so the relative error is 1 / (fc x T) whatever the signal frequency:
10 ns in 1 s is 0.01 ppm.

The reciprocal method is far better everywhere, but in this design it costs one interrupt per
period. At 1 MHz that is one interrupt every 100 CPU cycles, which the CPU cannot do. So:

| Range | Used when | Method | Timer | CPU cost |
|---|---|---|---|---|
| low | below 40 kHz | reciprocal | TIM5 PWM input, interrupt per period | one short interrupt per period |
| high | above 40 kHz | counting | TIM2 counts ETR edges in hardware | none, one read per 100 ms |

Above 40 kHz with a 1 s gate the counting error is under 25 ppm, and above 100 kHz under 10 ppm.
The switch back to low happens below 30 kHz, so a signal near the border does not flip
between ranges on every window.

## Reciprocal method in detail

TIM5 is in PWM input mode with slave reset mode. Each rising edge copies the counter to CCR1 and
resets it to zero, so CCR1 holds the last full period in ticks without any software timing. The
falling edge copies the counter to CCR2, which is the high time.

The CC1 interrupt adds each period and high time to an accumulator (`cap_acc_t`). When the window
ends (gate time reached and at least one period seen) the tick interrupt computes

```
f    = n x 100000000 x 1000 / sum_period        in mHz, rounded
duty = sum_high x 10000 / sum_period            in 0.01 percent, rounded
```

Because every period is captured, the sum of periods equals the time from the first to the last
rising edge in the window. The quantisation error is at most one tick in total, not one tick per
period. The maths is all integer: a float has 24 bits of mantissa, which is about 0.06 ppm, and
would throw away the resolution the timer gives.

The largest number in the sum is n x 100000000 x 1000. With a 10 s gate at 40 kHz, n is 400000
and the product is 4 x 10^16, well inside 64 bits.

**Slow signals.** At 1 Hz a 1 s window often ends before a whole period has arrived. Then the
window stays open until the next rising edge, so slow signals still get a result, just later. With
no full period in 3 s the meter prints `none`.

**Output unit.** Frequencies are kept in mHz. Below about 100 Hz the 1 mHz step is bigger than the
timer error (at 1 Hz it is up to 500 ppm). The model in `tools/meter_model.py` shows this.

## Counting method in detail

TIM2 counts rising edges on its ETR pin with no CPU help. Every 100 ms the TIM11 interrupt reads
the counter and adds the difference since the last read to the window total. The difference is
taken with unsigned wrap around (`cnt_diff`), so the counter never needs to be reset.

Consecutive windows share their boundary reading. An edge is never lost or counted twice, and
the small jitter in when the interrupt runs moves one boundary but does not add up over time.

The duty in the high range comes from the last cycle that TIM5 latched in hardware (CCR2 / CCR1).
It is a single cycle, so its step size is one tick out of the period: 0.01 percent at 10 kHz,
1 percent at 1 MHz.

## Range protection

If the signal jumps from 1 kHz to 1 MHz while the meter is in the low range, the CC1 interrupt
would fire a million times a second and starve everything else. The capture callback counts its
calls in each 100 ms tick. Above 5000 calls (50 kHz) it turns its own interrupt off and sets a
flag. The next tick switches to the high range. With `range low` forced, the meter prints `over`
instead and tries again.

## CPU load (estimate, not measured)

The HAL interrupt handler plus the callback is roughly 150 to 250 cycles. At the 40 kHz switch
point that is about 6 to 10 percent of a 100 MHz CPU, and at the 50 kHz flood limit about 8 to
13 percent. In the high range the load is near zero. Measure it in the test plan with a GPIO
toggle if it matters for your use.

## Limits

| Item | Value | Why |
|---|---|---|
| Lowest frequency | about 0.4 Hz | TIM5 ARR is 2.5 s. Use 1 Hz as the practical floor |
| Highest frequency | 1 MHz (stated range) | TIM2 ETR can count up to one quarter of the timer clock (25 MHz) in theory, but nothing above 1 MHz was looked at here |
| Timer resolution | 10 ns | 100 MHz timer clock |
| Accuracy | the board clock, typically tens of ppm | Use `cal` against a better reference |
| Input | 0 to 5 V logic | U1 input limit is 5.5 V |

## Calibration

`cal <ppm>` tells the meter how fast its own clock really is. Both methods scale the same way:
if the clock runs 50 ppm fast, every reading is 50 ppm low, so the result is multiplied by
(1 + ppm / 10^6). To find the number, measure a reference you trust, for example a GPS 1 PPS
output or a lab counter, and use ppm = (f_reference / f_shown - 1) x 10^6.
The built in generator cannot be used for this, because it runs from the same clock and the
error cancels.

## Results of the model

`python tools/meter_model.py` runs an ideal square wave through copies of both methods (same
integer maths as the firmware) with random phase. Worst case of 20 runs, 1 s gate:

| f | capture error | count error | auto range uses |
|---|---|---|---|
| 1.00031 Hz | 310 ppm (the 1 mHz unit) | 310 ppm | capture |
| 7.3127 Hz | 41 ppm (the 1 mHz unit) | 94000 ppm | capture |
| 50.0021 Hz | 2 ppm | 42 ppm | capture |
| 999.9713 Hz | 0.3 ppm | 29 ppm | capture |
| 12345.67 Hz | under 0.001 ppm | 54 ppm | capture |
| 41001.7 Hz | under 0.001 ppm | 17 ppm | count |
| 100003.1 Hz | | 1.0 ppm | count |
| 999983.7 Hz | | 0.7 ppm | count |

The model has no noise, no jitter and a perfect clock. On real hardware the clock error from the
crystal will be larger than all of these until you calibrate.
