# Perfboard build

A 7 x 9 cm perfboard holds the electronics. The heatsink with Q1, the shunt R1 and the cell holder sit off the board
on short thick wires, so heat stays away from the Nano and the op-amp. Use a DIP-8 socket for U2 and female headers
for the Nano.

## Suggested layout

```
 +--------------------------------------------------------+
 |  [Nano on female headers]       U2 MCP601 (socket)     |       +-----------------+
 |   USB to the left edge          R5 R6 C2  (setpoint)   |       | heatsink        |
 |                                 R2 C1 R3 R4 (gate)     |=======| Q1 IRLZ44N      |
 |  SW1 START   SW2 MODE           C3 next to U2 pin 7    |       | TH1 NTC glued on|
 |                                                        |       +-----------------+
 |  R11 + BZ1                      R7 R8 C4  (battery)    |        R1 1R 3W on long legs
 |  C7 at AREF, C8 at +5V          R9 C5     (current)    |
 |  J1 LCD header                  R10 C6    (NTC)        |=======  F1 + D1 + 18650 holder
 +--------------------------------------------------------+
```

Run a +5V rail along the top edge and a GND rail along the bottom.

## Two kinds of wire

The cell current (up to 1 A) flows in a loop: holder + to F1, D1, Q1, R1 and back to holder -.
Make that loop with 0.5 mm2 (20 AWG) or thicker wire, and keep it short. Solder joints only, no breadboard,
no Dupont jumpers. A loose joint at 1 A gets hot and also ruins the reading.

The sense wires carry almost no current. Use thin wire, but take them **from the holder tabs themselves**:

- holder + tab to R7 (battery divider)
- holder - tab to the board GND rail, at one point next to R8, C4 and C5

R1's low end goes to the holder - tab with the thick wire. Do not run the 1 A return through the board GND rail.
This "star ground" at the holder - tab keeps the load current out of the Nano's ground, so A0 and A1 read clean.

## Heatsink

- Mount Q1 on a finned TO-220 heatsink of about 9 C/W or better (roughly 40 x 40 x 20 mm). The IRLZ44N tab is the drain,
  so the heatsink is live at the cell voltage. Use a mica or silicone pad and an insulating washer, or keep the heatsink
  away from everything else.
- Glue TH1 to the heatsink next to Q1 with a dab of thermal epoxy or Kapton tape over thermal paste.
- Keep Q1's gate, drain and source leads short. Put R3 (100R) right at the gate pin.

## Build order

1. Nano headers, U2 socket, power rails. Check +5V to GND is not shorted.
2. C3 next to U2 pin 7, C7 at the Nano AREF pin, C8 near the Nano +5V pin.
3. Setpoint: R5, R6, C2 (C2 is polarised, + to SETP).
4. Gate drive: R2, C1, R3, R4.
5. Measurement parts: R7, R8, C4, R9, C5, R10, C6.
6. Buttons, R11 and the buzzer, J1 for the LCD.
7. Off-board: heatsink with Q1 and TH1, R1, F1 holder, D1, the cell holder. Thick wires for the load loop.
8. Inspect every joint, then go to `test-plan.md`.

## Full wiring table

Taken from the netlist (`hardware/reports/netlist.xml`). Nano pin names are as printed on the board.

| Net | Connects |
|---|---|
| +5V | Nano 5V, U2 pin 7, C3, C8, R10 top, J1 pin 2 (LCD VCC) |
| GND | Nano GND (both pins), U2 pin 4, R1 low end (thick wire to holder -), R4, R6, C2 -, R8, C3, C4, C5, C6, C7, C8, TH1, SW1, SW2, buzzer -, J1 pin 1, holder - (sense wire) |
| BAT_P | Holder + tab, F1 one side, R7 top (thin sense wire) |
| BAT_F | F1 other side, D1 anode |
| DRAIN | D1 cathode (band), Q1 drain (middle pin and tab) |
| SRC | Q1 source (right pin), R1 top, R2, R9 |
| GATE | Q1 gate (left pin), R3, R4 |
| OPA_OUT | U2 pin 6, R3, C1 |
| FB | U2 pin 2 (-), R2, C1 |
| SETP | U2 pin 3 (+), R5, R6, C2 + |
| SET_PWM | Nano D9, R5 |
| VBAT_A | Nano A0, R7 bottom, R8 top, C4 |
| ISENSE_A | Nano A1, R9, C5 |
| NTC_A | Nano A2, R10 bottom, TH1, C6 |
| AREF | Nano AREF, C7 |
| START | Nano D2, SW1 |
| MODE | Nano D3, SW2 |
| BUZ | Nano D6, R11 |
| BUZ_R | R11 other end, buzzer + |
| SDA | Nano A4, J1 pin 3 (LCD SDA) |
| SCL | Nano A5, J1 pin 4 (LCD SCL) |

U2 pins 1, 5 and 8 are not connected. Do not connect anything to the Nano AREF pin except C7: the sketch switches
on the internal reference, and an external voltage on AREF would fight it.

## Parts notes

- R7 and R8 should be 1 percent metal film. They set the battery voltage reading directly.
- The LCD backpack usually has its own 4.7k pull-ups on SDA and SCL, so none are on this board.
  If the screen stays blank, try address 0x3F in the sketch and turn the contrast pot on the backpack.
- The buzzer must be a passive piezo (no built-in oscillator), because the sketch drives it with `tone()`.
