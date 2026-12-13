# Test plan

None of this has been done yet. It is the checklist for the first time the firmware runs on a
board. Write the results in the table at the end.

Equipment: NUCLEO-F411RE, a USB to serial adapter with **3.3 V** logic (CP2102, CH340 or FT232 module),
3 jumper wires, two USB cables, Python 3 with pyserial on the PC, and two serial terminals.
Useful but optional: a logic analyser on PA10 and one spare GPIO for timing.

## 1. Before wiring

1. Check the adapter's logic level. Many modules have a 3.3 V / 5 V jumper. Set it to 3.3 V.
   PA10 is 5 V tolerant, but the adapter's RX pin then sees only 3.3 V from PA9, and some 5 V adapters
   do not read that reliably.
2. Do not connect the adapter's VCC pin. Both boards are powered from their own USB cable.

## 2. Build and start

1. Build with the settings in `cubemx-config.md`. No warnings.
2. Wire as in `hardware/wiring.svg`: adapter TX to D2 (PA10), adapter RX to D8 (PA9), GND to GND.
3. Open the ST-LINK port at 115200. Reset the board. Expect the banner and the CSV header, then one row
   per second with all counters at 0 except `t_s`.

## 3. Single commands

| Command | Expect |
|---|---|
| `python tools/send_frames.py --port COMx ping` | `reply 0x81:` with no payload |
| `... led 1` | `reply 0x83: 01`, green LED LD2 on |
| `... led 0` | `reply 0x83: 00`, LD2 off |
| `... echo hello` | `reply 0x82: 68 65 6C 6C 6F` |
| `... stats` | 8 counters, `frames` counts up by one per command |

## 4. Soak tests

Run each for the given count. Write down the result line and the `stats` output after it.

| Run | Command | Pass |
|---|---|---|
| a | `soak --count 5000` | 5000 good, 0 wrong, 0 no reply |
| b | `soak --count 5000 --split` | same |
| c | `soak --count 5000 --junk` | same. `skipped` and maybe `aborted` count up |
| d | `soak --count 5000 --split --junk` | same |
| e | `soak --count 5000 --stream` | 5000 good. Frames go out back to back without waiting for replies |

In all five runs `dropped` and `crc_err` should stay at 0. A CRC error on a clean bench link means
a wiring or ground problem.

## 5. Errors and recovery

1. Pull the adapter's TX wire out and put it back several times while the soak runs. Expect some
   "no reply" lines, `uart_err` and maybe `crc_err` going up, and then good replies again without a reset.
2. Unplug the adapter's USB cable and plug it in again. Same: the board must recover by itself.
3. Send a frame with a wrong CRC by hand (change the last byte of a PING). Expect no reply and
   `crc_err` + 1.
4. Send `A5 5A 10` and nothing else. After about 5 ms `aborted` goes up by one. Then a normal PING must work.

## 6. Speed

1. Change the baud rate of USART1 to 921600 in CubeMX and pass `--baud 921600` to `send_frames.py`.
   Repeat soak runs d and e.
2. Check `max_chunk` in the CSV. It must never be above 128.
3. Optional: toggle a spare GPIO at the start and end of `HAL_UARTEx_RxEventCallback` and look at it with
   the logic analyser during a soak. Write down the longest pulse and the number of pulses per second.
   This replaces the 10 cycles per byte estimate in `architecture.md` with a real number.

## 7. Main loop stalls

The stop and wait soaks never have more than one frame in flight, so they cannot fill the FIFO.
Use the stream soak here.

1. Add `HAL_Delay(50);` inside the `if` that prints the CSV report in `app_poll`, at 115200.
   Run soak e. Expect no drops (`dropped` stays 0) and `max_fill` of several hundred bytes.
2. Change it to `HAL_Delay(120);`. 120 ms is longer than the 89 ms FIFO time at full line rate.
   Now `dropped` must go up, the CSV must still come every second, and the stream soak must show
   missing replies but no wrong ones. Remove the delay afterwards.

## Results

| Step | Date | Result | Notes |
|---|---|---|---|
| 2 Start | | | |
| 3 Commands | | | |
| 4a Soak | | | |
| 4b Split | | | |
| 4c Junk | | | |
| 4d Split + junk | | | |
| 5 Recovery | | | |
| 6 921600 | | | |
| 6 Interrupt time | | | |
| 7 Stalls | | | |
