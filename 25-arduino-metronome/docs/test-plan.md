# Test plan

None of these steps has been done on a real build yet. They are the checks to run, in order, on
the first one. Write down what you measure next to each step.

## 1. Software checks on a PC

```
cd firmware/test
sh check_syntax.sh
```

Expected: three `OK` lines. The second one means all 59 logic checks passed inside the compiler.

Optional full build for the ATmega328P with the real Arduino core:

```
AVR_BIN=<folder with avr-g++> AVR_CORE=<Arduino AVR core folder> sh avr_build.sh
```

Expected: about 7.8 KB of flash and 330 bytes of RAM.

## 2. Power and display

| Check | Expected |
|---|---|
| Nano on USB, nothing else connected, Serial Monitor | The three start lines from the build guide |
| Add the TM1637 module | ` 120` after a reset, no "Display did not answer" |
| Current from USB (USB meter), stopped | Under 60 mA |
| CLK and DIO with a meter, idle | Close to 5 V (pulled up by the module) |

## 3. Buttons

| Check | Expected |
|---|---|
| UP once | ` 121` |
| UP held 3 s | Counts by 1, then by 5 after 2 s |
| DOWN held until it stops | ` 30` |
| MODE | `b  4`, then `d  1`, then the tempo |
| MODE, wait 6 s | Back to the tempo |
| Send `?` after each change | The status line agrees with the display |

## 4. Sound and LEDs

| Check | Expected |
|---|---|
| START/STOP at 60 BPM, 4 beats | High click and green LED on beat 1, lower click and yellow LED on 2, 3, 4 |
| `d3` | Two short low clicks between beats, no LED for them |
| `b1` | Every beat the same, yellow LED only |
| 300 BPM, `d4` | Clicks clean and evenly spaced, nothing missed (record it and look at it in an audio editor if unsure) |
| STOP during a click | Sound stops after the click, D11 ends low |

## 5. Timing

Use one of these, from the best to the simplest.

**Scope or logic analyser on D11.** At 120 BPM, plain, measure the time between the starts of
consecutive clicks. Expected 499.97 or 500.03 ms, alternating, plus the clock error. At 97 BPM
expect 618.50 or 618.56 ms. The spread from click to click should be under 0.1 ms.

**Frequency on D11.** Send `f`. Read the tone with a multimeter's Hz range or a frequency counter.
Expected 1000 Hz plus the clock error. Work out the error:

```
ppm = (measured Hz / 1000 - 1) x 1 000 000
```

Example: 999.62 Hz is -380 ppm. Send `f` to stop, then `c-380`. Repeat `f`: the tone does not
change (it comes straight from the clock), but the tempo is now corrected. Write the value down
in case the EEPROM is cleared.

**Stopwatch.** At 60 BPM, start the metronome and a phone stopwatch on the same click. After
exactly 10 minutes, the click should land on 10:00.00 within about a tenth of a second plus your
reaction time. Each 0.1 s late or early is about 170 ppm.

| Check | Expected |
|---|---|
| Correction applied, scope at 120 BPM | 500.00 ms average over 10 clicks, within your scope's accuracy |
| UP and DOWN while running | Tempo changes without a stutter or a double click |
| Change from 30 to 300 BPM in one step (`t300` while at 30) | Next click within 50 ms of the command, not after up to 2 s |

## 6. Tap tempo

| Check | Expected |
|---|---|
| Tap TAP once | Nothing changes |
| Tap twice, 0.5 s apart | ` 120` (or close) |
| Tap along with a track you know the tempo of, 8 taps | Within 1 to 2 BPM of the real tempo |
| Tap at about 100, then switch to about 140 | New tempo after two taps |
| Wait 3 s, tap twice | New count, not mixed with the old taps |
| Tap while running | The bar restarts on the tap (accent on the tap) |
| Footswitch on J1 | Same as the TAP button |

## 7. Settings memory

| Check | Expected |
|---|---|
| Set 96 BPM, `b3`, `d2`, wait 6 s, unplug, plug in | Starts with 96, 3, 2 |
| Change the tempo, unplug within 2 s | Old value comes back (only saved after 5 s) |
| `r`, wait 6 s, replug | 120, 4, 1, cal 0 |
