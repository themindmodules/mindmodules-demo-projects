# Hardware plan (optional, design only, not built or tested in this package)

The demo needs only a laptop. This plan is for a small pilot: five sensor nodes on five slots and one
gateway, all low voltage.

## Block diagram

```
slot node (x5)                                  gateway
1 x 18650 cell or 3 x AA (3.0 to 4.5 V)         USB 5 V adapter
   |                                               |
low dropout 3.3 V regulator                     ESP32 dev board + LoRa module
   |                                               |
small MCU + LoRa module + distance sensor  ---> Wi-Fi to the laptop running analyze.py
```

## Suggested parts per node

| Part | Notes |
|---|---|
| Low power MCU board with a LoRa radio | Sleeps between readings |
| Ultrasonic or IR distance sensor that runs at 3.3 V | On the kerb facing up, or on the ceiling in a covered car park |
| 18650 cell with a protection board, or 3 x AA alkaline | Nothing above 4.5 V on the node |
| Weatherproof box (IP65 class) | Open car parks get rain |

## Power budget (estimate, check against your parts' datasheets)

A node that wakes once a second for a 20 ms reading at about 15 mA, sleeps at about 20 uA, and sends
a short LoRa message on each change plus a heartbeat every 5 minutes averages very roughly 0.4 to
0.6 mA. On a 2500 mAh cell that is in the region of 6 months. This is arithmetic only. Real sensor
current and radio time on air must be measured.

## Safety rules

1. Battery or USB 5 V only. No mains anywhere near a slot.
2. Use protected 18650 cells from a known brand in a proper holder. Never leave a bare cell in a
   sealed box in direct sun.
3. Mount nodes where a wheel cannot crush them, or use a ceiling mount under cover.
4. Get written permission from the estates office before fixing anything to the ground.

## Firmware outline

1. Wake every second, read the distance, decide "car" or "no car" with a fixed threshold.
2. If the decision changed, send a change message. Every 5 minutes send a heartbeat anyway.
3. Keep debouncing and all health rules on the server, so the node stays simple and cheap.
