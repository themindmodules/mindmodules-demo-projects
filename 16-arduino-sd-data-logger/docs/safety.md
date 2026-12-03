# Safety and failure modes

This project runs from a 9 to 12 V DC adapter. Nothing in it touches mains voltage.

| Risk | What protects you | What you still must do |
|---|---|---|
| Hold-up capacitor fitted backwards | Nothing. A reversed electrolytic can vent | Check the stripe (negative) on C1 before the first power up |
| 4700 uF inrush when you plug in | D1 handles a 25 A surge; most adapters current limit | Do not hot-plug into a bench supply set to a high current limit without a series resistor or a soft start |
| Supply above 12 V | Nothing in software | The Nano regulator is rated about 15 V and gets hot above 12 V. Stay at 9 to 12 V |
| Analog input above 5 V or below 0 V | Optional 1 kohm series resistor limits the clamp current | Keep every sensor output inside 0 to 5 V. Never wire a 12 V signal straight to A0 to A2 |
| Card pulled while a write is running | The file system can be left with a wrong file size or a lost block | Press the button first and wait for the LED to go solid before pulling the card |
| Power lost during a write | Supply monitor closes the file early; every line has a checksum | Expect the last few seconds to be missing after a hard power cut. See the design notes |
| C1 holds charge after unplugging | It drains through the Nano in a second or two | Wait for the LEDs to go out before you touch the board |

The power fail handling lowers the risk of a damaged file. It does not remove it. Back up the card
before you rely on long recordings, and check the files with `tools/check_log.py`.
