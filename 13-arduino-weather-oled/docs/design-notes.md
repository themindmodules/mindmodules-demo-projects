# Design notes

## Why SHT31 and not DHT22

The DHT22 is cheaper and very common, but it uses its own timing-critical one-wire protocol and blocks
interrupts while reading. The SHT31 sits on I2C next to the OLED, uses two pins that are already wired,
and every value comes with a CRC, so a bad read is detected instead of shown. Typical accuracy is
about 0.2 to 0.3 C and 2 %RH, which is better than a DHT22.

## Reading the sensor

Command `0x24 0x00`: single shot, high repeatability, clock stretching off. The datasheet gives
15.5 ms as the maximum measurement time, so the sketch waits 16 ms, then reads 6 bytes:

| Byte | Meaning |
|---|---|
| 0, 1 | raw temperature, MSB first |
| 2 | CRC of bytes 0 and 1 |
| 3, 4 | raw humidity, MSB first |
| 5 | CRC of bytes 3 and 4 |

Single shot mode means the sensor sleeps between reads, so self-heating is not an issue at one read every 2 s.

### CRC

CRC-8 with polynomial 0x31 (x^8 + x^5 + x^4 + 1), start value 0xFF, no reflection, no final XOR.
The datasheet example is CRC(0xBE, 0xEF) = 0x92. That exact case is one of the checks in `firmware/test/logic_check.cpp`.
If either CRC fails, the whole reading is thrown away. It does not touch min/max or the trend.

### Conversion, integers only

```
T  [C]  = -45 + 175 * raw / 65535
RH [%]  = 100 * raw / 65535
```

The code works in hundredths to avoid floats on the AVR:

```
T100  = (17500 * raw + 32767) / 65535 - 4500
RH100 = (10000 * raw + 32767) / 65535
```

The `+ 32767` rounds to the nearest hundredth. The biggest intermediate value is 17500 * 65535 = 1 146 862 500,
which fits in a signed 32-bit `long` (limit 2 147 483 647).

Worked example: raw temperature 0x6666 = 26214.
17500 * 26214 = 458 745 000. Divided by 65535 that is exactly 7000. 7000 - 4500 = 2500, so 25.00 C.

## Min and max

Stored as hundredths. The first good reading after power up or reset sets both. Only good readings update them.
A 2 second hold on the button resets both temperature and humidity. Min/max is lost on power off on purpose:
"since I plugged it in" is easy to understand, and it saves EEPROM wear.

## Trend arrow

Short term readings jump around by a few hundredths, and opening a door changes things for a minute or two.
The trend should show the real direction over an hour, not that noise.

How it works:

1. Every good reading (every 2 s) is added to a running sum.
2. Every 10 minutes the average of that block (about 300 readings) is stored in a ring buffer of 7 slots.
   The very first reading is stored immediately, so the buffer covers 0, 10, 20 ... 60 minutes.
3. Once all 7 slots are filled (after 60 minutes), delta = newest slot minus oldest slot.
   That is the change over the last hour.
4. delta at or above the threshold shows a rising arrow, at or below minus the threshold a falling arrow,
   anything between shows a flat bar. Before 60 minutes the screen shows `?`.

| Quantity | Threshold | Why |
|---|---|---|
| Temperature | 0.50 C per hour | Bigger than sensor noise after averaging, small enough to catch a room warming up |
| Humidity | 3.00 %RH per hour | Humidity moves more; this ignores small swings |

Averaging 300 readings cuts random noise by about sqrt(300), so roughly 17 times. Single readings jitter by
about 0.02 to 0.05 C, so the averaged slots are far steadier than the 0.5 C threshold.

All the time checks use `(uint32_t)(now - last) >= interval`, which keeps working when `millis()` rolls over
after about 49.7 days. One of the checks runs the trend straight through a rollover.

Memory: each trend uses 7 x 2 bytes of slots plus about 14 bytes of bookkeeping.

## Button

- 30 ms debounce: the raw pin must stay the same for 30 ms before the state is accepted.
- Short press is reported on release, so a long press never also produces a short one.
- Long press (2 s) fires once while you are still holding the button. That gives instant feedback.
- The loop is not fully non-blocking. Each sample waits 16 ms for the sensor, and a full screen redraw sends
  1024 bytes over I2C, which at 100 kHz takes roughly 1024 x 9 bits / 100 000 = 92 ms. A tap that starts and
  ends inside that window of about 110 ms can be missed. Normal presses last longer than that. If it bothers you,
  run the bus at 400 kHz with a short sensor cable (redraw drops to about 25 ms).

## Sensor health

Three bad reads in a row (no answer on I2C or CRC error) switch the main page to `SENSOR?`.
One good read switches it back. A running total of bad reads is on the status page and in the serial log,
so an occasional glitch is visible without being alarming.

## I2C pull-ups

Both modules usually carry pull-ups and they end up in parallel. A common combination:

```
SHT31 board 10 k  ||  OLED board 4.7 k  =  10 * 4.7 / 14.7  =  3.2 k
Sink current at 5 V:  5 V / 3.2 k = 1.6 mA     (I2C allows up to 3 mA)
Rise time:  t_r = 0.8473 * R * C
            with 100 pF of bus capacitance:  0.8473 * 3.2 k * 100 pF = 271 ns
Standard mode (100 kHz) allows 1000 ns, so the bus can take up to about
            1000 ns / (0.8473 * 3.2 k) = 369 pF
```

Hook-up wire is roughly 50 to 100 pF per metre, so keep the sensor cable under about 50 cm.
That is also why the sketch runs the bus at 100 kHz instead of 400 kHz.

Some sensor boards pull SDA/SCL up to their own 3.3 V. The ATmega328P sees a logic high above 0.6 x VCC = 3.0 V,
so 3.3 V pull-ups work but with little margin. If you see random bad reads, that is one place to look.

## RAM budget (estimate)

The ATmega328P has 2048 bytes of RAM. These numbers are estimates from the library sources, not from a build report.

| Item | Bytes |
|---|---|
| OLED frame buffer (128 x 64 / 8, allocated by `begin()`) | 1024 |
| Wire library buffers | about 160 |
| Serial buffers (RX + TX) | 128 |
| Sketch globals (readings, min/max, two trends, button, health) | about 100 |
| Total before stack | about 1410 |

That leaves roughly 600 bytes for the stack and the Arduino core. To keep it that way every fixed text uses `F("...")`
so it stays in flash. If you add features, check the "Global variables use" line after compiling, and keep it
under about 1000 bytes (the OLED buffer is not included in that figure because it is allocated at run time).
