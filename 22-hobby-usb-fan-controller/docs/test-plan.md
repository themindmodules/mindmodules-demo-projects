# Test plan

Do these in order. You need a multimeter, a USB cable, and the 5 V fan. A USB current meter helps but is optional.
Nothing here has been carried out yet for this design, so expect to find and fix the odd wiring mistake.

## 1. Before power

- [ ] Meter on continuity: +5V to GND is open (a capacitor charging may beep for a moment, that is fine).
- [ ] +5V_FAN (J1 pin 1) to GND is open.
- [ ] J1 pin 2 to GND is open (Q1 off, nothing plugged in).
- [ ] D1 band points to J1 pin 1. C1 stripe goes to GND.
- [ ] Q1 is an IRLZ44N or another logic level part, not an IRFZ44N.

## 2. Power, no fan

- [ ] Plug the Nano into USB. The Nano power LED lights.
- [ ] +5V rail reads 4.5 to 5.25 V. J1 pin 1 reads the same within 0.1 V (through F1).
- [ ] Q1 gate reads 0 V before the sketch is uploaded (R2 holds it down).

## 3. Firmware checks on a PC (optional but quick)

- [ ] In `firmware/test/`: `g++ -std=c++11 logic_check.cpp -I../fan_controller -o logic_check` then run `./logic_check`.
- [ ] It prints `all logic checks passed` and exits with 0.
- [ ] `python tools/fan_sim.py --selftest` prints `selftest passed`.

## 4. Upload, no fan

- [ ] Upload the sketch. Open the serial monitor at 115200.
- [ ] The header line appears, then one line per second.
- [ ] Turn the pot from end to end. `pot` goes from near 0 to near 1023. If it goes the other way, swap the pot's outer pins.
- [ ] `temp_c10` reads room temperature (about 200 to 260). Hold the NTC between two fingers: it rises within 10 to 20 s.
- [ ] Pot fully left: `duty_pm` is 0 and Q1 gate reads 0 V.
- [ ] Pot fully right: `duty_pm` is 1000 and the gate reads close to 5 V.
- [ ] Pot in the middle: the gate reads about 3 to 3.5 V on a meter (the meter shows the average of the 25 kHz PWM).

## 5. Fan, MANUAL mode

- [ ] Unplug USB. Plug in the fan (red to pin 1). Plug USB back in, pot fully left.
- [ ] Fan stays still.
- [ ] Turn the pot just past the left end. The fan spins up hard for about half a second, then slows to its lowest speed.
- [ ] It keeps turning at the lowest speed. If it stops, raise `DUTY_MIN` in `fan_logic.h` (try 350, then 400).
- [ ] Turn the pot slowly to the right. The speed rises smoothly. Turn it fast: the speed follows over about a second.
- [ ] Listen at mid speed. No whine. If there is a whine, or the speed does not change, see "PWM frequency" in `design-notes.md`.
- [ ] With a USB current meter: total current at full speed is under 300 mA.
- [ ] Touch Q1, D1 and F1 after 5 minutes at full speed. None should feel warm.

## 6. AUTO mode

- [ ] Press the button once. The LED lights. The serial line shows `auto`.
- [ ] At room temperature (under 28 C) the fan stops.
- [ ] Warm the NTC with your fingers or a hair dryer from a distance. At 28 C (`temp_c10` 280) the fan starts with the kick.
- [ ] Keep warming. The duty rises, and reaches 1000 at 40 C.
- [ ] Let it cool. The fan slows, and stops when the reading falls under 26 C.
- [ ] Unplug USB, plug it back in. The LED is still on (mode was saved).

## 7. Sensor fault

- [ ] In AUTO, unplug or cut one NTC lead (or lift R3). The LED blinks and the fan runs at full speed. `temp_c10` shows `fault`.
- [ ] Short the NTC leads together. Same result.
- [ ] Reconnect the NTC. The LED goes steady and the fan returns to the curve.
- [ ] Press the button to go back to MANUAL. The LED goes off, and the pot controls the fan again.

## 8. Fuse

- [ ] Optional and quick: with the fan at full speed, hold the fan blades still with a pencil eraser for a few seconds.
  The fan current rises. With most small fans F1 will not trip in that time, which is fine. Do not hold it for long.
- [ ] Do not deliberately short J1. F1 should protect the port, but there is no reason to test that on your laptop.

## Record

Write down your fan model, its lowest reliable duty, the current at full speed, and anything you changed.
