# Arduino Metronome with Tap Tempo

A metronome on an Arduino Nano. Tap a button a few times and it picks up your tempo, or set it
with up and down buttons from 30 to 300 BPM. It accents the first beat of the bar (1 to 9 beats),
can add eighths, triplets or sixteenths, flashes two LEDs and shows the tempo and the beat number
on a TM1637 4 digit display. Settings are kept in EEPROM.

The timing does not depend on `loop()`. Timer1 fires an interrupt on every click, and the click
sound comes from Timer2 toggling the piezo pin in hardware. The click periods are spread over each
minute so that every click lands within one timer tick (64 us) of where it should, and the long run
tempo is exact to the board's clock.

It runs from USB 5 V. Nothing in it is above 5 V.

> **Status:** reference design. `firmware/test/check_syntax.sh` passes with arm-none-eabi-g++ 12.2:
> `metronome_logic.h` compiles as C++11, the 59 logic checks in `firmware/test/logic_check.cpp` are
> `static_assert`s and all pass at compile time, and the sketch compiles against small stub headers.
> The sketch was also built for the ATmega328P with avr-gcc 7.3.0 and the real Arduino AVR core 1.8.8
> (`firmware/test/avr_build.sh`, sketch built with `-Wall -Wextra -Werror`): it links to 7820 bytes of
> flash and 332 bytes of RAM.
> It has **not** been uploaded to a Nano, and no display, button, LED or piezo has been connected to it.
> No hardware has been built yet. The timing, current and sound figures in the design notes are
> calculations, not measurements. The TM1637 driver follows the datasheet timing and has not been
> tried against a real module.

## What you get

| Path | Contents |
|---|---|
| `firmware/metronome/metronome.ino` | The sketch: Timer1 click timing, Timer2 click sound, TM1637 driver, buttons, serial commands, EEPROM |
| `firmware/metronome/metronome_logic.h` | Click period spreading, bar position, tone settings, debounce, key repeat, tap tempo, settings record with CRC, display patterns, command parser. No Arduino calls |
| `firmware/test/logic_check.cpp` | 59 checks that run inside the compiler (or as a normal program on a PC) |
| `firmware/test/check_syntax.sh` | Runs all compile checks |
| `firmware/test/avr_build.sh` | Optional full ATmega328P build with the Arduino core, without the IDE |
| `firmware/test/stubs/` | Minimal Arduino and EEPROM headers used only for the compile check |
| `docs/build-guide.md` | Parts, wiring table, first power-up, using it, serial commands, troubleshooting |
| `docs/design-notes.md` | Timer maths, period spreading, click sound, tap tempo rules, display bus, EEPROM, current budget |
| `docs/test-plan.md` | Step by step checks for the first build, including how to measure the timing |
| `docs/safety.md` | Power, hearing and failure notes |
| `docs/bom.csv` | Parts list |
| `hardware/wiring.svg` | Wiring diagram |

## How it behaves

| Control | Result |
|---|---|
| START/STOP | Starts with an accent at once, or stops |
| TAP | Two taps set the tempo, more taps refine it (average of the last four). While running, each tap restarts the bar on the tap |
| UP / DOWN | Change the value on the display. Hold to repeat; after 2 s the tempo moves in steps of 5 |
| MODE | Tempo, then `b  4` (beats per bar), then `d  1` (clicks per beat). Back to tempo after 5 s |

| Display | Meaning |
|---|---|
| ` 120` | Stopped at 120 BPM |
| `3120` | Running at 120 BPM, on beat 3 of the bar |
| `b  4` | 4 beats per bar, the first one accented (1 means no accent) |
| `d  3` | 3 clicks per beat (triplets) |

| Sound | Pitch | Length | LED |
|---|---|---|---|
| First beat of the bar | about 1984 Hz | 30 ms | Accent (green) |
| Other beats | 1000 Hz | 25 ms | Beat (yellow) |
| Clicks between beats | about 698 Hz | 14 ms | none |

Serial at 115200 baud: `t96` sets 96 BPM, `b3` three beats, `d2` eighths, `g` start, `x` stop,
`c-1500` a clock correction in ppm, `f` a steady 1000 Hz test tone, `r` defaults, `?` status, `h` help.

## Quick start

1. Wire it as in `hardware/wiring.svg` and `docs/build-guide.md`.
2. Open `firmware/metronome/metronome.ino` in the Arduino IDE, board "Arduino Nano", upload over
   USB. No extra libraries are needed.
3. Open the Serial Monitor at 115200 baud (line ending: newline) and send `?`.
4. Press START/STOP. Tap TAP along with a song to match its tempo.

Run the checks yourself:

```
cd firmware/test
sh check_syntax.sh            # uses arm-none-eabi-g++ by default
CXX=g++ sh check_syntax.sh    # or any g++
```

## License

Personal and educational use for MindModules Inner Circle subscribers. See `LICENSE.md`.
