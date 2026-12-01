# STM32 Input Capture Frequency and Duty Meter

A frequency and duty cycle meter for logic signals from 1 Hz to 1 MHz, on an STM32F411
(Nucleo-F411RE). Below 40 kHz it times every period with a 100 MHz timer (reciprocal method).
Above 40 kHz it counts edges in hardware (gated count). It switches between the two on its own,
handles timer overflow properly, and has a built in test signal so you can check it with one jumper.
Results come out of the USB serial port as CSV.

> **Status:** reference design. `firmware/App` compiles clean for Cortex-M4F with
> `-Wall -Wextra -Werror -Wshadow -Wconversion` (see `firmware/test/check_build.sh`).
> `tools/meter_model.py` was run: it pushes an ideal signal through copies of the firmware maths
> and checks the overflow logic with 200000 random cases (results in `docs/architecture.md` and
> `docs/overflow.md`). The expected values in `firmware/test/test_freq_meter.c` come from that
> model, but the C test itself was **not run**, because no PC C compiler was available here.
> The firmware has **not** been run on a board and no signal has been measured with it.
> `docs/test-plan.md` is the bring-up checklist.

## What you get

| Path | Contents |
|---|---|
| `firmware/App/app.c`, `app.h` | HAL glue: capture interrupt, 10 Hz window tick, range switching, test signal, serial commands, CSV log |
| `firmware/App/freq_meter.c`, `freq_meter.h` | Pure C, no HAL: wrap safe counter maths, 64 bit capture extension, reciprocal and count maths, duty, calibration, range hysteresis, generator settings, number formatting, command parser |
| `firmware/test/test_freq_meter.c` | Expected results for every function in `freq_meter.c` |
| `firmware/test/check_build.sh` | Compile check with `arm-none-eabi-gcc` and a stub HAL header |
| `tools/meter_model.py` | Accuracy model of both methods, random test of the overflow logic, test vectors |
| `docs/cubemx-config.md` | Exact CubeMX settings: clocks, TIM5, TIM2, TIM11, TIM3, USART2 |
| `docs/architecture.md` | Signal path, the two methods, error maths, range protection, CPU load, limits, calibration |
| `docs/overflow.md` | The three overflow problems in a meter like this and how each is handled |
| `docs/test-plan.md` | Step by step bring-up and what pass looks like |
| `docs/bom.csv` | Parts for the bench |
| `hardware/wiring.svg` | Wiring diagram |

## How it works

```
input --R1-- 74LVC1G17 --+--> PA0  TIM5_CH1  PWM input mode: CCR1 = period, CCR2 = high time
                         +--> PA15 TIM2_ETR  free running edge counter
```

- **TIM5** (32 bit) is in PWM input mode. Each rising edge latches the period and resets the
  counter. Each falling edge latches the high time. In the low range one short interrupt per period
  adds them up, and the result is f = n x 100 MHz / sum of periods. The error is about one 10 ns
  tick over the whole window.
- **TIM2** (32 bit) counts rising edges on its ETR pin with no CPU help at all. In the high range
  the meter reads it every 100 ms and f = edges / window. The error is one edge per window.
- **TIM11** ticks at 10 Hz and closes each window. **TIM3** makes the test signal on PA6.

Two pins are used because one pin can only feed one timer at a time.

## Quick start

1. Create a CubeIDE or CubeMX project for the **NUCLEO-F411RE** and apply `docs/cubemx-config.md`.
2. Copy `firmware/App/*` into the project (for example `Core/Src` and `Core/Inc`).
3. In `main.c` call `app_init(&htim5, &htim2, &htim11, &htim3, &huart2);` before the loop and
   `app_poll();` inside it.
4. Build the input stage from `hardware/wiring.svg`. Put a jumper from PA6 (D12) to the input.
5. Open a terminal at 115200 8N1 and type:

```
gen 1000 25        test signal: 1 kHz, 25 percent duty
gen 250000         250 kHz, 50 percent
gate 100           10 results per second
range auto         or low / high to force a method
cal -12            correct for a clock that runs 12 ppm slow
log off            stop the CSV rows
status
```

The log prints one row per window (1 s by default):

```
ms,freq_hz,duty_pct,method,periods,edges,window_ms
8000,1000.000,25.00,capture,1000,1000,1000
```

These rows show the expected format, not a recording from a board.

## Design notes

- All maths is integer. Frequency is kept in milli-hertz in 64 bits. A float has 24 bits of
  mantissa, which would throw away most of the 0.01 ppm the timer can resolve.
- The switch points are 40 kHz up and 30 kHz down, so a signal near the border does not flip on
  every window.
- If the signal jumps to a high frequency while the meter is in the low range, the capture
  interrupt turns itself off after 5000 calls in one 100 ms tick, and the next tick moves to the
  high range. The CPU can never be flooded.
- Overflow: TIM2 is never reset and only differences are used, so wraps cost nothing. TIM5 only
  overflows if no edge came for 2.5 s, and the capture after that is thrown away. For ports to
  16 bit timers, `ext_capture` builds a 64 bit timestamp and gets the capture versus overflow race
  right. `docs/overflow.md` explains all three.
- Slow signals keep the window open until a whole period has ended, so 1 Hz works with any gate.
- Accuracy depends on the board clock. The Nucleo gets 8 MHz from the ST-LINK crystal, which is
  typically tens of ppm off. Use `cal` with a better reference. The built in generator cannot be
  used for this because it shares the same clock.

## Safety

Everything runs from USB. The input takes 0 to 5 V logic only. Do not connect mains, motor
supplies or anything above 5 V to the input. Measure higher voltage signals only through a proper
isolated or divided probe stage, which is not part of this design.

## Check the build

```sh
cd firmware/test
sh check_build.sh      # needs arm-none-eabi-gcc on PATH
```

## Run the model

```sh
python tools/meter_model.py             # accuracy of both methods
python tools/meter_model.py --ovf       # random test of the overflow logic
python tools/meter_model.py --vectors   # numbers used in test_freq_meter.c
```

## License

Personal and educational use for MindModules Inner Circle subscribers. See `LICENSE.md`.
