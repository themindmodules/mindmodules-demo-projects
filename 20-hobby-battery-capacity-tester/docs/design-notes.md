# Design notes

## Block diagram

```
 18650 (+) --- F1 2A --- D1 1N5822 ---> Q1 drain
    |                                    Q1 IRLZ44N
    |                                    Q1 source ---+--- R1 1R shunt --- GND = cell (-)
    |                                                 |
    +-- R7 100k --+-- A0                              +-- R9 1k --+-- A1
                 R8 27k                               |          C5 100nF
                  |                                   +-- R2 1k -- U2 (-)
                 GND                                              U2 MCP601 --- R3 100R --- Q1 gate
 D9 PWM --- R5 10k --+--- U2 (+)                                  C1 10nF from U2 out to U2 (-)
                    R6 2.7k  C2 10uF                              R4 100k gate to GND
                     |        |
                    GND      GND
```

## Constant current load

U2 drives the gate of Q1 until the voltage on the shunt equals the setpoint on its + input.
So the load current is

```
I_load = V_set / R1        (R1 = 1 ohm, so 1 mV of setpoint = 1 mA)
```

The setpoint comes from D9. The PWM swings 0 to 5 V and R5 / R6 divide it down:

```
V_set = 5 V x duty x 2.7k / (10k + 2.7k) = 1.063 V x duty
duty for 1000 mA = 1.000 / 1.063 = 0.94   (240 of 255)
duty for  500 mA = 120 of 255
duty for  250 mA =  60 of 255
```

Timer1 runs 8-bit phase-correct PWM with no prescaler: 16 MHz / 510 = 31.4 kHz.
R5 and R6 in parallel are 2.13k, and with C2 (10 uF) the filter corner is 7.5 Hz (time constant 21 ms).
The worst case ripple at 50 percent duty is about

```
ripple = 1.063 V x 0.25 / (31.4 kHz x 2.13k x 10 uF) = 0.4 mV p-p   (0.4 mA)
```

The USB rail is rarely exactly 5.00 V, so the feed-forward duty is only a first guess.
Every 250 ms the firmware reads the real shunt voltage and adds `16/256` of a duty step per mA of error.
One duty step is about 4.2 mA, so the loop gain per tick is about 0.26. The analog filter settles in about 0.1 s,
well inside one 250 ms tick, so the loop settles in a few seconds without overshoot.
The simulator shows the logged current within 3 mA of target at all three settings, with the rail set to 4.92 V.

### Why these parts

- **MCP601**: single op-amp in DIP-8 that runs from 5 V. Its output swings almost to the rails, and its inputs work down to 0 V.
  An LM358 also works if you only need 250 and 500 mA. Its output tops out near 3.5 V, which can be marginal for 1 A.
- **IRLZ44N**: logic-level MOSFET in TO-220. At 1 A it needs about 2.5 to 3 V on the gate, so 5 V op-amp drive is plenty.
  It is used here as a linear pass element, so heat matters more than Rds(on). Any logic-level TO-220 N-MOSFET rated
  above 20 V and 5 A, with a safe operating area that covers 4 V at 1 A DC, will do.
- **C1, R2, R3**: R3 isolates the op-amp from the gate capacitance (about 1.7 nF). C1 with R2 makes the op-amp
  an integrator above a few kHz, so the loop stays stable with a long battery lead.
- **R4**: holds the gate low when the Nano is unplugged or still booting. With no USB power the load is off.
- **D1 1N5822**: if the cell goes in backwards, the MOSFET body diode and the shunt would short it (about 3 A),
  and the op-amp input would be pulled 3 V below ground. D1 blocks that path. Its 0.4 V drop also takes heat off Q1.

### Headroom at the end of a run

At 1 A and a 2.8 V cut-off the load path needs D1 0.45 V + shunt 1.0 V + Q1 about 0.05 V + wiring about 0.05 V = 1.55 V.
That leaves more than a volt in hand, so the current holds right to the end.

## Heat

Q1 burns whatever voltage is left over:

```
P_Q1 = (V_cell - V_D1 - I x R1 - I x R_wiring) x I
1000 mA, fresh cell: (4.2 - 0.45 - 1.0 - 0.05) x 1.0 = 2.7 W
 500 mA, fresh cell: (4.2 - 0.40 - 0.5 - 0.03) x 0.5 = 1.6 W
 250 mA, fresh cell: about 0.85 W
```

With a finned TO-220 heatsink of about 9 C/W, 2.7 W gives about 25 C rise. Junction to case (about 1.4 C/W) and the
pad add a few more degrees. The simulator uses 9 C/W with a 5 minute time constant and reaches 47 C on the heatsink
at 1 A in a 25 C room. A small clip-on heatsink (20 C/W or worse) is fine at 250 mA but will trip the 70 C limit at 1 A.

The shunt dissipates I squared R: 1 W at 1 A, 0.25 W at 500 mA. Use a 3 W or 5 W part and keep it off the board
on longer legs. A cement resistor can drift by 1 to 2 percent when hot because of its tempco. A wirewound or
metal-film power resistor is better if you care about the last percent at 1 A.

## Measurements (ADC with the internal 1.1 V reference)

| Channel | Scaling | One ADC step |
|---|---|---|
| A0 battery | 100k / 27k divider, ratio 0.2126, full scale 5.17 V | 5.06 mV |
| A1 current | 1 ohm shunt through R9 / C5 filter, full scale 1100 mA | 1.07 mA |
| A2 NTC | 10k NTC to GND, 100k to +5V | about 0.35 C near 70 C |

Each reading is the sum of 16 conversions after one throw-away read, so noise averages out.
The battery divider draws 33 uA from the cell, which is under 0.3 mAh over a 10 hour run.
When the Nano is unpowered the A0 pin sees at most 0.9 V through 100k, so no current flows into its protection diodes.

**Sense the cell at the holder.** Take a separate thin wire from the holder's + tab to R7, and from the - tab to the
Nano GND. The 1 A load current then does not flow in the sense wires, so the voltage you read is the cell voltage
and not the cell minus the lead drop. See `build-perfboard.md`.

### NTC choice

With 47k in series the 1.1 V reference saturates below about 19 C, so the display would read nothing in a cool room.
With 100k it saturates only below about 2.5 C. At 70 C the NTC is 1.76k and the pin sits at 86 mV.
The divider runs from the 5 V rail while the ADC uses the internal reference, so a low rail makes the temperature
read slightly high. That errs on the safe side.

## Calibration (two numbers at the top of the sketch)

1. **VREF_MV.** The ATmega328 internal reference is 1.1 V nominal, but each chip is somewhere from 1.0 to 1.2 V.
   With the sketch running, measure the AREF pin to GND with a meter. That is the reference. Enter it in mV.
2. **SHUNT_MOHM.** Start a 500 mA run with a meter in series with the cell. If the meter says 490 mA and the LCD says
   500 mA, multiply SHUNT_MOHM by 500 / 490 (1000 becomes 1020). Upload and check again.

The simulator shows why this matters. With the real reference at 1085 mV and the sketch left at 1100 mV, the counted
capacity is 1.4 percent high. With VREF_MV set to 1085 the error drops to 0.1 percent or less.

## Charge and energy counting

Every 250 ms the logic adds `I x dt` in mA x ms to a remainder and moves whole micro-amp-hours out of it
(1 uAh = 3600 mA x ms). Energy works the same way with `V x I / 1000` in mW. Everything is 32-bit integers,
so nothing is lost to float rounding even on a 16 hour run. The 32-bit counters overflow at 4.29 million mAh.

## Internal resistance

```
R_int = (V_open - V_load) / I_load      taken 2 s after the load turns on
```

V_open is read with the load off, just before the start. Two seconds in, the reading includes a little of the cell's
chemical polarisation, so it reads higher than a 1 kHz AC meter. Use it to compare cells with each other,
not against a datasheet AC figure. A healthy new 18650 is usually 30 to 80 mOhm. Over about 150 mOhm means it is worn.

## Stop rules (from `capacity_logic.h`)

| Check | Value | Why |
|---|---|---|
| Start refused under | 2.5 V | Cell is over-discharged. Charging it again carries a risk, so do not use it in a pack |
| Start refused over | 4.35 V | Not a standard Li-ion cell, or the divider is wired wrong |
| Cut-off | 2.8 / 3.0 / 3.2 V, 3 readings in a row | One reading can dip on noise or a contact wobble |
| No cell | under 0.5 V | Cell pulled out mid-run |
| No current | under half the target after 3 s | Blown fuse, open diode, bad MOSFET or loose wire |
| Hot | 70 C on the heatsink | Protects Q1 and stops you from burning a finger |
| Time limit | 16 h | A 3500 mAh cell at 250 mA takes about 14 h |

The cut-off is measured with the load on, which is how cell datasheets rate capacity.

## Simulation results

`tools/capacity_sim.py` contains a line by line Python port of `capacity_logic.h` (same integer maths). It drives the
port with a simple model:

- open circuit voltage against state of charge for a typical NMC 18650 (rough curve from public datasheets)
- 80 mOhm internal resistance
- USB rail at 4.92 V feeding the PWM divider
- 10-bit ADC with 16 times oversampling
- heatsink at 9 C/W with a 5 minute time constant, room at 25 C

| Run | Ends | Tester counted | True charge in model | Error | Peak heatsink |
|---|---|---|---|---|---|
| 500 mA, 2500 mAh cell, VREF_MV not calibrated (real 1085, set 1100) | cutoff, 5.00 h | 2498 mAh | 2464 mAh | +1.4 % | 39 C |
| 500 mA, 2500 mAh cell, calibrated | cutoff, 4.92 h | 2460 mAh | 2459 mAh | +0.1 % | 39 C |
| 1000 mA, 2500 mAh cell, calibrated | cutoff, 2.45 h | 2453 mAh | 2453 mAh | 0.0 % | 47 C |
| 250 mA, 3500 mAh cell, calibrated | cutoff, 13.77 h | 3442 mAh | 3446 mAh | -0.1 % | 33 C |

The internal resistance reads 79 to 81 mOhm against the 80 mOhm in the model. The true charge is a little under the
model capacity because the run stops when the voltage under load reaches the cut-off, before the cell is fully empty.

These numbers check the logic and the maths. They do not show how a real cell, a real Nano reference or a real
heatsink behaves. The sample log is in `tools/sample/sim_500ma.csv` and its curve in `docs/sim-discharge-500ma.svg`.

![Simulated discharge](sim-discharge-500ma.svg)

## Limits and ideas for v2

- One cell at a time, discharge only. A TP4056 charger stage would allow a full charge, rest, discharge cycle.
- A 4-wire holder (separate sense contacts) would make the voltage and resistance readings better than the
  thin sense wires on a normal holder.
- An SD card would remove the need for a PC during long runs (see project 16 in this repo for an SD logger).
- A small 5 V fan on the heatsink would make 1 A runs comfortable. Above 1 A you need a bigger MOSFET, a bigger
  heatsink and a smaller shunt.
- The ATmega internal reference drifts a little with temperature. An external 1.024 V or 2.048 V reference on AREF
  would make the calibration hold better.
