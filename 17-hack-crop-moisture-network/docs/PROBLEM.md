# Problem

A small farmer with four plots waters by habit: every third morning, the same amount, unless it
rained hard the day before. Some plots get far more water than the crop can use, and it drains
below the roots with the fertiliser in it. Other plots on light soil run dry between waterings in a
hot spell. Pumping costs diesel or electricity, and in many places the water itself is limited.

## Who has it

- **Small and medium farmers** who pump from a well, a canal or a tank. Ask at your venue or call
  someone who farms and write down real numbers. Do not quote ours: we have none.
- **Farm workers** who walk the field to decide. A finger in the soil works, but nobody does it on
  every plot every day.
- **Extension officers and cooperatives** who give advice to many farms and cannot visit each one.

## Why the obvious fix is not enough

Cheap capacitive soil moisture probes cost very little, so "put a sensor in every plot" looks like
the whole answer. It is not. In the field these probes:

1. **get pulled up** by animals, tools or a tractor, and then read almost dry air,
2. **drift**: water creeps into a badly sealed probe and it reads wetter week after week,
3. **freeze**: a firmware or ADC hang sends the same number forever,
4. **go quiet** when the battery runs flat,
5. **disagree** with each other a little anyway, because soil is never the same from one metre to
   the next.

One probe pulled out of the soil makes the plot look bone dry, and the pump runs for nothing. One
probe drifting wet makes the plot look fine while the crop starts to suffer. A farmer who sees
wrong advice twice stops looking at the app.

## What we want

One line per plot every morning: "water 18 mm on P1", "no water today on P3", or "rain is
forecast, wait". The advice must stay right with a few broken probes in the field. When a probe is
not trusted, the system must say so in plain words and stop using it, and the farmer must get a
short list of what to fix.

## Questions to ask at the venue (hours 1 to 3)

1. How do you decide when to water today? How much do you put on?
2. What does one hour of pumping cost you?
3. Which plot dries out first in a hot week?
4. Have you used a sensor or an app before? Why did you stop?
