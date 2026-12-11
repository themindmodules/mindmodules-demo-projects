# Perfboard build

Everything fits on a 5 x 7 cm perfboard. Put the Nano on female headers so you can take it out, and keep the
fan current path (F1, C1, J1, D1, Q1) together at one end, away from the pot and NTC wiring.

## Suggested layout

```
 +-------------------------------------------------+
 |  [Nano on female headers, USB to the left edge] |
 |                                                 |
 |  C5 next to the Nano 5V pin                     |
 |                                                 |
 |  RV1 pot   C3        R3  C4   TH1 leads -> box  |
 |  SW1 MODE            R4  D2 LED                 |
 |                                                 |
 |  F1 PTC   C1 470uF  C2   D1    Q1 IRLZ44N  R1 R2|
 |                           J1 FAN (+ -)          |
 +-------------------------------------------------+
```

Run a +5V rail along the top and a GND rail along the bottom. Bring the fan GND (Q1 source) back to the Nano GND pin
with its own short wire, so the pulsed fan current does not flow through the pot and NTC ground connections.

## Wire

The fan current is at most 250 mA. Ordinary 0.25 mm² (24 AWG) hook-up wire is fine for every connection.
Keep the loop F1, C1, J1, D1, Q1 short. Thin solid core wire or solder bridges on the perfboard are fine.

## Wiring table

Check off each line as you solder it. Nano pins are named as printed on the board.

| # | From | To | Net |
|---|---|---|---|
| 1 | Nano 5V | +5V rail | +5V |
| 2 | Nano GND (either) | GND rail | GND |
| 3 | C5 (100nF) | +5V rail to GND rail, next to the Nano | +5V |
| 4 | F1 lead 1 | +5V rail | +5V |
| 5 | F1 lead 2 | C1 + (long leg) | +5V_FAN |
| 6 | C1 - (striped side) | GND, close to Q1 source | GND |
| 7 | C2 (100nF) | C1 + to C1 - | +5V_FAN |
| 8 | C1 + | J1 pin 1 (fan +, red wire) | +5V_FAN |
| 9 | D1 cathode (band) | J1 pin 1 | +5V_FAN |
| 10 | D1 anode | J1 pin 2 (fan -, black wire) | FAN_N |
| 11 | Q1 drain (middle leg) | J1 pin 2 | FAN_N |
| 12 | Q1 source (right leg, legs down, text facing you) | GND rail | GND |
| 13 | Nano D9 | R1 (100R) | PWM |
| 14 | R1 other end | Q1 gate (left leg) | GATE |
| 15 | R2 (100k) | Q1 gate to GND | GATE |
| 16 | RV1 outer pin 1 | +5V rail | +5V |
| 17 | RV1 wiper (middle) | Nano A0 | POT_W |
| 18 | RV1 outer pin 3 | GND rail | GND |
| 19 | C3 (100nF) | A0 to GND | POT_W |
| 20 | R3 (10k 1%) | +5V rail to Nano A1 | NTC_A |
| 21 | TH1 lead 1 | Nano A1 | NTC_A |
| 22 | TH1 lead 2 | GND rail | GND |
| 23 | C4 (100nF) | A1 to GND, at the board end of the NTC leads | NTC_A |
| 24 | SW1 one side | Nano D3 | BTN |
| 25 | SW1 other side | GND rail | GND |
| 26 | Nano D5 | R4 (1k) | LED |
| 27 | R4 other end | D2 anode (long leg) | LED_A |
| 28 | D2 cathode (flat side, short leg) | GND rail | GND |

If you wired the pot the other way round, the fan speeds up when you turn left. Swap the two outer pins (16 and 18).

## NTC placement

Solder TH1 to a pair of thin wires (up to about 50 cm is fine, twist them) and cover the joints with heat shrink.
Put the sensor where you care about the temperature: in the air near the hot part of the box, or taped to a heatsink.
Not in the fan's direct airflow, or it reads the incoming air and the fan never speeds up.

## Fan connector

Most small fans come with a 2 or 3 pin plug. J1 is a plain 2 pin header: red to pin 1, black to pin 2.
For a 3 wire fan, leave the yellow (speed sense) wire unconnected and insulate its end.
Mark pin 1 with a dot of paint or a marker on the board.

## Before you close it up

Do the checks in `test-plan.md`, sections 1 and 2, before you plug in the fan.
