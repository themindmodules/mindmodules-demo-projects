# Build guide

Everything runs from USB 5 V. There is no mains wiring anywhere in this project.

## 1. Parts

See `bom.csv`. Two things to check before you buy:

- **SHT31 breakout:** it must accept 5 V on VIN (most have a 3.3 V regulator and pull-ups on board).
  A bare SHT31 chip is 3.3 V only and would need a level shifter.
- **OLED:** the common 4-pin 0.96 inch I2C modules have their own regulator and work on 5 V.
  Check the listing. Some cheap modules have the pins in the order GND VCC SCL SDA, others VCC GND SCL SDA.
  Read the silkscreen, not a photo.

## 2. Wiring

| From | To | Note |
|---|---|---|
| Arduino 5V | SHT31 VIN, OLED VCC | |
| Arduino GND | SHT31 GND, OLED GND, button leg 2 | |
| Arduino A4 | SHT31 SDA, OLED SDA | I2C data |
| Arduino A5 | SHT31 SCL, OLED SCL | I2C clock |
| Arduino D2 | button leg 1 | internal pull-up, pressed = LOW |
| SHT31 ADDR | GND (or leave open if the board pulls it low) | address 0x44 |

The diagram is in `../hardware/wiring.svg`.

Placement matters more than people expect. The Nano's regulator and the OLED both warm up a little.
Put the sensor at least 5 cm away from them, ideally on a short cable, and keep it out of direct sunlight.
If you build it into a box, give the sensor its own vented corner.

## 3. Libraries

In the Arduino IDE open Library Manager and install:

- **Adafruit SSD1306**
- **Adafruit GFX Library** (the IDE usually offers to install it with SSD1306)

The SHT31 is read with plain `Wire` calls, so no sensor library is needed.

## 4. First upload

1. Open `firmware/weather_oled/weather_oled.ino`. Keep `weather_logic.h` in the same folder.
2. Board: Arduino Nano (or Uno). For older Nano clones pick Processor "ATmega328P (Old Bootloader)".
3. Upload and open the Serial Monitor at 115200 baud.

You should see a header line and then one line about every 2 seconds (example):

```
ms,temp_c,rh_pct,trend_t,trend_rh,bad_reads
412,23.4,48.1,?,?,0
2507,23.4,48.2,?,?,0
```

The trend columns show `?` for the first 60 minutes, then `^` (rising), `v` (falling) or `-` (steady).

## 5. Using it

| Action | Result |
|---|---|
| Short press | Next page: main, min/max, status |
| Hold 2 s | Reset min and max (also logged as `# min/max reset`) |

Main page: big temperature with its trend arrow, then humidity with a DRY / OK / HUMID label and its own arrow.
Min/max page: lowest and highest values since power up or the last reset.
Status page: uptime, total bad reads, how many trend slots are filled, and the change per hour.

## 6. Troubleshooting

| Symptom | Likely cause |
|---|---|
| Serial says `# OLED not found` | Wrong address. Change `OLED_ADDR` to 0x3D, or check SDA/SCL are not swapped |
| Screen shows `SENSOR?` | SHT31 not answering or failing CRC 3 times in a row. Check wiring and `SHT31_ADDR` (0x45 if ADDR is high) |
| `nan,nan` in some lines only | Noisy or long sensor cable. Shorten it, add the 100 nF capacitor at the sensor |
| Temperature reads 1 to 3 C high | Sensor too close to the board or OLED, or inside a closed box |
| Nothing on serial | Wrong baud rate, or the old-bootloader setting for clones |
| Board resets when the screen updates | Weak USB cable or port. Try a different cable |

To find what is on the bus, run the I2C scanner sketch that ships with many Arduino examples. You should see 0x3C (or 0x3D) and 0x44 (or 0x45).
