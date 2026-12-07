# Safety and failure modes

This project runs from a 12 V DC adapter. Nothing in it touches mains voltage. The adapter itself plugs
into the mains, so use a certified adapter and do not open it.

| Risk | What protects you | What you still must do |
|---|---|---|
| Strip or wiring short on the 12 V side | F1 (3 A) | Use the fuse. A 12 V 3 A adapter into a short can still melt thin wire before it limits |
| Too much strip on one channel | Nothing in software | Keep each channel at 1.5 A or less and the total at 2.5 A with a 3 A adapter |
| Thin wire on the strip side | Nothing | 0.5 mm2 (20 AWG) or thicker for strip feed and ground return |
| IRFZ44N fitted instead of IRLZ44N | Nothing | Read the part marking. The wrong part runs hot from a 5 V gate |
| MOSFET tab is live (drain) | Nothing | Keep tabs apart. Use insulating pads if they share a heatsink |
| Supply connected backwards | D1 protects the Nano | The strips and C3 are not protected. Check polarity before plugging in. C3 can be damaged by reverse voltage |
| Strips on during upload | R5 to R7 hold the gates low | Fit them |
| LED strip heat | Nothing | Mount strips on aluminium if run at full for long periods, and never on a flammable surface without a profile |

A failed MOSFET usually fails shorted, which leaves that strip on full. The fuse does not help in that
case because the current is normal. If a strip will not turn off, unplug the adapter and replace the
MOSFET.
