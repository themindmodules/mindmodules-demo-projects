# Design notes

## Block diagram

```
USB 5 V ──> Nano 5V pin ──┬── F1 PTC ── +5V_FAN ──┬── C1 470uF, C2 100nF
                          │                       ├── J1 pin 1 (fan +)
                          │                       └── D1 cathode
                          │                    FAN_N = J1 pin 2 = D1 anode = Q1 drain
                          │                    Q1 source = GND
                          ├── RV1 pot ── A0
                          └── R3 10k ── A1 ── TH1 NTC ── GND
D9 ── R1 100R ── Q1 gate (R2 100k to GND)
D3 ── SW1 to GND (internal pull-up)       D5 ── R4 1k ── D2 LED
```

## Current budget

Everything comes from one USB port through the Nano. On most Nano boards the USB 5 V passes through a small Schottky
diode (often rated 0.5 to 1 A, depending on the clone), then appears on the 5V pin at about 4.6 to 4.8 V.

| Load | Current |
|---|---|
| Nano itself | about 20 to 30 mA |
| LED D2 (5 V minus 2 V over 1k) | 3 mA |
| Pot and NTC divider | under 1 mA |
| Fan, rated | up to 250 mA |
| Total | about 285 mA, under the 500 mA a USB 2 port must supply |

A fan starting from standstill can briefly draw 1.5 to 2 times its rated current. C1 covers the first milliseconds.
F1 is a resettable fuse with 0.33 A hold current. It does not trip during a normal start, but it does trip within seconds
if the fan is jammed or its wires short, which protects the Nano's diode and the USB port. It resets when the fault is
cleared and the power is cycled.

## Low side switch

Q1 is an IRLZ44N. It is far bigger than needed, but it is cheap, easy to find, and its R<sub>DS(on)</sub> is specified at
V<sub>GS</sub> = 5 V (about 0.025 ohm, under 0.035 ohm max). Conduction loss at 250 mA:

P = I² × R = 0.25² × 0.035 = 2.2 mW

Switching loss at 25 kHz is also tiny (a few mW with a 100 ohm gate resistor), so Q1 runs cold with no heatsink.
Any logic level N MOSFET in TO-220 with R<sub>DS(on)</sub> under 0.1 ohm at 4.5 V works (IRLZ34N, IRL540N, IRLB8721).
Do **not** use an IRFZ44N (no L): it is not fully on at 5 V gate drive.

- R1 100R limits the gate charge current from the Nano pin and damps ringing.
- R2 100k holds the gate low while the Nano is resetting or being programmed, so the fan stays off until the sketch starts.
  `pwmBegin()` is the first line of `setup()` so the pin goes to a defined low output straight away.

## Flyback diode

A fan motor is an inductor. When Q1 switches off, the fan current must keep flowing somewhere, or the drain voltage
jumps far above 5 V. D1 (1N5819 Schottky, 1 A, 40 V) gives it a path back to +5V_FAN. A Schottky is used because it
switches fast enough for 25 kHz and drops only about 0.3 V. A 1N4007 is too slow at this frequency and runs warm.

## PWM frequency

Timer1 runs in phase correct mode 10 with TOP in ICR1 and no prescaler:

f = 16 MHz / (2 × 1 × TOP) = 16 000 000 / (2 × 320) = 25 kHz

That is above hearing, so the fan does not sing. The duty resolution is 320 steps, more than enough for a fan.
`dutyToCompare()` converts permille to the compare value: 300 permille gives OCR1A = 96, 1000 gives 320.

Some cheap brushless fans do not like high frequency low side PWM. Their internal driver loses its ground every cycle.
Symptoms: the fan whines, stops at low duty, or runs at full speed regardless of duty. If that happens, slow the PWM:

| Change in `pwmBegin()` | Frequency | Notes |
|---|---|---|
| `_BV(CS10)` (default) | 25 kHz | silent, works with most small fans |
| `_BV(CS11)` | 3.1 kHz | audible whine from some fans |
| `_BV(CS11) \| _BV(CS10)` | 390 Hz | audible ticking, but almost every 2 wire fan follows it |

## Supply ripple

With D1 in place the fan current is close to steady, but the current drawn from +5V_FAN is pulsed (on while Q1 conducts).
Worst case at 50 percent duty and 250 mA:

ΔV ≈ I × D × (1 - D) / (f × C) = 0.25 × 0.5 × 0.5 / (25 000 × 470 µF) = 5.3 mV

plus the ESR of C1 (around 0.1 ohm on a general purpose part, so about 25 mV peak). The F1 resistance (around 1 ohm)
keeps most of that out of the Nano's supply.

## Pot

RV1 is a 10k linear pot across 5 V. C3 100nF on the wiper removes scratch noise. The firmware also smooths the reading
with a first order filter of about 4 ticks (80 ms).

| Pot reading (0 to 1023) | Result |
|---|---|
| under 40 | off |
| 40 to 60 | keeps its last state (hysteresis band) |
| over 60 | on: duty = 300 + (pot - 60) × 700 / 963 permille |

The hysteresis band stops the fan from flicking on and off if the knob sits right at the bottom of its travel.

## NTC temperature

TH1 is a 10k NTC with B = 3950 at the bottom of a divider with R3 10k to 5 V, so the reading falls as the temperature rises.

R<sub>NTC</sub> = 10 000 × adc / (1023 - adc)

1/T = 1/298.15 + ln(R<sub>NTC</sub> / 10 000) / 3950   (T in kelvin)

| Temperature | R<sub>NTC</sub> | ADC reading |
|---|---|---|
| 25 C | 10.0k | 512 |
| 28 C | 8.76k | 478 |
| 34 C | 6.76k | 413 |
| 40 C | 5.30k | 354 |

That is about 10 counts per degree around the working range, much finer than a fan needs.
Both ends of the ADC range are checked: over 1010 means the NTC is open or unplugged, under 15 means it is shorted.
Either way AUTO mode runs the fan at full speed and blinks the LED. Running hot by mistake is worse than running loud.

The NTC reading uses the 5 V supply as the ADC reference, and the divider is fed from the same 5 V, so supply changes
cancel out. No calibration is needed. Accuracy is set by R3 (1 percent) and the NTC tolerance, about ±1 C.

## Speed curve and output shaping

AUTO target:

| Temperature | Duty |
|---|---|
| under 26 C (after running) | 0 |
| 28 C (start) | 300 permille |
| 28 to 40 C | 300 + (T - 28) × 700 / 12, in a straight line |
| 40 C and above | 1000 permille |

The output stage then shapes the target before it reaches the PWM:

1. **Instant stop.** A target of 0 switches the fan off at once. Ramping down through the stall region has no value.
2. **Kick-start.** Starting from 0, the fan gets 100 percent for 26 ticks (520 ms), so it always starts even if the
   target is only 30 percent.
3. **Slew limit.** After that the duty moves towards the target at most 20 permille per tick going up (0 to 100 percent
   in 1 s) and 10 permille per tick going down (2 s). This avoids sudden noise changes when the knob is turned fast.
4. **Minimum duty.** Every non zero target is at least 300 permille, because most small 5 V fans stall somewhere around
   20 to 25 percent. If your fan still stalls at 30 percent, raise `DUTY_MIN`.

## Button and EEPROM

D3 uses the internal pull-up. The button must read the same for 3 ticks (60 ms) to count, and only the press edge
switches the mode. The mode is saved with `EEPROM.update()`, which only writes when the value changes, so the
EEPROM wear is one write per button press. A magic byte at address 1 tells a fresh Nano (all 0xFF) from a saved one;
a fresh board starts in MANUAL.

## Simulation results

`tools/fan_sim.py` is a line by line Python port of `fan_logic.h`. Its self test runs the same checks as
`logic_check.cpp` plus an NTC round trip from 0 to 80 C, and it passes.

The `--auto` mode runs the real control logic against a simple thermal model of a closed box:

dT/dt = (P - G × (T - T<sub>amb</sub>)) / C<sub>th</sub>

with T<sub>amb</sub> = 24 C, C<sub>th</sub> = 400 J/K, G = 0.35 W/K with the fan stopped plus 1.6 W/K at full speed,
and a fan that does not turn below 20 percent duty. The heat load is 3 W, then 8 W from minute 5 to 25, then 3 W again.
**These numbers are a rough guess for a small plastic box, not measurements.** They only show that the logic behaves sensibly.

Output of `python tools/fan_sim.py --auto tools/sample/sim_auto_40min.csv`:

```
idle 0-5 min       temp 27.0 to 27.9 C, duty 0 to 300 permille
busy 5-25 min      temp 27.9 to 31.1 C, duty 300 to 480 permille
busy, last 5 min   temp 31.1 to 31.1 C, duty 480 to 480 permille
idle 25-40 min     temp 27.9 to 31.1 C, duty 300 to 480 permille
idle, last 5 min   temp 27.9 to 28.2 C, duty 300 to 317 permille
```

What it shows:

- The fan stays off at first and starts at 28 C with the kick, then settles at 30 percent.
- Under the 8 W load the loop settles at 31.1 C with the fan at 48 percent. There is no oscillation.
- When the load drops, the fan slows back towards 30 percent. In this model 30 percent is enough to hold the box near
  28 C at 3 W but not enough to pull it under 26 C, so the fan keeps running slowly instead of cycling on and off.
  That is the hysteresis doing its job.

![Simulated AUTO run](sim-auto-40min.svg)

## Things not in this design

- **RPM reading.** A 3 wire fan's tach output is referenced to the fan's own ground, which is chopped by low side PWM,
  so the pulses are garbage unless you add pulse stretching or high side switching. Left out on purpose.
- **Reverse polarity.** The fan connector is a plain 2 pin header. Plug a fan in backwards and most brushless fans simply
  do not turn (many have an internal diode), but check yours. Mark pin 1 on the board.
