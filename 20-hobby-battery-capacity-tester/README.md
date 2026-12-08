# 18650 Battery Capacity Tester (hobby grade, Arduino Nano + constant current load)

Puts a fixed load on one 18650 Li-ion cell, counts the charge that comes out, and stops at a cut-off voltage.
At the end it shows the capacity in mAh, the energy in mWh, and a rough DC internal resistance.
Use it to sort salvaged laptop cells, check if a "3000 mAh" cell from a market stall really is one,
or match cells before you build a pack.

The load is an op-amp, a logic-level MOSFET and a 1 ohm shunt. The Nano sets the current with filtered PWM
(250, 500 or 1000 mA). It reads the shunt back and trims the PWM so the measured current stays on target.
A 16x2 I2C LCD shows the live numbers. A CSV line goes out on USB serial every 10 seconds,
so you can plot the discharge curve afterwards. Everything runs from the Nano's USB 5 V. The only other
energy source is the cell itself (4.2 V max).

![Schematic](hardware/docs/capacity_tester.svg)

> **Status:** the schematic passes KiCad ERC with 0 errors and 0 warnings, and the exported netlist was checked
> against the intended connections. The sketch, `capacity_logic.h` and the unit tests compile with
> `-Wall -Wextra -Werror` (`firmware/test/check_syntax.sh`, using `arm-none-eabi-g++` and small Arduino stubs).
> The C++ unit tests in `firmware/test/logic_check.cpp` were **not executed** here (no host compiler was available).
> A line by line Python port of the same logic (`tools/capacity_sim.py`) was run: its self test passes, and simulated
> discharges of a model cell at 250, 500 and 1000 mA end at the cut-off as expected (results in `docs/design-notes.md`).
> The circuit has **not** been built or measured yet. The discharge curve in `docs/` comes from the simulator, not a real cell.
> There is no PCB layout in this package.

## What you get

| Path | Contents |
|---|---|
| `hardware/kicad/` | KiCad project and schematic (`.kicad_sch`) |
| `hardware/docs/` | Schematic as PDF and SVG |
| `hardware/reports/` | ERC report and netlist |
| `firmware/capacity_tester/` | Arduino sketch + `capacity_logic.h` (all decisions, no hardware calls) |
| `firmware/test/` | Unit tests, Arduino and LCD stubs, and the syntax check script |
| `tools/capacity_sim.py` | Python port of the logic, with a cell model and a self test |
| `tools/log_report.py` | Turns a saved serial log into a summary and an SVG discharge curve |
| `tools/sample/` | A simulated 500 mA log in the same format the sketch prints |
| `docs/build-perfboard.md` | Perfboard layout, heatsink, and the full wiring table |
| `docs/design-notes.md` | Load maths, ADC scaling, heat, calibration, accuracy and simulation results |
| `docs/safety.md` | Li-ion and heat safety. Read this before the first run |
| `docs/test-plan.md` | What to check, in order, after you build it |
| `bom/bom.csv` | Bill of materials (exported from the schematic) |
| `tools/build_capacity_sch.py`, `tools/kigen.py` | Python scripts that generate the schematic |

## Quick start

1. Read `docs/safety.md`.
2. Gather the parts in `bom/bom.csv`. You also need a heatsink for Q1 and an 18650 holder with thick leads.
3. Build it with `docs/build-perfboard.md`.
4. Install the `LiquidCrystal_I2C` library (Frank de Brabander) from the Library Manager.
   Open `firmware/capacity_tester/capacity_tester.ino` (board: Arduino Nano) and upload.
5. Calibrate `VREF_MV` and `SHUNT_MOHM` at the top of the sketch (two meter readings, see `docs/design-notes.md`).
6. Follow `docs/test-plan.md`. Start with an old or cheap cell, not your best one.

## How to use it

| Button | Idle | Running | After a run |
|---|---|---|---|
| START short press | Measure the open voltage and start | Stop (result is kept) | Start a new run |
| MODE short press | Next current: 250, 500, 1000 mA | Ignored | Show page 2, then back to Ready |
| MODE hold 1 s | Next cut-off: 2.8, 3.0, 3.2 V | Ignored | Next cut-off |

The test stops by itself when any of these happen:

| End | Shown as | Meaning |
|---|---|---|
| Cell under cut-off for 3 readings in a row | `DONE cutoff` | Normal end. Two beeps |
| START pressed | `DONE stopped` | You stopped it |
| 16 hours passed | `DONE timeout` | Safety limit |
| Heatsink at 70 C | `FAULT too hot` | Five beeps. Let it cool, add a bigger heatsink or use less current |
| Cell voltage under 0.5 V | `FAULT no cell` | Cell pulled out or a contact opened |
| Current under half the target after 3 s | `FAULT no current` | Fuse, diode, MOSFET or wiring problem |
| Start with a cell over 4.35 V or under 2.5 V | `Not started` | Wrong cell type, or a cell too flat to test safely |

Serial monitor, 115200 baud:

```
t_s,mv,ma,mah,mwh,temp_c
10,4198,499,1,5,25
...
# end reason=cutoff mah=2498 mwh=9369 open_mv=4238 rint_mohm=80 target_ma=500 cutoff_mv=3000
```

Save that text to a file and run `python tools/log_report.py mycell.csv --svg mycell.svg` for a summary and a curve.

## Limits

This only discharges one cell. It does not charge. Capacity depends on the current and the cut-off you choose,
so compare cells at the same settings. Accuracy depends on the two calibration values. Without calibration,
expect up to about 10 percent error from the Nano's internal reference alone. The internal resistance is a DC figure
taken 2 seconds after the load turns on, so it reads higher than a 1 kHz AC meter would.

## License

Personal and educational use for MindModules Inner Circle subscribers. See `LICENSE.md`.
