# Hardware plan (optional, design only, not built or tested in this package)

The demo needs only a laptop. This plan is for a small pilot: two plots with three probes each, and
one gateway. Everything is low voltage: one Li-ion cell per node and a USB 5 V adapter for the
gateway. The parts list is in `bom.csv`.

## Block diagram

```
probe node (x6)                                  gateway
1 x protected 18650 cell (3.0 to 4.2 V)          USB 5 V adapter
  + optional 5 to 6 V 1 W solar panel and         |
    a 1-cell charger board                      ESP32 dev board + LoRa module
   |                                               |
low dropout 3.3 V regulator                     Wi-Fi or USB serial to the laptop running analyze.py
   |
small MCU + LoRa radio + capacitive soil probe
```

## Node wiring (per node)

| From | To | Notes |
|---|---|---|
| Cell + (through the holder) | Regulator input | Cell must have a protection board |
| Regulator 3.3 V out | MCU 3V3, probe VCC through an MCU pin or a small switch | Power the probe only while reading |
| Probe signal | MCU ADC input | Read 10 times and average |
| Cell + | Resistor divider (two 100 k) to a second ADC input | Battery voltage for LOW-BATT |
| All grounds | Common ground | |

## Power budget (estimate, check against your parts' datasheets)

A node that wakes once an hour, powers the probe for about 200 ms at about 30 mA, sends one short
LoRa message (about 100 ms at about 120 mA) and sleeps at about 20 uA averages very roughly 0.03 mA.
On a 2500 mAh cell that is several years on paper, so the cell's own self-discharge becomes the limit. This is arithmetic only. Many dev boards draw
several mA in sleep through their USB chip, LED and regulator, which cuts this to a few weeks. Measure
the real sleep current before you trust any number, and use the LOW-BATT flag in the meantime.

## Safety rules

1. Battery, small solar panel or USB 5 V only. No mains anywhere in the field.
2. Use protected 18650 cells from a known brand in a proper holder. Never leave a bare cell in a
   sealed box in direct sun. Put the box in the shade of the crop or under a small cover.
3. Seal the cable gland and the top of the probe where the electronics are. Only the marked part
   of the probe goes in the soil.
4. Mark every node with a tall stake so it is not hit by a tool or a tractor.
5. Ask the farmer before you put anything in the field, and take it all out at the end.

## Firmware outline

1. Wake every hour. Switch the probe on, wait 100 ms, read the ADC 10 times, switch it off.
2. Read the battery voltage.
3. Send one message: node id, raw count, battery volts.
4. Sleep. Keep all calibration, health rules and advice on the server so the node stays simple.

## Calibration (one hour per soil type)

1. Read the probe in open air and in a glass of water. These are the two ends of the scale.
2. Push a tin of known volume into the soil next to the probe to take a sample. Weigh it, dry it
   in an oven at low heat, weigh it again. Water lost in grams divided by the tin volume in cm3 is the
   water content the probe should have read.
3. Do this on a wet day and a dry day, and use the two points to correct `RAW_AIR` and `RAW_PER_VWC` in `farm.py` for that soil.
