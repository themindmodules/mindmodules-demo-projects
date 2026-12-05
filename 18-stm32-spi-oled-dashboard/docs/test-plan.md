# Test plan

None of this has been done yet. It is the checklist for the first time the firmware runs on a
board. Write the results in the table at the end.

Equipment: NUCLEO-F411RE, a 0.96 inch SSD1306 128 x 64 module with the 7 pin SPI header
(GND, VCC, D0, D1, RES, DC, CS), 7 jumper wires, a USB cable and a serial terminal at 115200 8N1.
Useful but optional: a logic analyser on SCK, MOSI, DC and CS.

## 1. Check the module before wiring

1. Look at the back of the module. Some 7 pin modules ship set for I2C and need a resistor moved
   to select 4 wire SPI. The silk screen shows which.
2. Check that VCC accepts 3.3 V. Most modules have a regulator and accept 3.3 V to 5 V.
   This project powers it from the Nucleo 3V3 pin, so the logic levels match.

## 2. Build and start

1. Build with the settings in `cubemx-config.md`. No warnings.
2. Open the terminal and reset the board. Expect the banner and the CSV header.
3. Within 1 s the panel shows the overview: inverted header with `DASH` and the uptime, a large
   temperature, VDDA on the right, `WAITING` until the first history point, and the graph box.
4. If the panel stays dark: check CS, DC and RES wiring first, then the SPI mode setting on the
   module. If it shows noise or a shifted image: the module may be an SH1106 (see `architecture.md`).

## 3. Values

| Check | Expect |
|---|---|
| VDDA | 3.2 to 3.35 V on a Nucleo powered from USB |
| Temperature | a few degrees above room temperature, rising slowly for the first minutes |
| Touch the MCU with a finger | temperature moves within a few seconds |
| Graph | one new point per second, newest on the right, fills the box after 126 s |
| LO / HI | follow the lowest and highest point in the graph |

## 4. Partial updates

1. Press B1. The statistics page appears. Press again, the overview comes back.
2. Hold B1. The page must change once, not repeat.
3. Read the CSV rows. On the overview, with the temperature steady, expect roughly:
   `frames` 20, `flushes` 5 to 10, `bytes` a few hundred per second, `last_bytes` mostly under 100.
4. Once a minute one row shows a flush of 1048 bytes. That is the planned full refresh.
5. `errors` must stay 0.
6. With a logic analyser: CS stays low for the whole flush, DC is low for exactly 3 bytes before
   each data run, and DC never changes while SCK is toggling.

## 5. Timing

1. Note `flush_us` for small flushes (one changing digit) and for the full refresh.
   Compare with the model: about 75 us and about 1400 us. A big difference means the DMA overhead
   estimate of 4 us per transfer is wrong. Write the real value here and update `XFER_OVERHEAD_US`
   in `tools/oled_model.py`.
2. Measure the render time: wrap `dash_render` in `app_poll` with two reads of `DWT->CYCCNT` and print
   the difference once a second. Divide by 100 for microseconds.
3. Try `GFX_MERGE_GAP` at 0, 6 and 20 and compare `bytes` and `flush_us`. Keep the best.

## 6. Robustness

1. Unplug the module VCC wire for a second and plug it back. The panel stays dark (it lost its
   init). Reset the board: it must come back. This design does not detect a missing panel.
2. Run for one hour. Uptime must keep counting and the screen must stay clean.

## Results

| Step | Date | Result | Notes |
|---|---|---|---|
| 2 Build and start | | | |
| 3 Values | | | |
| 4 Partial updates | | | |
| 5 Timing: flush_us small / full | | | |
| 5 Render time | | | |
| 6 Robustness | | | |
