# Architecture

## The idea in one paragraph

The firmware draws the whole screen from scratch into a RAM framebuffer every 50 ms. It never tries
to work out by hand what changed. Instead it compares the new frame with a second buffer that holds
exactly what the panel shows, and sends only the bytes that differ, over SPI with DMA. Drawing stays
simple (clear, draw everything, done) and the bus stays almost idle.

## Framebuffer layout

The SSD1306 has 1024 bytes of display RAM in 8 pages of 128 columns. Each byte is a vertical strip
of 8 pixels, bit 0 at the top. The framebuffer uses the same layout, so a run of bytes in RAM is a
run of bytes on the panel and can be sent without any repacking.

```
pixel (x, y)  ->  buf[(y / 8) * 128 + x], bit (y % 8)
```

Two buffers are kept, 1 KB each:

| Buffer | Who writes it | Who reads it |
|---|---|---|
| `frame` (app.c) | `dash_render`, every frame | `gfx_plan` |
| `shown` (oled.c) | `gfx_plan`, only while no flush runs | the SPI DMA |

## The planner (`gfx_plan`)

For each page it walks the 128 columns and finds runs of bytes where `frame` and `shown` differ.

- Two runs are merged when the gap between them is 6 bytes or less. A new span costs 3 command
  bytes plus two extra DMA transfers. At 6.25 MHz one byte takes 1.28 us, and one DMA start plus its
  interrupt is estimated at about 4 us, so a new span costs about 3 + 2 x 4 / 1.28 = 9 byte times.
  Sending a gap of up to 6 unchanged bytes is cheaper. The number is a compile time setting
  (`GFX_MERGE_GAP`) and is not critical.
- At most 4 spans per page. A fifth run is folded into the fourth span. This caps the span list at
  32 entries, so it is a fixed array.
- After a page is planned, the changed bytes are copied from `frame` into `shown`. From that point
  `shown` is what the panel will hold once the DMA is done, and the DMA sends straight out of it.
- If the caller's span array is full, planning stops. Bytes it did not reach are still different
  and go out in the next flush. Nothing is lost.

`tools/oled_model.py --plan-test` checks this logic on 50000 random frames (in a Python copy of the
code): after the spans are applied the panel copy always equals the frame, spans never overlap, and
the span limits hold. All 50000 frames passed.

## The DMA chain

One flush is a chain of transfers. `oled_flush` starts the first one, every later one is started
from `HAL_SPI_TxCpltCallback`:

```
CS low
for each span:
    DC low,  DMA 3 bytes:  0xB0 | page,  0x00 | (col & 15),  0x10 | (col >> 4)
    DC high, DMA len bytes from shown[page * 128 + x0]
CS high, store the flush time
```

Page addressing mode is used because it needs only 3 command bytes per span. Horizontal mode can send
a rectangle in one go, but changes on a dashboard are scattered (a digit here, a bar there), and one
rectangle around all of them would resend most of the screen.

### When can DC change

DC is sampled by the panel on the last bit of each byte. If DC went high while the last command byte
was still in the shift register, that byte would be taken as pixel data. The DMA complete event only
means the last byte was written into the SPI data register, not that it has left the pin.

The STM32F4 HAL handles this in normal DMA mode: its internal `SPI_DMATransmitCplt` waits for the BSY
flag to clear before it calls `HAL_SPI_TxCpltCallback`. So by the time `oled_spi_done` runs, the line
is idle and DC can change. That wait is inside the DMA interrupt and lasts at most one byte time
(1.28 us). This is why the DMA must not be set to circular mode. If you port this to a register level
driver, wait for `TXE = 1` and then `BSY = 0` before you touch DC.

### No tearing between drawing and sending

The DMA reads `shown`, and `shown` only changes inside `gfx_plan`, which only runs when no flush is
active. The application can draw into `frame` at any time without corrupting a transfer in progress.
`app_poll` still waits for the flush to finish before drawing, because a new frame could not be sent
before then anyway.

### Errors

If `HAL_SPI_Transmit_DMA` refuses to start, `shown` already claims bytes that never reached the panel.
The driver then sets a flag that makes the next flush resend the whole frame (`gfx_invalidate` turns
every byte of `shown` into the inverse of `frame`, so all of them differ). The CSV report counts these
events in the `errors` column. As a second safety net the whole frame is resent once a minute anyway,
in case noise on the wires flipped a pixel in the panel RAM.

## Numbers from the model

`tools/oled_model.py` runs the screen for 10 simulated minutes at 20 frames per second, with a
fake die temperature that warms from 26 to about 31 degC with ADC noise. Output of the run:

| Item | Value |
|---|---|
| Full frame | 1048 bytes (8 x (3 + 128)), about 1.41 ms |
| Frames with nothing to send | 7315 of 12000 (61.0 percent) |
| Bytes sent compared with a full redraw every frame | 2.3 percent (97.7 percent saved) |
| Bytes per flush | median 39, 95th percentile 242, max 1048 (the full refresh) |
| Bytes per second | mean 488, max 1368 (a full redraw at 20 fps would be 20960) |
| Flush time | median 74 us, max 1405 us |
| SPI busy | 0.09 percent of the time (2.8 percent with full redraws) |
| Statistics page, 20 s | 98.5 percent saved |

The DMA overhead per transfer (4 us) is an estimate, not a measurement. The test plan measures the
real flush time with the DWT cycle counter. The once per second spikes come from the history graph:
it scrolls left by one pixel every second, so most of the bottom three pages change at once.

## Timing and CPU

| Task | Period | Notes |
|---|---|---|
| Button sample | 10 ms | 3 sample integrator, so a press is seen after 30 ms of stable contact |
| ADC scan | 100 ms | 2 channels, 480 cycles each, read back by DMA |
| Draw and flush | 50 ms | skipped while a flush is still running |
| History, stats, CSV row | 1 s | the UART write is blocking, about 3 ms for a 35 character row |
| Full refresh | 60 s | resend all 1048 bytes |

Drawing works one pixel at a time (`gfx_fill` calls `gfx_pixel`), which is simple to follow but not
the fastest way. A full frame of this dashboard touches a few thousand pixels. The render time has
not been measured. Step 5 of the test plan measures it, and if it ever matters, `gfx_fill` can be
rewritten to work on whole bytes per page.

## Sensor maths

The die temperature comes from the internal sensor, corrected with the two factory calibration
points in system memory (30 degC and 110 degC, both taken at VDDA = 3.3 V):

```
ts_3v3  = ts_raw x VREFINT_CAL / vref_raw          reading scaled to VDDA = 3.3 V
temp    = 30 + (ts_3v3 - TS_CAL1) x 80 / (TS_CAL2 - TS_CAL1)
VDDA    = 3300 mV x VREFINT_CAL / vref_raw
```

All in integers, temperature in 0.1 degC. A first order filter (new = old + (x - old) / 8, at 10 Hz)
smooths the ADC noise. The sensor measures the silicon, not the room. Expect it to read a few
degrees above the air around the board. It is here as a live value that needs no extra parts, not as
a thermometer.

## Memory

From `check_build.sh` (`-Os`, Cortex-M4F): code about 5.1 KB for the four files, static RAM about
2.5 KB (two framebuffers, span list, history, statistics). The `lin[]` copy of the history in
`render_overview` adds 252 bytes of stack during a draw.

## Porting notes

- **SH1106 (many 1.3 inch modules):** 132 column RAM with the glass on columns 2 to 129. Build with
  `-DOLED_COL_OFFSET=2u`. The SH1106 only has page addressing, which is what this driver uses anyway.
  Its init sequence differs a little (no `0x20` and no `0x8D` charge pump command), check its datasheet.
- **128 x 32 panels:** set `GFX_H` to 32, multiplex `0x1F` and COM pins `0x02` in the init sequence,
  and move the dashboard layout.
- **I2C modules:** the framebuffer and planner stay the same. Each span becomes one I2C write with a
  control byte (0x00 for commands, 0x40 for data). At 400 kHz a full frame takes about 26 ms, so
  partial updates help even more there.
