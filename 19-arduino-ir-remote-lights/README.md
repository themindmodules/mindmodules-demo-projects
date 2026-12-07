# Arduino IR Remote Light Controller

An Arduino Nano that drives three dimmable 12 V LED strip channels from a cheap NEC infrared remote.
The NEC decoding is written from scratch, with no IR library: an interrupt time stamps every edge from
the receiver and a small state machine turns those times into key codes. Any NEC remote can be taught
to the controller with a learn mode, and the settings survive a power cut.

The channels switch through logic level MOSFETs, not relays, so they can dim smoothly and make no noise.

> **Status:** reference design. `firmware/test/check_syntax.sh` passes with arm-none-eabi-g++ 12.2:
> the logic header compiles as C++11, the 29 logic checks in `firmware/test/logic_check.cpp` are
> `static_assert`s and all pass at compile time (including the decoder reading two lines from the sample
> capture), and the sketch compiles against small stub headers.
> It has **not** been compiled with the Arduino IDE or avr-gcc, and it has not run on a Nano.
> `tools/nec_tool.py` was run on `tools/sample/capture.txt` and decodes it as expected, but that sample is
> synthetic (made by the same tool), not a capture from a real remote.
> No hardware has been built yet. The current, heat and timing figures in the design notes are calculations, not measurements.

## What you get

| Path | Contents |
|---|---|
| `firmware/ir_lights/ir_lights.ino` | The sketch: edge interrupt, ring buffer, PWM, button, serial commands, EEPROM |
| `firmware/ir_lights/irlights_logic.h` | NEC decoder, key hold and repeat handling, light state, gamma, fades, learn mode, EEPROM record, button. No Arduino calls |
| `firmware/test/logic_check.cpp` | 29 checks that run inside the compiler (or as a normal program on a PC) |
| `firmware/test/sample_frames.h` | Two lines from the sample capture, used by the checks |
| `firmware/test/check_syntax.sh` | Runs all compile checks |
| `firmware/test/stubs/` | Minimal Arduino and EEPROM headers used only for the compile check |
| `tools/nec_tool.py` | Decodes raw timing dumps from the serial monitor and makes test lines for any address and command |
| `tools/sample/capture.txt` | Example raw dump with frames, repeats, a damaged frame and a 16 bit address remote |
| `docs/build-guide.md` | Parts, wiring table, first run, learn mode, troubleshooting |
| `docs/design-notes.md` | NEC timing, the decoder, ring buffer sizing, hold handling, PWM, gamma, MOSFET maths, EEPROM wear |
| `docs/test-plan.md` | Step by step checks for the first build |
| `docs/safety.md` | Current, heat, polarity and fuse notes |
| `docs/bom.csv` | Parts list |
| `hardware/wiring.svg` | Wiring diagram |

## How it behaves

| Key (default remote) | Action |
|---|---|
| 1, 2, 3 | Toggle that channel and select it |
| + / - | Brighter / dimmer on the selected channel. Hold to keep going (16 levels, about 1.9 s from lowest to highest) |
| Play/pause | Anything on: all off. Everything off: all back on at their last levels |
| EQ | All channels on at full brightness |
| 0 | Night light: channel 1 at level 2, the others off |
| Button, short press | Same as play/pause, so the lights work without the remote |
| Button, hold 2 s | Learn mode: press the key you want for each of the 8 actions in turn |

- Brightness has 16 levels on a gamma 2.2 curve, so each step looks about the same size.
- Changes fade over at most 380 ms instead of jumping.
- A held toggle key does nothing extra. Only + and - auto-repeat, after a 350 ms delay.
- Levels, on/off state and the key table are saved to EEPROM 5 s after the last change, with a CRC.
- Every key prints its address and command on serial at 115200 baud. `r` turns on a raw timing dump,
  `s` prints the status, `l` starts learn mode, `d` restores the default keys.

## Quick start

1. Wire it as in `hardware/wiring.svg` and `docs/build-guide.md`. Fit the fuse.
2. Open `firmware/ir_lights/ir_lights.ino` in the Arduino IDE, board "Arduino Nano", upload over USB.
3. Open the Serial Monitor at 115200 baud and press keys on the remote. If they show `not assigned`,
   hold the button for 2 s and teach the keys you want.
4. Plug in the 12 V adapter and connect the strips.

Run the checks yourself:

```
cd firmware/test
sh check_syntax.sh            # uses arm-none-eabi-g++ by default
CXX=g++ sh check_syntax.sh    # or any g++

cd ../../tools
python nec_tool.py decode sample/capture.txt      # expect 6 frames, 4 repeats, 1 error
python nec_tool.py encode 0x00 0x45 --repeats 2   # timing line for address 0x00, command 0x45
```

## License

Personal and educational use for MindModules Inner Circle subscribers. See `LICENSE.md`.
