# Build guide

Everything runs from the Nano's USB socket. Build it on a breadboard first, then move it to
perfboard or into a small box if you want to keep it.

## Parts

See `bom.csv`. The parts that matter most:

- **Passive piezo.** A bare piezo disc or a "passive buzzer" module without its own oscillator.
  If it beeps when you put 5 V across it, it is an active buzzer and the clicks will all sound the
  same. A 27 mm disc in a small enclosure is louder than a 12 mm buzzer.
- **TM1637 module.** The common 4 digit, 0.36 inch module with a colon. The colon is not used.
  Most modules have 10 kohm pull-ups on CLK and DIO. Check with a meter: with the module
  unpowered, measure from CLK to VCC and from DIO to VCC. If you see no resistor (open circuit),
  add 10 kohm from each line to 5 V.
- **Buttons.** Any normally open push buttons. Use a bigger one for TAP; it gets hit the most.

## Wiring table

| From | To | Notes |
|---|---|---|
| Nano 5V | TM1637 VCC | |
| Nano GND | TM1637 GND, button commons, LED cathodes, piezo | One ground row on the board |
| Nano D9 | TM1637 CLK | |
| Nano D10 | TM1637 DIO | |
| Nano D11 | R1 220 ohm, then piezo | Other piezo lead to GND |
| Nano D7 | R2 330 ohm, then green LED anode | Accent LED |
| Nano D8 | R3 330 ohm, then yellow LED anode | Beat LED |
| Nano D2 | SW1 TAP, other side to GND | Also the tip of J1 |
| Nano D3 | SW2 START/STOP, other side to GND | |
| Nano D4 | SW3 UP, other side to GND | |
| Nano D5 | SW4 DOWN, other side to GND | |
| Nano D6 | SW5 MODE, other side to GND | |
| J1 tip / sleeve | D2 / GND | Optional 6.35 mm mono jack for a footswitch |

No pull-up resistors are needed on the buttons; the sketch turns on the internal ones.

The footswitch must be a momentary, normally open type (a sustain pedal often is; some are
normally closed and would read as a held button). With a normally closed pedal, swap it or
use a different one.

## Uploading

1. Install the Arduino IDE. No extra libraries are needed (`EEPROM.h` comes with the AVR core).
2. Open `firmware/metronome/metronome.ino`. Keep `metronome_logic.h` in the same folder.
3. Board: Arduino Nano. Processor: ATmega328P, or "ATmega328P (Old Bootloader)" for most clones.
4. Upload. The Serial Monitor at 115200 baud, line ending "Newline", should print:

```
Tap tempo metronome
No saved settings, using defaults
tempo 120 BPM, 4 beats per bar, 1 clicks per beat, cal 0 ppm, stopped
```

"No saved settings" only appears on the first start. If you also see "Display did not answer",
check CLK, DIO and the pull-ups.

## Using it

- **START/STOP** starts with an accent straight away.
- **TAP** at least twice to set the tempo. Keep tapping and it refines the average of your last
  four taps. Pause for more than about 2 s and the next tap starts a new count.
- **MODE** steps through tempo, beats per bar (`b  4`) and clicks per beat (`d  1`). **UP** and
  **DOWN** change the value shown. After 5 s without a press it goes back to the tempo.
- Clicks per beat: 1 plain, 2 eighths, 3 triplets, 4 sixteenths.
- Beats per bar 1 means no accent at all.
- Settings are saved 5 s after the last change. Unplug it sooner and the last change is lost.

## Serial commands

Send one per line.

| Command | Effect |
|---|---|
| `t96` | Tempo 96 BPM (30 to 300) |
| `b3` | 3 beats per bar (1 to 9) |
| `d2` | 2 clicks per beat (1 to 4) |
| `g` / `x` | Start / stop |
| `c-1500` | Clock correction in ppm, see the test plan |
| `f` | Steady 1000 Hz test tone on D11 (stops the metronome); `f` again to stop |
| `r` | Back to defaults (keeps running if it was) |
| `?` | Print the status |
| `h` | Print the command list |

Values outside the range are clamped, so `t500` gives 300 BPM.

## Making it louder

The piezo straight from the pin is fine for a desk. For a band room, drive a small 8 ohm speaker
from D11 through an NPN transistor (BC337, 1 kohm to the base) with a 33 ohm resistor in series
with the speaker from 5 V, and a 1N4148 across the speaker (band to 5 V). That is about
(5 - 0.3) V / 41 ohm = 115 mA during a click, which USB can supply. Keep the 220 ohm out of that circuit; the 1 kohm base resistor limits the pin current.
This option is not in the BOM and has not been worked through in the design notes.

## Troubleshooting

| Problem | Check |
|---|---|
| Display blank, "Display did not answer" | CLK on D9, DIO on D10, VCC 5 V, pull-ups on the module |
| Display shows garbage | CLK and DIO swapped |
| No sound | Piezo on D11 (not D10 or D12), passive type, other lead to GND |
| Same tone on every click | Active buzzer fitted; use a passive piezo |
| Tempo jumps when tapping | Taps more than 30 % apart restart the average; tap steadily |
| A button seems stuck | Button wired from the pin to 5 V instead of to GND |
| Footswitch reads as always pressed | Normally closed pedal |
| Settings forgotten | Unplugged within 5 s of the last change |
| Tempo slightly off against another metronome | Board clock; measure and set `c` as in the test plan |
