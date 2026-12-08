# Safety notes

The circuit is low voltage: USB 5 V and one Li-ion cell at 4.2 V at most. The risks come from the cell's stored energy
and from heat, not from shock.

## The cell

- An 18650 can deliver tens of amps into a short. A short through a thin wire or a ring will make it glowing hot in seconds.
  Take rings and watch straps off while you work on the load loop.
- Never test a cell that is dented, swollen, leaking, smells sweet, or has a torn wrapper. Wrap damage near the + end
  can short the can to the + cap.
- Do not test cells that read under 2.5 V before the test. The firmware refuses to start on them. Over-discharged
  Li-ion cells can grow internal shorts when they are charged again, so recycle them.
- Check the polarity mark on the holder before inserting. D1 blocks the load path if the cell is reversed, but do not rely on it.
- Do not leave a run completely unattended, and do not run it overnight on a wooden desk next to paper.
  Put the holder and heatsink on a ceramic tile or a metal tray.
- Do not connect a charger, a pack or a second cell to this circuit.

## Heat

- Q1's heatsink reaches about 50 C at 1 A in the simulator, and more in a warm room or with a smaller heatsink.
  The firmware stops at 70 C, but the heatsink stays hot for a few minutes after that.
- The shunt R1 runs hot at 1 A (1 W in a small body). Mount it on long legs, off the board, away from wires and plastic.
- The IRLZ44N tab is connected to the drain, so the heatsink is at cell voltage. Insulate it, or make sure nothing
  else touches it.

## The fuse

F1 (2 A fast, 5 x 20 mm) protects the wiring if Q1 fails short, or if something in the load loop shorts to the cell.
Without it, a shorted MOSFET would discharge the cell at whatever current the cell and wires allow. Do not replace it
with a bigger fuse or a piece of wire.

## If something goes wrong

- If anything smells hot, smokes, or the cell gets warm to the touch (over about 45 C), pull the USB cable.
  Then lift the cell out with a dry cloth or pliers. Only grab it if you can do it without risk.
- A cell that vents or burns: get away from it and let it burn out on a non-flammable surface. Use plenty of water
  to cool what is around it. Do not breathe the smoke.
