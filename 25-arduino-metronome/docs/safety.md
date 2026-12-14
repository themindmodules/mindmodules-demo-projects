# Safety and limits

This project runs from USB 5 V. Nothing in it touches mains voltage. If you power it from a USB
charger, use a certified one and do not open it.

## Power

- The whole circuit draws under 100 mA (estimated, see the design notes). Any USB port can supply
  that.
- Do not feed 5 V into the Nano's 5V pin while USB is also plugged in from a different source.
  Use one supply at a time.
- If you build the louder speaker option from the build guide, keep the speaker current near the
  115 mA worked out there. Smaller speaker resistors raise the current fast and can heat the
  transistor and the resistor.

## Hearing

- A piezo is shrill at 2 kHz. Do not hold it next to your ear while testing.
- With the speaker option and headphones or an amplifier, start quiet. A metronome is listened to
  for a long time, and a hard click at high level adds up.

## Pins

- The piezo resistor (220 ohm) keeps the current spikes from the piezo's capacitance under the
  pin limit. Do not leave it out.
- Buttons go between a pin and GND, never to 5 V. A button to 5 V on a pin that the sketch ever
  drives low would short the supply through the pin.
- The TM1637 lines are only ever pulled low by the Nano. Do not add code that drives them high;
  the chip pulls DIO low during the acknowledge bit and the two would fight.
- A long footswitch cable picks up noise. The debounce handles short spikes. If the cable runs
  near mains wiring or lights and you see stray taps, add a 1 kohm resistor in series at D2 and a
  100 nF capacitor from D2 to GND.

## What can go wrong

| Fault | Result |
|---|---|
| Display unplugged or broken | Metronome keeps working; the start message warns about it |
| EEPROM record damaged | CRC fails, defaults are used |
| Button stuck pressed | That button stops responding; the others still work |
| Clock source off | Tempo off by the same fraction; measure and correct with `c` |
| Piezo shorted | 23 mA through the 220 ohm resistor during clicks; nothing is damaged |
