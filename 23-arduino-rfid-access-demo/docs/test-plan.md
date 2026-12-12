# Test plan

None of these steps has been done on a real build yet. They are the checks to run, in order, on
the first one. Write down what you measure next to each step.

## 1. Software checks on a PC

```
cd firmware/test
sh check_syntax.sh
```

Expected: three `OK` lines. The second one means all 40 logic checks passed inside the compiler.

Optional full build for the ATmega328P with the real Arduino core:

```
AVR_BIN=<folder with avr-g++> AVR_CORE=<Arduino AVR core folder> sh avr_build.sh
```

Expected: about 9.5 KB of flash and 840 bytes of RAM.

## 2. Power, no solenoid

| Check | Expected |
|---|---|
| Resistance 5 V rail to GND, adapter unplugged | More than 1 kohm once C1 has charged from the meter |
| 5 V rail | 4.9 to 5.25 V |
| Nano 5V pin | 0.2 to 0.4 V below the rail |
| Reader 3.3V | 3.2 to 3.4 V |
| Reader SDA, SCK idle | under 3.7 V |
| Q1 gate | 0 V |
| Adapter reversed for one second (only if you accept the risk to C1) | Nano stays off |

## 3. Reader

| Check | Expected |
|---|---|
| Status line after boot | `reader 0x..`, not 0x00 or 0xFF |
| MIFARE Classic card (4 byte UID) | UID printed, `master card set` on a fresh board |
| NTAG or Ultralight tag (7 byte UID) | 7 byte UID printed, for example `04:A2:...` |
| Read distance | Write down the distance at which a card still reads. Typically 2 to 4 cm |
| Card left on the reader for 10 s | Acted on once, then silent |
| Two cards at once | Nothing, or one of them. No crash |
| Disconnect the reader 3.3 V for a second while running | `reader restarted` within 10 s of putting it back |

## 4. Modes

| Check | Expected |
|---|---|
| Master, then a new card, then master | `enrol mode on`, `card added`, `enrol mode off` |
| Master, the same card again | `card removed` |
| Master, then wait 15 s | `enrol mode off` |
| `l` on serial | The list matches what you enrolled |
| Power cycle, then `l` | Same list |
| `d0` | First card deleted, the others move up one number |
| `X`, `X` | All cards gone, master still listed |
| Five unknown cards within 30 s | Lockout pattern, then cards ignored. `s` shows the remaining time |
| Exit button during lockout | Opens |
| Exit button held 8 s, then a card | `master card set` with the new card. The old master is now a normal unknown card |

## 5. Solenoid

| Check | Expected |
|---|---|
| Known card | Lock pulls in for 3 s, then drops |
| Rail during pull-in, measured at C1 | Stays above 4.6 V. Note the lowest value seen |
| Q1 drain while on | Under 0.1 V |
| Q1 case after 4 openings | Not warm to the touch |
| Five openings in a row with the exit button | Fifth one refused with the cooling pattern |
| Solenoid temperature after 10 minutes of opening as fast as allowed | Write it down. Compare with the solenoid's rating |
| Scope on Q1 drain at turn-off, if you have one | Spike clamped to about rail + 0.5 V by D1 |
| Upload a sketch while the lock is connected | No click |

## 6. Door sensor (only with `HAS_DOOR_SENSOR = true`)

| Check | Expected |
|---|---|
| Card, open the door within 3 s | Solenoid drops about 300 ms after opening |
| Card, do not open | Locks again after 3 s |
| Leave the door open 30 s | `alarm: door held open`, chirp once a second |
| Shut it | Chirping stops |
| Open the door without a card | `alarm: door forced` |

## 7. Long run

Leave it powered for 24 hours with a card read every few minutes (by hand, or a card on a servo if
you have one). Check that it still reads, the list is unchanged and nothing got warm.
