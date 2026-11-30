# 3-minute pitch (6 slides, 30 seconds each)

**Slide 1: Hook.**
"This morning at 08:45 the car park was full. One of us drove round it three times. The app said the
slot next to the library was free. It was not. Its sensor was lying."
(Use your own real story or a quote from someone at the venue.)

**Slide 2: Why sensors alone fail.**
"Everyone puts a sensor on every slot. Cheap sensors bounce, blink at passing cars, die and get
stuck. One stuck sensor on a popular slot sends driver after driver to a taken space, and nobody
trusts the sign after that."

**Slide 3: Our solution.**
"SlotSense: debounce every reading, four simple health rules that stop trusting bad sensors, and a
sign at each gate that says exactly which slot to drive to."

**Slide 4: Live demo (the most important slide).**
Open the dashboard at 08:40, gate G1, going to the Library. Tick "show the real state". Say:
"This is a simulated day. We planted four broken sensors. At 08:40 the system sends you to B09, and
B09 is really taken: its sensor never sees a car. Now drag to 09:20. Cars kept parking around B09 and
never in it, so the PASSED-OVER rule caught it, and you are sent to a slot that really is free."
Then point at the flags table and the score table: "Over 30 simulated days, good advice goes from
54% to 83%."
(Say "simulated" before anyone asks.)

**Slide 5: How it works.**
The diagram and rule table from `SOLUTION.md`. "Every flag comes with one sentence a caretaker
understands. No cameras, no number plates."

**Slide 6: Roadmap and ask.**
"Next: five real sensors on five real slots for a week, to measure bounce, blips and battery life.
Then one zone. We need permission for one row in the staff car park."

## Delivery tips

- Run the demo from `file://` so venue Wi-Fi cannot break it.
- Practise the 08:40 to 09:20 drag until it takes ten seconds.
- Do not claim minutes saved per driver. You did not measure it.
