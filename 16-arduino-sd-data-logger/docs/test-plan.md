# Test plan

None of these steps have been done yet. This is the plan for the first build. Tick them off as you go.

## A. Before power

- [ ] C1 polarity: stripe to GND.
- [ ] D1 polarity: band towards C1 and VIN, not towards the jack.
- [ ] No short between J1 + and GND, and between 5V and GND (meter, nothing plugged in).
- [ ] R1 connects on the jack side of D1.

## B. Supply and sense, no Arduino code needed

- [ ] Plug in the adapter. VIN on the Nano is the adapter voltage minus 0.3 to 0.4 V.
- [ ] A3 reads adapter voltage x 0.175 (2.10 V at 12.0 V).
- [ ] 5V pin reads 4.9 to 5.1 V. Write the value into `VREF_MV`.

## C. Firmware basics on USB

- [ ] Upload with no adapter. Serial shows `vin_sense off (USB only)`, then `# new file LG0000.CSV`, then a line per second.
- [ ] LED gives a short blink every second.
- [ ] Connect A0 to 3.3V: `a0_mv` reads 3250 to 3350. Connect it to GND: under 10.
- [ ] Press the button: serial shows `# stopped, safe to remove the card`, LED solid.
- [ ] Pull the card, read it on a PC. `python tools/check_log.py <card>` reports 0 bad lines and no cut-off ending.
- [ ] Put the card back, press the button. A new file `LG0001.CSV` starts. `seq` keeps counting from where it was.
- [ ] Reset the Nano. The next file is `LG0002.CSV` and the header says `boot 2`.

## D. Card faults

- [ ] Start with no card. LED blinks fast and serial shows `# card not found` every 5 s.
- [ ] Insert a card. Within 5 s logging starts by itself.
- [ ] Pull the card while logging (do this with a spare card). Serial shows `# write failed, will retry`
      within one flush period. Put it back, logging resumes in a new file. The old file checks out up to
      its last flush, at most with a cut-off last line.

## E. Rotation and retention (shortened)

- [ ] Temporarily set `MAX_FILE_BYTES` to 2000 and `KEEP_FILES` to 5. Upload.
- [ ] A new file starts about every 55 lines (2000 / 36). No line is split across two files.
- [ ] After 7 files only the last 5 are on the card.
- [ ] The checker shows no sequence gaps across file changes.
- [ ] Put the settings back.

## F. Power fail (adapter connected)

- [ ] Boot with the adapter. Serial shows `vin_sense on`. `vin_mv` reads within 2 % of the adapter voltage.
- [ ] Disconnect USB (USB power would keep the Nano running and hide the test). Pull the barrel plug
      while logging. Check the card: the last file must pass the checker with at most a cut-off ending.
- [ ] Repeat 20 times. Count how many files end cleanly. Note the card brand in the results.
- [ ] Same 20 pulls with C1 removed, for comparison. You should see more damaged endings.
- [ ] Bench supply: lower it slowly from 12 V. Logging stops at 7.4 to 7.6 V (LED slow blink). Raise it:
      logging starts again about 2 s after passing 8.5 V, in a new file.
- [ ] Scope on VIN and the SD module CS while pulling the plug. Measure the time from the drop to the last
      CS activity, and from there to the 5 V rail leaving regulation. The second must be longer than the first.

## G. Long run

- [ ] Run for 24 h on the adapter. Expect about 3 files (about 7.7 h each) and about 3.1 MB.
- [ ] Checker: 0 bad lines, 0 gaps.
- [ ] `uptime_s` in the last line is within 1 % of 86400 (the Nano's resonator is not a precise clock).

## Results

| Date | Test | Card | Result | Notes |
|---|---|---|---|---|
| | | | | |
