# Build guide

Everything runs from a 12 V DC adapter, or from USB on the bench. No mains wiring.
Read `safety.md` before the first power up.

## 1. Parts

See `bom.csv`. Things to check before you buy:

- **MOSFET:** IRLZ44N (with the L). The IRFZ44N looks the same but needs 10 V on the gate and will run
  hot or barely turn on from a 5 V pin.
- **Receiver:** any 38 kHz IR receiver module with output, ground and supply pins, such as TSOP38238 or
  VS1838B. Check the pin order on the datasheet of the one you have. Bare receivers on a small red board
  often already include a resistor and capacitor; fitting R1 and C1 as well does no harm.
- **Strips:** 12 V single colour strips. Add up the current of all three. With a 3 A adapter, keep the
  total at 2.5 A or less. A common 5050 strip draws about 1.2 A per metre at 12 V, so that is about 2 m
  in total.
- **Wire:** 0.5 mm2 (20 AWG) or thicker for the 12 V feed, the strip leads and the ground return.

## 2. Wiring

| From | To | Note |
|---|---|---|
| J1 + | F1 | Adapter positive |
| F1 other side | 12 V rail: C3 +, D1 anode, strip + on J2, J3, J4 | Thick wire |
| J1 - | GND rail: C3 -, Q1 to Q3 source, Nano GND | Thick wire for the MOSFET sources |
| D1 cathode | Nano VIN | Band towards the Nano |
| Nano 5V | R1 (100 ohm) | |
| R1 other end | U2 supply pin, C1 +, C2 | Receiver filter |
| C1 -, C2 other end | GND | Close to U2 |
| U2 GND pin | GND | |
| U2 output pin | Nano D2 | |
| Nano D9 | R2 (100 ohm), then Q1 gate | R5 (10k) from Q1 gate to GND |
| Nano D10 | R3 (100 ohm), then Q2 gate | R6 (10k) from Q2 gate to GND |
| Nano D11 | R4 (100 ohm), then Q3 gate | R7 (10k) from Q3 gate to GND |
| Q1 drain | J2 strip - | Channel 1 |
| Q2 drain | J3 strip - | Channel 2 |
| Q3 drain | J4 strip - | Channel 3 |
| Nano D4 | SW1 | Other side of SW1 to GND |

IRLZ44N pins, looking at the front (text side) with the legs down: gate, drain, source, left to right.
The metal tab is the drain, so it is at 12 V minus the strip drop whenever the strip is off. Do not let
the tabs touch each other or a grounded case.

The diagram is in `../hardware/wiring.svg`.

Layout tips:

- Run the three MOSFET sources to one ground point, and the thick ground wire from there to J1 -. The
  Nano and receiver ground connect to that point too, not partway along the strip return.
- Put the receiver where it can see the room, at least 5 cm from the MOSFETs and strip wires, with its
  lens not facing the strips.

## 3. First run (USB only, no strips)

1. Upload `firmware/ir_lights/ir_lights.ino`. Board "Arduino Nano", processor "ATmega328P" (or
   "ATmega328P (Old Bootloader)" for many clones).
2. Serial Monitor at 115200 baud. You should see `# IR light controller` and
   `# no valid settings, using default keys` on the first boot.
3. Point the remote at the receiver and press keys. Each press prints
   `key addr 0x0000 cmd 0x0C -> channel 1` or `-> not assigned`.
4. If nothing prints at all, send `r` and press a key. If raw lines appear, the receiver works and the
   remote is probably not NEC. Copy a few lines into a text file and run
   `python tools/nec_tool.py decode file.txt` to see what is wrong.

## 4. Learn mode

Hold the button for 2 s (or send `l`). The status LED blinks slowly. The serial monitor asks for each
action in turn:

```
channel 1, channel 2, channel 3, brighter, dimmer, all on/off, full, night
```

Press the key you want for each. A key that is already used is refused. After the eighth key the table
is saved and the controller goes back to normal. A short button press cancels, and 15 s without a key
also cancels; in both cases the old keys stay.

Send `d` to go back to the default key table.

## 5. With the strips

1. Unplug USB. Connect the strips. Plug in the 12 V adapter.
2. Press 1, 2, 3 and check that the right strip comes on each time.
3. Hold + and - and watch the dimming. Press play/pause twice.
4. Change something, wait 6 s, unplug, plug back in. The lights come back as they were.

## 6. Troubleshooting

| Symptom | Likely cause |
|---|---|
| Strip on full all the time | MOSFET drain and source swapped, or a damaged MOSFET (drain shorted to source) |
| Strip dim and MOSFET hot | IRFZ44N used instead of IRLZ44N, or gate resistor missing its connection |
| Strips flash during upload | R5 to R7 missing |
| Keys work only from close up | Receiver lens facing away, or it sits in strong sunlight. Check R1/C1 |
| Random keys with the strips on | Receiver ground or supply shares the strip current path. Rewire grounds to one point |
| `errors` count rising with nothing pressed | Electrical noise into the receiver. Same fix as above |
| Settings lost after power cut | Unplugged within 5 s of the last change; this is by design |
