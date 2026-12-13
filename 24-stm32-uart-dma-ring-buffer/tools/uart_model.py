"""Python model of the receive path: circular DMA buffer, software FIFO, frame parser.

The classes below copy the logic of firmware/App/rxring.c and frame.c line by line.
The simulation feeds them a byte stream with exact UART timing and the same
interrupt events the HAL produces (half transfer, transfer complete, idle line).

  python tools/uart_model.py                     60 s of traffic at 115200 baud
  python tools/uart_model.py --baud 921600 --gap 0 --stall 10
  python tools/uart_model.py --ring-test         random test of the ring copy logic
  python tools/uart_model.py --budget            timing table for docs/architecture.md
  python tools/uart_model.py --vectors           numbers used in firmware/test/test_rx.c
"""
import argparse
import random

RX_DMA_SIZE = 256
RX_FIFO_SIZE = 1024
SYNC0, SYNC1 = 0xA5, 0x5A
MAX_PAYLOAD = 64
GAP_MS = 5


# ---- frame.c ----

def crc16_update(crc, b):
    crc ^= b << 8
    for _ in range(8):
        crc = ((crc << 1) ^ 0x1021) & 0xFFFF if crc & 0x8000 else (crc << 1) & 0xFFFF
    return crc


def crc16(data, crc=0xFFFF):
    for b in data:
        crc = crc16_update(crc, b)
    return crc


def encode(cmd, payload=b""):
    if len(payload) > MAX_PAYLOAD:
        raise ValueError("payload too long")
    body = bytes([len(payload), cmd]) + bytes(payload)
    c = crc16(body)
    return bytes([SYNC0, SYNC1]) + body + bytes([c >> 8, c & 0xFF])


class Parser:
    SYNC0, SYNC1, LEN, CMD, DATA, CRC_HI, CRC_LO = range(7)

    def __init__(self):
        self.state = self.SYNC0
        self.len = self.cmd = self.crc = self.crc_hi = 0
        self.buf = bytearray()
        self.ok = self.crc_err = self.len_err = self.aborted = self.skipped = 0

    def busy(self):
        return self.state != self.SYNC0

    def abort(self):
        if self.state == self.SYNC0:
            return 0
        self.aborted += 1
        self.state = self.SYNC0
        return 1

    def feed(self, b):
        s = self.state
        if s == self.SYNC0:
            if b == SYNC0:
                self.state = self.SYNC1
            else:
                self.skipped += 1
        elif s == self.SYNC1:
            if b == SYNC1:
                self.state = self.LEN
            elif b == SYNC0:
                self.skipped += 1
            else:
                self.skipped += 2
                self.state = self.SYNC0
        elif s == self.LEN:
            if b > MAX_PAYLOAD:
                self.len_err += 1
                self.state = self.SYNC0
            else:
                self.len = b
                self.crc = crc16_update(0xFFFF, b)
                self.state = self.CMD
        elif s == self.CMD:
            self.cmd = b
            self.crc = crc16_update(self.crc, b)
            self.buf = bytearray()
            self.state = self.DATA if self.len > 0 else self.CRC_HI
        elif s == self.DATA:
            self.buf.append(b)
            self.crc = crc16_update(self.crc, b)
            if len(self.buf) >= self.len:
                self.state = self.CRC_HI
        elif s == self.CRC_HI:
            self.crc_hi = b
            self.state = self.CRC_LO
        else:
            rx = (self.crc_hi << 8) | b
            self.state = self.SYNC0
            if rx != self.crc:
                self.crc_err += 1
            else:
                self.ok += 1
                return (self.cmd, bytes(self.buf))
        return None


# ---- rxring.c ----

class Ring:
    def __init__(self):
        self.dma = bytearray(RX_DMA_SIZE)
        self.last = 0
        self.fifo = bytearray(RX_FIFO_SIZE)
        self.head = self.tail = 0
        self.events = self.bytes_in = self.dropped = self.bad_pos = 0
        self.max_chunk = self.max_fill = 0
        self.offered = 0           # model only: bytes offered to the FIFO so far
        self.drop_ranges = []      # model only: [start, end) offsets of dropped bytes

    def _push(self, data):
        used = self.head - self.tail
        space = RX_FIFO_SIZE - used
        n = len(data)
        self.offered += n
        if n > space:
            self.dropped += n - space
            self.drop_ranges.append((self.offered - (n - space), self.offered))
            n = space
        for i in range(n):
            self.fifo[(self.head + i) & (RX_FIFO_SIZE - 1)] = data[i]
        self.head += n
        self.max_fill = max(self.max_fill, used + n)

    def on_event(self, pos):
        if pos > RX_DMA_SIZE:
            self.bad_pos += 1
            return 0
        self.events += 1
        last = self.last
        if pos == last:
            return 0
        if pos > last:
            n = pos - last
            self._push(self.dma[last:pos])
        else:
            n = RX_DMA_SIZE - last
            self._push(self.dma[last:])
            self._push(self.dma[:pos])
            n += pos
        self.last = 0 if pos == RX_DMA_SIZE else pos
        self.bytes_in += n
        self.max_chunk = max(self.max_chunk, n)
        return n

    def count(self):
        return self.head - self.tail

    def read(self, maxn):
        n = min(self.head - self.tail, maxn)
        out = bytes(self.fifo[(self.tail + i) & (RX_FIFO_SIZE - 1)] for i in range(n))
        self.tail += n
        return out


# ---- traffic simulation ----

def build_traffic(rnd, baud, seconds, flip_rate, noise_rate, split_rate, err_every, gap_ms):
    """Returns the byte timeline and the list of frames that were sent."""
    char_t = 10.0 / baud
    arrivals = []          # (time the stop bit ends, byte, frame index or -1)
    frames = []
    t = 0.010
    seq = 0
    while t < seconds:
        if rnd.random() < noise_rate:
            for _ in range(rnd.randint(1, 8)):
                t += char_t
                arrivals.append((t, rnd.randrange(256), -1))
            t += rnd.uniform(0.001, 0.020)
        plen = rnd.randint(2, MAX_PAYLOAD)
        payload = bytes([seq & 0xFF, seq >> 8]) + bytes(rnd.randrange(256) for _ in range(plen - 2))
        data = bytearray(encode(0x02, payload))
        flipped = rnd.random() < flip_rate
        if flipped:
            k = rnd.randrange(len(data))
            data[k] ^= 1 << rnd.randrange(8)
        split_at = rnd.randrange(1, len(data)) if rnd.random() < split_rate else -1
        idx = len(frames)
        frames.append({"seq": seq, "payload": payload, "flipped": flipped, "lost_bytes": 0,
                       "first": len(arrivals), "last": len(arrivals) + len(data) - 1})
        for k, b in enumerate(data):
            if k == split_at:
                t += rnd.uniform(0.0002, 0.003)   # the USB adapter splits the frame
            t += char_t
            arrivals.append((t, b, idx))
        seq = (seq + 1) & 0xFFFF
        t += rnd.uniform(0.0, gap_ms / 1000.0)
    errors = []
    if err_every > 0:
        e = rnd.uniform(0.5, err_every)
        while e < seconds:
            errors.append(e)
            e += rnd.uniform(0.5 * err_every, 1.5 * err_every)
    return arrivals, frames, errors


def simulate(baud=115200, seconds=60.0, stall_ms=0.0, seed=1, flip_rate=0.01, noise_rate=0.03,
             split_rate=0.2, err_every=10.0, loop_us=50.0, gap_ms=20.0, quiet=False):
    rnd = random.Random(seed)
    char_t = 10.0 / baud
    log_char_t = 10.0 / 115200
    arrivals, frames, errors = build_traffic(rnd, baud, seconds, flip_rate, noise_rate, split_rate, err_every, gap_ms)

    # Interrupt side timeline: bytes, idle line events and UART errors, in time order.
    events = []
    for i, (t, b, fi) in enumerate(arrivals):
        events.append((t, 0, i))
        nxt = arrivals[i + 1][0] if i + 1 < len(arrivals) else t + 1.0
        if nxt - t > char_t * 1.01:
            events.append((t + char_t, 1, i))        # idle after one character time
    for e in errors:
        events.append((e, 2, -1))
    events.sort()

    ring, parser = Ring(), Parser()
    pos = 0
    running = True
    need_restart = False
    uart_errors = restarts = lost_stopped = 0
    received = []
    dma_order = []         # arrival index of every byte the DMA stored, in order
    ev_i = 0
    now = 0.0
    seen_pos, activity = 0, 0.0
    next_report = 1.0
    next_stall = 0.5
    end = seconds + 0.1

    while now < end:
        # everything the interrupts did up to now
        while ev_i < len(events) and events[ev_i][0] <= now:
            _, kind, i = events[ev_i]
            ev_i += 1
            if kind == 2:
                if running:
                    uart_errors += 1
                    running = False          # the HAL aborts the DMA reception
                    need_restart = True
                continue
            if not running:
                if kind == 0:
                    lost_stopped += 1
                    fi = arrivals[i][2]
                    if fi >= 0:
                        frames[fi]["lost_bytes"] += 1
                continue
            if kind == 0:
                dma_order.append(i)
                ring.dma[pos] = arrivals[i][1]
                pos += 1
                if pos == RX_DMA_SIZE // 2:
                    ring.on_event(pos)
                elif pos == RX_DMA_SIZE:
                    ring.on_event(pos)
                    pos = 0
            else:
                ring.on_event(pos)

        # main loop pass, same order as app_poll
        cost = 0.0
        if need_restart:
            need_restart = False
            ring.on_event(pos)
            ring.last = 0
            pos = 0
            seen_pos = 0
            running = True
            restarts += 1
        got = 0
        while True:
            chunk = ring.read(64)
            if not chunk:
                break
            got += len(chunk)
            for b in chunk:
                fr = parser.feed(b)
                if fr is not None:
                    received.append((now, fr))
                    cost += (len(fr[1]) + 6) * char_t      # blocking echo reply on USART1
        t_check = now + cost                                # HAL_GetTick() after the drain
        if got > 0 or pos != seen_pos:
            seen_pos = pos
            activity = t_check
        elif parser.busy() and ring.count() == 0 and (t_check - activity) * 1000.0 > GAP_MS:
            parser.abort()
        if now >= next_report:
            next_report += 1.0
            cost += 80 * log_char_t                         # CSV line on USART2, blocking
        if stall_ms > 0 and now >= next_stall:
            next_stall += 0.5
            cost += stall_ms / 1000.0                       # some other slow task
        now += loop_us * 1e-6 + cost

    # ---- check the result ----
    for a0, a1 in ring.drop_ranges:
        for k in range(a0, a1):
            fi = arrivals[dma_order[k]][2]
            if fi >= 0:
                frames[fi]["fifo_drop"] = True
    sent_clean = [f for f in frames if not f["flipped"] and f["lost_bytes"] == 0]
    by_payload = {}
    for f in frames:
        by_payload.setdefault(f["payload"], []).append(f)
    got = set()
    false_accept = 0
    for _, (cmd, payload) in received:
        match = [f for f in by_payload.get(payload, []) if not f["flipped"] and f["lost_bytes"] == 0]
        if cmd != 0x02 or not match:
            false_accept += 1
        else:
            got.add(id(match[0]))
    seqs = [p[0] | (p[1] << 8) for _, (c, p) in received if len(p) >= 2]
    order_ok = all(seqs[i] < seqs[i + 1] for i in range(len(seqs) - 1))
    lost = [f for f in sent_clean if id(f) not in got]

    # Why was each clean frame lost?
    #   overflow: some of its bytes were dropped because the FIFO was full
    #   after junk: it came right after a damaged frame, noise, or another lost frame,
    #               so the parser was still busy with the junk when it started
    lost_ids = set(id(f) for f in lost)
    overflow = 0
    junk_before = 0
    for f in lost:
        if f.get("fifo_drop"):
            overflow += 1
            continue
        j = f["first"] - 1
        if j >= 0:
            fi = arrivals[j][2]
            if fi < 0 or frames[fi]["flipped"] or frames[fi]["lost_bytes"] > 0 or id(frames[fi]) in lost_ids \
                    or frames[fi].get("fifo_drop"):
                junk_before += 1
    res = {
        "baud": baud, "seconds": seconds, "stall_ms": stall_ms, "gap_ms": gap_ms,
        "frames": len(frames), "clean": len(sent_clean),
        "flipped": sum(f["flipped"] for f in frames),
        "hit_by_error": sum(1 for f in frames if f["lost_bytes"] > 0),
        "received": len(received), "clean_received": len(sent_clean) - len(lost),
        "lost": len(lost), "lost_overflow": overflow, "lost_after_junk": junk_before,
        "lost_other": len(lost) - junk_before - overflow,
        "false_accept": false_accept, "order_ok": order_ok,
        "uart_errors": uart_errors, "restarts": restarts, "lost_while_stopped": lost_stopped,
        "parser": (parser.ok, parser.crc_err, parser.len_err, parser.aborted, parser.skipped),
        "ring": (ring.events, ring.bytes_in, ring.max_chunk, ring.max_fill, ring.dropped),
    }
    if not quiet:
        print_result(res)
    return res


def print_result(r):
    print("baud %d, %.0f s simulated, frame gaps 0 to %.0f ms, extra main loop stall %.0f ms every 0.5 s"
          % (r["baud"], r["seconds"], r["gap_ms"], r["stall_ms"]))
    print("  frames sent              %6d" % r["frames"])
    print("    clean                  %6d" % r["clean"])
    print("    with one flipped bit   %6d" % r["flipped"])
    print("    hit by a UART error    %6d" % r["hit_by_error"])
    print("  clean frames received    %6d of %d" % (r["clean_received"], r["clean"]))
    print("  clean frames lost        %6d (FIFO overflow: %d, right after junk: %d, other: %d)"
          % (r["lost"], r["lost_overflow"], r["lost_after_junk"], r["lost_other"]))
    print("  bad frames accepted      %6d" % r["false_accept"])
    print("  received in order        %6s" % ("yes" if r["order_ok"] else "NO"))
    print("  UART errors / restarts   %6d / %d (bytes lost while stopped: %d)"
          % (r["uart_errors"], r["restarts"], r["lost_while_stopped"]))
    print("  parser ok/crc/len/abort/skip  %d / %d / %d / %d / %d" % r["parser"])
    print("  ring events/bytes/max_chunk/max_fill/dropped  %d / %d / %d / %d / %d" % r["ring"])


# ---- ring copy test ----

def ring_test(cases, seed):
    """Random byte streams and random event positions. The FIFO output must equal the input
    whenever events come at most RX_DMA_SIZE - 1 bytes apart (half transfer and transfer
    complete guarantee at most RX_DMA_SIZE / 2)."""
    rnd = random.Random(seed)
    fails = 0
    total = 0
    for _ in range(cases):
        ring = Ring()
        stream = bytes(rnd.randrange(256) for _ in range(rnd.randint(1, 5000)))
        out = bytearray()
        pos = 0
        since = 0
        for b in stream:
            ring.dma[pos] = b
            pos += 1
            since += 1
            fire = pos in (RX_DMA_SIZE // 2, RX_DMA_SIZE) or rnd.random() < 0.05 or since >= RX_DMA_SIZE - 1
            if fire:
                ring.on_event(pos)
                since = 0
            if pos == RX_DMA_SIZE:
                pos = 0
            if rnd.random() < 0.02 or ring.count() > RX_FIFO_SIZE - 300:
                out += ring.read(rnd.randint(1, 200))
        ring.on_event(pos)
        while ring.count():
            out += ring.read(64)
        total += len(stream)
        if bytes(out) != stream or ring.dropped:
            fails += 1
    print("ring test: %d random streams, %d bytes, %d failures" % (cases, total, fails))

    # the one case the design cannot see: exactly one full buffer between two events
    ring = Ring()
    for i in range(RX_DMA_SIZE):
        ring.dma[i] = i & 0xFF
    ring.on_event(10)
    n = ring.on_event(10)
    print("known limit: %d bytes between two events reads as %d new bytes" % (RX_DMA_SIZE, n))
    return fails


def budget():
    print("| Baud | Byte time | Half buffer (%d B) | FIFO (%d B) | Bytes per second |" % (RX_DMA_SIZE // 2, RX_FIFO_SIZE))
    print("|---|---|---|---|---|")
    for baud in (9600, 115200, 460800, 921600):
        bt = 10.0 / baud
        print("| %d | %.2f us | %.2f ms | %.1f ms | %d |"
              % (baud, bt * 1e6, bt * RX_DMA_SIZE / 2 * 1e3, bt * RX_FIFO_SIZE * 1e3, baud // 10))


def vectors():
    print("crc16(\"123456789\") = 0x%04X" % crc16(b"123456789"))
    for name, cmd, payload in [("PING", 0x01, b""), ("LED on", 0x03, b"\x01"),
                               ("ECHO 'hi'", 0x02, b"hi"), ("STATS", 0x04, b"")]:
        print("%-10s %s" % (name, " ".join("%02X" % b for b in encode(cmd, payload))))
    # ring vector used in test_rx.c: positions 100, 128, 256, 40 then 40 again
    ring = Ring()
    for i in range(RX_DMA_SIZE):
        ring.dma[i] = i & 0xFF
    ns = [ring.on_event(p) for p in (100, 128, 256, 40, 40)]
    print("ring events 100,128,256,40,40 -> new bytes", ns, "count", ring.count())
    ring2 = Ring()
    for i in range(RX_DMA_SIZE):
        ring2.dma[i] = i & 0xFF
    ring2.on_event(200)
    ring2.read(200)
    n = ring2.on_event(30)
    data = ring2.read(100)
    print("wrap: last 200, event 30 -> %d bytes, first %d last %d" % (n, data[0], data[-1]))


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--baud", type=int, default=115200)
    ap.add_argument("--seconds", type=float, default=60.0)
    ap.add_argument("--stall", type=float, default=0.0, help="extra main loop stall in ms, every 0.5 s")
    ap.add_argument("--gap", type=float, default=20.0, help="largest gap between frames in ms (0 = back to back)")
    ap.add_argument("--seed", type=int, default=1)
    ap.add_argument("--ring-test", action="store_true")
    ap.add_argument("--budget", action="store_true")
    ap.add_argument("--vectors", action="store_true")
    a = ap.parse_args()
    if a.ring_test:
        raise SystemExit(1 if ring_test(2000, a.seed) else 0)
    if a.budget:
        budget()
        return
    if a.vectors:
        vectors()
        return
    simulate(a.baud, a.seconds, a.stall, a.seed, gap_ms=a.gap)


if __name__ == "__main__":
    main()
