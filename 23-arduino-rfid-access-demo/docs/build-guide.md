# Build guide

Everything runs from a 5 V adapter. Build it on perfboard with the reader module and the solenoid
on short flying leads.

## Parts

See `bom.csv`. The parts that matter most:

- **MFRC522 reader module.** The common blue RC522 board. It is a 3.3 V part. Do not connect it to
  the Nano's 5 V outputs without the dividers below.
- **IRLZ44N.** A logic level MOSFET. The similar looking IRFZ44N is not logic level and will run hot.
- **5 V solenoid lock.** Measure its coil resistance. 5 ohm means about 1 A. Anything above
  1.5 A needs a bigger adapter and fuse.
- **MCP1700-3302.** 3.3 V regulator for the reader. Check the TO-92 pin order: on the MCP1700 it
  is GND, VIN, VOUT looking at the flat face, which is not the same as a 78L33.

## Wiring table

| From | To | Notes |
|---|---|---|
| J1 + | F1 | 5 V adapter in |
| F1 out | 5 V rail | |
| J1 - | GND | One ground point near C1 |
| C1 1000 uF + / - | 5 V rail / GND | Right at the solenoid terminal |
| C2 100 nF | 5 V rail / GND | Next to C1 |
| 5 V rail | D2 anode | |
| D2 cathode | Nano 5V pin | Band toward the Nano |
| Nano GND | GND | |
| Nano 5V pin | U3 VIN, C3 1 uF to GND | |
| U3 VOUT | Reader 3.3V, C4 1 uF and C5 100 nF to GND | |
| U3 GND | GND | |
| Reader GND | GND | |
| Nano D13 | R1 1k, then reader SCK | R5 2.2k from reader SCK to GND |
| Nano D11 | R2 1k, then reader MOSI | R6 2.2k from reader MOSI to GND |
| Nano D10 | R3 1k, then reader SDA (SS) | R7 2.2k from reader SDA to GND |
| Nano D9 | R4 1k, then reader RST | R8 2.2k from reader RST to GND |
| Nano D12 | Reader MISO | Direct |
| Reader IRQ | not connected | |
| Nano D6 | R9 220 ohm, then Q1 gate | R10 10k from Q1 gate to GND |
| Q1 source | GND | Thick wire |
| Q1 drain | J2 pin 2 (solenoid -) | Thick wire |
| 5 V rail | J2 pin 1 (solenoid +) | Thick wire |
| D1 | across J2 | Cathode (band) to pin 1 (+5 V), anode to pin 2 |
| Nano D4 | R11 330 ohm, green LED anode | LED cathode to GND |
| Nano D5 | R12 330 ohm, red LED anode | LED cathode to GND |
| Nano D7 | R13 1k, Q2 base | Q2 emitter to GND |
| 5 V rail | Buzzer + | Buzzer - to Q2 collector |
| Nano D2 | SW1 exit button, other side to GND | Internal pull-up |
| Nano D3 | SW2 reed switch, other side to GND | Optional. Closed = door shut |

Use 0.5 mm2 (20 AWG) or thicker for the 5 V rail, the solenoid and the ground from Q1. Thin wire is
fine for the signals. Keep the reader leads under 15 cm and away from the solenoid wires.

If the exit button or reed switch is more than a metre away, add a 4.7k pull-up to the Nano 5V pin
and 100 nF to GND at the Nano end of each. The internal pull-up alone is weak for long wires.

## First power-up

1. Leave the solenoid unplugged. Check with a meter that the 5 V rail is not shorted to GND.
2. Plug in the adapter. Check: 5 V rail about 5 V, Nano 5V pin about 4.7 V, reader 3.3V pin 3.3 V.
3. Check the divider outputs: with the Nano running, reader SDA should sit at about 3.2 V.
4. Upload `firmware/rfid_access/rfid_access.ino` (board "Arduino Nano", processor ATmega328P, or
   "ATmega328P (Old Bootloader)" for many clones). No extra libraries are needed: SPI and EEPROM
   come with the Arduino AVR core.
5. Open the Serial Monitor at 115200 baud. You should see `RFID access demo` and a status line
   with `reader 0x92` or `0x91` (genuine chips) or another non-zero value (clones often show 0x88
   or 0xB2). `reader 0x00` or `0xFF` means a wiring problem.
6. Unplug the adapter, connect the solenoid to J2, plug it back in.

## Setting it up

1. A new board starts in setup mode (red and green LEDs alternate). Hold the card you want as the
   master on the reader. It beeps twice and the serial monitor says `master card set`.
   Keep the master card somewhere safe. It does not open the door.
2. Show the master card again. The green LED blinks slowly: enrol mode.
3. Show each card that should open the door. Each one gets a double beep and `card added`.
   A card that is already on the list is removed instead (long beep, red LED).
4. Show the master card once more, or wait 15 s, to go back to normal.

Up to 20 cards fit. They survive a power cut.

## Using it

| You do | It does |
|---|---|
| Known card | Short beep, green LED, lock open for 3 s |
| Unknown card | Long beep, red LED |
| Five unknown cards in 30 s | Triple beep, then cards are ignored for 60 s (red blinks fast) |
| Exit button | Opens the lock, in every mode, even during a lockout |
| Exit button held 8 s | Setup mode: the next card becomes the new master |
| Many openings close together | Two chirps with both LEDs: the solenoid is cooling, try again in a few seconds |

Serial commands (115200 baud, any line ending):

| Send | Result |
|---|---|
| `l` | List the master and all cards with their numbers |
| `s` | Status: mode, door, alarm, card count, heat budget, lockout time, reader version |
| `d3` | Delete card number 3 |
| `X` then `X` within 5 s | Delete all normal cards. The master stays |

## Adding a reed switch

1. Fit a reed switch on the frame and the magnet on the door so the switch is closed when the door
   is shut. Wire it between D3 and GND.
2. Set `const bool HAS_DOOR_SENSOR = true;` near the top of the sketch and upload again.

The solenoid then drops 300 ms after the door opens, a door left open for 30 s chirps once a second
until it is shut, and a door opened without a card or the exit button raises a "forced" alarm.

## Troubleshooting

| Problem | Likely cause |
|---|---|
| `reader 0x00` or `0xFF` | SPI wiring, a divider in the wrong order (1k must be on the Nano side), no 3.3 V, or SDA and RST swapped |
| Reader found, cards never read | Antenna too close to metal or to the solenoid. Try the reader on its own first |
| Cards read only sometimes | MISO margin. Shorten the leads, or add a 74AHCT125 buffer on MISO |
| Nano resets when the lock clicks | C1 missing or far from the solenoid, thin ground wire, or a weak adapter |
| Lock clicks during upload | R10 missing |
| Lock buzzes or stays weak | Adapter can not supply the coil current. Measure the rail while it is on |
| Q1 gets warm | IRFZ44N fitted instead of IRLZ44N |
| `unsupported card` | A 10 byte UID card. Use a 4 or 7 byte one |
