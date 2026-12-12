# Safety and limits

This project runs from a 5 V DC adapter. Nothing in it touches mains voltage. The adapter itself plugs
into the mains, so use a certified adapter and do not open it.

## This is a demo, not a security product

- It checks only the card's UID. UIDs are not secret. They can be read from a distance of a few
  centimetres and copied onto "magic" cards that let you set any UID. Anyone with a cheap cloning
  tool can get past this lock. Real access systems use cards with cryptographic authentication.
- The wiring to the solenoid is the weak point anyway. Anyone who can reach J2 or Q1 can open the
  lock with a battery.
- Use it to learn, for a cupboard, a box or a prop. Do not use it to protect anything valuable.

## Never on an escape route

A solenoid lock of this kind is locked when it has no power. In a power cut, a crash of the Nano or a
blown fuse, the door stays locked. **Do not fit it to any door that people may need to leave through,
and never to a fire exit.** Always keep a mechanical way to open the door from both sides.

## Electrical

| Risk | What protects you | What you still must do |
|---|---|---|
| Short on the 5 V side | F1 (2 A) | Use the fuse. A 2 A adapter into a short can still heat thin wire |
| Solenoid drawing more than expected | F1 | Measure the coil resistance before you start. Under 3.5 ohm needs a bigger adapter and fuse |
| Coil heat from long on time | Heat budget in the firmware | Check the solenoid's duty rating. A failed MOSFET can hold it on, see below |
| Reader damaged by 5 V logic | Dividers R1 to R8, separate 3.3 V regulator | Fit the 1k on the Nano side and the 2.2k to GND. Measure before plugging in the reader |
| Adapter reversed | D2 protects the Nano, regulator and reader | The solenoid, buzzer and C1 are not protected. C1 can be damaged by reverse voltage. Check polarity |
| Lock clicking during upload | R10 holds the gate low | Fit it |
| MOSFET tab is the drain | Nothing | Keep it away from other metal |

## When the MOSFET fails

A MOSFET usually fails shorted. The solenoid then stays on, the door stays open and the coil heats up
with no limit, because the firmware no longer controls it. The fuse does not help because the current
is normal. If the lock does not drop after an opening, unplug the adapter and replace Q1. If the lock
is mounted where you can not see it, check now and then that it drops.

## Solenoid temperature

A 5 V coil held on continuously runs at about 5 W, which is enough to make a small solenoid too hot to
touch and to soften plastic parts around it. The default heat budget limits the average to 20 % duty.
Do not raise `OPEN_MS` or `HEAT_MAX_MS` without checking the datasheet of your solenoid.
