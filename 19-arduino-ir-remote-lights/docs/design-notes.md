# Design notes

## 1. The NEC protocol

Most cheap remotes (the 21 key "Car MP3" remote, LED strip remotes, many TV and audio remotes) send NEC.
The remote flashes an IR LED at 38 kHz. A burst is called a mark, a gap is a space. The receiver module
filters the 38 kHz out and gives a clean logic signal: **low during a mark, high during a space**.

| Part | Mark | Space |
|---|---|---|
| Leader (new frame) | 9000 us | 4500 us |
| Leader (repeat frame) | 9000 us | 2250 us |
| Bit 0 | 562 us | 562 us |
| Bit 1 | 562 us | 1687 us |
| Stop | 562 us | (idle) |

A new frame carries 32 bits, sent least significant bit first:

| Byte | Content |
|---|---|
| 0 | Address |
| 1 | Inverted address, or the high byte of a 16 bit address ("extended NEC") |
| 2 | Command |
| 3 | Inverted command |

A standard frame always lasts 67.5 ms: each byte is followed by its inverse, so there are always
16 ones and 16 zeros. With a 16 bit address the length varies a little. While a key is held, the remote sends a short repeat frame (9 ms + 2.25 ms + 0.56 ms)
every 108 ms. The repeat frame carries no data; it only means "the same key is still down".

The decoder accepts a frame only if byte 3 is the inverse of byte 2. It accepts both 8 bit and 16 bit
addresses. The full 32 bit value is the key code, so two remotes with the same command but different
addresses are different keys.

## 2. Reading the receiver without a library

The receiver output goes to D2, which is INT0 on the ATmega328P. The interrupt fires on every edge and
does very little:

1. Read `micros()` and work out how long the period that just ended lasted.
2. Read the pin. If it is high now, the period that ended was a mark.
3. Pack length and mark flag into one 16 bit word (bit 15 = mark, bits 0 to 14 = microseconds, clipped at
   32767) and put it in a ring buffer.

The main loop takes words out of the ring buffer and feeds them to `NecDecoder::feed()`. All the timing
decisions happen outside the interrupt, so the interrupt stays short (a few microseconds) and the
decoder can be tested on a PC.

**Ring buffer size.** One frame is 67 periods. The loop normally empties the buffer within a
millisecond, but a long serial print can block for a few ms when the serial TX buffer is full. At 115200
baud the 64 byte TX buffer drains in about 5.6 ms, during which at most about 10 edges arrive (the
fastest NEC edge rate is one every 562 us). 128 entries is more than one whole frame, so even a loop
stall of a full frame time loses nothing. It costs 256 bytes of RAM. If an edge does get lost, the
`overflows` counter in the `s` status output goes up.

**micros() resolution.** On a 16 MHz Nano `micros()` counts in 4 us steps. The smallest window edge is
300 us, so this is not a concern.

## 3. The decoder state machine

| State | Waiting for | Accepted range | Next |
|---|---|---|---|
| IDLE | Leader mark | 7000 to 11000 us | LEADER_SPACE |
| LEADER_SPACE | Space | 3500 to 5500 us | BIT_MARK (new frame) |
| | | 1700 to 2800 us | REPEAT_STOP |
| BIT_MARK | Mark | 300 to 900 us | BIT_SPACE, or done after 32 bits |
| BIT_SPACE | Space | 300 to 900 us (0) or 1300 to 2100 us (1) | BIT_MARK |
| REPEAT_STOP | Mark | 300 to 900 us | report a repeat |

Why the windows are this wide:

- Receivers stretch marks and shorten spaces. The datasheet for a typical 38 kHz receiver allows the
  output pulse to be off by up to about 150 us. The checks feed frames with +150 us on every mark and
  -150 us on every space and they still decode.
- Remotes use a cheap ceramic resonator. The checks feed frames 8 % fast and 8 % slow.
- The gap between a 0 space (562 us) and a 1 space (1687 us) is large, so a split at 900 / 1300 us still
  leaves a clear dead band. A space of 1100 us is rejected instead of being guessed.

When something does not fit, the frame is dropped and the error counter goes up. One detail matters a
lot in practice: if the period that broke the frame is itself a 9 ms leader mark (a frame that was cut
off by a hand in the way, then a new one), the decoder starts the new frame from there instead of
waiting for the next one. Short glitches while idle (sunlight, a phone charger, fluorescent lamps) are
ignored without counting as errors.

## 4. Press, hold and repeat

`KeyTracker` turns frames and repeats into key events:

- A new frame is a **press**.
- A repeat frame within 160 ms of the last frame or repeat means the key is still down. After 350 ms it
  becomes a **hold** event, once per repeat (about every 108 ms).
- A repeat with no key down, or one that comes too late, is ignored. Otherwise a repeat that follows a
  missed frame could act on an old key.
- Some remotes resend the whole frame instead of repeat frames. A frame with the same code within 160 ms
  is treated as a hold, not a new press.

Only + and - act on hold. A held channel key does not make the lights flicker on and off.

Brightness ramp when + is held: 1 step at the press, nothing for 350 ms, then one step every 108 ms.
From level 1 to 16 that is 0.43 s + 13 x 0.108 s = about 1.9 s.

## 5. PWM, gamma and fades

| Channel | Pin | Timer | PWM frequency |
|---|---|---|---|
| 1 | D9 | Timer1 | 490 Hz |
| 2 | D10 | Timer1 | 490 Hz |
| 3 | D11 | Timer2 | 490 Hz |

D5 and D6 (Timer0, 980 Hz) are left free on purpose: Timer0 also runs `millis()` and `micros()`, and
keeping the LED pins off it means nobody is tempted to change its prescaler. 490 Hz is fine to the
eye. A phone camera may show bands at low levels; raising the Timer1 and Timer2 frequency is a later
improvement and is not done here.

The eye sees brightness roughly on a power law. Equal PWM steps look like big jumps at the bottom and no
change at the top. The 16 levels use `255 x (level / 16) ^ 2.2`, rounded, with level 1 at least 1:

```
1 3 6 12 20 29 41 55 72 91 112 135 161 190 221 255
```

The fade runs every 10 ms and moves one eighth of the remaining distance (at least 1 count). From 0 to
255 that takes 38 ticks, so 380 ms; from 0 to 55 (level 8) it takes 26 ticks. It never overshoots, which
the checks confirm for both directions.

## 6. MOSFET stage

Each channel is a low side switch: strip + to 12 V, strip - to the MOSFET drain, source to ground.

- **IRLZ44N** is a logic level part: its on resistance is specified at 5 V gate drive, 25 mohm maximum
  at 5 V (datasheet, at 25 C and high current). A plain IRFZ44N is specified at 10 V gate drive and is
  not a good choice here.
- At 1.5 A per channel: P = I^2 x R = 1.5^2 x 0.025 = 56 mW. Allow for R rising about 1.6 times when
  warm: about 90 mW. No heatsink needed. The TO-220 package can drop about 1.5 W in free air before it
  gets dangerously hot.
- **100 ohm gate resistor.** Limits the pin current while the gate charges (5 V / (100 + about 25 ohm pin
  resistance) = 40 mA peak, for well under a microsecond, so the average is tiny) and damps ringing on
  long gate wires.
- **10 kohm pull-down** on each gate keeps the strips off while the Nano is resetting or being
  programmed, when the pins float.
- Switching loss at 490 Hz is negligible: the gate charges in well under 10 us against a 2 ms period.

## 7. Power

- 12 V 3 A adapter. The 3 A fuse right after the jack protects the wiring if a strip shorts.
- The Nano takes 12 V on VIN through D1 (1N5819). D1 protects the Nano if the supply is connected
  backwards. VIN then sits at about 11.6 V. The Nano's 5 V regulator drops 6.6 V at about 30 mA, about
  0.2 W, which it handles without getting hot.
- The strips do not go through D1: at 3 A it would waste 1.2 W and get hot.
- The receiver gets its own 100 ohm + 4.7 uF filter from 5 V. The receiver has high gain at 38 kHz and
  the 490 Hz PWM current on the shared ground can otherwise show up as false edges.
- 470 uF on the 12 V side, close to the MOSFETs, gives the PWM current a short path.

## 8. EEPROM

The settings record is 40 bytes at address 0: magic, version, 3 levels, on bits, selected channel, 8 key
codes and a CRC-8. It is checked field by field on load, not just by CRC, and a blank or damaged record
means "use defaults".

Saving waits until there has been no change for 5 s, so holding + for two seconds is one save, not 18.
`EEPROM.update` only writes bytes that differ, so a brightness change writes one or two bytes, and the
key table is only rewritten after learn mode.

Wear estimate: the ATmega328P EEPROM is rated for 100,000 writes per byte. If the lights are adjusted 50
times a day and each adjustment rewrites the same byte, that byte lasts 100,000 / 50 = 2000 days, about
5.5 years. For heavier use, moving the record to a new address every few thousand saves would spread
the wear; that is not done here.

## 9. Memory use (estimate)

| Item | RAM |
|---|---|
| Ring buffer | 256 bytes |
| Key table + learn table | 64 bytes |
| Decoder, tracker, lights, button, timers | about 40 bytes |
| Serial RX and TX buffers | 128 bytes |
| Arduino core and stack | about 300 bytes |

About 800 of the 2048 bytes. The text strings use `F()` so they stay in flash. This is an estimate; the
real figure is printed by the Arduino IDE after compiling, which has not been done yet.
