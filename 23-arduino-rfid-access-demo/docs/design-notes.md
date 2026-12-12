# Design notes

## Block diagram

```
 5 V 2 A adapter -> F1 2 A -> 5 V rail --+--> solenoid (+)        solenoid (-) -> Q1 drain
                                         |    D1 across the coil   Q1 source -> GND
                                         +--> C1 1000 uF, C2 100 nF
                                         +--> buzzer (+)
                                         +--> D2 1N5819 -> Nano 5V pin -> MCP1700 -> 3.3 V -> MFRC522

 Nano D13/D11/D10/D9 -> 1k/2.2k dividers -> MFRC522 SCK/MOSI/SDA/RST
 Nano D12 <- MFRC522 MISO
 Nano D6 -> 220 ohm -> Q1 gate (10k to GND)
```

## Reading a card

The MFRC522 only handles the radio and framing. The firmware runs the ISO 14443A steps itself:

| Step | Sent | Answer | Notes |
|---|---|---|---|
| REQA | `26` (7 bits) | ATQA, 2 bytes | Any idle card in the field answers |
| Anticollision CL1 | `93 20` | 4 bytes + BCC | BCC is the XOR of the 4 bytes |
| SELECT CL1 | `93 70` + 5 bytes + CRC_A | SAK + CRC_A | SAK bit 2 set means the UID goes on |
| Anticollision CL2 | `95 20` | 4 bytes + BCC | Only for 7 byte UIDs |
| SELECT CL2 | `95 70` + 5 bytes + CRC_A | SAK + CRC_A | |
| HLTA | `50 00` + CRC_A | none | The card goes quiet until it leaves the field |

For a 7 byte UID the first level answers `88` (the cascade tag) and then the first 3 UID bytes,
and the second level gives the last 4. `uidAddLevel()` in `access_logic.h` puts that together and
refuses a third level, so 10 byte UIDs are rejected instead of being cut short.

CRC_A is done in software (`crcA()`), not in the reader's CRC unit. That keeps the reader setup
simple and lets the test file check the CRC against the values printed in ISO/IEC 14443-3 Annex B
(`00 00` gives `A0 1E`, `12 34` gives `26 CF`). Every SELECT answer has its CRC checked before the
SAK is trusted.

Two cards on the reader at once give a collision error. The firmware skips that read and tries
again 100 ms later. It does not resolve collisions, which is fine for a door reader.

### Reader timer

The reader's timer stops a transceive when no card answers:

```
f_timer = 13.56 MHz / (2 x TPrescaler + 1) = 13.56 MHz / (2 x 169 + 1) = 40 kHz   (25 us per tick)
timeout = (TReload + 1) x 25 us = 401 x 25 us = 10 ms
```

With no card present, one poll costs one 10 ms timeout. Polling every 100 ms keeps the reader busy
about 10 % of the time. A full read with a card takes about 15 ms, most of it the HLTA timeout,
so a card is acted on within roughly 120 ms of arriving.

There is also a 30 ms millis() limit on the wait loop, so a reader that stops responding can not
hang the sketch. Every 10 s the version register is read back. If it reads 0x00 or 0xFF or has
changed, the reader is reset and set up again. Cheap modules sometimes lock up after a dip in the
supply, and this brings them back without a power cycle.

## Level shifting the SPI bus

The MFRC522 runs from 3.3 V and its inputs are rated to VDD + 0.5 V, about 3.8 V. The Nano drives
5 V logic, so the four Nano outputs (SCK, MOSI, SS, RST) each go through a 1k over 2.2k divider:

```
V_high = V_nano x 2.2 / (1 + 2.2) = 4.7 V x 0.6875 = 3.23 V       (3.61 V with a 5.25 V rail)
R_thevenin = 1k || 2.2k = 688 ohm
rise time (10 to 90 %) = 2.2 x 688 ohm x 15 pF = 23 ns
```

15 pF is a guess for the pin plus a short wire. 23 ns is small next to the 500 ns half period at the
1 MHz SPI clock used here. Faster clocks would work too, but the reader is not the bottleneck.

MISO goes the other way with no shifter. The reader drives about 3.3 V. The ATmega328P needs
0.6 x VCC to see a high:

```
VIH(min) = 0.6 x 4.7 V = 2.82 V    margin about 0.45 V
```

The Nano runs at about 4.7 V because it is fed through D2 (see below), which helps this margin. If
reads are unreliable, put a 74AHCT125 buffer in the MISO line. Its input threshold is 2.0 V.

## Power

| Load | Current |
|---|---|
| Solenoid (check yours) | about 1 A while on |
| Nano | about 25 mA |
| MFRC522 | 15 to 100 mA, depending on the module and antenna load |
| LEDs | 8 mA each |
| Buzzer | about 30 mA |
| Total, solenoid on | about 1.2 A |

A 5 V 2 A adapter covers this with room to spare.

D2 (1N5819) sits between the 5 V rail and the Nano 5V pin. It does two jobs:

1. A reversed adapter can not reach the Nano, the regulator or the reader.
2. When the Nano is on USB and the adapter is off, USB can not try to power the solenoid through
   the 5 V rail. The Nano has its own diode on the USB side, so USB and the adapter can both be
   plugged in.

The cost is about 0.3 V, so the Nano sees about 4.7 V. That is inside the ATmega328P's safe range
for 16 MHz.

The reader gets its own MCP1700-3302 regulator instead of the Nano's 3V3 pin. On many Nano
boards that pin comes from the USB chip and is rated for only a few tens of mA.

```
P(MCP1700) = (4.7 V - 3.3 V) x 0.1 A = 0.14 W at the worst case reader current
```

C1 (1000 uF) sits right at the solenoid terminal. When the solenoid switches on, the coil current
rises over a few milliseconds and C1 supplies the first part of it, so the rail does not dip far
enough to reset the Nano or upset the reader.

## Solenoid driver

Q1 is an IRLZ44N, a logic level MOSFET. With about 4.6 V on the gate its on resistance is under
0.035 ohm:

```
P(Q1) = I^2 x R = 1 A^2 x 0.035 ohm = 35 mW      no heatsink needed
```

R9 (220 ohm) limits the gate charging current to about 21 mA so the Nano pin stays inside its
rating. R10 (10k) holds the gate low while the Nano is in reset or being programmed, so the lock
does not click during upload.

D1 (1N5819) sits across the coil, cathode to +5 V. When Q1 turns off, the coil current carries on
through D1 instead of producing a voltage spike on Q1's drain. The 1N5819 handles 1 A continuous
and 25 A surge, so a 1 A coil is fine. A plain diode makes the solenoid release a little slower
(tens of ms). That does not matter for a lock.

## Heat budget

Small 5 V solenoid locks are usually rated for short pulses, often 10 s on at most. Held on for
long, the coil runs at about 5 W and gets hot. The firmware keeps a budget:

- on time counts up 1 ms per ms
- off time drains it at a quarter of that rate
- an opening (3 s) is only allowed if it fits under 12 s

From cold that allows four openings in a row. After that each opening needs 12 s of rest. The
long term duty can not go above 20 %, so the coil averages at most about 1 W. If the budget is
used up, a valid card gets the "cooling" pattern (both LEDs, two chirps) and the serial monitor
says so. Check the duty rating of the solenoid you buy and change `OPEN_MS`, `HEAT_MAX_MS` or
`COOL_DIV` if it needs to be stricter.

The budget is settled at the exact moment of an unlock, so it does not depend on how often the
loop runs. The tests check that short off steps do not lose time to rounding.

## Door logic

Without a reed switch the door logic is simple: a valid card or the exit button turns the solenoid
on for 3 s.

With a reed switch on D3 (closed = door shut, set `HAS_DOOR_SENSOR = true`):

| State | Solenoid | Leaves when | Goes to |
|---|---|---|---|
| Locked | off | valid card or exit button | Released |
| Locked | off | door opens | Locked, alarm "forced" |
| Released | on | door opens, then 300 ms | Open |
| Released | on | 3 s with the door still shut | Locked |
| Open | off | door shuts | Locked, alarm cleared |
| Open | off | 30 s open | Open, alarm "held open" |

Turning the solenoid off 300 ms after the door opens saves heat and gives the latch time to clear.

## Modes and the master card

| Mode | Card on the reader does |
|---|---|
| Setup | becomes the master card (and leaves the normal list if it was on it) |
| Normal | known card: open. Master: start enrol mode. Unknown: refused, counts toward lockout |
| Enrol | unknown card: added. Known card: removed. Master: back to normal |

Enrol mode ends by itself 15 s after the last card. A fresh board starts in setup mode. Holding the
exit button for 8 s also enters setup mode, which is how a lost master card is replaced. The exit
button is on the inside of the door, so it is trusted. Setup started this way gives up after 30 s
and keeps the old master.

Five refused cards within 30 s start a 60 s lockout. The lockout is checked before the master card,
so it can not be skipped with the master either. The exit button still works during a lockout.

A card is halted after every read, so it stays quiet while it lies on the reader. On top of that,
the same UID is ignored until it has been gone for 1.5 s. This matters most in enrol mode: without
it a card at the edge of the field could be added and then removed again a moment later.

## EEPROM

| Bytes | Contents |
|---|---|
| 0, 1 | `R`, `A` |
| 2 | version (1) |
| 3 | number of cards |
| 4 to 11 | master card: length, then 7 UID bytes |
| 12 to 171 | 20 cards, 8 bytes each |
| 172 | CRC-8 (polynomial 0x07, start 0xFF) of bytes 0 to 171 |

A fresh chip reads 0xFF, which fails the magic check, so the board starts empty in setup mode. A
damaged record (bad CRC, impossible length, duplicate card, too many cards) is also treated as
empty. The record is written only when the list or the master changes, with `EEPROM.update()`, so
only bytes that differ are written. The count and CRC bytes change on almost every edit, so they
wear first: at 100,000 cycles per byte that is 100,000 enrol actions.

## Memory and timing

Built with the Arduino AVR core 1.8.8 and avr-gcc 7.3.0 (`firmware/test/avr_build.sh`):

| | Used | Of |
|---|---|---|
| Flash | 9492 bytes | 30720 bytes available next to the Nano bootloader |
| RAM (static) | 839 bytes | 2048 bytes |

The largest stack user is the 173 byte EEPROM image built while loading or saving. That still
leaves over 1 KB free.

The loop runs as fast as it can between reader polls. The only blocking parts are the reader
transactions (10 ms with no card, about 15 ms with one), so LED and buzzer patterns are accurate
to about 10 ms.
