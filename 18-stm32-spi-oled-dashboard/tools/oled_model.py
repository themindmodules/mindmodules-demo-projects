"""Model of the dashboard firmware: same font, same drawing rules, same partial update planner.

  python tools/oled_model.py              simulate 10 minutes, print traffic and timing numbers
  python tools/oled_model.py --png        also write docs/img/overview.png and docs/img/stats.png
  python tools/oled_model.py --plan-test  random test of the planner (50000 frames)
  python tools/oled_model.py --vectors    numbers used in firmware/test/test_gfx.c

Plain Python 3, no packages needed. The integer maths copies gfx.c and dash.c line by line,
so the previews show what the firmware should draw. It is still a copy: a difference between
this file and the C code would not be caught here.
"""
import math
import random
import struct
import sys
import zlib
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
import font5x7 as F  # noqa: E402

W, H, PAGES = 128, 64, 8
CMD_BYTES, MERGE_GAP, SPANS_PER_PAGE = 3, 6, 4
MAX_SPANS = PAGES * SPANS_PER_PAGE
FULL_FRAME = PAGES * (CMD_BYTES + W)
HIST = 126
INVALID = None

# SPI timing assumptions (see docs/architecture.md)
SPI_HZ = 100_000_000 // 16        # APB2 100 MHz, prescaler 16
BYTE_US = 8 * 1e6 / SPI_HZ
XFER_OVERHEAD_US = 4.0            # DMA start plus complete interrupt, per transfer, estimated


def cdiv(a, b):
    """C integer division (truncates toward zero)."""
    q = abs(a) // abs(b)
    return q if (a >= 0) == (b >= 0) else -q


def div_round(n, d):
    return cdiv(n + d // 2, d) if n >= 0 else -cdiv(-n + d // 2, d)


def floor_div(n, d):
    return n // d


# ---------------------------------------------------------------- framebuffer (gfx.c)
class FB:
    def __init__(self):
        self.buf = bytearray(W * PAGES)

    def clear(self):
        self.buf[:] = bytes(W * PAGES)

    def pixel(self, x, y, on=True):
        if 0 <= x < W and 0 <= y < H:
            i = (y >> 3) * W + x
            m = 1 << (y & 7)
            self.buf[i] = (self.buf[i] | m) if on else (self.buf[i] & ~m & 0xFF)

    def get(self, x, y):
        return 0 <= x < W and 0 <= y < H and bool((self.buf[(y >> 3) * W + x] >> (y & 7)) & 1)

    def fill(self, x, y, w, h, on=True):
        for yy in range(max(0, y), min(H, y + h)):
            for xx in range(max(0, x), min(W, x + w)):
                self.pixel(xx, yy, on)

    def rect(self, x, y, w, h, on=True):
        if w <= 0 or h <= 0:
            return
        self.fill(x, y, w, 1, on)
        self.fill(x, y + h - 1, w, 1, on)
        self.fill(x, y, 1, h, on)
        self.fill(x + w - 1, y, 1, h, on)

    def line(self, x0, y0, x1, y1, on=True):
        dx = abs(x1 - x0)
        dy = -abs(y1 - y0)
        sx = 1 if x0 < x1 else -1
        sy = 1 if y0 < y1 else -1
        err = dx + dy
        while True:
            self.pixel(x0, y0, on)
            if x0 == x1 and y0 == y1:
                break
            e2 = 2 * err
            if e2 >= dy:
                err += dy
                x0 += sx
            if e2 <= dx:
                err += dx
                y0 += sy

    def char(self, x, y, c, scale=1, on=True):
        cols = F.columns(c if F.FIRST <= ord(c.upper()) <= F.LAST else "?")
        for col in range(5):
            for row in range(7):
                if (cols[col] >> row) & 1:
                    self.fill(x + col * scale, y + row * scale, scale, scale, on)
        return x + 6 * scale

    def text(self, x, y, s, scale=1, on=True):
        for c in s:
            x = self.char(x, y, c, scale, on)
        return x

    def text_right(self, xr, y, s, scale=1, on=True):
        x = xr - text_width(s, scale) + 1
        self.text(x, y, s, scale, on)
        return x

    def bar(self, x, y, w, h, value, full):
        self.rect(x, y, w, h)
        if full <= 0 or w < 3 or h < 3:
            return
        value = max(0, min(full, value))
        self.fill(x + 1, y + 1, cdiv((w - 2) * value + full // 2, full), h - 2)

    def spark(self, x, y, w, h, v, lo, hi):
        if not v:
            return
        v = v[-w:]
        px = x + w - len(v)

        def sy(val):
            val = max(lo, min(hi, val))
            span = hi - lo
            if span <= 0:
                return y + h // 2
            return y + (h - 1) - cdiv((val - lo) * (h - 1) + span // 2, span)

        prev = sy(v[0])
        self.pixel(px, prev)
        for i in range(1, len(v)):
            cy = sy(v[i])
            self.line(px + i - 1, prev, px + i, cy)
            prev = cy


def text_width(s, scale=1):
    return len(s) * 6 * scale - scale if s else 0


def plan(draw, shown, max_spans=MAX_SPANS):
    """Copy of gfx_plan. Returns the spans and updates `shown` like the C code."""
    spans = []
    for page in range(PAGES):
        base = page * W
        d, s = draw.buf, shown.buf
        first = len(spans)
        x = 0
        stop = False
        while x < W:
            if d[base + x] == s[base + x]:
                x += 1
                continue
            start = end = x
            gap = 0
            y = x + 1
            while y < W:
                if d[base + y] != s[base + y]:
                    end = y
                    gap = 0
                else:
                    gap += 1
                    if gap > MERGE_GAP:
                        break
                y += 1
            if len(spans) - first >= SPANS_PER_PAGE:
                p, x0, _ = spans[-1]
                spans[-1] = (p, x0, end - x0 + 1)
            elif len(spans) < max_spans:
                spans.append((page, start, end - start + 1))
            else:
                stop = True
                break
            x = y
        for p, x0, n in spans[first:]:
            s[p * W + x0:p * W + x0 + n] = d[p * W + x0:p * W + x0 + n]
        if stop or len(spans) >= max_spans:
            break
    return spans


def plan_bytes(spans):
    return sum(CMD_BYTES + n for _, _, n in spans)


def flush_us(spans):
    return plan_bytes(spans) * BYTE_US + 2 * len(spans) * XFER_OVERHEAD_US


# ---------------------------------------------------------------- dashboard (dash.c)
def fmt_fixed(v, dec):
    if v is INVALID:
        return "--.-" if dec else "--"
    div = 10 ** dec
    mag = abs(v)
    s = ("-" if v < 0 else "") + str(mag // div)
    return s + ("." + str(mag % div).rjust(dec, "0") if dec else "")


def fmt_hms(s):
    h = s // 3600
    if h >= 1000:
        return "%dD %02dH" % (h // 24, h % 24)
    return "%02d:%02d:%02d" % (h, (s // 60) % 60, s % 60)


def vdda_mv(vref_raw, vref_cal):
    return INVALID if vref_raw == 0 else div_round(3300 * vref_cal, vref_raw)


def temp_c10(ts_raw, vref_raw, cal1, cal2, vref_cal):
    if vref_raw == 0 or cal2 <= cal1:
        return INVALID
    ts_x10 = div_round(ts_raw * vref_cal * 10, vref_raw)
    return 300 + div_round((ts_x10 - cal1 * 10) * 800, (cal2 - cal1) * 10)


class EMA:
    def __init__(self):
        self.acc = None

    def __call__(self, x):
        if self.acc is None:
            self.acc = x * 16
        else:
            self.acc += div_round(x * 16 - self.acc, 8)
        return div_round(self.acc, 16)


def hist_range(hist):
    if not hist:
        return 200, 300
    lo = floor_div(min(hist), 5) * 5
    hi = -floor_div(-max(hist), 5) * 5
    while hi - lo < 10:
        hi += 5
        if hi - lo < 10:
            lo -= 5
    return lo, hi


def header(fb, title, up):
    fb.fill(0, 0, W, 9)
    fb.text(2, 1, title, 1, False)
    fb.text_right(W - 3, 1, fmt_hms(up), 1, False)


def render(fb, view):
    fb.clear()
    if view["page"] == 1:
        s = view["stats"]
        header(fb, "SPI", view["uptime"])
        for y, label, val in ((11, "FRAMES/S", s["frames"]), (19, "FLUSHES/S", s["flushes"]),
                              (27, "BYTES/S", s["bytes_sec"]), (35, "LAST BYTES", s["bytes_last"]),
                              (43, "FLUSH US", s["flush_us"])):
            fb.text(2, y, label)
            fb.text_right(W - 3, y, str(val))
        full = s["frames"] * FULL_FRAME
        saved = 100 - cdiv(s["bytes_sec"] * 100 + full - 1, full) if 0 < full and s["bytes_sec"] <= full else 0
        fb.text(2, 54, "SAVED")
        fb.bar(36, 53, 60, 9, saved, 100)
        fb.text_right(W - 3, 54, "%d%%" % saved)
        return
    header(fb, "DASH", view["uptime"])
    x = fb.text(2, 13, fmt_fixed(view["temp"], 1), 2)
    fb.text(x, 13, chr(F.DEGREE) + "C")
    fb.text_right(W - 3, 13, "VDDA")
    v = view["vdda"]
    fb.text_right(W - 3, 22, fmt_fixed(INVALID if v is INVALID else cdiv(v, 10), 2) + "V")
    hist = view["hist"]
    if hist:
        x = fb.text(2, 31, "LO ")
        x = fb.text(x, 31, fmt_fixed(min(hist), 1))
        x = fb.text(x + 6, 31, "HI ")
        fb.text(x, 31, fmt_fixed(max(hist), 1))
    else:
        fb.text(2, 31, "WAITING")
    fb.rect(0, 40, W, 24)
    lo, hi = hist_range(hist)
    fb.spark(1, 41, W - 2, 22, hist, lo, hi)


# ---------------------------------------------------------------- PNG output (no packages)
def write_png(fb, path, scale=4):
    on, off = (120, 210, 255), (6, 10, 16)
    gap = 1 if scale >= 3 else 0
    rows = []
    for y in range(H * scale):
        r = bytearray([0])
        py, iy = divmod(y, scale)
        for x in range(W * scale):
            px, ix = divmod(x, scale)
            lit = fb.get(px, py) and ix < scale - gap and iy < scale - gap
            r += bytes(on if lit else off)
        rows.append(bytes(r))
    raw = zlib.compress(b"".join(rows), 9)

    def chunk(t, d):
        c = struct.pack(">I", len(d)) + t + d
        return c + struct.pack(">I", zlib.crc32(t + d) & 0xFFFFFFFF)

    ihdr = struct.pack(">IIBBBBB", W * scale, H * scale, 8, 2, 0, 0, 0)
    Path(path).write_bytes(b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", ihdr) + chunk(b"IDAT", raw) + chunk(b"IEND", b""))


# ---------------------------------------------------------------- simulation
def fake_adc(t_s, rnd):
    """Die temperature that warms from 26 to about 31 degC with ADC noise, turned into raw counts."""
    vref_cal, cal1, cal2 = 1652, 943, 1209          # typical shape of F411 values, not from a real chip
    vdda = 3.28
    temp = 26.0 + 5.0 * (1 - math.exp(-t_s / 180.0)) + 0.4 * math.sin(t_s / 40.0)
    ts_3v3 = cal1 + (temp - 30.0) * (cal2 - cal1) / 80.0
    vref_raw = round(vref_cal * 3.3 / vdda + rnd.gauss(0, 1.0))
    ts_raw = round(ts_3v3 * 3.3 / vdda + rnd.gauss(0, 2.0))
    return ts_raw, vref_raw, cal1, cal2, vref_cal


def simulate(seconds=600, page_switch_at=None, seed=1):
    rnd = random.Random(seed)
    draw, shown = FB(), FB()
    ema = EMA()
    hist = []
    stats = dict(frames=0, flushes=0, bytes_sec=0, bytes_last=0, flush_us=0)
    view = dict(page=0, uptime=0, temp=INVALID, vdda=INVALID, hist=hist, stats=stats)
    per_frame, per_sec, flush_times = [], [], []
    frames = flushes = sec_bytes = 0
    for tick in range(seconds * 20):           # 50 ms frames
        t_ms = tick * 50
        if t_ms % 100 == 0:
            ts, vr, c1, c2, vc = fake_adc(t_ms / 1000.0, rnd)
            view["vdda"] = vdda_mv(vr, vc)
            view["temp"] = ema(temp_c10(ts, vr, c1, c2, vc))
        if t_ms % 1000 == 0 and t_ms > 0:
            view["uptime"] += 1
            hist.append(view["temp"])
            del hist[:-HIST]
            stats.update(frames=frames, flushes=flushes, bytes_sec=sec_bytes)
            per_sec.append(sec_bytes)
            frames = flushes = sec_bytes = 0
            if view["uptime"] % 60 == 0:
                shown.buf[:] = bytes(b ^ 0xFF for b in draw.buf)   # gfx_invalidate
        if page_switch_at is not None and t_ms == page_switch_at * 1000:
            view["page"] ^= 1
        render(draw, view)
        frames += 1
        sp = plan(draw, shown)
        b = plan_bytes(sp)
        per_frame.append(b)
        if sp:
            flushes += 1
            sec_bytes += b
            us = flush_us(sp)
            flush_times.append(us)
            stats.update(bytes_last=b, flush_us=round(us))
    return dict(per_frame=per_frame, per_sec=per_sec, flush_times=flush_times, view=view,
                draw=draw, stats=stats)


def report():
    r = simulate()
    pf, ps, ft = r["per_frame"], r["per_sec"], r["flush_times"]
    n = len(pf)
    sent = sum(pf)
    print("simulated %d s, %d frames at 20 per second" % (len(ps), n))
    print("SPI clock %.2f MHz, %.2f us per byte, %.0f us assumed per DMA transfer" % (SPI_HZ / 1e6, BYTE_US, XFER_OVERHEAD_US))
    print("full frame: %d bytes, %.2f ms" % (FULL_FRAME, FULL_FRAME * BYTE_US / 1000 + 16 * XFER_OVERHEAD_US / 1000))
    print("frames with no change: %d of %d (%.1f%%)" % (pf.count(0), n, 100.0 * pf.count(0) / n))
    print("bytes sent: %d, full redraw would be %d, saved %.1f%%" % (sent, n * FULL_FRAME, 100.0 - 100.0 * sent / (n * FULL_FRAME)))
    nz = sorted(b for b in pf if b)
    print("bytes per flush: median %d, 95th %d, max %d" % (nz[len(nz) // 2], nz[int(len(nz) * 0.95)], nz[-1]))
    print("bytes per second: mean %.0f, max %d (full redraw: %d)" % (sum(ps) / len(ps), max(ps), 20 * FULL_FRAME))
    print("flush time: median %.0f us, max %.0f us" % (sorted(ft)[len(ft) // 2], max(ft)))
    busy = sum(ft) / (len(ps) * 1e6) * 100
    print("SPI busy %.2f%% of the time (full redraw at 20 fps: %.1f%%)" % (busy, 20 * (FULL_FRAME * BYTE_US + 16 * XFER_OVERHEAD_US) / 1e4))
    s = simulate(seconds=120, page_switch_at=100)
    pf2 = s["per_frame"][2000:]
    print("stats page, 20 s: bytes sent %d, saved %.1f%%" % (sum(pf2), 100 - 100.0 * sum(pf2) / (len(pf2) * FULL_FRAME)))
    print("last overview values: temp %s, vdda %s mV, history points %d" % (
        fmt_fixed(r["view"]["temp"], 1), r["view"]["vdda"], len(r["view"]["hist"])))
    return r, s


def plan_test(frames=50000, seed=7):
    """Random frames: after applying the spans the panel copy must equal the frame,
    no span may overlap another, and spans must stay inside a page."""
    rnd = random.Random(seed)
    draw, shown, panel = FB(), FB(), FB()
    worst = 0
    limited = 0
    for i in range(frames):
        kind = rnd.random()
        if kind < 0.05:
            for k in range(len(draw.buf)):
                draw.buf[k] = rnd.randrange(256)
        else:
            for _ in range(rnd.randrange(0, 40)):
                draw.buf[rnd.randrange(len(draw.buf))] ^= 1 << rnd.randrange(8)
        max_spans = MAX_SPANS if rnd.random() < 0.9 else rnd.randrange(1, MAX_SPANS)
        before = bytes(shown.buf)
        sp = plan(draw, shown, max_spans)
        assert len(sp) <= max_spans
        per_page = {}
        for p, x0, n in sp:
            assert 0 <= p < PAGES and 0 <= x0 and n >= 1 and x0 + n <= W
            per_page.setdefault(p, []).append((x0, n))
            panel.buf[p * W + x0:p * W + x0 + n] = shown.buf[p * W + x0:p * W + x0 + n]
        for p, lst in per_page.items():
            assert len(lst) <= SPANS_PER_PAGE
            lst.sort()
            for (a, n), (b, _) in zip(lst, lst[1:]):
                assert a + n <= b, "overlap"
        assert panel.buf == shown.buf, "panel and shown copy differ"
        if max_spans < MAX_SPANS:
            limited += 1
            if draw.buf != shown.buf:
                continue    # rest goes in the next plan
        else:
            assert draw.buf == shown.buf, "plan left bytes behind"
        worst = max(worst, plan_bytes(sp))
        del before
    # drain: with the full span budget one plan must always finish the job
    sp = plan(draw, shown)
    assert draw.buf == shown.buf
    print("planner test: %d random frames ok (%d with a reduced span budget), worst flush %d bytes" % (frames, limited, worst))


def vectors():
    print("dash_vdda_mv(1652, 1652) =", vdda_mv(1652, 1652))
    print("dash_vdda_mv(1500, 1652) =", vdda_mv(1500, 1652))
    print("dash_temp_c10(943, 1652, 943, 1209, 1652) =", temp_c10(943, 1652, 943, 1209, 1652))
    print("dash_temp_c10(1209, 1652, 943, 1209, 1652) =", temp_c10(1209, 1652, 943, 1209, 1652))
    print("dash_temp_c10(900, 1500, 943, 1209, 1652) =", temp_c10(900, 1500, 943, 1209, 1652))
    e = EMA()
    print("ema 250 then 330 x3 =", [e(250), e(330), e(330), e(330)])
    print("hist_range([271, 272]) =", hist_range([271, 272]))
    print("hist_range([-12, 3]) =", hist_range([-12, 3]))
    print("hist_range([250, 318]) =", hist_range([250, 318]))
    for v, d in ((274, 1), (-5, 1), (3287, 0), (329, 2), (0, 1)):
        print("fmt_fixed(%d, %d) = %r" % (v, d, fmt_fixed(v, d)))
    for s in (0, 59, 3661, 359999, 3600 * 1000 + 5):
        print("fmt_hms(%d) = %r" % (s, fmt_hms(s)))
    print("text_width('27.4', 2) =", text_width("27.4", 2), " text_width('VDDA', 1) =", text_width("VDDA", 1))
    a, b = FB(), FB()
    a.buf[3] = 0xFF
    a.buf[9] = 0x01
    a.buf[20] = 0x80
    a.buf[2 * W + 127] = 0x10
    print("plan (one page with runs at 3, 9, 20, plus page 2 col 127) =", plan(a, b), "bytes", plan_bytes(plan(a, FB())))
    a, b = FB(), FB()
    for x in range(0, 128, 16):
        a.buf[x] = 1
    sp = plan(a, b)
    print("plan (8 runs 16 apart on page 0) =", sp)
    print("full frame bytes =", FULL_FRAME)


def main():
    if "--plan-test" in sys.argv:
        plan_test()
        return
    if "--vectors" in sys.argv:
        vectors()
        return
    r, s = report()
    if "--png" in sys.argv:
        out = HERE.parent / "docs" / "img"
        out.mkdir(parents=True, exist_ok=True)
        write_png(r["draw"], out / "overview.png")
        write_png(s["draw"], out / "stats.png")
        print("wrote docs/img/overview.png and docs/img/stats.png")


if __name__ == "__main__":
    main()
