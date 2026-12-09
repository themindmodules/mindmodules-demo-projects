# Two Stage RC Low-Pass Filter Board

A small through-hole board with two passive RC low-pass sections in series. A jumper picks the
output: after the first section (20 dB per decade roll-off) or after both (40 dB per decade).
A probe header brings out the input, the middle node and the second node so you can put a scope
on every point and see what each section does. Good for learning filters, cleaning up a PWM
signal into a steady voltage, or taking the hiss off a slow sensor signal before an ADC.

![PCB top layer](hardware/docs/rc_filter-pcb-top.png)

> **Status:** the schematic passes KiCad ERC (0 issues) and the PCB passes DRC (0 violations,
> 0 unconnected). The exported netlist was checked against the intended connections, net by net.
> The frequency response, step response and PWM ripple figures come from `tools/rc_response.py`,
> which solves the circuit two independent ways (closed form and nodal analysis) and checks that they agree.
> The circuit was **not simulated in SPICE** and the board has **not been built or measured yet**.
> Treat the first build as a prototype and compare your readings with `docs/measurement-guide.md`.

![Frequency response](docs/frequency-response.svg)

## What it does

| Block | Parts | Value |
|---|---|---|
| Stage 1 | R1 1k5, C1 100 nF film | corner 1061 Hz on its own |
| Stage 2 | R2 15k, C2 10 nF film | corner 1061 Hz on its own, 10 times the impedance of stage 1 |
| Output select | JP1, 3 pin header and jumper | 1-2 takes node N1 (1 stage), 2-3 takes node N2 (2 stages) |
| Probe points | J3, 4 pin header | IN, N1, N2, GND |

## At a glance

| Item | Value |
|---|---|
| -3 dB point, 2 stages | **637 Hz** (no load) |
| -3 dB point, 1 stage tap | **958 Hz** (no load, stage 2 still fitted) |
| Roll-off well above the corner | 20 dB per decade (1 stage), 40 dB per decade (2 stages) |
| At 10 kHz | -19.6 dB (1 stage), -39.1 dB (2 stages) |
| Output resistance | 1.5 kohm (1 stage tap), 16.5 kohm (2 stages) |
| Best load | 1 Mohm or more (scope, op amp input, most ADC inputs with a slow sample rate) |
| Input range | **24 V DC maximum**, low voltage only, never mains |
| Board | 63 x 40 mm, 2 layers, all through-hole, two M3 holes |
| Tools | KiCad 10 (project files included), Python 3 for the maths script |

The corner moves if you change the parts. `docs/design-notes.md` has a table of other value pairs.

## Connectors

| Connector | Pins |
|---|---|
| J1 screw terminal | IN, GND (signal in) |
| J2 screw terminal | OUT, GND (filtered signal out) |
| JP1 jumper | 1-2: 1 STAGE, 2-3: 2 STAGE. Fit exactly one jumper |
| J3 pin header | IN, N1, N2, GND for scope probes |

All GND pins are the same net.

## Folder map

| Path | Contents |
|---|---|
| `hardware/kicad/` | KiCad project: `.kicad_pro`, `.kicad_sch`, `.kicad_pcb` |
| `hardware/gerbers/` | Gerbers, drill file and placement file |
| `hardware/docs/` | Schematic PDF, PCB PDF and SVG, top layer preview |
| `hardware/reports/` | DRC, ERC and netlist reports |
| `bom/bom.csv` | Bill of materials |
| `docs/design-notes.md` | How the filter works, every formula, loading and value choices |
| `docs/measurement-guide.md` | Build order, checks with a multimeter, sweep with a scope, PWM test with an Arduino |
| `docs/ordering-gerbers.md` | How to order the PCB |
| `docs/frequency-response.svg` | Gain plot from the maths script |
| `tools/` | Python scripts that generate the schematic and PCB, and the response calculator |

## Quick start

1. Read `docs/design-notes.md` to see where 637 Hz comes from and why stage 2 uses 15k and 10 nF.
2. Order the PCB from the files in `hardware/gerbers/` (see `docs/ordering-gerbers.md`) and buy the parts in `bom/bom.csv`.
3. Build it and check it with `docs/measurement-guide.md`.

## Rebuild the design files

```sh
python tools/rc_response.py --svg docs/frequency-response.svg
"<KiCad>/bin/python.exe" tools/build_rc.py <path-to-this-project>
sh tools/export.sh <path-to-this-project> rc_filter     # needs kicad-cli
```

To try other values, edit `R1, C1, R2, C2` at the top of `tools/rc_response.py` and run it again.
`tools/router.py` is a small grid router that lays the tracks.

## License

Personal and educational use for MindModules Inner Circle subscribers. See `LICENSE.md`.
