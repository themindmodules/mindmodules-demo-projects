"""Generate the 18650 capacity tester schematic (KiCad). Pure Python.
Usage: python build_capacity_sch.py <project_root>
"""
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import kigen

ROOT = sys.argv[1]
NAME = "capacity_tester"
OUT = os.path.join(ROOT, "hardware", "kicad")
os.makedirs(OUT, exist_ok=True)

R_H = "Resistor_THT:R_Axial_DIN0207_L6.3mm_D2.5mm_P10.16mm_Horizontal"
R_PWR = "Resistor_THT:R_Axial_Power_L20.0mm_W6.4mm_P25.40mm"
CDISC = "Capacitor_THT:C_Disc_D5.0mm_W2.5mm_P5.00mm"
CPOL = "Capacitor_THT:CP_Radial_D5.0mm_P2.00mm"
SW = "Button_Switch_THT:SW_PUSH_6mm"


def R(ref, value, a, b, at, fp=R_H):
    return dict(ref=ref, lib="Device:R", value=value, fp=fp, pins={"1": a, "2": b}, at=at)


def C(ref, value, a, b, at):
    return dict(ref=ref, lib="Device:C", value=value, fp=CDISC, pins={"1": a, "2": b}, at=at)


parts = [
    # Nano: D2 start/stop, D3 mode, D6 buzzer, D9 PWM setpoint, A0 battery, A1 current, A2 NTC, A4/A5 I2C LCD
    dict(ref="U1", lib="MCU_Module:Arduino_Nano_v2.x", value="Arduino Nano", fp="Module:Arduino_Nano", nc=True,
         pins={"5": "START", "6": "MODE", "9": "BUZ", "12": "SET_PWM", "18": "AREF",
               "19": "VBAT_A", "20": "ISENSE_A", "21": "NTC_A", "23": "SDA", "24": "SCL",
               "27": "+5V", "4": "GND", "29": "GND"},
         at=(45.72, 101.6)),

    # Constant current sink: op-amp forces the shunt voltage to equal the setpoint
    dict(ref="U2", lib="Amplifier_Operational:MCP601-xP", value="MCP601-I/P", fp="Package_DIP:DIP-8_W7.62mm_Socket",
         nc=True, pins={"3": "SETP", "2": "FB", "6": "OPA_OUT", "7": "+5V", "4": "GND"}, at=(127.0, 60.96)),
    dict(ref="Q1", lib="Transistor_FET:IRLIZ44N", value="IRLZ44N (on heatsink)",
         fp="Package_TO_SOT_THT:TO-220-3_Vertical", pins={"1": "GATE", "2": "DRAIN", "3": "SRC"}, at=(175.26, 60.96)),
    R("R1", "1R 3W (shunt)", "SRC", "GND", (190.5, 91.44), fp=R_PWR),
    R("R2", "1k", "SRC", "FB", (147.32, 91.44)),
    C("C1", "10nF", "OPA_OUT", "FB", (147.32, 38.1)),
    R("R3", "100R", "OPA_OUT", "GATE", (157.48, 60.96)),
    R("R4", "100k", "GATE", "GND", (162.56, 81.28)),

    # Setpoint: PWM from D9, divided and smoothed to 0..1.06 V
    R("R5", "10k", "SET_PWM", "SETP", (96.52, 38.1)),
    R("R6", "2.7k", "SETP", "GND", (96.52, 66.04)),
    dict(ref="C2", lib="Device:C_Polarized", value="10uF 16V", fp=CPOL, pins={"1": "SETP", "2": "GND"},
         at=(106.68, 66.04)),
    C("C3", "100nF", "+5V", "GND", (116.84, 91.44)),

    # Battery, fuse and reverse blocking diode
    dict(ref="BT1", lib="Device:Battery_Cell", value="18650 cell (holder)",
         fp="Battery:BatteryHolder_Keystone_1042_1x18650", pins={"1": "BAT_P", "2": "GND"}, at=(231.14, 50.8)),
    dict(ref="F1", lib="Device:Fuse", value="2A fast", fp="Fuse:Fuseholder_Clip-5x20mm_Bel_FC-203-22_Lateral_P17.80x5.00mm_D1.17mm_Horizontal",
         pins={"1": "BAT_P", "2": "BAT_F"}, at=(205.74, 38.1)),
    # Schottky in the load path: blocks the reverse current if the cell goes in backwards
    dict(ref="D1", lib="Device:D", value="1N5822", fp="Diode_THT:D_DO-201AD_P15.24mm_Horizontal",
         pins={"2": "BAT_F", "1": "DRAIN"}, at=(190.5, 38.1)),

    # Measurements
    R("R7", "100k 1%", "BAT_P", "VBAT_A", (231.14, 91.44)),
    R("R8", "27k 1%", "VBAT_A", "GND", (231.14, 114.3)),
    C("C4", "100nF", "VBAT_A", "GND", (243.84, 114.3)),
    R("R9", "1k", "SRC", "ISENSE_A", (205.74, 114.3)),
    C("C5", "100nF", "ISENSE_A", "GND", (215.9, 114.3)),
    R("R10", "100k", "+5V", "NTC_A", (205.74, 147.32)),
    dict(ref="TH1", lib="Device:Thermistor_NTC", value="NTC 10k B3950 (on heatsink)",
         fp="Resistor_THT:R_Axial_DIN0207_L6.3mm_D2.5mm_P10.16mm_Horizontal", pins={"1": "NTC_A", "2": "GND"},
         at=(205.74, 170.18)),
    C("C6", "100nF", "NTC_A", "GND", (218.44, 170.18)),
    C("C7", "100nF", "AREF", "GND", (73.66, 147.32)),

    # User interface
    dict(ref="SW1", lib="Switch:SW_Push", value="START / STOP", fp=SW, pins={"1": "START", "2": "GND"},
         at=(25.4, 160.02)),
    dict(ref="SW2", lib="Switch:SW_Push", value="MODE", fp=SW, pins={"1": "MODE", "2": "GND"}, at=(25.4, 177.8)),
    R("R11", "220R", "BUZ", "BUZ_R", (106.68, 160.02)),
    dict(ref="BZ1", lib="Device:Buzzer", value="Piezo buzzer (passive)", fp="Buzzer_Beeper:Buzzer_12x9.5RM7.6",
         pins={"1": "BUZ_R", "2": "GND"}, at=(119.38, 172.72)),
    dict(ref="J1", lib="Connector_Generic:Conn_01x04", value="LCD 16x2 I2C (GND VCC SDA SCL)",
         fp="Connector_PinHeader_2.54mm:PinHeader_1x04_P2.54mm_Vertical",
         pins={"1": "GND", "2": "+5V", "3": "SDA", "4": "SCL"}, at=(147.32, 167.64)),
    C("C8", "100nF", "+5V", "GND", (86.36, 147.32)),
    dict(ref="#FLG01", lib="power:PWR_FLAG", value="PWR_FLAG", fp="", pins={"1": "GND"}, at=(20.32, 30.48)),
]

kigen.generate_sch(os.path.join(OUT, NAME + ".kicad_sch"), NAME,
                   "18650 Battery Capacity Tester (USB 5 V, 0.25 to 1 A load)", "A", parts,
                   "Demo project for MindModules Inner Circle")
kigen.write_project(os.path.join(OUT, NAME + ".kicad_pro"), NAME)
print("wrote schematic")
