"""Check SD logger CSV files on a PC.

    python check_log.py LG0042.CSV LG0043.CSV
    python check_log.py path/to/card          (checks every LG*.CSV in the folder, in order)
    python check_log.py --clean IN.CSV OUT.CSV (writes only the good data lines, no checksum column)

For every file it reports good lines, bad checksums, wrong field counts, gaps in the
sequence number and a cut-off last line. A cut-off last line is what a power loss
during a write normally leaves behind, so it is reported but not counted as an error.
Exit code 0 if no file has a bad line in the middle, 1 otherwise.

Plain Python 3, no extra packages.
"""
import sys
from pathlib import Path

FIELDS = 7   # seq, uptime_s, a0_mv, a1_mv, a2_mv, vin_mv, ck


def checksum(text):
    """XOR of all characters, as two upper case hex digits. Same as xorSum() in the firmware."""
    x = 0
    for ch in text.encode("ascii", "replace"):
        x ^= ch
    return "%02X" % x


def parse_line(raw):
    """Return (fields, problem). problem is None for a good data line."""
    if not raw.endswith("\r\n"):
        return None, "cut off"
    body = raw[:-2]
    head, sep, ck = body.rpartition(",")
    if not sep:
        return None, "no checksum"
    if checksum(head) != ck:
        return None, "bad checksum"
    parts = head.split(",")
    if len(parts) != FIELDS - 1 or not all(p.isdigit() for p in parts):
        return None, "bad fields"
    return [int(p) for p in parts], None


def check_file(path, last_seq):
    data = Path(path).read_bytes().decode("ascii", "replace")
    lines = data.splitlines(keepends=True)
    stats = {"good": 0, "bad": 0, "gaps": 0, "cut_off_end": False, "boot": None}
    for i, raw in enumerate(lines):
        if raw.startswith("#"):
            words = raw.split()
            if len(words) > 2 and words[1] == "boot":
                stats["boot"] = words[2]
            continue
        if raw.startswith("seq,"):
            continue
        fields, problem = parse_line(raw)
        if problem == "cut off" and i == len(lines) - 1:
            stats["cut_off_end"] = True
            continue
        if problem:
            stats["bad"] += 1
            print("  line %d: %s: %r" % (i + 1, problem, raw[:60]))
            continue
        seq = fields[0]
        if last_seq is not None and seq != last_seq + 1:
            stats["gaps"] += 1
            print("  line %d: sequence jumps from %d to %d" % (i + 1, last_seq, seq))
        last_seq = seq
        stats["good"] += 1
    return stats, last_seq


def peek_boot(path):
    with open(path, "rb") as fh:
        words = fh.readline().decode("ascii", "replace").split()
    return words[2] if len(words) > 2 and words[0] == "#" and words[1] == "boot" else None


def clean(src, dst):
    out = ["seq,uptime_s,a0_mv,a1_mv,a2_mv,vin_mv\n"]
    for raw in Path(src).read_bytes().decode("ascii", "replace").splitlines(keepends=True):
        fields, problem = parse_line(raw)
        if fields and not problem:
            out.append(",".join(str(v) for v in fields) + "\n")
    Path(dst).write_text("".join(out), encoding="ascii")
    print("wrote %d data lines to %s" % (len(out) - 1, dst))


def main(argv):
    if len(argv) == 4 and argv[1] == "--clean":
        clean(argv[2], argv[3])
        return 0
    if len(argv) < 2:
        print(__doc__)
        return 2
    files = []
    for a in argv[1:]:
        p = Path(a)
        files += sorted(p.glob("LG*.CSV")) if p.is_dir() else [p]
    errors = 0
    last_seq = None
    last_boot = None
    for f in files:
        print(f.name)
        # the sequence number only continues across files from the same boot
        same_boot = peek_boot(f) == last_boot
        stats, seq = check_file(f, last_seq if same_boot else None)
        last_seq, last_boot = seq, stats["boot"]
        errors += stats["bad"]
        print("  boot %s: %d good, %d bad, %d gaps%s" % (
            stats["boot"], stats["good"], stats["bad"], stats["gaps"],
            ", last line cut off (power loss during a write?)" if stats["cut_off_end"] else ""))
    print("total bad lines: %d" % errors)
    return 1 if errors else 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))
