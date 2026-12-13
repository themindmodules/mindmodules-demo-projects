# STM32 UART DMA Ring Buffer with Idle Line Detection

A receive path for UART frames of any length that never blocks and never stops the DMA. USART1 on an
STM32F411 (Nucleo-F411RE) receives into a 256 byte circular DMA buffer. The half transfer, full
transfer and idle line events copy new bytes into a 1 KB FIFO, and the main loop feeds them to a
frame parser with a CRC. A short command set (ping, echo, LED, statistics) lets a PC script check the
link, and a CSV line on the ST-LINK port shows every counter once a second.

> **Status:** reference design. `firmware/App` compiles clean for Cortex-M4F with
> `-Wall -Wextra -Werror -Wshadow -Wconversion` (see `firmware/test/check_build.sh`).
> `tools/uart_model.py` was run: it drives Python copies of the ring and the parser with a byte stream
> with exact UART timing and the same events the HAL gives. The ring passed a random test of 2000 streams
> (5 million bytes) and the 60 s traffic runs in `docs/architecture.md` accepted no damaged frame.
> The model also found a false gap timeout in the first version, which is fixed in both the firmware
> and the model. The expected values in `firmware/test/test_rx.c` come from the model, but the C test
> itself was **not run**, because no PC C compiler was available here. `tools/send_frames.py` was only
> run in `--dry` mode. The firmware has **not** been run on a board and the link has not been measured.
> `docs/test-plan.md` is the bring-up checklist.

## What you get

| Path | Contents |
|---|---|
| `firmware/App/rxring.c`, `rxring.h` | Pure C, no HAL: DMA position tracking with wrap, lock free FIFO, statistics |
| `firmware/App/frame.c`, `frame.h` | Pure C, no HAL: CRC-16/CCITT-FALSE, byte by byte frame parser with resync, frame encoder |
| `firmware/App/app.c`, `app.h` | HAL glue: starts the reception, the two callbacks, error restart, gap timeout, commands, CSV report |
| `firmware/test/test_rx.c` | Expected results for the pure C functions |
| `firmware/test/check_build.sh` | Compile check with `arm-none-eabi-gcc` and a stub HAL header |
| `tools/uart_model.py` | Traffic simulation, ring test, timing table, test vectors |
| `tools/send_frames.py` | PC side: single commands, stop and wait soak, stream soak |
| `docs/cubemx-config.md` | Exact CubeMX settings: clocks, USART1 with circular DMA, USART2, baud rate error table |
| `docs/architecture.md` | Receive path, timing budget, parser, error recovery, model results, limits |
| `docs/protocol.md` | Frame layout, commands, example frames |
| `docs/test-plan.md` | Step by step bring-up and what pass looks like |
| `docs/bom.csv` | Parts list |
| `hardware/wiring.svg` | Wiring diagram |

## How it works

```
USART1 RX -> DMA circular dma[256] --(half / full / idle event)--> fifo[1024] --(main loop)--> parser -> command
                  never stops           interrupt copies only          plain byte stream      CRC checked
```

- **Variable length without guessing.** The idle line event fires one character time after the sender
  stops, so a 6 byte frame is seen as soon as it ends. Half and full transfer events cover long streams.
- **No lost bytes while busy.** The DMA keeps running all the time. The interrupt only copies, so the
  main loop can be away for up to 89 ms at 115200 baud with the line fully loaded.
- **Garbage in, nothing out.** The parser hunts for `A5 5A`, rejects impossible lengths at once, checks
  a CRC-16, and drops a partial frame after 5 ms of silence.
- **Recovers by itself.** In DMA mode the HAL stops reception on any UART error, which happens every time
  the adapter is plugged in. The firmware saves what arrived and restarts the DMA on the next poll.

In the model, back to back traffic at 921600 baud with 1 percent damaged frames delivered 56316 of
56326 clean frames. The 10 it missed all came straight after a damaged frame or noise. Those are model
numbers. The test plan measures the real ones.

## Quick start

1. Create a CubeIDE or CubeMX project for the **NUCLEO-F411RE** and apply `docs/cubemx-config.md`.
2. Copy `firmware/App/*` into the project (for example `Core/Src` and `Core/Inc`).
3. In `main.c` call `app_init(&huart1, &huart2);` before the loop and `app_poll();` inside it.
4. Wire a 3.3 V USB serial adapter as in `hardware/wiring.svg`:

| Nucleo | Adapter |
|---|---|
| D2 (PA10, USART1_RX) | TXD |
| D8 (PA9, USART1_TX) | RXD |
| GND | GND |

5. Open the ST-LINK port at 115200 8N1 to see one CSV row per second:

```
t_s,bytes,events,frames,crc_err,len_err,aborted,skipped,dropped,uart_err,max_chunk,max_fill
42,18350,612,401,0,0,0,3,0,1,70,70
```

This row shows the format with values in the range the model predicts. It is not a recording from a board.

6. Talk to the board from the PC (needs `pip install pyserial`):

```sh
python tools/send_frames.py --port COM5 ping
python tools/send_frames.py --port COM5 led 1
python tools/send_frames.py --port COM5 stats
python tools/send_frames.py --port COM5 soak --count 5000 --split --junk
```

## Design notes

- 256 bytes of DMA buffer is enough for interrupt latency (half a buffer is 11 ms at 115200 and
  1.4 ms at 921600). The bigger FIFO is for main loop stalls, which are much longer.
- One writer, one reader: the interrupt only moves `head`, the main loop only moves `tail`. No interrupt
  is ever disabled.
- The gap timeout looks at both the FIFO and the DMA counter. The counter alone can come back to the
  same value one whole buffer later, which caused false timeouts in the model. `architecture.md` explains it.
- Replies are blocking `HAL_UART_Transmit` calls to keep the code short. Under a full duplex load this
  is the first thing to change to DMA.
- On an F7 or H7 with the data cache on, put the DMA buffer in non-cached RAM.

## Safety

Everything runs from USB at 5 V, and both boards use 3.3 V logic. Do not connect the adapter's VCC pin
to the Nucleo. Set the adapter to 3.3 V logic before wiring. Unplug both USB cables before changing wires.

## Check the build

```sh
cd firmware/test
sh check_build.sh      # needs arm-none-eabi-gcc on PATH
```

## Run the model

```sh
python tools/uart_model.py                                  # 60 s at 115200, gaps between frames
python tools/uart_model.py --baud 921600 --gap 0            # back to back frames
python tools/uart_model.py --baud 921600 --gap 0 --stall 10 # with a slow main loop
python tools/uart_model.py --ring-test                      # random test of the ring copy logic
python tools/uart_model.py --budget                         # timing table
python tools/uart_model.py --vectors                        # numbers used in test_rx.c
python tools/send_frames.py --dry                           # example frames in hex
```

## License

Personal and educational use for MindModules Inner Circle subscribers. See `LICENSE.md`.
