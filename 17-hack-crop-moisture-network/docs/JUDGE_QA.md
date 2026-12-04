# Judge Q&A (prepare honest answers)

**Is this real data?**
No. A simulator with typical soil and crop numbers, a made-up weather season and four broken probes
planted on purpose. `analyze.py` scores itself against the true soil water. Say this first.

**Why three probes per plot? That triples the cost.**
With one probe you cannot tell a broken probe from a dry plot. With two you can see that they
disagree but not which one is wrong. Three is the smallest number that gives a majority. A pilot
should test whether two probes plus a weekly hand check is good enough for small plots.

**The fixed schedule had fewer stress hours. Why is yours better?**
It is not better on stress. It is better on water: about 35% less water and a third of the
drainage loss, for the same crop water use, in the simulator. The fixed schedule avoids stress by
over-watering. If the crop cannot take any stress, raise the refill target in `advisor.py` and the
water use goes up. That is a choice for the farmer, and the dashboard shows both.

**Why is the plain average so bad?**
Because one broken probe moves the average a lot when there are only three. A probe out of the soil
reads near zero, so the plot always looks dry and gets water every day. That is the problem the
health rules exist to solve.

**How do you know the thresholds work?**
Only on simulated data. `check_rules.py` runs hand-made cases for each rule and 20 random seasons.
Real probe drift, noise, and the way neighbours disagree after heavy rain must be measured in a real
field before trusting any of them.

**Drift takes a week to catch. Is that acceptable?**
In the simulator the crop barely notices: a small drift moves the median of three probes very little.
Catching it sooner raises false alarms (the table in `SOLUTION.md`). A monthly hand check with a
simple soil sample also catches it.

**What does a node cost and how long does the battery last?**
We have not built one. `HARDWARE_PLAN.md` has the plan and a rough power estimate. Say clearly that
it is an estimate, and that the sleep current of most dev boards is far higher than the bare chip.

**Why not use satellite data or a weather model only?**
A weather model gives crop water use, and we use it. It does not know when you last watered or how
much rain your field really got. A probe does. The two together are the point.

**Business model?**
Do not invent numbers. Options: a cooperative owns the gateway and rents nodes per season, or the
software runs free on top of probes that farmers already have. Both are hypotheses for a pilot.

**What did you build in 24 hours versus plan?**
Built and run: field model, simulator, health rules, advice, self-test and dashboard. Planned:
sensor nodes, gateway, SMS message. Change this answer to match what you actually built.
