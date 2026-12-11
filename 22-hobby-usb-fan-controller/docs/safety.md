# Safety notes

This is a low voltage project. The only supply is a USB port at 5 V, and nothing in the circuit makes a higher voltage.
Still, a few things are worth knowing.

## USB port current

- Use a 5 V fan rated 250 mA or less. A bigger fan can overload the Nano's input diode and the USB port.
- F1 trips on a jammed or shorted fan, but it takes seconds. Do not test it on purpose with your laptop.
- If you want to run a bigger fan, power the fan from a separate 5 V adapter and only share GND with the Nano.
  That is a different design: F1, C1 and the wiring table would change.

## Fan blades

- Even small fans can nip a finger at full speed. Keep a finger guard on the fan if it is not inside a box.
- The fan can start on its own in AUTO mode, and it starts with a full speed kick. Unplug USB before you reach near the blades.

## Heat

- Nothing on this board should get warm. If Q1, D1 or F1 feels hot, unplug and check the parts and the wiring.
  The usual cause is an IRFZ44N used in place of the logic level IRLZ44N.
- AUTO mode runs the fan at full speed when the sensor fails, but it cannot fix a box that is too hot for one small fan.
  Check the temperature yourself the first few times you use it in a new place.

## Wiring

- Insulate the NTC joints and the yellow wire of a 3 wire fan with heat shrink.
- Do not let the bare board touch metal inside the box. Use standoffs or put it in a small enclosure.
