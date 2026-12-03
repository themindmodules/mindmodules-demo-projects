# Build guide

Everything runs from a 9 to 12 V DC adapter, or from USB on the bench. No mains wiring.
Read `safety.md` before the first power up.

## 1. Parts

See `bom.csv`. Things to check before you buy:

- **SD module:** pick one that lists a 3.3 V regulator and a 74LVC125A (or similar) level shifter.
  Those take 5 V on VCC and 5 V logic.
- **Card:** a name brand microSD, 4 to 16 GB. Format it FAT32 with the SD Association's "SD Memory Card
  Formatter", not the operating system's quick format. Cards over 32 GB come as exFAT, which the
  Arduino SD library cannot read.
- **C1:** 4700 uF, 25 V or more. A 16 V part is too close to a 12 V input once the adapter overshoots.

## 2. Wiring

| From | To | Note |
|---|---|---|
| J1 + | D1 anode, R1 | Adapter positive |
| D1 cathode | C1 +, Arduino VIN | Hold-up node |
| J1 - | GND | |
| R1 (47k) other end | A3, R2, C2 | Supply sense |
| R2 (10k), C2 other ends | GND | |
| C1 - | GND | Stripe side |
| Arduino 5V | SD module VCC, C3, C4 + | Fit C3 and C4 right at the module pins |
| Arduino GND | SD module GND, C3, C4 -, button, LED cathode, J2 GND | |
| Arduino D10 | SD module CS | |
| Arduino D11 | SD module MOSI | |
| Arduino D12 | SD module MISO | |
| Arduino D13 | SD module SCK | The onboard LED on D13 flickers with SPI traffic. That is normal |
| Arduino D7 | R3 330 ohm, then LED1 anode | Status LED |
| Arduino D2 | SW1 | Other side of SW1 to GND |
| J2 terminals 1 to 3 | A0, A1, A2 (through R4 to R6 if fitted) | 0 to 5 V sensor outputs |

The diagram is in `../hardware/wiring.svg`.

Keep the SPI wires under about 15 cm. Long flying leads to the SD module are the most common reason
for a card that "sometimes" fails to start.

Unused analog inputs float and log noise. Tie them to GND with a 10 kohm resistor or ignore those columns.

## 3. Libraries

`SD`, `SPI` and `EEPROM` all come with the Arduino IDE. Nothing to install. The sketch calls `SD.end()`
before starting the card again, so use a current version of the SD library (update it in the
Library Manager if the compiler says `end` is not a member of `SDClass`).

## 4. First upload

1. Open `firmware/sd_logger/sd_logger.ino`. Keep `sdlog_logic.h` in the same folder.
2. Measure the 5V pin with a meter and put the value in `VREF_MV`.
3. Board: Arduino Nano (or Uno). For older Nano clones pick Processor "ATmega328P (Old Bootloader)".
4. Upload with the card in and open the Serial Monitor at 115200 baud.

On USB only (no adapter) you should see:

```
# sd logger boot 1 vin_sense off (USB only)
# new file LG0000.CSV
0,1,412,398,405,0,29
1,2,410,401,404,0,2F
```

The analog values above are only an example; floating inputs read random numbers. `vin_mv` is 0
because the monitor is off without an adapter.

## 5. Using it

- **To take the card out:** press the button. The LED goes solid. Now pull the card.
- **To start again:** put the card back and press the button. A new file starts.
- **If the LED blinks fast:** no card, or the card failed. It retries every 5 s by itself.
- **If the LED blinks slowly:** the supply is below 7.5 V. Logging starts again 2 s after it comes back above 8.5 V.

On the PC, check a card before you trust it:

```
python tools/check_log.py E:\
python tools/check_log.py --clean E:\LG0042.CSV clean.csv
```

The first command checks every `LG*.CSV`. The second writes a plain CSV with only the good lines and no
checksum column, ready for a spreadsheet. `tools/sample/` has three small files to try it on, one with a
damaged line and a cut-off ending.

## 6. Troubleshooting

| Symptom | Likely cause |
|---|---|
| `# card not found` every 5 s | Wiring, a card over 32 GB (exFAT), or a module without a level shifter |
| Works on the bench, fails in the box | SPI leads too long, or a poor ground. Shorten them, add C3 and C4 at the module |
| `vin_mv` reads about 0.35 V lower than the adapter | You put R1 after D1. It belongs on the adapter side |
| The last few seconds are missing from a file | Card pulled without pressing the button first. Up to 5 s since the last flush is lost |
| New file starts at every power up | That is by design. Each boot gets a fresh file |
| `vin_sense off` with the adapter plugged in | R1 or R2 not connected, or the adapter is under 3 V |
