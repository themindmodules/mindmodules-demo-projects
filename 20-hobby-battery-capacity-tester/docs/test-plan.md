# Test plan

Do these in order. You need a multimeter, a USB cable, and one old 18650 that you do not mind using as a test cell.
A USB current meter and a second meter for current help but are optional.
Nothing here has been carried out yet for this design, so expect to find and fix the odd wiring mistake.

## 1. Before power

- [ ] Meter on continuity: +5V to GND is open.
- [ ] Holder + to holder - is open (no cell inserted).
- [ ] D1 band points towards Q1. F1 is fitted.
- [ ] Q1 tab to heatsink: open if you used an insulating pad.
- [ ] C2 + side goes to SETP.

## 2. Power, no chips, no cell

- [ ] U2 socket empty. Plug the Nano into USB.
- [ ] U2 socket pin 7 reads 4.75 to 5.25 V. Pin 4 reads 0 V.
- [ ] Q1 gate reads 0 V (R4 holds it down).

## 3. Firmware unit tests on a PC (optional but quick)

- [ ] In `firmware/test/`: `g++ -std=c++11 logic_check.cpp -I../capacity_tester -o logic_check` then run `./logic_check`.
- [ ] It prints `all logic checks passed` and exits with 0.
- [ ] `python tools/capacity_sim.py --selftest` prints `selftest passed`.

## 4. First upload, no cell

- [ ] Insert U2 with the power off. Upload the sketch.
- [ ] The LCD shows `Ready 500mA` and `Cut 3.000V`. If it is blank, turn the backpack contrast pot, then try address 0x3F.
- [ ] The serial monitor at 115200 shows `# 18650 capacity tester ready`.
- [ ] MODE short press steps the current 1000, 250, 500 mA. MODE held 1 s steps the cut-off.
- [ ] AREF pin to GND reads 1.0 to 1.2 V. Write the value into `VREF_MV` and upload again.
- [ ] START with no cell: `Not started` / `no cell` and five beeps.

## 5. Load check with a test cell, 250 mA

- [ ] Insert the test cell. The idle screen shows its voltage. Compare with a meter on the holder tabs: within 20 mV.
- [ ] Set 250 mA. Press START. One beep, the LCD shows about 250 mA.
- [ ] Meter across R1 reads about 0.250 V. U2 pin 3 reads about the same.
- [ ] Q1 gate sits somewhere between 2 and 3.5 V and is steady.
- [ ] The heatsink temperature on the top line reads close to room temperature.
- [ ] After a minute press START to stop. `DONE stopped`, two beeps, gate back to 0 V.
- [ ] MODE shows page 2: energy, internal resistance (Ri) and open voltage. Ri of 30 to 150 mOhm is normal for an 18650.

## 6. Current calibration, 500 mA

- [ ] Put a meter on its 10 A range in series with the cell (between holder + and F1).
- [ ] Run at 500 mA for one minute. Compare the meter with the LCD.
- [ ] Adjust `SHUNT_MOHM` as in `design-notes.md`, upload, repeat until they agree within 1 percent.

## 7. Stop rules

| Action | Expected |
|---|---|
| Pull the cell out during a run | `FAULT no cell` within 0.25 s, five beeps |
| Remove F1 and press START | `FAULT no current` after 3 s |
| Warm TH1 with a hair dryer during a run | `FAULT too hot` at 70 C |
| Start with a cell under 2.5 V (if you have one) | `Not started` / `under 2.5V` |
| Choose cut-off 3.2 V, run a nearly flat cell | `DONE cutoff` once the reading stays under 3.2 V |

## 8. Heat at 1 A

- [ ] Run at 1000 mA for 20 minutes. Watch the temperature on the LCD.
- [ ] It should level off well under 70 C with a 9 C/W heatsink. If it keeps climbing, use a bigger heatsink or a fan.
- [ ] R1 is hot but not discoloured. The thick wires and the fuse holder are only warm.

## 9. Full run

- [ ] Charge the test cell fully with a proper charger and let it rest for an hour.
- [ ] Run at 500 mA, cut-off 3.0 V, with the serial monitor logging to a file.
- [ ] At the end: `DONE cutoff`, two beeps. Note mAh, mWh and Ri.
- [ ] `python tools/log_report.py yourlog.csv --svg yourlog.svg`. The curve should look like the simulated one:
      a quick drop from 4.2 V, a long slope around 3.6 to 3.8 V, then a steep fall at the end.
- [ ] Repeat on the same cell. Two runs should agree within about 2 percent.
