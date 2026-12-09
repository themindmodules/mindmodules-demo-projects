"""Generate the two stage RC low-pass filter board: KiCad schematic + routed PCB.
Run with KiCad's bundled Python:  <KiCad>/bin/python.exe build_rc.py <repo_root>
"""
import os
import sys

import pcbnew

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import kigen
from router import Router

REPO = sys.argv[1]
NAME = "rc_filter"
OUT = os.path.join(REPO, "hardware", "kicad")
os.makedirs(OUT, exist_ok=True)
FPLIB = r"D:\KICAD INSTALLATION\share\kicad\footprints"

R_FP = "Resistor_THT:R_Axial_DIN0207_L6.3mm_D2.5mm_P7.62mm_Horizontal"
FILM = "Capacitor_THT:C_Rect_L7.2mm_W3.5mm_P5.00mm_FKS2_FKP2_MKS2_MKP2"
TERM2 = "TerminalBlock_Phoenix:TerminalBlock_Phoenix_MKDS-1,5-2-5.08_1x02_P5.08mm_Horizontal"
HDR3 = "Connector_PinHeader_2.54mm:PinHeader_1x03_P2.54mm_Vertical"
HDR4 = "Connector_PinHeader_2.54mm:PinHeader_1x04_P2.54mm_Vertical"

W, H = 63.0, 40.0
PARTS = []


def add(ref, lib, value, fp, pins, pcb=None, unit=1):
    PARTS.append(dict(ref=ref, lib=lib, value=value, fp=fp, pins=pins, pcb=pcb, unit=unit))


# signal flows left to right: J1 -> R1 -> N1 (C1) -> R2 -> N2 (C2) -> JP1 -> J2
add("J1", "Connector:Screw_Terminal_01x02", "IN", TERM2, {"1": "IN", "2": "GND"}, (6.0, 18.0, 90))
add("R1", "Device:R", "1k5", R_FP, {"1": "IN", "2": "N1"}, (14.0, 9.0, 0))
add("C1", "Device:C", "100n film", FILM, {"1": "N1", "2": "GND"}, (24.0, 14.0, 270))
add("R2", "Device:R", "15k", R_FP, {"1": "N1", "2": "N2"}, (28.0, 9.0, 0))
add("C2", "Device:C", "10n film", FILM, {"1": "N2", "2": "GND"}, (38.0, 14.0, 270))
add("JP1", "Connector_Generic:Conn_01x03", "STAGES", HDR3, {"1": "N1", "2": "OUT", "3": "N2"}, (45.5, 9.5, 0))
add("J2", "Connector:Screw_Terminal_01x02", "OUT", TERM2, {"1": "OUT", "2": "GND"}, (57.0, 13.0, 270))
add("J3", "Connector_Generic:Conn_01x04", "PROBE", HDR4, {"1": "IN", "2": "N1", "3": "N2", "4": "GND"},
    (18.57, 33.0, 90))

for i, p in enumerate(PARTS):
    p["at"] = (25.4 + 33.02 * (i % 4), 40.64 + 45.72 * (i // 4))

# ------------------------------------------------------------------ schematic
kigen.generate_sch(os.path.join(OUT, NAME + ".kicad_sch"), NAME, "Two stage RC low-pass filter board",
                   "A", PARTS, "Demo project for MindModules Inner Circle")
kigen.write_project(os.path.join(OUT, NAME + ".kicad_pro"), NAME)

# ------------------------------------------------------------------ PCB
FM = pcbnew.FromMM
board = pcbnew.BOARD()
nets = {}
for nn in sorted({v for p in PARTS for v in p["pins"].values()}):
    ni = pcbnew.NETINFO_ITEM(board, nn)
    board.Add(ni)
    nets[nn] = ni


def P(x, y):
    return pcbnew.VECTOR2I(FM(x), FM(y))


pinmap = {p["ref"]: p["pins"] for p in PARTS}
fps = {}
for p in PARTS:
    lib, name = p["fp"].split(":")
    fp = pcbnew.FootprintLoad(os.path.join(FPLIB, lib + ".pretty"), name)
    fp.SetReference(p["ref"])
    fp.SetValue(p["value"])
    x, y, rot = p["pcb"]
    fp.SetPosition(P(x, y))
    if rot:
        fp.SetOrientationDegrees(rot)
    for pad in fp.Pads():
        net = pinmap[p["ref"]].get(pad.GetNumber())
        if net:
            pad.SetNet(nets[net])
    fp.Value().SetVisible(False)
    board.Add(fp)
    fps[p["ref"]] = fp

for r in ("J1", "J2", "J3", "JP1"):
    fps[r].Reference().SetVisible(False)
# references inside the body outline of the resistors, beside the capacitors
for r, fp in fps.items():
    rf = fp.Reference()
    a, b = [pd.GetPosition() for pd in fp.Pads()][:2]
    if r.startswith("R"):
        rf.SetPosition(pcbnew.VECTOR2I((a.x + b.x) // 2, (a.y + b.y) // 2))
        rf.SetTextSize(pcbnew.VECTOR2I(FM(0.9), FM(0.9)))
        rf.SetTextThickness(FM(0.14))
        rf.SetTextAngleDegrees(0)
    if r.startswith("C"):
        rf.SetPosition(pcbnew.VECTOR2I((a.x + b.x) // 2 + FM(3.0), (a.y + b.y) // 2))
        rf.SetTextSize(pcbnew.VECTOR2I(FM(0.9), FM(0.9)))
        rf.SetTextThickness(FM(0.14))
        rf.SetTextAngleDegrees(0)


def pads_of(ref):
    out = {}
    for pd in fps[ref].Pads():
        pos = pd.GetPosition()
        sz = pd.GetSize()
        out[pd.GetNumber()] = (round(pcbnew.ToMM(pos.x), 3), round(pcbnew.ToMM(pos.y), 3),
                               max(pcbnew.ToMM(sz.x), pcbnew.ToMM(sz.y)) / 2)
    return out


for r in sorted(fps):
    bb = fps[r].GetBoundingBox(False)
    print("bbox", r, round(pcbnew.ToMM(bb.GetLeft()), 1), round(pcbnew.ToMM(bb.GetTop()), 1),
          round(pcbnew.ToMM(bb.GetRight()), 1), round(pcbnew.ToMM(bb.GetBottom()), 1),
          "pads", {k: v[:2] for k, v in pads_of(r).items()})


def track(net, layer, pts, width):
    for a, b in zip(pts, pts[1:]):
        t = pcbnew.PCB_TRACK(board)
        t.SetStart(P(*a))
        t.SetEnd(P(*b))
        t.SetWidth(FM(width))
        t.SetLayer(layer)
        t.SetNet(nets[net])
        board.Add(t)


def via(net, x, y):
    v = pcbnew.PCB_VIA(board)
    v.SetPosition(P(x, y))
    v.SetWidth(FM(0.8))
    v.SetDrill(FM(0.4))
    v.SetNet(nets[net])
    v.SetViaType(pcbnew.VIATYPE_THROUGH)
    board.Add(v)


def line(a, b, layer, width):
    s = pcbnew.PCB_SHAPE(board)
    s.SetShape(pcbnew.SHAPE_T_SEGMENT)
    s.SetStart(P(*a))
    s.SetEnd(P(*b))
    s.SetLayer(layer)
    s.SetWidth(FM(width))
    board.Add(s)


for a, b in [((0, 0), (W, 0)), ((W, 0), (W, H)), ((W, H), (0, H)), ((0, H), (0, 0))]:
    line(a, b, pcbnew.Edge_Cuts, 0.1)

HOLES = [(4, H - 4), (W - 4, H - 4)]
for hx, hy in HOLES:
    mh = pcbnew.FootprintLoad(os.path.join(FPLIB, "MountingHole.pretty"), "MountingHole_3.2mm_M3")
    mh.SetReference("H")
    mh.Reference().SetVisible(False)
    mh.Value().SetVisible(False)
    mh.SetPosition(P(hx, hy))
    board.Add(mh)

# ---------------------------------------------------------------- routing
rt = Router(W, H)
for hx, hy in HOLES:
    for L in (0, 1):
        rt.mark(L, hx, hy, 3.4, "HOLE")

netpads = {}
for ref in fps:
    for num, (x, y, r) in pads_of(ref).items():
        net = pinmap[ref].get(num)
        if net is None:
            continue
        rt.add_pad(x, y, r, net)
        netpads.setdefault(net, []).append((x, y))

fails = []
signal = [nn for nn in netpads if nn != "GND"]
order = sorted(signal, key=lambda nn: sum(abs(a[0] - b[0]) + abs(a[1] - b[1])
                                          for a, b in zip(netpads[nn], netpads[nn][1:])))
for net in order + ["GND"]:
    f = rt.route_net(net, netpads[net])
    if f:
        fails.append((net, f))

for net, layer, a, b in rt.tracks:
    track(net, pcbnew.F_Cu if layer == 0 else pcbnew.B_Cu, [a, b], 0.5 if net == "GND" else 0.4)
for net, x, y in rt.vias:
    via(net, x, y)

print("ROUTE FAILURES:", fails if fails else "none", "| tracks", len(rt.tracks), "vias", len(rt.vias))

# GND pour on B.Cu over the whole board
z = pcbnew.ZONE(board)
z.SetLayer(pcbnew.B_Cu)
z.SetNet(nets["GND"])
ol = z.Outline()
ol.NewOutline()
for cx, cy in [(0.6, 0.6), (W - 0.6, 0.6), (W - 0.6, H - 0.6), (0.6, H - 0.6)]:
    v = P(cx, cy)
    ol.Append(v.x, v.y)
z.SetMinThickness(FM(0.25))
z.SetLocalClearance(FM(0.4))
z.SetPadConnection(pcbnew.ZONE_CONNECTION_THERMAL)
board.Add(z)
pcbnew.ZONE_FILLER(board).Fill(board.Zones())


def text(s, x, y, size=1.0, layer=pcbnew.F_SilkS):
    t = pcbnew.PCB_TEXT(board)
    t.SetText(s)
    t.SetPosition(P(x, y))
    t.SetLayer(layer)
    t.SetTextSize(pcbnew.VECTOR2I(FM(size), FM(size)))
    t.SetTextThickness(FM(size / 6))
    board.Add(t)


def labels():
    J1, J2, J3, JP = pads_of("J1"), pads_of("J2"), pads_of("J3"), pads_of("JP1")
    for num, lab in (("1", "IN"), ("2", "GND")):
        text(lab, J1[num][0] + 7.0, J1[num][1], 0.8)
    for num, lab in (("1", "OUT"), ("2", "GND")):
        text(lab, J2[num][0] - 7.0, J2[num][1] - 1.4, 0.8)
    for num, lab in (("1", "IN"), ("2", "N1"), ("3", "N2"), ("4", "GND")):
        text(lab, J3[num][0], J3[num][1] - 2.4, 0.8)
    text("1 STAGE", JP["1"][0], JP["1"][1] - 2.6, 0.8)
    text("2 STAGE", JP["3"][0], JP["3"][1] + 2.6, 0.8)
    text("RC LOW-PASS v1.0", W / 2, 23.5, 1.0)
    text("MindModules", W / 2, 25.4, 0.8)
    text("24V DC MAX", W / 2, 27.2, 0.8)


labels()

pcb_path = os.path.join(OUT, NAME + ".kicad_pcb")
board.Save(pcb_path)
print("saved", pcb_path, "fails", len(fails))
