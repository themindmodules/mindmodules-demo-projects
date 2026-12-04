"""PlotPulse core: sensor health rules, a trusted moisture estimate per plot, and the morning advice.

Used the same way by the simulator (live, hour by hour) and by analyze.py (replaying a CSV).

    h = Health()
    h.ingest(hour, node, raw, batt_v)      # every message as it arrives
    h.evaluate(hour)                       # once at the end of every hour
    h.estimate("P1", hour)                 # trusted median, or None
    advise(theta, plot, weather_day)       # what to tell the farmer at 05:00
"""
from collections import deque
from statistics import median

from farm import (DRIFT_VWC, DRIFT_WIN_H, EFFICIENCY, LEARN_H, LOW_BATT_V, OFFLINE_H,
                  OUTLIER_N, OUTLIER_VWC, P_STRESS, PLOT_M2, PLOTS, RAW_MAX, RAW_MIN, ROOT_MM, STUCK_N,
                  STUCK_SPREAD, node_ids, plot_of, raw_to_vwc, soil_of)

FRESH_H = 2           # a reading older than this is not used for neighbour comparisons
EST_FRESH_H = 3       # or for the plot estimate
BAD = ("OFFLINE", "STUCK", "OUTLIER", "DRIFT")


class Health:
    def __init__(self):
        self.nodes = node_ids()
        self.last_msg = {n: -1 for n in self.nodes}       # any message, even a rejected one
        self.last = {n: None for n in self.nodes}         # (hour, vwc) of the last valid reading
        self.any_last = {n: None for n in self.nodes}     # same, but for any message
        self.raws = {n: deque(maxlen=STUCK_N) for n in self.nodes}
        self.batt = {n: None for n in self.nodes}
        self.rejected = {n: 0 for n in self.nodes}
        self.active = {n: {} for n in self.nodes}         # rule -> start hour
        self.log = []                                     # finished and open flags
        self.pairs = {}
        self.learn = {}
        self.base = {}
        for p in PLOTS:
            ns = [n for n in self.nodes if plot_of(n) == p["id"]]
            for a in range(len(ns)):
                for b in range(a + 1, len(ns)):
                    self.pairs[(ns[a], ns[b])] = deque(maxlen=DRIFT_WIN_H)
                    self.learn[(ns[a], ns[b])] = []

    # ---- input ----
    def ingest(self, h, node, raw, batt):
        self.last_msg[node] = h
        self.batt[node] = batt
        self.any_last[node] = (h, raw_to_vwc(raw))
        if not RAW_MIN <= raw <= RAW_MAX:
            self.rejected[node] += 1
            return
        self.raws[node].append(raw)
        self.last[node] = (h, raw_to_vwc(raw))

    def fresh(self, node, h, limit=FRESH_H):
        x = self.last[node]
        return x[1] if x is not None and h - x[0] <= limit else None

    def trusted(self, node):
        return not any(r in self.active[node] for r in BAD)

    # ---- rules ----
    def _set(self, node, rule, on, h, text):
        act = self.active[node]
        if on and rule not in act:
            act[rule] = h
            self.log.append({"node": node, "rule": rule, "start": h, "end": None, "text": text})
        elif not on and rule in act:
            del act[rule]
            for f in reversed(self.log):
                if f["node"] == node and f["rule"] == rule and f["end"] is None:
                    f["end"] = h
                    break

    def _dev(self, a, b):
        """Recent deviations of a minus b from their learned normal difference, newest last."""
        if (a, b) in self.pairs:
            return list(self.pairs[(a, b)])
        return [-x for x in self.pairs[(b, a)]]

    def evaluate(self, h):
        for n in self.nodes:
            gap = h - self.last_msg[n]
            self._set(n, "OFFLINE", gap > OFFLINE_H, h, "no message for more than %d h" % OFFLINE_H)
            b = self.batt[n]
            self._set(n, "LOW-BATT", b is not None and b < LOW_BATT_V and gap <= OFFLINE_H, h,
                      "battery %.2f V, swap it soon" % (b or 0))
            r = self.raws[n]
            stuck = len(r) == STUCK_N and max(r) - min(r) <= STUCK_SPREAD and self.fresh(n, h) is not None
            if "STUCK" in self.active[n] and len(r) and max(r) - min(r) <= STUCK_SPREAD:
                stuck = True                                  # stays stuck until the number moves
            self._set(n, "STUCK", stuck, h, "same reading (%s) %d times in a row" % (r[-1] if r else "?", STUCK_N))

        # neighbour comparisons
        for (a, b), q in self.pairs.items():
            va, vb = self.fresh(a, h), self.fresh(b, h)
            if va is None or vb is None:
                continue
            d = va - vb
            if h < LEARN_H:
                self.learn[(a, b)].append(d)
            else:
                if (a, b) not in self.base:
                    self.base[(a, b)] = median(self.learn[(a, b)]) if self.learn[(a, b)] else 0.0
                q.append(d - self.base[(a, b)])
        if h < LEARN_H:
            return
        for n in self.nodes:
            peers = [m for m in self.nodes if plot_of(m) == plot_of(n) and m != n
                     and not any(r in self.active[m] for r in ("OFFLINE", "STUCK", "OUTLIER", "DRIFT"))
                     and self.fresh(m, h) is not None]
            out_on, drift_on, odev, ddev = False, False, 0.0, 0.0
            if len(peers) >= 2 and self.fresh(n, h) is not None and "STUCK" not in self.active[n]:
                devs = [self._dev(n, m) for m in peers]
                agree = self._dev(peers[0], peers[1])
                # OUTLIER: last OUTLIER_N deviations all large, same sign, against every peer
                if all(len(d) >= OUTLIER_N for d in devs) and len(agree) >= 1:
                    last = [d[-OUTLIER_N:] for d in devs]
                    big = all(abs(x) > OUTLIER_VWC for d in last for x in d)
                    sign = len({x > 0 for d in last for x in d}) == 1
                    calm = abs(agree[-1]) < OUTLIER_VWC / 2
                    was = "OUTLIER" in self.active[n]
                    if was:
                        out_on = any(abs(x) > OUTLIER_VWC / 2 for d in last for x in d)
                    else:
                        out_on = big and sign and calm
                    odev = sum(d[-1] for d in devs) / len(devs)
                # DRIFT: average deviation over the window too large against every peer
                if not out_on and all(len(d) >= DRIFT_WIN_H * 3 // 4 for d in devs) and len(agree) >= DRIFT_WIN_H * 3 // 4:
                    means = [sum(d) / len(d) for d in devs]
                    am = sum(agree) / len(agree)
                    was = "DRIFT" in self.active[n]
                    lim = DRIFT_VWC / 2 if was else DRIFT_VWC
                    drift_on = all(abs(m) > lim for m in means) and len({m > 0 for m in means}) == 1 \
                        and abs(am) < DRIFT_VWC / 2
                    if not was and any(abs(d[-1]) > OUTLIER_VWC for d in devs):
                        drift_on = False                  # a sudden jump: leave it to OUTLIER
                    ddev = sum(means) / len(means)
            elif "OUTLIER" in self.active[n] or "DRIFT" in self.active[n]:
                # not enough trusted neighbours to clear it: keep the flag
                out_on = "OUTLIER" in self.active[n]
                drift_on = "DRIFT" in self.active[n]
            self._set(n, "OUTLIER", out_on, h, "reads %+.2f against its neighbours for %d h"
                      % (odev, OUTLIER_N) + (" (looks out of the soil)" if odev < -0.08 else ""))
            self._set(n, "DRIFT", drift_on, h, "creeping: averages %+.3f against its neighbours over %d h"
                      % (ddev, DRIFT_WIN_H))

    # ---- outputs ----
    def estimate(self, plot, h):
        vals = [v for n in self.nodes if plot_of(n) == plot and self.trusted(n)
                for v in [self.fresh(n, h, EST_FRESH_H)] if v is not None]
        return median(vals) if vals else None

    def raw_estimate(self, plot, h):
        """What a system with no health rules shows: the plain average of every recent reading."""
        return raw_average(self.any_last, plot, h)


def raw_average(latest, plot, h):
    """latest: node -> (hour, vwc) of the last message of any kind. Plain mean, nothing rejected."""
    vals = [v for n, x in latest.items() if plot_of(n) == plot and x is not None
            for t, v in [x] if h - t <= EST_FRESH_H]
    return sum(vals) / len(vals) if vals else None


def thresholds(plot_id):
    s = soil_of(plot_id)
    aw = s["fc"] - s["wp"]
    return {"fc": s["fc"], "wp": s["wp"], "stress": s["fc"] - P_STRESS * aw, "target": s["fc"] - 0.1 * aw}


def advise(theta, plot, wd):
    """Morning advice for one plot. theta: estimated water content at 05:00 (or None).
    wd: today's forecast {fc_et0, fc_rain}. Returns {action, gross_mm, text, days_left}."""
    if theta is None:
        return {"action": "CHECK", "gross_mm": 0, "days_left": None,
                "text": "no trusted sensor in this plot: check the soil by hand"}
    t = thresholds(plot["id"])
    need = plot["kc"] * wd["fc_et0"]                       # mm the crop will use today
    rain = 0.8 * wd["fc_rain"]                             # count only part of forecast rain
    days_left = max(0.0, (theta - t["stress"]) * ROOT_MM / need) if need > 0 else None
    tomorrow = theta - need / ROOT_MM                      # by tomorrow's check, if it does not rain
    if tomorrow >= t["stress"]:
        return {"action": "OK", "gross_mm": 0, "days_left": round(days_left, 1),
                "text": "no water today, about %.1f days before the crop feels it" % days_left}
    net = (t["target"] - theta) * ROOT_MM
    if rain >= net * 0.7:
        return {"action": "WAIT", "gross_mm": 0, "days_left": round(days_left, 1),
                "text": "dry, but %.0f mm of rain is forecast today: wait and check tomorrow" % wd["fc_rain"]}
    gross = round(max(0.0, net - 0.5 * rain) / EFFICIENCY)
    if gross < 3:
        return {"action": "OK", "gross_mm": 0, "days_left": round(days_left, 1), "text": "close to dry, top-up too small to bother"}
    return {"action": "WATER", "gross_mm": gross, "days_left": round(days_left, 1),
            "text": "water %d mm (%d litres on this plot) this morning" % (gross, gross * PLOT_M2)}

