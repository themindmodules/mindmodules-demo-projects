# Judge Q&A (prepare honest answers)

**Is this real data?**
No. A simulator with known drivers and four planted sensor faults per day. `analyze.py` scores
itself against that ground truth. Say this first.

**Why not one camera over the whole car park?**
A camera with car detection can be cheaper per slot in an open lot and is a fair answer. It needs a
pole, a clear view, mains power and a privacy policy, and it struggles under trees and at night.
Per-slot sensors work under cover and keep no images. For a pilot we would try both.

**83% good advice is not great. Why?**
Two reasons. A sensor stuck on "free" is only caught once enough cars park around it, a median of
87 minutes into the day. And the page refreshes once a minute, so two drivers can be sent to the same
slot. Both have fixes we have not built: an "I parked in B09" button, and spreading drivers over the
top three slots instead of always the top one.

**What about false alarms?**
PASSED-OVER flags about 2.7 healthy slots a day out of 96 in the simulator. Each one hides one free
slot until a car parks there. We chose that over catching the stuck sensor later. The table in
`SOLUTION.md` shows the trade-off.

**How do you know the thresholds work?**
Only on simulated data. `check_rules.py` runs hand-made cases for each rule and 30 random days. Real
bounce times, blip rates and battery life must be measured on real sensors before trusting them.

**What does a sensor cost and how long does the battery last?**
We have not built one. `HARDWARE_PLAN.md` has the plan and a rough power estimate. Say clearly that
it is an estimate.

**Business model?**
Do not invent numbers. Options: sell to campuses as a service with sensors included, or offer the
software on top of sensors they already have. Both are hypotheses for a pilot.

**What did you build in 24 hours versus plan?**
Built and run: simulator, analyzer with four rules, self-test and dashboard. Planned: sensor nodes,
gateway, gate sign. Change this answer to match what you actually built.
