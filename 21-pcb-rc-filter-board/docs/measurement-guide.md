# Assembly and measurement guide

The board has not been built yet, so these are the expected readings from the maths in
`docs/design-notes.md`, not results from a real board. If your readings are far off, the
"If something looks wrong" section at the end lists the usual causes.

## Tools

- Soldering iron, solder, side cutters
- Multimeter
- For the sweep: a function generator (or a phone tone generator app through a headphone cable)
  and an oscilloscope. A cheap single channel scope is enough
- For the PWM demo: an Arduino Uno or Nano and a USB cable

## Build order

Lowest parts first, so the board sits flat on the bench while you solder.

1. R1 (1k5) and R2 (15k). Check the colour bands or measure before fitting, they look alike.
   1k5 is brown green red, 15k is brown green orange.
2. C1 (100 nF, often marked 104) and C2 (10 nF, often marked 103). Film capacitors have no polarity.
3. JP1 (3 pin header) and J3 (4 pin header), short pins down.
4. J1 and J2 screw terminals. Before soldering, check that the wire openings face the board edge.

## Checks before applying any signal

Board unpowered, jumper removed.

| Measure between | Expected | What it proves |
|---|---|---|
| J3 IN and J3 N1 | 1.5 kohm (1.48k to 1.52k) | R1 fitted and soldered |
| J3 N1 and J3 N2 | 15 kohm (14.85k to 15.15k) | R2 fitted and soldered |
| J3 N1 and GND | reading climbs and goes open | C1 charging from the meter, no short |
| J3 N2 and GND | reading climbs and goes open | C2 charging, no short |
| J1 IN and J3 IN | 0 ohm | terminal soldered |
| J1 GND and J2 GND | 0 ohm | ground pour connected |

Then fit the jumper on 1-2 and check J2 OUT to J3 N1 is 0 ohm. Move it to 2-3 and check
J2 OUT to J3 N2 is 0 ohm.

## DC check

Connect 5 V from a USB supply or an Arduino 5V pin to J1 (IN to 5V, GND to GND). Nothing is
connected to J2.

| Point | Expected |
|---|---|
| J3 N1 | same as the input, within a few mV |
| J3 N2 | same as the input, within a few mV |
| J2 OUT (either jumper position) | same as the input |

A passive low-pass filter passes DC with no loss when nothing loads the output. If OUT is lower,
something is loading it (see the loading table in the design notes).

## Frequency sweep with a scope

Generator: sine wave, 1 V peak to peak, no DC offset, into J1. Scope channel on J2 OUT, 1x or 10x probe.
Read the output amplitude at each frequency and compare:

| f | 1 stage (jumper 1-2) | 2 stages (jumper 2-3) |
|---|---|---|
| 100 Hz | 0.99 V p-p | 0.99 V p-p |
| 500 Hz | 0.88 V p-p | 0.79 V p-p |
| 1 kHz | 0.69 V p-p | 0.50 V p-p |
| 2 kHz | 0.45 V p-p | 0.21 V p-p |
| 5 kHz | 0.21 V p-p | 43 mV p-p |
| 10 kHz | 0.11 V p-p | 11 mV p-p |

Two things to look for:

- **The -3 dB point.** Tune the generator until the output is 0.707 V p-p. Expect about 958 Hz with
  the jumper on 1-2 and about 637 Hz on 2-3. With 5 percent capacitors, anything from about
  600 Hz to 680 Hz on 2-3 is normal.
- **The phase lag.** Put a second scope channel on the input (or J3 IN). At 1 kHz with two stages
  the output lags by about 87 degrees, close to a quarter of a cycle, so the output peak arrives
  about 0.24 ms after the input peak.

Above 10 kHz the 2 stage output gets small. Use the 10x probe setting and the scope's averaging
mode, and keep the probe ground lead short, or noise will hide the signal.

You can also skip the jumper and probe J3 N1 and J3 N2 directly. With nothing connected to J2,
N1 gives the 1 stage column and N2 the 2 stage column, whichever way the jumper is set.

## PWM demo with an Arduino

This shows why the filter corner has to sit well below the PWM frequency.
The sketch below was written for this guide but has **not been compiled or run**.

```cpp
// PWM test source for the RC filter board. Output on pin 9, 50 percent duty.
// Send 'f' in the serial monitor for 31.4 kHz PWM, 's' for the normal 490 Hz,
// or a digit 0 to 9 to change the duty cycle.
void setup() {
  Serial.begin(9600);
  pinMode(9, OUTPUT);
  analogWrite(9, 128);
}

void loop() {
  if (Serial.available()) {
    char c = Serial.read();
    if (c == 'f') TCCR1B = (TCCR1B & 0xF8) | 0x01;   // Timer 1 prescaler 1: 31.4 kHz
    if (c == 's') TCCR1B = (TCCR1B & 0xF8) | 0x03;   // Timer 1 prescaler 64: 490 Hz (default)
    if (c >= '0' && c <= '9') analogWrite(9, (c - '0') * 28);
  }
}
```

Wiring: Arduino pin 9 to J1 IN, Arduino GND to J1 GND. Scope on J2 OUT, DC coupled.

| PWM | Jumper | Expected on the scope |
|---|---|---|
| 490 Hz | 2-3 | still a rounded square wave, about 4.9 V p-p. The filter barely helps |
| 31.4 kHz | 1-2 | 2.5 V with a small triangle ripple, about 0.27 V p-p |
| 31.4 kHz | 2-3 | 2.5 V with about 7 mV p-p ripple, hard to see without averaging |

Now send digits to change the duty cycle. The 2 stage output should follow at about
duty x 5 V (digit 9 gives 252 of 255, about 4.94 V) and settle within about 1 ms of each change.

A multimeter on DC volts also reads the average voltage correctly. Its AC range is usually not
reliable at 31.4 kHz, so use the scope for the ripple.

## If something looks wrong

| Symptom | Likely cause |
|---|---|
| Corner far too low (for example 60 Hz) | 1 uF (105) fitted instead of 100 nF (104), or 150k instead of 15k |
| Corner far too high | 10 nF and 100 nF swapped between C1 and C2 |
| Output lower than input at DC | load on J2 too heavy, or a solder bridge to GND |
| No output on J2, but signal on J3 N1 and N2 | jumper missing |
| Same response on both jumper positions | jumper on the wrong pins, check with the 0 ohm test above |
| Lots of fuzz on the 2 stage trace at high frequency | probe ground lead too long, or scope at 1x; use 10x and a short ground spring |
