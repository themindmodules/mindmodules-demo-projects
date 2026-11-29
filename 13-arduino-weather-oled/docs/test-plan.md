# Test plan

None of these steps have been done yet. This is the plan for the first build. Tick them off as you go.

## A. Before power

- [ ] No short between 5V and GND (multimeter continuity, board unplugged).
- [ ] SDA goes to A4 and SCL to A5 on both modules. Not swapped.
- [ ] OLED pin order checked against its silkscreen.

## B. Bus check

- [ ] Run an I2C scanner sketch. Expect 0x44 (or 0x45) and 0x3C (or 0x3D). Nothing else.
- [ ] With the board powered, measure SDA and SCL to GND: both should idle high (3.3 V to 5 V depending on the modules).

## C. Firmware basics

- [ ] Upload. Serial shows the CSV header and a new line every 2 s (the `ms` column steps by 2000 to about 2100).
- [ ] OLED shows temperature and humidity within 2 s of power up.
- [ ] Short press cycles main, min/max, status, then back to main.
- [ ] Hold 2 s: serial prints `# min/max reset`, and releasing does not also change the page.
- [ ] Ten normal taps, about two per second, give ten page changes, none missed and none doubled.
      (Very fast taps under about 100 ms can be missed, see the button section of the design notes.)

## D. Accuracy

- [ ] Put the station next to a reference thermometer for 30 minutes, away from heat sources.
      Pass: within 0.5 C of the reference.
- [ ] Humidity: compare with a reference hygrometer, or do a salt test (sealed container with damp table salt
      settles near 75 %RH after several hours). Pass: within 3 %RH.
- [ ] Breathe gently on the sensor. Humidity should jump up within a few seconds and fall back within a minute.
- [ ] Hold the sensor between two fingers for 30 s. Temperature should rise and min/max should follow.

## E. Fault handling

- [ ] Pull the SHT31 SDA wire while running. Within 6 s the main page shows `SENSOR?`,
      serial shows `nan,nan` and `bad_reads` counts up.
- [ ] Plug it back. Normal readings return on the next sample, `bad_reads` stops increasing.
- [ ] Min/max did not change while the sensor was missing.
- [ ] Unplug the OLED and reset. Serial says `# OLED not found` and keeps logging.

## F. Trend

- [ ] After power up the arrows show `?`, and the status page counts trend slots 1 to 7.
- [ ] At about 60 minutes the slots read 7/7 and arrows appear.
- [ ] Steady room: both arrows show the flat bar for at least an hour.
- [ ] Move the station into a warmer or cooler room (at least 2 C different). Within an hour the temperature arrow
      turns up or down, and `dT/h` on the status page matches the change you see in the serial log.

## G. Long run

- [ ] Run for 24 hours with the Serial Monitor (or a logger) capturing the CSV. No resets, no stuck screen,
      `bad_reads` at or near 0.
- [ ] Optional: plot the CSV and check the trend arrow changes match the slope of the curve.

## Record

Write down the board type, module types, reference instruments and the results next to each line.
If a step fails, note what you saw before changing anything.
