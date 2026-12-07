# Test plan

None of these steps have been done yet. This is the plan for the first build. Tick them off as you go.

## A. Before power

- [ ] All three MOSFETs are IRLZ44N (read the marking).
- [ ] D1 band towards the Nano VIN pin.
- [ ] Fuse fitted. No short between the 12 V rail and GND (meter, nothing plugged in).
- [ ] Each gate measures about 10 kohm to GND.
- [ ] Receiver pin order checked against its datasheet.

## B. Firmware on USB, no 12 V, no strips

- [ ] Upload. Serial shows `# IR light controller` and `# no valid settings, using default keys`.
- [ ] Each key on the remote prints one `key addr ... cmd ...` line. Note the codes.
- [ ] Hold a key for 3 s: only one `key` line is printed (the repeats are not printed).
- [ ] Send `s`: `errors 0  overflows 0` with nothing else going on.
- [ ] Send `r`, press a key, copy the line into a file. `python tools/nec_tool.py decode file.txt`
      gives the same address and command as the sketch.
- [ ] Measure how much the receiver stretches marks: average the `+` values of the 562 us bit marks in the
      raw line. Write it down. The decoder accepts 300 to 900 us.

## C. Outputs without strips

- [ ] Meter or scope on the D9 side of R2. Press 1: the PWM duty rises over about 0.3 s.
- [ ] Hold +: the duty steps up about 9 times a second after a short pause and stops at 100 %.
- [ ] Repeat for D10 (key 2) and D11 (key 3).
- [ ] During upload (press reset) the gates stay at 0 V.

## D. With strips on 12 V

- [ ] Plug in the adapter with USB unplugged. Nano starts, strips off.
- [ ] Each channel key switches only its own strip.
- [ ] Level 1 is just visible, level 16 is full. The steps look even.
- [ ] Play/pause switches all off, then all back on at their old levels.
- [ ] EQ: all full. 0: only channel 1, dim.
- [ ] Button short press does the same as play/pause.
- [ ] All three channels at full for 30 minutes. MOSFET tab temperature: write it down. Expect only a few
      degrees above room temperature at 1 A per channel.
- [ ] Current from the adapter at full on all channels is under the fuse rating with some margin.

## E. Learn mode

- [ ] Hold the button 2 s. LED blinks slowly, serial asks for `channel 1`.
- [ ] Press the same key twice for two steps: the second time it is refused.
- [ ] Teach all 8 keys from a different NEC remote. The new remote works, the old one does not.
- [ ] Start learn mode and wait 15 s: it times out, the old keys still work.
- [ ] Send `d`: the default keys work again.

## F. Settings across power cuts

- [ ] Set some levels, wait 6 s (serial shows `# saved`). Power cycle. Lights come back the same.
- [ ] Change a level and power cycle within 2 s. The previous saved state comes back (expected).
- [ ] Hold + for 3 s: only one `# saved` line, 5 s after letting go.

## G. Noise and range

- [ ] With all strips at level 4 (where PWM noise is worst), leave it for 10 minutes. `errors` should stay
      at or near 0 and no key should act by itself.
- [ ] Find the furthest distance that still works every time, straight on and at 45 degrees.
- [ ] Try under a fluorescent or LED room light and in sunlight from a window. Note the range.
