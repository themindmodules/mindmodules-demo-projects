# Frame protocol

## Layout

```
+------+------+-----+-----+----------------------+--------+--------+
| 0xA5 | 0x5A | LEN | CMD | payload, LEN bytes   | CRC hi | CRC lo |
+------+------+-----+-----+----------------------+--------+--------+
```

| Field | Size | Notes |
|---|---|---|
| Sync | 2 | `A5 5A`. With two bytes a false start in random data is 256 times rarer than with one. A false start is then caught by LEN or the CRC |
| LEN | 1 | Payload length, 0 to 64. Anything larger is rejected at once |
| CMD | 1 | Command. A reply uses the same value with bit 7 set |
| Payload | 0 to 64 | Data |
| CRC | 2 | CRC-16/CCITT-FALSE over LEN, CMD and the payload, high byte first |

CRC-16/CCITT-FALSE: polynomial 0x1021, initial value 0xFFFF, no input or output reflection, no final XOR.
The check value for the ASCII string `123456789` is `0x29B1`. `test_rx.c` checks this.

Smallest frame: 6 bytes. Largest: 70 bytes.

## Commands

| CMD | Name | Request payload | Reply CMD | Reply payload |
|---|---|---|---|---|
| 0x01 | PING | none | 0x81 | none |
| 0x02 | ECHO | 0 to 64 bytes | 0x82 | the same bytes |
| 0x03 | LED | 1 byte: 0 = off, other = on. Empty = just read | 0x83 | 1 byte, LED state now |
| 0x04 | STATS | none | 0x84 | 8 x uint32, little endian, see below |
| other | | | 0xFF (NAK) | 1 byte: the CMD that was not known |

STATS reply, in order: bytes received, receive events, good frames, CRC errors, LEN errors, partial
frames dropped by the gap timeout, bytes dropped because the FIFO was full, UART errors.

## Examples

From `python tools/uart_model.py --vectors` and `python tools/send_frames.py --dry`:

| Frame | Bytes |
|---|---|
| PING | `A5 5A 00 01 0D 2E` |
| LED on | `A5 5A 01 03 01 BE DE` |
| LED off | `A5 5A 01 03 00 AE FF` |
| STATS | `A5 5A 00 04 5D 8B` |
| ECHO "hi" | `A5 5A 02 02 68 69 78 C4` |

You can send these by hand from any terminal that sends hex (for example the "send hex" box in a
serial terminal program) to check the board before writing any PC code.

## Rules for the sender

- Send a frame in one go if you can. A pause inside a frame must stay below 5 ms, or the board drops
  the partial frame (`GAP_MS` in `app.c`).
- Wait for the reply before the next request, or allow for up to 1 KB in flight (the FIFO size).
- After a CRC error the board sends nothing. Use a timeout on the sender side and resend.

## Why not text commands

A text protocol (`LED 1\n`) is easier to type, and for a human at a terminal it is the better choice.
This project is about a machine to machine link: binary data in the payload, a length known up front,
and a CRC so a damaged frame is never acted on. The `--dry` output above shows how to test it by hand anyway.
