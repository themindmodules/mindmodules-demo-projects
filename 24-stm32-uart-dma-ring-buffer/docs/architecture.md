# Architecture

## The problem

A UART receiver has to cope with three things at once:

1. Bytes arrive whenever the other side sends them, one every 86.8 us at 115200 baud.
2. Frames have different lengths, so you cannot ask the DMA for "the next N bytes".
3. The main loop is sometimes busy for many milliseconds (a blocking transmit, a flash write, a slow sensor).

The common first attempts each fail one of these. Receiving one byte per interrupt works but costs an
interrupt per byte. `HAL_UART_Receive_DMA` with a fixed length waits forever for a short frame.
Restarting the DMA after every frame loses the bytes that arrive while it is stopped.

## The receive path

```
USART1 RX --> DMA2 Stream 2, circular --> dma[256]
                                             |
              half transfer, full transfer,  |  rx_ring_on_event(pos)   (interrupt)
              idle line                      v
                                         fifo[1024]
                                             |
                                             |  rx_ring_read()          (main loop)
                                             v
                                      frame_parser_feed() --> handle_frame() --> reply on USART1
```

- **The DMA never stops.** It runs in circular mode over a 256 byte buffer and keeps writing whatever
  happens in software. Only a UART error stops it (see below).
- **Three events tell us where the DMA is.** `HAL_UARTEx_ReceiveToIdle_DMA` enables the half transfer
  and transfer complete interrupts of the DMA and the idle line interrupt of the USART. All three end up
  in `HAL_UARTEx_RxEventCallback(huart, size)`, where `size` is the DMA write position in the buffer.
  Half and full transfer guarantee an event at least every 128 bytes, even in a continuous stream.
  Idle line gives an event one character time after the sender stops, so a short frame is seen at once.
- **The interrupt copies, the main loop parses.** `rx_ring_on_event` copies the new bytes (from the
  last position to the new one, in two parts if the DMA wrapped) into a 1024 byte FIFO. That is all the
  interrupt does. The parser runs in the main loop and can take its time.
- **One writer, one reader, no locks.** Only the interrupt writes `head`, only the main loop writes `tail`.
  Both are 32 bit free running counters, so `head - tail` is the fill level even after they wrap.
  The data is written before `head` moves, and read before `tail` moves. A compiler barrier keeps that order.
  On a Cortex-M4 (one core, no data cache) that is all that is needed.

### Why copy at all

You could parse straight out of the DMA buffer. The copy buys two things. The DMA buffer can stay small
(it only has to cover the interrupt latency), while the FIFO covers the much longer main loop stalls.
And the parser sees a plain byte stream without any wrap logic of its own.

## Timing budget

`python tools/uart_model.py --budget`:

| Baud | Byte time | Half buffer (128 B) | FIFO (1024 B) | Bytes per second |
|---|---|---|---|---|
| 9600 | 1041.67 us | 133.33 ms | 1066.7 ms | 960 |
| 115200 | 86.81 us | 11.11 ms | 88.9 ms | 11520 |
| 460800 | 21.70 us | 2.78 ms | 22.2 ms | 46080 |
| 921600 | 10.85 us | 1.39 ms | 11.1 ms | 92160 |

- **Interrupt latency limit = half buffer time.** After a half transfer event the DMA fills the other
  half, then wraps and starts writing over the first half. The callback must have copied the first half
  by then. At 921600 baud that is 1.39 ms, at 115200 it is 11.1 ms. Any normal interrupt latency is far
  below this.
- **Main loop stall limit = FIFO time, at full line rate.** With the line 100 percent busy the main loop
  can be away for about 89 ms at 115200 or 11 ms at 921600 before bytes are dropped. With gaps between
  frames the limit is longer.
- **Interrupt load.** A continuous stream gives 2 events per 256 bytes, plus one idle event per burst.
  At 921600 baud that is at most 720 events a second from half and full transfer. Each event copies at
  most 128 bytes. A rough estimate of 10 cycles per byte gives about 0.9 ms of CPU time per second at
  100 MHz for a fully loaded 921600 baud line, under 1 percent. This is an estimate, not a measurement.
  `docs/test-plan.md` step 6 measures it.
- **RAM.** 256 B DMA buffer, 1024 B FIFO, about 90 B of parser state. `check_build.sh` reports 1510 B of
  `.bss` for `app.o`, which holds all of it.

## The frame and the parser

See `protocol.md` for the byte layout. The parser is a 7 state machine fed one byte at a time.

- **Resync.** In the hunt states it looks for `A5 5A`. `A5 A5 5A` is handled: the second `A5` is taken
  as the start.
- **LEN check.** A length above 64 is impossible, so the parser drops back to hunting at once instead of
  waiting for up to 255 bytes.
- **CRC.** CRC-16/CCITT-FALSE over LEN, CMD and the payload. It catches every 1 and 2 bit error and every
  burst up to 16 bits in these short frames.
- **Gap timeout.** If a frame stops in the middle (the sender was reset, a byte was lost), the parser
  would otherwise eat the start of the next frame as payload. `app_poll` drops a partial frame when no byte
  has arrived for 5 ms. Two things count as "a byte arrived": the FIFO gave the main loop new bytes, or
  the DMA counter moved since the last poll. The counter catches bytes that no interrupt has reported yet.
  The counter alone is not enough. After a long blocking reply it can be back at the same value exactly
  one buffer later, and the loop would think the line was quiet. That was found in the model (see below)
  and fixed: a full buffer always passes the half and full transfer events, so the FIFO had bytes in
  that case.

The 5 ms gap has to be longer than any pause the sender makes inside a frame. USB serial adapters send
in USB frames of 1 ms (full speed), so a frame can be split with a pause of 1 to 2 ms. 5 ms leaves room.
If your sender pauses longer inside a frame, raise `GAP_MS` in `app.c`.

## UART errors

In DMA mode the HAL treats any receive error (overrun, framing, noise, parity) as fatal. It stops the
DMA, then calls `HAL_UART_ErrorCallback`. A framing error happens every time the adapter is plugged in
or the PC opens the port, so this path matters. The callback only sets a flag. The next `app_poll`:

1. reads the DMA counter and copies the bytes that arrived before the error,
2. tells the ring the DMA restarts at position 0,
3. calls `HAL_UARTEx_ReceiveToIdle_DMA` again.

Bytes that arrive between the error and the restart are lost. The parser and the CRC deal with the
damaged frame.

## Results from the model

`tools/uart_model.py` copies `rxring.c` and `frame.c` into Python and drives them with a byte stream with
exact UART timing. It produces the same events as the HAL: half transfer at position 128, full transfer
at 256, idle one character time after the last byte. The main loop runs every 50 us plus the time of
its blocking echo replies and a 1 s CSV line. Traffic: ECHO frames with 2 to 64 byte payloads and a
sequence number, 20 percent of frames split with a 0.2 to 3 ms pause, 1 percent with one flipped bit,
noise bursts before 3 percent of frames, and a UART error at a random time about every 10 s.

`python tools/uart_model.py --ring-test`: 2000 random streams, 5068096 bytes, with random event points
(but at most 255 bytes apart). The FIFO output equalled the input every time. 0 failures.

60 s runs, seed 1:

| Run | Clean frames | Received | Lost: overflow / after junk / other | Bad accepted | Max FIFO fill | Dropped bytes |
|---|---|---|---|---|---|---|
| 115200, gaps 0 to 20 ms | 4189 | 4188 | 0 / 1 / 0 | 0 | 70 | 0 |
| 921600, gaps 0 to 20 ms | 5321 | 5320 | 0 / 1 / 0 | 0 | 163 | 0 |
| 115200, back to back | 14794 | 14788 | 0 / 6 / 0 | 0 | 218 | 0 |
| 921600, back to back | 56326 | 56316 | 0 / 10 / 0 | 0 | 632 | 0 |
| 115200, back to back, 50 ms stall every 0.5 s | 14780 | 14775 | 0 / 5 / 0 | 0 | 768 | 0 |
| 921600, back to back, 10 ms stall every 0.5 s | 56322 | 56292 | 17 / 13 / 0 | 0 | 1024 | 562 |
| 115200, back to back, 100 ms stall every 0.5 s | 14739 | 13939 | 730 / 70 / 0 | 0 | 1024 | 25225 |

How to read it:

- "Clean" frames had no flipped bit and lost no byte to a UART error.
- "After junk" means the clean frame came straight after a damaged frame, noise or another lost frame.
  The parser was still inside the junk when the good frame started. With back to back frames there is no
  5 ms gap to reset it. This is the cost of a simple byte by byte parser, see "Limits".
- No damaged frame was ever accepted, and frames always came out in order.
- Without extra stalls nothing was dropped, even with a back to back stream at 921600.
- The 10 ms stall at 921600 overflowed although 10 ms is less than the 11.1 ms FIFO time. The reason is
  the blocking echo: with back to back frames, sending the replies takes as long as receiving the
  requests, so the main loop never gets ahead and the stall adds on top of a FIFO that is already part
  full. This is a limit of blocking replies under full load, not of the receive path.
- The 100 ms stall at 115200 is longer than the 89 ms FIFO time and loses frames as expected.

Before the gap timeout fix described above, the 50 ms stall run showed 5 clean frames lost for no
visible reason. The model traced them to the counter coming back to the same value. After the fix all
losses have a known cause.

## Limits

- Exactly 256 bytes between two events would look like 0 new bytes. Half and full transfer make this
  impossible unless the interrupt is blocked for more than 128 byte times. `--ring-test` shows the case.
- After a damaged frame the parser restarts after the bad frame, not one byte after its start. If the
  damage was in LEN, the following frame can be swallowed too. A parser that keeps the raw bytes and
  rescans from the byte after the `A5` would recover more, at the cost of a second buffer.
- Replies are blocking. Under a full duplex load at the same baud rate, use `HAL_UART_Transmit_DMA` with
  its own queue so the main loop does not wait for the line.

## Porting

- `rxring.c` and `frame.c` have no HAL calls. They only need `<stdint.h>` and `<string.h>`.
- The only link to the hardware is in `app.c`: the start call, the two callbacks and `__HAL_DMA_GET_COUNTER`.
- With more than one UART, give each its own `rx_ring_t` and pick it by handle in the callback.
