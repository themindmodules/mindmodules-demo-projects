"""PC side of the link: sends frames to the board over a USB serial adapter and checks the replies.

  python tools/send_frames.py --dry                    print the frames, open no port
  python tools/send_frames.py --port COM5 ping
  python tools/send_frames.py --port COM5 led 1
  python tools/send_frames.py --port COM5 stats
  python tools/send_frames.py --port COM5 soak --count 2000
  python tools/send_frames.py --port COM5 soak --count 2000 --split --junk
  python tools/send_frames.py --port COM5 soak --count 2000 --stream

The soak test sends ECHO frames with a sequence number and random data, then checks
that every reply comes back with the same payload. --split sends each frame in two
writes with a short pause, --junk puts random bytes between frames.
--stream sends all frames back to back without waiting for replies, which is the
load that fills the board's FIFO.
Needs pyserial (pip install pyserial) for everything except --dry.
"""
import argparse
import random
import struct
import sys
import time

from uart_model import Parser, encode

CMD_PING, CMD_ECHO, CMD_LED, CMD_STATS, CMD_NAK = 0x01, 0x02, 0x03, 0x04, 0xFF
STATS_NAMES = ["bytes", "events", "frames", "crc_err", "len_err", "aborted", "dropped", "uart_err"]


def hexs(b):
    return " ".join("%02X" % x for x in b)


def read_reply(port, parser, timeout=0.5):
    end = time.time() + timeout
    while time.time() < end:
        data = port.read(64)
        for b in data:
            fr = parser.feed(b)
            if fr is not None:
                return fr
    return None


def transact(port, parser, cmd, payload=b""):
    port.write(encode(cmd, payload))
    return read_reply(port, parser)


def soak_stream(port, count, seed):
    rnd = random.Random(seed)
    parser = Parser()
    sent = {}
    good = bad = 0
    t0 = time.time()

    def collect():
        nonlocal good, bad
        for b in port.read(port.in_waiting or 1):
            fr = parser.feed(b)
            if fr is None:
                continue
            seq = struct.unpack("<H", fr[1][:2])[0] if len(fr[1]) >= 2 else -1
            if fr[0] == (CMD_ECHO | 0x80) and sent.pop(seq, None) == fr[1]:
                good += 1
            else:
                bad += 1

    for seq in range(count):
        payload = struct.pack("<H", seq & 0xFFFF) + bytes(rnd.randrange(256) for _ in range(rnd.randint(0, 62)))
        sent[seq & 0xFFFF] = payload
        port.write(encode(CMD_ECHO, payload))
        collect()
    end = time.time() + 1.0
    while time.time() < end and sent:
        collect()
    dt = time.time() - t0
    print("stream: %d sent, %d good, %d wrong, %d no reply, %.1f s" % (count, good, bad, len(sent), dt))
    return 0 if good == count else 1


def soak(port, count, split, junk, seed):
    rnd = random.Random(seed)
    parser = Parser()
    good = bad = missing = 0
    t0 = time.time()
    for seq in range(count):
        payload = struct.pack("<H", seq & 0xFFFF) + bytes(rnd.randrange(256) for _ in range(rnd.randint(0, 62)))
        frame = encode(CMD_ECHO, payload)
        if junk and rnd.random() < 0.1:
            port.write(bytes(rnd.randrange(256) for _ in range(rnd.randint(1, 8))))
            time.sleep(0.010)    # longer than the 5 ms gap, so the board drops any partial frame
        if split:
            k = rnd.randrange(1, len(frame))
            port.write(frame[:k])
            port.flush()
            time.sleep(0.002)
            port.write(frame[k:])
        else:
            port.write(frame)
        fr = read_reply(port, parser)
        if fr is None:
            missing += 1
        elif fr[0] == (CMD_ECHO | 0x80) and fr[1] == payload:
            good += 1
        else:
            bad += 1
    dt = time.time() - t0
    print("soak: %d sent, %d good, %d wrong, %d no reply, %.1f s" % (count, good, bad, missing, dt))
    return 0 if good == count else 1


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--port")
    ap.add_argument("--baud", type=int, default=115200)
    ap.add_argument("--dry", action="store_true")
    ap.add_argument("--count", type=int, default=1000)
    ap.add_argument("--split", action="store_true")
    ap.add_argument("--junk", action="store_true")
    ap.add_argument("--stream", action="store_true")
    ap.add_argument("--seed", type=int, default=1)
    ap.add_argument("cmd", nargs="?", default="ping", choices=["ping", "led", "stats", "echo", "soak"])
    ap.add_argument("arg", nargs="?", default="1")
    a = ap.parse_args()

    if a.dry:
        print("PING   ", hexs(encode(CMD_PING)))
        print("LED 1  ", hexs(encode(CMD_LED, b"\x01")))
        print("LED 0  ", hexs(encode(CMD_LED, b"\x00")))
        print("STATS  ", hexs(encode(CMD_STATS)))
        print("ECHO hi", hexs(encode(CMD_ECHO, b"hi")))
        return 0
    if not a.port:
        ap.error("--port is needed unless --dry is given")

    import serial  # pyserial
    with serial.Serial(a.port, a.baud, timeout=0.02) as port:
        time.sleep(0.1)
        port.reset_input_buffer()
        if a.cmd == "soak" and a.stream:
            return soak_stream(port, a.count, a.seed)
        if a.cmd == "soak":
            return soak(port, a.count, a.split, a.junk, a.seed)
        parser = Parser()
        if a.cmd == "ping":
            fr = transact(port, parser, CMD_PING)
        elif a.cmd == "led":
            fr = transact(port, parser, CMD_LED, bytes([1 if a.arg != "0" else 0]))
        elif a.cmd == "echo":
            fr = transact(port, parser, CMD_ECHO, a.arg.encode()[:64])
        else:
            fr = transact(port, parser, CMD_STATS)
        if fr is None:
            print("no reply")
            return 1
        cmd, payload = fr
        if cmd == (CMD_STATS | 0x80) and len(payload) == 32:
            for name, v in zip(STATS_NAMES, struct.unpack("<8I", payload)):
                print("%-9s %d" % (name, v))
        else:
            print("reply 0x%02X: %s" % (cmd, hexs(payload)))
    return 0


if __name__ == "__main__":
    sys.exit(main())
