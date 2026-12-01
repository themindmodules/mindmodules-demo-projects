# Test plan

None of this has been done yet. It is the checklist for the first time the firmware runs on a
board. Write the results in the table at the end.

Equipment: NUCLEO-F411RE with the input stage on a breadboard (see `hardware/wiring.svg`), a USB
cable, a serial terminal at 115200 8N1. Useful but optional: a function generator, an oscilloscope
or logic analyser, and a reference you trust (GPS 1 PPS, a lab counter).

## 1. Build and start

1. Build with the settings in `cubemx-config.md`. No warnings.
2. Open the terminal and reset the board. Expect the banner and the CSV header.
3. With nothing on the input, after about 3 s expect rows with method `none` and frequency `0.000`.
   R2 pulls the input low, so it must not show random numbers.

## 2. Loopback with the built in generator

Put a jumper from PA6 (D12) to the input J1 (before R1, so the buffer is in the path).
The generator and the meter share a clock, so these tests check the logic, not the accuracy.

| Command | Expect |
|---|---|
| `gen 1000 25` | `capture`, freq `1000.000`, duty `25.00`, periods about 1000 per row |
| `gen 1 50` | about one row per second, freq `1.000` (the generator gives 0.999997 Hz), duty `50.00` |
| `gen 7 50` | freq `7.000`, duty `50.00`, rows sometimes a little longer than the gate |
| `gen 39000 50` | still `capture` |
| `gen 50000 33` | switches to `count`, freq `50000.000`, duty about `33.00` |
| `gen 1000000 50` | `count`, freq `1000000.000`, edges 1000000 per 1 s row, duty `50.00` |
| `gen 35000` after `gen 50000` | stays `count` (hysteresis), goes `capture` only below 30 kHz |
| `gate 100` | 10 rows per second, count resolution now 10 Hz |
| `range low` then `gen 200000` | `over` rows, no lock up, commands still answer |
| `range auto` | back to `count` |
| `gen off` | `none` after about 3 s |

**One tick offset check.** With `gen 1000 25` the sum of periods should be exactly 100000 ticks per
period. If the frequency at `gen 39000` reads a steady few hundred ppm off while 1 kHz is exact,
the reset mode capture on your part has a constant offset of one tick per period. Fix it by adding
that offset to `period` in `HAL_TIM_IC_CaptureCallback` and note it here.

## 3. Overflow and slow signals

1. `gen 1 50`, wait for two rows, then pull the jumper for 5 s and put it back.
   Expect `none` rows while it is out, then good `1.000` rows again. The first period after the gap
   must not show up as a strange low number. That would mean the skip logic in the capture
   callback is wrong.
2. Repeat, but put the jumper back after about 2.4 s and then 2.6 s (around the 2.5 s TIM5 wrap).
   Again no strange values.

## 4. Accuracy against a reference

1. Feed a 1 PPS signal or a known 10 kHz from a lab source through J1.
2. Note the reading with `cal 0`. Work out ppm = (f_reference / f_shown - 1) x 10^6.
3. Set `cal <ppm>`. The reading should now match within a few ppm. Record the number. It will drift
   with temperature.

## 5. Input stage

1. Feed a 5 V logic signal from a function generator (0 to 5 V, 1 kHz). Check with the scope that
   PA0 swings 0 to 3.3 V only.
2. Feed a 1 kHz sine of 4 V peak to peak with a 2 V offset. The Schmitt trigger should give clean
   readings with no double counting (frequency exactly 1 kHz, not 2 kHz or jumping).
3. Never connect anything above 5 V or below 0 V to J1.

## 6. CPU load (optional)

Toggle a spare GPIO at the start and end of `HAL_TIM_IC_CaptureCallback` and look at it on the
scope at 39 kHz. The high time over the period is the load. `architecture.md` estimates 6 to
10 percent.

## Results

| Test | Date | Pass or fail | Notes |
|---|---|---|---|
| 1 Start, no input | | | |
| 2 Loopback 1 Hz to 1 MHz | | | |
| 2 Range switch and hysteresis | | | |
| 2 Flood guard | | | |
| 2 One tick offset | | | |
| 3 Overflow and gaps | | | |
| 4 Calibration ppm | | | |
| 5 Input stage | | | |
| 6 CPU load | | | |
