# USB Fan Speed Controller (hobby grade, Arduino Nano + MOSFET PWM)

Controls a small 5 V fan from the USB port. Turn the knob for manual speed, or press the button and let
a temperature sensor set the speed for you. Good for a Raspberry Pi case, a 3D printer electronics box,
a router shelf, or a desk fan that is too loud at full speed.

A logic level MOSFET switches the low side of the fan at 25 kHz, so you do not hear the PWM.
The firmware gives the fan a short full power kick when it starts from standstill, never runs it below
the speed where small fans stall, and ramps speed changes so the fan does not surge.
Everything runs from the Nano's USB 5 V. There is no other supply in this project.

![Schematic](hardware/docs/fan_controller.svg)

> **Status:** the schematic passes KiCad ERC with 0 errors and 0 warnings, and the exported netlist was checked
> pin by pin against the intended connections. The sketch, `fan_logic.h` and the unit tests compile with
> `-Wall -Wextra -Werror` (`firmware/test/check_syntax.sh`, using `arm-none-eabi-g++` and small Arduino stubs).
> The C++ unit tests in `firmware/test/logic_check.cpp` were **not executed** here (no host compiler was available).
> A line by line Python port of the same logic (`tools/fan_sim.py`) was run: its self test passes, and a 40 minute
> simulation of AUTO mode in a warm box behaves as designed (results in `docs/design-notes.md`).
> The thermal model in that simulation is a rough guess, not a measured box.
> The circuit has **not** been built or measured yet. There is no PCB layout in this package.

## What you get

| Path | Contents |
|---|---|
| `hardware/kicad/` | KiCad project and schematic (`.kicad_sch`) |
| `hardware/docs/` | Schematic as PDF and SVG |
| `hardware/reports/` | ERC report and netlist |
| `firmware/fan_controller/` | Arduino sketch + `fan_logic.h` (all decisions, no hardware calls) |
| `firmware/test/` | Unit tests, Arduino and EEPROM stubs, and the syntax check script |
| `tools/fan_sim.py` | Python port of the logic, with a self test and a simple box temperature model |
| `tools/sample/` | The simulated 40 minute AUTO run as CSV |
| `tools/build_fan_sch.py`, `tools/kigen.py` | Python scripts that generate the schematic |
| `docs/build-perfboard.md` | Perfboard layout and the full wiring table |
| `docs/design-notes.md` | MOSFET, diode, fuse, PWM frequency, NTC maths, speed curve and simulation results |
| `docs/test-plan.md` | What to check, in order, after you build it |
| `docs/safety.md` | Short notes on USB current, fan blades and heat |
| `bom/bom.csv` | Bill of materials (exported from the schematic) |

## Quick start

1. Gather the parts in `bom/bom.csv`. The fan must be a **5 V** fan rated **250 mA or less** (most 30 to 60 mm 5 V fans are 80 to 200 mA).
2. Build it with `docs/build-perfboard.md`.
3. Open `firmware/fan_controller/fan_controller.ino` (board: Arduino Nano) and upload. No extra libraries are needed.
4. Follow `docs/test-plan.md`.

## How to use it

| Control | What it does |
|---|---|
| Knob fully left | Fan off (MANUAL mode) |
| Knob just past the left end | Fan starts with a short full speed kick, then settles at 30 percent |
| Knob further right | 30 to 100 percent |
| Button short press | Switch between MANUAL and AUTO. The choice is kept after power off |

| LED | Meaning |
|---|---|
| Off | MANUAL: the knob sets the speed |
| On | AUTO: the temperature sets the speed |
| Blinking | AUTO, but the sensor is open or shorted. The fan runs at full speed until it is fixed |

AUTO curve: off below 26 C, starts at 28 C at 30 percent, rises in a straight line to 100 percent at 40 C.
The 2 degree gap between start and stop keeps the fan from switching on and off around one temperature.
Change `T_ON_C10`, `T_OFF_C10` and `T_FULL_C10` in `fan_logic.h` for your own box.

Serial monitor, 115200 baud, one line per second:

```
t_s,mode,pot,temp_c10,target_pm,duty_pm
12,manual,611,243,700,700
13,auto,611,243,0,0
```

`temp_c10` is tenths of a degree (243 = 24.3 C). `target_pm` and `duty_pm` are permille (700 = 70 percent).

## Limits

The fan runs from the same USB port as the Nano, so keep the fan at 250 mA or less (see `docs/design-notes.md`).
This drives 2 wire fans and the two power wires of 3 wire fans. The speed sense wire is not used, so there is no RPM
reading and no stall alarm. Low side PWM works with most small brushless fans, but the speed is not a straight line
against duty, and a few fans whine or ignore 25 kHz PWM. The design notes explain how to drop to a lower PWM frequency
if yours does. 4 wire PC fans with their own PWM input are not the target of this design.

## License

Personal and educational use for MindModules Inner Circle subscribers. See `LICENSE.md`.
