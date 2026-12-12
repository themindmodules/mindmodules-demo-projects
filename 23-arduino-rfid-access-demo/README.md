# Arduino RFID Access Demo

An Arduino Nano reads 13.56 MHz cards with an MFRC522 module and opens a 5 V solenoid lock for
known cards. Cards are added and removed with a master card, the list of up to 20 cards survives a
power cut, and a MOSFET with a flyback diode switches the solenoid.

The reader is driven with a few registers over SPI and no reader library. The ISO 14443A steps
(request, anticollision, select, halt) and the CRC are in the sketch and a pure logic header, so
both 4 and 7 byte UIDs work and the logic can be checked on a PC.

It is a learning project. A UID check is not real security, and a lock that stays shut without power
must never go on an exit door. See `docs/safety.md`.

> **Status:** reference design. `firmware/test/check_syntax.sh` passes with arm-none-eabi-g++ 12.2:
> `access_logic.h` compiles as C++11, the 40 logic checks in `firmware/test/logic_check.cpp` are
> `static_assert`s and all pass at compile time, and the sketch compiles against small stub headers.
> The sketch was also built for the ATmega328P with avr-gcc 7.3.0 and the real Arduino AVR core 1.8.8
> (`firmware/test/avr_build.sh`, sketch built with `-Wall -Wextra -Werror`): it links to 9492 bytes of flash
> and 839 bytes of RAM.
> It has **not** been uploaded to a Nano, and no reader, card or solenoid has been connected to it.
> No hardware has been built yet. The current, voltage, timing and heat figures in the design notes
> are calculations, not measurements. The CRC code is checked against the reference values in
> ISO/IEC 14443-3, not against a real card.

## What you get

| Path | Contents |
|---|---|
| `firmware/rfid_access/rfid_access.ino` | The sketch: MFRC522 register access, card read sequence, outputs, serial commands, EEPROM |
| `firmware/rfid_access/access_logic.h` | CRC_A, UID cascade, allow-list, EEPROM record, repeat filter, lockout, heat budget, door state machine, modes, LED and buzzer patterns. No Arduino calls |
| `firmware/test/logic_check.cpp` | 40 checks that run inside the compiler (or as a normal program on a PC) |
| `firmware/test/check_syntax.sh` | Runs all compile checks |
| `firmware/test/avr_build.sh` | Optional full ATmega328P build with the Arduino core, without the IDE |
| `firmware/test/stubs/` | Minimal Arduino, SPI and EEPROM headers used only for the compile check |
| `docs/build-guide.md` | Parts, wiring table, first power-up, setup, serial commands, reed switch, troubleshooting |
| `docs/design-notes.md` | Card read sequence, reader timer, level shifting, power, MOSFET and flyback, heat budget, door logic, EEPROM layout |
| `docs/test-plan.md` | Step by step checks for the first build |
| `docs/safety.md` | Security limits, escape routes, current, heat and failure modes |
| `docs/bom.csv` | Parts list |
| `hardware/wiring.svg` | Wiring diagram |

## How it behaves

| Event | Result |
|---|---|
| Fresh board | Setup mode: the first card shown becomes the master card |
| Known card | Short beep, green LED, lock open for 3 s |
| Unknown card | Long beep, red LED |
| Master card | Enrol mode: each card shown is added, or removed if it was already there. Master again or 15 s idle ends it |
| Five unknown cards in 30 s | Cards ignored for 60 s |
| Exit button | Opens the lock in every mode, even during a lockout |
| Exit button held 8 s | Setup mode, to replace a lost master card |
| Many openings close together | Refused until the solenoid has cooled (at most 20 % average duty) |
| Card left on the reader | Acted on once |

With an optional reed switch on D3 the solenoid drops 300 ms after the door opens, and the buzzer
warns about a door held open for 30 s or opened without a card.

Serial at 115200 baud: `l` lists cards, `s` prints the status, `d3` deletes card 3, `X` twice clears
the list.

## Quick start

1. Wire it as in `hardware/wiring.svg` and `docs/build-guide.md`. Fit the fuse and the SPI dividers.
2. Open `firmware/rfid_access/rfid_access.ino` in the Arduino IDE, board "Arduino Nano", upload
   over USB. No extra libraries are needed.
3. Open the Serial Monitor at 115200 baud and check that the reader version is not 0x00 or 0xFF.
4. Show the card that will be the master, then follow "Setting it up" in the build guide.

Run the checks yourself:

```
cd firmware/test
sh check_syntax.sh            # uses arm-none-eabi-g++ by default
CXX=g++ sh check_syntax.sh    # or any g++
```

## License

Personal and educational use for MindModules Inner Circle subscribers. See `LICENSE.md`.
