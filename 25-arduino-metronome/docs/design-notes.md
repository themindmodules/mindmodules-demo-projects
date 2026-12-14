# Design notes

## Block diagram

```
 USB 5 V -> Nano 5V rail -+-> TM1637 module VCC        Nano D9  -> TM1637 CLK (open drain)
                          |                            Nano D10 <-> TM1637 DIO (open drain)
                          +-> (nothing else draws much)

 Nano D11 (OC2A) -> 220 ohm -> passive piezo -> GND
 Nano D7 -> 330 ohm -> green LED (accent) -> GND
 Nano D8 -> 330 ohm -> yellow LED (beat) -> GND
 Nano D2..D6 <- buttons to GND (internal pull-ups), D2 also on the footswitch jack
```

## Why the clicks come from Timer1

A metronome that does `if (millis() - last >= period)` in `loop()` drifts and wobbles:

- `millis()` counts in 1.024 ms steps and corrects itself by jumping 2 ms now and then.
- Anything slow in `loop()` delays the click. Here a full display update takes about 1.7 ms
  (see below), and a click that waits for it would be late by that much.

So the click moment is a hardware compare match. Timer1 runs in CTC mode from the 16 MHz clock
divided by 1024:

```
tick      = 1024 / 16 MHz = 64 us
ticks/min = 16 000 000 / 1024 x 60 = 937 500
```

The interrupt loads the length of the next period into OCR1A and starts the click sound. The
time from the compare match to the sound starting is a few microseconds and the same every time,
so it does not show up as jitter.

### Range

| Setting | Clicks per minute | Period in ticks | Period |
|---|---|---|---|
| 30 BPM, plain | 30 | 31 250 | 2.000 s |
| 120 BPM, plain | 120 | 7 812 or 7 813 | 499.97 or 500.03 ms |
| 97 BPM, plain | 97 | 9 664 or 9 665 | 618.50 or 618.56 ms |
| 300 BPM, sixteenths | 1200 | 781 or 782 | 49.98 or 50.05 ms |

The longest period is 31 250 ticks, or 31 875 with the largest clock correction (+2 %). Both fit
in the 16 bit OCR1A. With clk/256 the longest period would only be 1.05 s, so 57 BPM would be the
slowest tempo; clk/1024 covers the whole range in one go.

### Spreading the remainder

937 500 is rarely a whole multiple of the clicks per minute. Rounding every period the same way
would leave the tempo a little off for good. At 300 BPM in sixteenths, 937 500 / 1200 = 781.25,
so always using 781 ticks runs 0.03 % fast, about 19 ms per minute. That is small, but it adds up
over a long session and there is no reason to accept it. Instead `ClickTimer` works like a
Bresenham line:

```
base = ticks_per_minute / clicks_per_minute
rem  = ticks_per_minute % clicks_per_minute
each click: acc += rem; if acc >= clicks_per_minute: acc -= clicks_per_minute, period = base + 1
            else period = base
```

After one minute exactly `ticks_per_minute` ticks have passed, and every single click is within
one tick (64 us) of its ideal time. Both facts are checked by `logic_check.cpp` for several
tempos, including 1117 clicks per minute, where the remainder is awkward.

64 us is far below what a player can hear. Timing differences people notice between clicks are
in the millisecond range.

### Changing the tempo while running

The new period is applied to the one already counting, measured from the last click
(`retargetCompare()`). If the counter has already passed the new length, the next click comes
128 us later. The bar does not restart, so you can nudge the tempo up and down while playing.

### Clock accuracy

The tempo is only as good as the board's 16 MHz source. Boards with a crystal are usually within
about 50 ppm. Many Nano clones use a ceramic resonator, which can be off by up to about 0.5 %,
which is 0.6 BPM at 120, or 3 s in a 10 minute practice session. The `c` command stores a
correction in ppm (up to 2 %):

```
ticks_per_minute = 937 500 + round(ppm x 15 / 16)     (15/16 = 937 500 / 1 000 000)
```

Positive ppm means the board runs fast. To measure it, send `f`. D11 then carries a steady tone
of 1000 Hz from the same clock. Read its frequency with a multimeter's Hz range or a scope:
1000.80 Hz means the clock is 800 ppm fast, so send `c800`. The test plan has the steps.

## Click sound

Timer2 in CTC mode with the toggle output on OC2A (D11). From clk/64:

```
f = 16 MHz / (2 x 64 x (OCR2A + 1)) = 125 000 / (OCR2A + 1)
```

| Click | Wanted | OCR2A | Actual | Half cycles | Length |
|---|---|---|---|---|---|
| Accent | 2000 Hz | 62 | 1984 Hz | 118 | 29.7 ms |
| Beat | 1000 Hz | 124 | 1000 Hz | 50 | 25.0 ms |
| Division | 700 Hz | 178 | 698 Hz | 20 | 14.3 ms |

The pin toggles in hardware. A short Timer2 interrupt counts the half cycles and disconnects the
pin when the count runs out, so the length is exact as well. The count is always even, so the pin
ends low. That costs about 2 to 4 kHz of very short interrupts during a click and nothing in
between.

`tone()` is not used. It would also use Timer2, but its length is set in milliseconds by an
interrupt and it does not reset the timer phase, so clicks would not all sound the same.

Timer2 also drives PWM on D3 and D11 in the Arduino core. Nothing here uses `analogWrite()`,
and D3 is only a button input.

### Piezo drive

A passive piezo disc is mostly a capacitor (about 10 to 30 nF). The 220 ohm resistor limits the
current spike at each edge to 5 V / 220 ohm = 23 mA, under the 40 mA absolute limit of an
ATmega pin, and takes the harshest edge off the sound. Use a passive piezo. An active buzzer has
its own oscillator and would make the same tone for every click.

## Tap tempo

`TapTempo` in `metronome_logic.h`:

| Rule | Value | Why |
|---|---|---|
| First tap | gives nothing | An interval needs two taps |
| Interval under 200 ms | ignored, not counted | Faster than 300 BPM: a bounce or a slip |
| Gap over 2.1 s | starts a new sequence | Slower than 30 BPM: the player paused |
| Interval more than 30 % from the average | average restarts from this interval | The player changed tempo on purpose |
| Kept intervals | last 4 | Smooths a few ms of human jitter but follows changes quickly |
| Tempo | round(60 000 / average ms), clamped to 30 to 300 | |

A tap is timed from the first edge on the pin, not after the bounce has settled (the debounce
takes the edge at once and then ignores the pin for 25 ms). The edge is seen on the next pass of
`loop()`. Most passes take a few microseconds; a pass with a display update takes about 1.7 ms,
so a single tap can be up to about 2 ms late. Averaging four intervals makes that small: at
120 BPM, 2 ms on one interval in four moves the tempo by about 0.12 BPM, which rounds away.

While running, each accepted tap restarts the bar so the clicks line up with your taps.

## Buttons

All five buttons pull a pin to GND, with the AVR's internal pull-ups (about 20 to 50 kohm). UP and
DOWN repeat: one step on press, again after 400 ms, then every 100 ms, and the tempo moves by 5
once the button has been held for 2 s. 30 to 300 BPM then takes about 7 s.

## TM1637 display

The TM1637 has a two wire bus that looks like I2C but is not (no address, LSB first). Both lines
are open drain: the Nano pulls a line low by switching the pin to output (its PORT bit is kept
low) and lets it go high by switching it back to input. The pull-up resistors on the display
module take released lines high. Never driving the lines high means the chip and the Nano can
never fight each other during the acknowledge bit.

Each line change waits 5 us. With `pinMode()` taking a few microseconds as well, one bit takes
about 27 us. A full update (data command, address, four digits, display control) is six bytes of
nine clocks each plus three start and stop conditions, about 190 line changes, roughly 1.7 ms. The display is only written when something changes:
once per beat while running, and when a setting changes.

Brightness is set to 3 of 7 (pulse width 10/16, `TM_BRIGHTNESS` in the sketch). The modules are
built without segment resistors; the chip's drivers set the current.

## EEPROM

Nine bytes at address 0:

| Byte | Contents |
|---|---|
| 0 | Magic 0xB7 |
| 1 | Layout version 1 |
| 2, 3 | Tempo, low byte first |
| 4 | Beats per bar |
| 5 | Clicks per beat |
| 6, 7 | Clock correction in ppm, signed, low byte first |
| 8 | CRC-8 (polynomial 0x07) over bytes 0 to 7 |

A record with a wrong magic, version or CRC, or any value out of range, is ignored and the
defaults are used (120 BPM, 4 beats, plain). A blank EEPROM (all 0xFF) fails the magic test.

The record is written 5 s after the last change, not on every button step, and `EEPROM.update()`
only writes bytes that changed. Holding UP for 10 s therefore costs one write, not one per step. At 100 000
erase cycles per cell that is far more changes than anyone will make.

## Current budget (estimated, not measured)

| Part | Current |
|---|---|
| Nano (ATmega328P at 16 MHz, USB chip, power LED) | about 20 to 25 mA |
| TM1637 module at brightness 3 | about 10 to 40 mA, depends on the module and how many segments are lit |
| LEDs | (5 V - 2 V) / 330 ohm = 9 mA each, only during a 60 ms flash |
| Piezo | a few mA on average during a click |
| Total | under 100 mA |

USB from a computer or a phone charger is plenty.
