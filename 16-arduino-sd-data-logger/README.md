# Arduino SD Card Data Logger

A data logger on an Arduino Nano that writes three analog channels and the supply voltage to a microSD
card once a second. It is built around the parts most SD logger examples skip: what happens when the
power goes, how to stop a card from filling up, and how to tell later which lines you can trust.

> **Status:** reference design. `firmware/test/check_syntax.sh` passes with arm-none-eabi-g++ 12.2:
> the logic header compiles as C++11, the 21 logic checks in `firmware/test/logic_check.cpp` are
> `static_assert`s and all pass at compile time, and the sketch compiles against small stub headers.
> It has **not** been compiled with the Arduino IDE or avr-gcc, so the real SD library was not used.
> `tools/check_log.py` was run on the sample files in `tools/sample/` and finds the planted faults.
> No hardware has been built yet. The hold-up times and RAM figures in the design notes are calculations, not measurements.

## What you get

| Path | Contents |
|---|---|
| `firmware/sd_logger/sd_logger.ino` | The sketch |
| `firmware/sd_logger/sdlog_logic.h` | File naming, rotation, flush timing, line format and checksum, supply monitor, EEPROM record, button. No Arduino calls |
| `firmware/test/logic_check.cpp` | 21 checks that run inside the compiler (or as a normal program on a PC) |
| `firmware/test/check_syntax.sh` | Runs all compile checks |
| `firmware/test/stubs/` | Minimal Arduino, SD, SPI and EEPROM headers used only for the compile check |
| `tools/check_log.py` | Checks log files on a PC: checksums, sequence gaps, cut-off endings. Can also write a clean CSV |
| `tools/sample/` | Three small example log files, one with a damaged line and a cut-off ending |
| `docs/build-guide.md` | Parts, wiring table, first run, using it, troubleshooting |
| `docs/design-notes.md` | How SD writes work, flush trade-off, rotation maths, hold-up capacitor maths, ADC, RAM |
| `docs/test-plan.md` | Step by step checks for the first build, including power cut tests |
| `docs/safety.md` | Failure modes and what to watch for |
| `docs/bom.csv` | Parts list |
| `hardware/wiring.svg` | Wiring diagram |

## How it behaves

- One line per second: `seq,uptime_s,a0_mv,a1_mv,a2_mv,vin_mv,ck`. The same line goes out on serial at 115200 baud.
- `ck` is an XOR checksum of the line, so a line cut short by a power loss can be found later.
- Files `LG0000.CSV` to `LG9999.CSV`. A new file every 1 MB (about 7.7 h), and every boot starts a new file.
  The file 500 numbers back is deleted, so the card holds about 160 days and never fills.
- The file is flushed every 5 s and closed at once when the supply drops below 7.5 V.
  A 4700 uF capacitor behind a diode keeps the Nano running long enough to finish (about 45 ms worst case,
  about 250 ms when the plug is pulled at 12 V).
- Button on D2 closes the file so the card can be pulled safely. Status LED on D7.
- The last file number and a boot counter live in EEPROM with a CRC, so a reset never overwrites an old file.

## Quick start

1. Wire it as in `hardware/wiring.svg`.
2. Format a 4 to 16 GB card as FAT32.
3. Open `firmware/sd_logger/sd_logger.ino`, set `VREF_MV` to your measured 5 V, upload, open the Serial Monitor.
4. Press the button before pulling the card. Check the files with `python tools/check_log.py <card drive>`.

Run the checks yourself:

```
cd firmware/test
sh check_syntax.sh            # uses arm-none-eabi-g++ by default
CXX=g++ sh check_syntax.sh    # or any g++

cd ../../tools
python check_log.py sample    # expect 1 bad line, 1 gap, 1 cut-off ending in LG0043.CSV
```

## License

Personal and educational use for MindModules Inner Circle subscribers. See `LICENSE.md`.
