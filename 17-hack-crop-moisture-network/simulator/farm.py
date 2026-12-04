"""Settings and models for the PlotPulse demo: soils, crops, weather, the water balance and the sensors.

Everything here is a simple textbook model chosen so the demo runs with plain Python. The numbers are
typical values, not measurements from a real farm. Tune them for your own site.
"""
import math
import random

HOURS_PER_DAY = 24
DAYS = 30
HOURS = DAYS * HOURS_PER_DAY
ROOT_MM = 300.0            # root zone depth used for every plot, mm
PLOT_M2 = 500.0            # plot area, so 1 mm of water on one plot is 500 litres
EFFICIENCY = 0.85          # share of pumped water that reaches the root zone (rest: evaporation, runoff)
CHECK_HOUR = 5             # advice is made at 05:00 from the readings so far
IRRIGATE_HOUR = 6          # water goes on at 06:00 for one hour
P_STRESS = 0.5             # crop starts to suffer once half of the available water is used

# Soil water contents are volumetric (m3 of water per m3 of soil).
SOILS = {
    "sand":       {"fc": 0.17, "wp": 0.07, "sat": 0.40, "drain": 0.25},
    "loam":       {"fc": 0.30, "wp": 0.14, "sat": 0.46, "drain": 0.12},
    "clay loam":  {"fc": 0.36, "wp": 0.20, "sat": 0.48, "drain": 0.06},
    "silt loam":  {"fc": 0.33, "wp": 0.13, "sat": 0.47, "drain": 0.10},
}

PLOTS = [
    {"id": "P1", "name": "North strip", "soil": "sand",      "crop": "tomato", "kc": 1.10},
    {"id": "P2", "name": "Middle field", "soil": "loam",     "crop": "maize",  "kc": 1.15},
    {"id": "P3", "name": "River side", "soil": "clay loam",  "crop": "chilli", "kc": 1.00},
    {"id": "P4", "name": "South corner", "soil": "silt loam", "crop": "okra",  "kc": 1.05},
]
NODES_PER_PLOT = 3

# Sensor model: a cheap capacitive probe read by a 12-bit ADC. Higher count = drier.
RAW_AIR = 2950             # reading in dry air
RAW_PER_VWC = 3000         # counts per unit of water content (generic calibration)
TEMP_COEF = -2.5           # counts per degC away from 25 degC (cheap probes drift with temperature)
NOISE_COUNTS = 6
PACKET_LOSS = 0.03

# Health rule settings
OFFLINE_H = 4              # no message for this long
STUCK_N = 12               # this many reports in a row inside STUCK_SPREAD counts
STUCK_SPREAD = 2
OUTLIER_VWC = 0.06         # disagrees with every trusted neighbour by this much...
OUTLIER_N = 6              # ...for this many reports in a row
DRIFT_VWC = 0.025          # average disagreement over DRIFT_WIN_H hours
DRIFT_WIN_H = 48
LEARN_H = 48               # first two days: learn the normal difference between neighbours
LOW_BATT_V = 3.45
RAW_MIN, RAW_MAX = 1000, 3100


def node_ids():
    return [p["id"] + "-N%d" % (k + 1) for p in PLOTS for k in range(NODES_PER_PLOT)]


def plot_of(node):
    return node.split("-")[0]


def soil_of(plot_id):
    return SOILS[next(p for p in PLOTS if p["id"] == plot_id)["soil"]]


def raw_to_vwc(raw):
    return (RAW_AIR - raw) / RAW_PER_VWC


def clock(h):
    return "day %d %02d:00" % (h // 24 + 1, h % 24)


def make_weather(rng):
    """Daily weather for the season: a dry spell, a wet spell, then mixed days."""
    days = []
    for d in range(DAYS):
        p_rain = 0.05 if d < 10 else (0.45 if d < 18 else 0.15)
        rain = round(rng.expovariate(1 / 14.0), 1) if rng.random() < p_rain else 0.0
        cloudy = rain > 0 or rng.random() < 0.25
        et0 = max(1.5, (3.0 if cloudy else 5.6) + rng.gauss(0, 0.4))
        start = rng.randint(12, 19)
        # what the free weather forecast said the evening before
        if rain > 0 and rng.random() < 0.85:
            fc_rain = round(rain * rng.uniform(0.6, 1.3), 1)
        elif rain == 0 and rng.random() < 0.10:
            fc_rain = round(rng.uniform(5, 15), 1)
        else:
            fc_rain = 0.0
        fc_et0 = round(et0 * (1 + rng.gauss(0, 0.1)), 2)
        days.append({"rain": rain, "rain_start": start, "et0": round(et0, 2),
                     "fc_rain": fc_rain, "fc_et0": fc_et0})
    return days


def hourly_et0(day, hour):
    """Spread the daily ET0 over 06:00 to 18:00 as half a sine wave."""
    if not 6 <= hour < 18:
        return 0.0
    return day["et0"] * (math.pi / 24) * math.sin(math.pi * (hour - 6 + 0.5) / 12)


def hourly_rain(day, hour):
    s = day["rain_start"]
    return day["rain"] / 3 if s <= hour < s + 3 else 0.0


def soil_temp(day_idx, hour, rng_off):
    return 24 + rng_off + 5 * math.sin(2 * math.pi * (hour - 9) / 24)


def ks(theta, soil):
    """Water stress factor: 1 = no stress, 0 = at wilting point."""
    aw = soil["fc"] - soil["wp"]
    dep = (soil["fc"] - theta) / aw
    if dep <= P_STRESS:
        return 1.0
    return max(0.0, (1 - dep) / (1 - P_STRESS))


def step_plot(theta, soil, kc, et0_h, rain_h, irr_net):
    """One hour of the bucket model. Returns (new theta, actual ET mm, drainage mm, runoff mm)."""
    k = ks(theta, soil)
    et = kc * et0_h * k
    theta = theta + (rain_h + irr_net - et) / ROOT_MM
    runoff = 0.0
    if theta > soil["sat"]:
        runoff = (theta - soil["sat"]) * ROOT_MM
        theta = soil["sat"]
    drain = 0.0
    if theta > soil["fc"]:
        drain = soil["drain"] * (theta - soil["fc"]) * ROOT_MM
        theta -= drain / ROOT_MM
    return max(theta, soil["wp"] * 0.6), et, drain, runoff


def make_nodes(rng):
    """Per node: fixed spatial offset from the plot average, calibration gain and offset, battery."""
    nodes = {}
    for n in node_ids():
        nodes[n] = {"space": rng.gauss(0, 0.008), "gain": rng.gauss(1, 0.04), "off": rng.gauss(0, 10),
                    "batt": rng.uniform(4.05, 4.18), "batt_rate": rng.uniform(0.003, 0.006),
                    "temp_off": rng.gauss(0, 1.0), "resp": rng.gauss(0, 0.2)}
    return nodes


def plant_faults(rng):
    """Four planted faults, each in a different plot, at random times."""
    plots = [p["id"] for p in PLOTS]
    rng.shuffle(plots)
    kinds = ["PULLED-UP", "DRIFT", "STUCK", "BATTERY"]
    faults = []
    for kind, pid in zip(kinds, plots):
        node = "%s-N%d" % (pid, rng.randint(1, NODES_PER_PLOT))
        start = {"PULLED-UP": rng.randint(4, 9), "DRIFT": rng.randint(3, 6),
                 "STUCK": rng.randint(9, 15), "BATTERY": rng.randint(8, 12)}[kind] * 24 + rng.randint(0, 23)
        faults.append({"kind": kind, "node": node, "start_h": start})
    return faults


def sensor_reading(node, cfg, theta_plot, h, faults_by_node, state, rng):
    """Return (raw, batt_v) or None if the message is lost or the node is dead."""
    f = faults_by_node.get(node)
    d = h / 24.0
    batt = cfg["batt"] - cfg["batt_rate"] * d
    if f and f["kind"] == "BATTERY" and h >= f["start_h"]:
        batt -= 0.09 * (h - f["start_h"]) / 24.0
    if batt < 3.25:
        return None
    if rng.random() < PACKET_LOSS:
        return None
    soil = soil_of(plot_of(node))
    # each probe sits in slightly different soil: a fixed offset, and it wets and dries a bit more or
    # less than the plot average, so neighbours disagree more when the soil is very wet or very dry
    local = theta_plot + cfg["space"] + cfg["resp"] * (theta_plot - (soil["fc"] + soil["wp"]) / 2)
    if f and f["kind"] == "DRIFT" and h >= f["start_h"]:
        local += 0.004 * (h - f["start_h"]) / 24.0       # water creeping into the probe: reads wetter
    if f and f["kind"] == "PULLED-UP" and h >= f["start_h"]:
        local = 0.02 + rng.gauss(0, 0.003)              # knocked out of the soil: reads almost air
    t = soil_temp(int(d), h % 24, cfg["temp_off"])
    raw = RAW_AIR - RAW_PER_VWC * cfg["gain"] * local + cfg["off"] + TEMP_COEF * (t - 25) + rng.gauss(0, NOISE_COUNTS)
    raw = int(round(raw))
    if f and f["kind"] == "STUCK" and h >= f["start_h"]:
        raw = state.setdefault(node + ":stuck", raw)    # firmware hang: same number every time
    return raw, round(batt, 3)


def new_rng(seed):
    return random.Random(seed)
