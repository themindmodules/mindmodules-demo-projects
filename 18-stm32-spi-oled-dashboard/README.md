# STM32 SPI OLED Status Dashboard

A two page status screen on a 0.96 inch SSD1306 OLED (128 x 64), driven by an STM32F411
(Nucleo-F411RE) over SPI with DMA. The firmware redraws the whole screen into a RAM framebuffer
20 times a second, compares it with what the panel already shows, and sends only the bytes that
changed. The screen shows the chip temperature, the supply voltage, a two minute history graph and
live statistics about the SPI traffic. It needs no parts other than the board and the display.

> **Status:** reference design. `firmware/App` compiles clean for Cortex-M4F with
> `-Wall -Wextra -Werror -Wshadow -Wconversion` (see `firmware/test/check_build.sh`).
> `tools/oled_model.py` was run: it draws the screens with a Python copy of the drawing code and the
> same font table, simulates 10 minutes of updates (results in `docs/architecture.md`) and checks the
> partial update planner on 50000 random frames, all of which passed. The two screen images in
> `docs/img` come from that model, not from a photo of a panel. The expected values in
> `firmware/test/test_gfx.c` come from the model, but the C test itself was **not run**, because no
> PC C compiler was available here. The firmware has **not** been run on a board or a display.
> `docs/test-plan.md` is the bring-up checklist.

![Overview page, drawn by the model](docs/img/overview.png)

![SPI statistics page, drawn by the model](docs/img/stats.png)

## What you get

| Path | Contents |
|---|---|
| `firmware/App/gfx.c`, `gfx.h` | Pure C, no HAL: 1 bit framebuffer, pixels, lines, rectangles, text at any scale, bar, sparkline graph, and the partial update planner |
| `firmware/App/font5x7.h` | 5x7 font, generated from `tools/font5x7.py` |
| `firmware/App/dash.c`, `dash.h` | Pure C, no HAL: temperature and VDDA maths, filter, history ring, button debounce, number formatting, the two screens |
| `firmware/App/oled.c`, `oled.h` | SSD1306 driver: reset and init, then flushes as a chain of DMA transfers |
| `firmware/App/app.c`, `app.h` | HAL glue: scheduling, ADC with DMA, button, CSV report over USB serial |
| `firmware/test/test_gfx.c` | Expected results for the pure C functions |
| `firmware/test/check_build.sh` | Compile check with `arm-none-eabi-gcc` and a stub HAL |
| `tools/font5x7.py`, `tools/gen_font.py` | The font as readable pixel art, and the script that writes the C header |
| `tools/oled_model.py` | Screen previews, traffic simulation, planner test, test vectors |
| `docs/cubemx-config.md` | Exact CubeMX settings: clocks, SPI1 with DMA, GPIO, ADC1 with DMA, USART2 |
| `docs/architecture.md` | Framebuffer layout, planner, DMA chain, when DC may change, numbers, porting |
| `docs/test-plan.md` | Step by step bring-up and what pass looks like |
| `docs/bom.csv` | Parts list |
| `hardware/wiring.svg` | Wiring diagram |

## How it works

```
dash_render()  ->  frame (1 KB)  --gfx_plan()-->  spans + shown (1 KB)  --SPI1 DMA-->  SSD1306
  every 50 ms      draw it all     only bytes       what the panel      3 cmd bytes +
                   from scratch    that differ      holds               data per span
```

- **Draw everything, send the difference.** The screen code clears the frame and draws every item
  each time. No "did this change" logic anywhere. The planner finds the changed runs of bytes in
  each of the 8 pages and merges runs that are close together.
- **DMA chain.** Each span is two DMA transfers: 3 command bytes with DC low (page and column),
  then the data with DC high. The next transfer is started from the transfer complete callback.
  The CPU is free while the panel updates.
- **No tearing.** The DMA sends out of the `shown` buffer, which only changes between flushes.
  Drawing a new frame can never corrupt a transfer in progress.
- **Safety net.** If a DMA start fails the next flush resends everything, and a full refresh runs
  once a minute in any case.

In the model, 61 percent of frames need no transfer at all and the bus carries 2.3 percent of the
bytes that full redraws would need. Those are model numbers; the test plan measures the real ones.

## Quick start

1. Create a CubeIDE or CubeMX project for the **NUCLEO-F411RE** and apply `docs/cubemx-config.md`.
2. Copy `firmware/App/*` into the project (for example `Core/Src` and `Core/Inc`).
3. In `main.c` call `app_init(&hspi1, &hadc1, &huart2);` before the loop and `app_poll();` inside it.
4. Wire the display as in `hardware/wiring.svg`:

| Nucleo | Module |
|---|---|
| GND | GND |
| 3V3 | VCC |
| D13 (PA5) | D0 (SCK) |
| D11 (PA7) | D1 (MOSI) |
| D8 (PA9) | RES |
| D7 (PA8) | DC |
| D10 (PB6) | CS |

5. Press the blue B1 button to switch between the overview and the SPI statistics page.
6. Open a terminal at 115200 8N1 to see one CSV row per second:

```
t_s,temp_c,vdda_mv,frames,flushes,bytes,last_bytes,last_spans,flush_us,errors
42,29.6,3281,20,8,322,40,2,75,0
```

This row shows the expected format with values in the range the model predicts. It is not a recording from a board.

## Design notes

- The framebuffer uses the panel's own layout (8 pages, one byte is 8 vertical pixels), so a run of
  bytes in RAM goes to the panel as it is.
- Page addressing mode costs only 3 command bytes per span, which suits small scattered changes.
- Runs closer than 6 bytes are merged, because a new span costs more than sending the gap.
- SPI runs at 6.25 MHz, inside the 10 MHz limit of the SSD1306 datasheet. A full frame is 1048 bytes
  and takes about 1.4 ms.
- The DMA must be in normal mode. The HAL then waits for the SPI busy flag before the callback, so the
  last command byte has left the pin before DC goes high. `docs/architecture.md` explains why this matters.
- All maths is integer. Temperature is in 0.1 degC, corrected with the factory calibration values.
- The temperature is the chip's own sensor. It reads the silicon, a few degrees above room
  temperature, and is used here because it needs no wiring.
- The font is drawn as pixel art in `tools/font5x7.py`. Run `python tools/gen_font.py` after editing it.

## Safety

Everything runs from USB at 5 V, and the display runs from the 3.3 V pin of the board. Do not power the
module from anything else while it is wired to the Nucleo. Unplug USB before changing wires.

## Check the build

```sh
cd firmware/test
sh check_build.sh      # needs arm-none-eabi-gcc on PATH
```

## Run the model

```sh
python tools/oled_model.py              # 10 minute traffic simulation
python tools/oled_model.py --png        # also redraw docs/img/*.png
python tools/oled_model.py --plan-test  # random test of the planner
python tools/oled_model.py --vectors    # numbers used in test_gfx.c
python tools/gen_font.py --check        # font header matches the pixel art
```

## License

Personal and educational use for MindModules Inner Circle subscribers. See `LICENSE.md`.
