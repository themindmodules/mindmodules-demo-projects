# Arduino Weather Station with OLED

An indoor weather station on an Arduino Nano. It reads temperature and humidity from an SHT31,
shows them on a 0.96 inch OLED, keeps the minimum and maximum since reset, and draws a trend
arrow for each value based on the change over the last hour. It also logs CSV over USB.

> **Status:** reference design. `firmware/test/check_syntax.sh` passes with arm-none-eabi-g++ 12.2:
> the logic header compiles as C++11, the 16 logic checks in `firmware/test/logic_check.cpp` are
> `static_assert`s and all pass at compile time, and the sketch compiles against small stub headers.
> It has **not** been compiled with the Arduino IDE or avr-gcc, so the real library headers were not used.
> No hardware has been built yet, and the RAM figures in the design notes are estimates.

## What you get

| Path | Contents |
|---|---|
| `firmware/weather_oled/weather_oled.ino` | The sketch |
| `firmware/weather_oled/weather_logic.h` | Sensor CRC and conversion, min/max, trend, button and formatting logic with no Arduino calls |
| `firmware/test/logic_check.cpp` | 16 checks that run inside the compiler (or as a normal program on a PC) |
| `firmware/test/check_syntax.sh` | Runs all compile checks |
| `firmware/test/stubs/` | Minimal Arduino, Wire and display headers used only for the compile check |
| `docs/build-guide.md` | Parts, wiring table, libraries, first run, troubleshooting |
| `docs/design-notes.md` | Conversion maths, CRC, trend method, I2C pull-up and RAM numbers |
| `docs/test-plan.md` | Step by step checks for the first build |
| `docs/bom.csv` | Parts list |
| `hardware/wiring.svg` | Wiring diagram |

## How it behaves

- One reading every 2 s, single shot mode, both values CRC checked. Bad reads are dropped.
- Integer maths only: values are kept in hundredths of a degree and of a percent.
- Trend: 10 minute averages in a 7 slot ring buffer. After 60 minutes the newest block is compared with the
  one from an hour earlier. 0.5 C or 3 %RH per hour or more shows an up or down arrow, less shows a flat bar.
- Three bad reads in a row show `SENSOR?` until the sensor answers again.
- Button on D2: short press changes page, 2 s hold resets min/max.
- Serial at 115200 baud: `ms,temp_c,rh_pct,trend_t,trend_rh,bad_reads`

## Quick start

1. Wire it as in `hardware/wiring.svg` (I2C on A4/A5, button on D2).
2. Install "Adafruit SSD1306" and "Adafruit GFX Library" from the Library Manager.
3. Open `firmware/weather_oled/weather_oled.ino`, upload, and open the Serial Monitor.
4. Wait an hour for the trend arrows to appear.

Run the compile checks yourself:

```
cd firmware/test
sh check_syntax.sh            # uses arm-none-eabi-g++ by default
CXX=g++ sh check_syntax.sh    # or any g++
```

## License

Personal and educational use for MindModules Inner Circle subscribers. See `LICENSE.md`.
