"""Generate the USB fan speed controller schematic (KiCad). Pure Python.
Usage: python build_fan_sch.py <project_root>
"""
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import kigen

ROOT = sys.argv[1]
NAME = "fan_controller"
OUT = os.path.join(ROOT, "hardware", "kicad")
os.makedirs(OUT, exist_ok=True)

R_H = "Resistor_THT:R_Axial_DIN0207_L6.3mm_D2.5mm_P10.16mm_Horizontal"
CDISC = "Capacitor_THT:C_Disc_D5.0mm_W2.5mm_P5.00mm"


def R(ref, value, a, b, at):
    return dict(ref=ref, lib="Device:R", value=value, fp=R_H, pins={"1": a, "2": b}, at=at)


def C(ref, value, a, b, at):
    return dict(ref=ref, lib="Device:C", value=value, fp=CDISC, pins={"1": a, "2": b}, at=at)


parts = [
    # Nano pin numbers (MCU_Module:Arduino_Nano_v2.x): 6 = D3, 8 = D5, 12 = D9, 19 = A0, 20 = A1, 27 = +5V, 4/29 = GND
    dict(ref="U1", lib="MCU_Module:Arduino_Nano_v2.x", value="Arduino Nano", fp="Module:Arduino_Nano", nc=True,
         pins={"6": "BTN", "8": "LED", "12": "PWM", "19": "POT_W", "20": "NTC_A",
               "27": "+5V", "4": "GND", "29": "GND"},
         at=(50.8, 101.6)),

    # Fan supply: USB 5 V through a resettable fuse, bulk and ceramic decoupling at the fan connector
    dict(ref="F1", lib="Device:Polyfuse", value="PTC 0.33A hold (0ZRE0033FF)",
         fp="Fuse:Fuse_BelFuse_0ZRE0033FF_L11.4mm_W3.8mm", pins={"1": "+5V", "2": "+5V_FAN"}, at=(119.38, 45.72)),
    dict(ref="C1", lib="Device:C_Polarized", value="470uF 10V", fp="Capacitor_THT:CP_Radial_D8.0mm_P3.50mm",
         pins={"1": "+5V_FAN", "2": "GND"}, at=(139.7, 63.5)),
    C("C2", "100nF", "+5V_FAN", "GND", (149.86, 63.5)),
    dict(ref="J1", lib="Connector_Generic:Conn_01x02", value="FAN 5V (1 = +, 2 = -)",
         fp="Connector_PinHeader_2.54mm:PinHeader_1x02_P2.54mm_Vertical",
         pins={"1": "+5V_FAN", "2": "FAN_N"}, at=(193.04, 50.8)),
    # Schottky across the fan: carries the motor current when the MOSFET switches off
    dict(ref="D1", lib="Device:D", value="1N5819", fp="Diode_THT:D_DO-41_SOD81_P10.16mm_Horizontal",
         pins={"1": "+5V_FAN", "2": "FAN_N"}, at=(172.72, 63.5)),

    # Low side switch
    dict(ref="Q1", lib="Transistor_FET:IRLIZ44N", value="IRLZ44N (no heatsink needed)",
         fp="Package_TO_SOT_THT:TO-220-3_Vertical", pins={"1": "GATE", "2": "FAN_N", "3": "GND"},
         at=(172.72, 96.52)),
    R("R1", "100R", "PWM", "GATE", (139.7, 96.52)),
    R("R2", "100k", "GATE", "GND", (154.94, 114.3)),

    # Speed pot with a small filter cap on the wiper
    dict(ref="RV1", lib="Device:R_Potentiometer", value="10k lin", fp="Potentiometer_THT:Potentiometer_Alps_RK09K_Single_Vertical",
         pins={"1": "+5V", "2": "POT_W", "3": "GND"}, at=(101.6, 144.78)),
    C("C3", "100nF", "POT_W", "GND", (116.84, 144.78)),

    # NTC divider: 10k pull-up, NTC to GND
    R("R3", "10k 1%", "+5V", "NTC_A", (139.7, 134.62)),
    dict(ref="TH1", lib="Device:Thermistor_NTC", value="NTC 10k B3950 (on leads)",
         fp=R_H, pins={"1": "NTC_A", "2": "GND"}, at=(139.7, 157.48)),
    C("C4", "100nF", "NTC_A", "GND", (152.4, 157.48)),

    # Mode button and LED
    dict(ref="SW1", lib="Switch:SW_Push", value="MODE", fp="Button_Switch_THT:SW_PUSH_6mm",
         pins={"1": "BTN", "2": "GND"}, at=(25.4, 160.02)),
    R("R4", "1k", "LED", "LED_A", (175.26, 134.62)),
    dict(ref="D2", lib="Device:LED", value="LED green 3mm (AUTO)", fp="LED_THT:LED_D3.0mm",
         pins={"2": "LED_A", "1": "GND"}, at=(175.26, 157.48)),

    C("C5", "100nF", "+5V", "GND", (88.9, 63.5)),
    dict(ref="#FLG01", lib="power:PWR_FLAG", value="PWR_FLAG", fp="", pins={"1": "GND"}, at=(20.32, 30.48)),
]

kigen.generate_sch(os.path.join(OUT, NAME + ".kicad_sch"), NAME,
                   "USB Fan Speed Controller (5 V fan, 25 kHz PWM)", "A", parts,
                   "Demo project for MindModules Inner Circle")
kigen.write_project(os.path.join(OUT, NAME + ".kicad_pro"), NAME)
print("wrote schematic")
