"""Shared settings, the campus lot map and path search for the SlotSense demo."""
from collections import deque

START_H = 7                 # the simulated day starts at 07:00
DAY_S = 12 * 3600           # and ends at 19:00
HEARTBEAT_S = 300           # every node reports its state every 5 min, even with no change
DEBOUNCE_S = 15             # a reading must hold this long before it is believed
OFFLINE_S = 2 * HEARTBEAT_S + 60   # silence longer than this means the node is offline
FLAP_N = 5                  # this many accepted changes ...
FLAP_WIN_S = 900            # ... inside 15 min means the sensor is flapping
FLAP_CALM_S = 1800          # quiet time before a flapping sensor is trusted again
STUCK_OCC_S = 9 * 3600      # taken for 9 h without one change: sensor is stuck
PASSED_MIN_S = 900          # shown free for 15 min ...
PASSED_CARS = 5             # ... while this many cars parked right next to it
WALK_W = 2                  # one step walked costs as much as two steps driven

# S slot, . aisle, G gate (first found is G1), L E H building doors, # wall or kerb
MAP = [
    "#########L########E#########",
    "#SSSSSSSS.SSSSSSSS.SSSSSSSS#",
    "G..........................#",
    "#SSSSSSSS.SSSSSSSS.SSSSSSSS#",
    "#########.########.#########",
    "#SSSSSSSS.SSSSSSSS.SSSSSSSS#",
    "#..........................G",
    "#SSSSSSSS.SSSSSSSS.SSSSSSSS#",
    "##################H#########",
]
DOORS = {"L": "Library", "E": "Engineering block", "H": "Hostel"}
STEPS = ((1, 0), (-1, 0), (0, 1), (0, -1))


def parse(rows=MAP):
    """Return (slots, gates, doors). Each slot is a dict with id, zone, r, c."""
    assert len({len(r) for r in rows}) == 1, "map rows must have equal length"
    slots, gates, doors = [], {}, {}
    for r, line in enumerate(rows):
        for c, ch in enumerate(line):
            if ch == "S":
                zone = "ABC"[0 if c < 9 else 1 if c < 18 else 2]
                slots.append({"zone": zone, "r": r, "c": c})
            elif ch == "G":
                gates["G%d" % (len(gates) + 1)] = (r, c)
            elif ch in DOORS:
                doors[ch] = (r, c)
    count = {}
    for s in slots:
        count[s["zone"]] = count.get(s["zone"], 0) + 1
        s["id"] = "%s%02d" % (s["zone"], count[s["zone"]])
    return slots, gates, doors


def bfs(start, rows=MAP):
    """Steps from start to every aisle cell, moving only along aisles."""
    dist = {start: 0}
    q = deque([start])
    while q:
        r, c = q.popleft()
        for dr, dc in STEPS:
            n = (r + dr, c + dc)
            if (0 <= n[0] < len(rows) and 0 <= n[1] < len(rows[0])
                    and n not in dist and rows[n[0]][n[1]] == "."):
                dist[n] = dist[(r, c)] + 1
                q.append(n)
    return dist


def slot_cost(dist, s):
    """Steps to the slot: reach the best aisle cell next to it, then one step in."""
    near = [dist[(s["r"] + dr, s["c"] + dc)] for dr, dc in STEPS
            if (s["r"] + dr, s["c"] + dc) in dist]
    return min(near) + 1 if near else None


def rankings(slots, gates, doors):
    """For every gate and door pair, slot indices ordered from best to worst.

    score = steps driven from the gate + WALK_W * steps walked to the door
    """
    out = {}
    for g, gp in gates.items():
        dg = bfs(gp)
        for d, dp in doors.items():
            dd = bfs(dp)
            scored = sorted((slot_cost(dg, s) + WALK_W * slot_cost(dd, s), i)
                            for i, s in enumerate(slots))
            out[g + "-" + d] = [i for _, i in scored]
    return out


def neighbours(slots):
    """Slots within two places in the same row, or facing it across the aisle."""
    out = []
    for s in slots:
        mine = []
        for j, o in enumerate(slots):
            if o is s:
                continue
            same_row = o["r"] == s["r"] and abs(o["c"] - s["c"]) <= 2
            facing = abs(o["r"] - s["r"]) == 2 and min(o["r"], s["r"]) % 4 == 1 and abs(o["c"] - s["c"]) <= 1
            if same_row or facing:
                mine.append(j)
        out.append(mine)
    return out


def recommend(view, order):
    """First slot in the ranked order that the view shows as free ('F'), or None."""
    for i in order:
        if view[i] == "F":
            return i
    return None


def clock(t):
    t = int(t)
    return "%02d:%02d" % (START_H + t // 3600, (t % 3600) // 60)


def collapse(changes):
    """Drop entries that repeat the previous state. changes = sorted [(t, state)]."""
    out = []
    for t, s in changes:
        if not out or out[-1][1] != s:
            out.append((t, s))
    return out


def state_at(changes, t):
    st = changes[0][1]
    for ct, s in changes:
        if ct > t:
            break
        st = s
    return st
