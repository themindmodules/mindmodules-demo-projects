"""NEC timing helper for the IR light controller. Plain Python 3, no extra packages.

  python nec_tool.py decode FILE [FILE ...]
      Decode raw dumps copied from the serial monitor (send 'r' to the controller first).
      One line per burst, periods in microseconds: +9012 is a mark, -4475 a space.

  python nec_tool.py encode ADDR CMD [--repeats N] [--stretch US] [--jitter US] [--seed S]
      Print the raw line for a key, in the same format, for testing the decoder or for
      comparing with a capture. ADDR and CMD take 0x.. hex or decimal. ADDR above 0xFF
      gives an extended (16 bit) address.

The thresholds are the same as in firmware/ir_lights/irlights_logic.h. This is a
separate implementation on purpose, so the two can be checked against each other.
"""
import random
import sys

LEADER_MARK = (7000, 11000)
LEADER_SPACE = (3500, 5500)
REPEAT_SPACE = (1700, 2800)
BIT_MARK = (300, 900)
ZERO_SPACE = (300, 900)
ONE_SPACE = (1300, 2100)


def inside(v, rng):
    return rng[0] <= v <= rng[1]


def make_raw(addr, cmd):
    if addr > 0xFF:
        return (addr & 0xFFFF) | (cmd << 16) | ((~cmd & 0xFF) << 24)
    return addr | ((~addr & 0xFF) << 8) | (cmd << 16) | ((~cmd & 0xFF) << 24)


def describe(raw):
    cmd = (raw >> 16) & 0xFF
    if ((raw >> 16) ^ (raw >> 24)) & 0xFF != 0xFF:
        return None
    if (raw ^ (raw >> 8)) & 0xFF == 0xFF:
        return "addr 0x%02X cmd 0x%02X" % (raw & 0xFF, cmd)
    return "addr 0x%04X (extended) cmd 0x%02X" % (raw & 0xFFFF, cmd)


def decode_periods(periods):
    """periods: list of (is_mark, us). Returns a list of result strings."""
    out = []
    i = 0
    n = len(periods)
    while i < n:
        mark, us = periods[i]
        if not (mark and inside(us, LEADER_MARK)):
            i += 1
            continue
        if i + 1 >= n:
            out.append("error: line ends after the leader")
            break
        smark, sus = periods[i + 1]
        if not smark and inside(sus, REPEAT_SPACE):
            if i + 2 < n and periods[i + 2][0] and inside(periods[i + 2][1], BIT_MARK):
                out.append("repeat")
                i += 3
            else:
                out.append("error: repeat without stop mark")
                i += 2
            continue
        if smark or not inside(sus, LEADER_SPACE):
            out.append("error: bad leader space %d us" % sus)
            i += 1
            continue
        raw = 0
        j = i + 2
        bad = None
        for bit in range(32):
            if j + 1 >= n:
                bad = "line ends at bit %d" % bit
                break
            (m1, u1), (m2, u2) = periods[j], periods[j + 1]
            if not (m1 and inside(u1, BIT_MARK)):
                bad = "bad mark %d us at bit %d" % (u1, bit)
                break
            if m2:
                bad = "two marks in a row at bit %d" % bit
                break
            if inside(u2, ONE_SPACE):
                raw |= 1 << bit
            elif not inside(u2, ZERO_SPACE):
                bad = "space %d us at bit %d is neither 0 nor 1" % (u2, bit)
                break
            j += 2
        if bad is None and not (j < n and periods[j][0] and inside(periods[j][1], BIT_MARK)):
            bad = "missing stop mark"
        if bad:
            out.append("error: " + bad)
            i = j if j > i else i + 1
            continue
        d = describe(raw)
        out.append(("frame 0x%08X  " % raw + d) if d else "error: check byte wrong (0x%08X)" % raw)
        i = j + 1
    return out


def parse_line(line):
    periods = []
    for tok in line.split():
        if tok[0] in "+-" and tok[1:].isdigit():
            periods.append((tok[0] == "+", int(tok[1:])))
    return periods


def encode(raw, repeats, stretch, jitter, rng):
    def j(us, mark):
        v = us + (stretch if mark else -stretch)
        if jitter:
            v += rng.randint(-jitter, jitter)
        return max(1, v)

    parts = [(True, 9000), (False, 4500)]
    for bit in range(32):
        parts += [(True, 562), (False, 1687 if (raw >> bit) & 1 else 562)]
    parts.append((True, 562))
    line = " ".join(("+%d" if m else "-%d") % j(us, m) for m, us in parts)
    lines = [line]
    for _ in range(repeats):
        rep = [(True, 9000), (False, 2250), (True, 562)]
        lines.append(" ".join(("+%d" if m else "-%d") % j(us, m) for m, us in rep))
    return lines


def main(argv):
    if len(argv) < 2 or argv[1] not in ("decode", "encode"):
        print(__doc__)
        return 2
    if argv[1] == "decode":
        total = {"frame": 0, "repeat": 0, "error": 0}
        for name in argv[2:]:
            with open(name, encoding="utf-8") as f:
                for no, line in enumerate(f, 1):
                    if line.startswith("#") or not line.strip():
                        continue
                    for r in decode_periods(parse_line(line)):
                        total[r.split()[0].rstrip(":")] += 1
                        print("%s:%d  %s" % (name, no, r))
        print("frames %d, repeats %d, errors %d" % (total["frame"], total["repeat"], total["error"]))
        return 0
    args = argv[2:]

    def opt(name, default):
        if name in args:
            k = args.index(name)
            v = int(args[k + 1], 0)
            del args[k:k + 2]
            return v
        return default

    repeats, stretch = opt("--repeats", 0), opt("--stretch", 0)
    jitter, seed = opt("--jitter", 0), opt("--seed", 1)
    addr, cmd = int(args[0], 0), int(args[1], 0)
    for line in encode(make_raw(addr, cmd), repeats, stretch, jitter, random.Random(seed)):
        print(line)
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))
