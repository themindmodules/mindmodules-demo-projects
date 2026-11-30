# Problem

At 08:45 on a weekday, a campus car park with 96 slots is full or nearly full. Drivers who arrive
then crawl along every aisle looking for the one free slot, often twice. They block the aisles for
people leaving, they are late for the first lecture, and some give up and park on the road.

## Who has it

- **Students and staff who drive in.** Searching costs them time on every bad morning. Ask at your
  venue and write down real numbers. Do not quote ours: we have none.
- **Security staff at the gate.** They cannot see which zone has space, so they wave everyone in.
- **The estates office.** They only know the car park is "always full", not when or where.

## Why the obvious fix is not enough

Putting a cheap sensor on every slot looks like the whole answer. It is not. Cheap ultrasonic and IR
slot sensors:

1. **bounce** for a few seconds while a car settles,
2. **blip** when a car drives past an empty slot,
3. **die** (battery, radio) and simply go quiet,
4. **flap** with a loose wire, toggling every minute,
5. **get stuck**: dirt or a leaf makes one always see a car, a knock makes one never see a car.

The last case is the worst. A sensor stuck on "free" in a popular slot sends driver after driver to
a slot that is already taken, and people stop trusting the sign in one morning.

## What we want

A sign at each gate and a phone page that say "go to B09, it is free", and that are right most of
the time even with a few broken sensors in the lot. When a sensor is not trusted, the system must
say so and stop using it, and the maintenance team must get a short list of what to fix.

## Questions to ask at the venue (hours 1 to 3)

1. What time does the car park fill on a normal day?
2. Which entrance and which building do most people use?
3. How long did your worst search take this month?
4. Would you trust a sign that was wrong once? Twice?
