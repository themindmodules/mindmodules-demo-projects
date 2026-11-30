# Team roles (3 or 4 people)

| Role | Owns | Hands off to |
|---|---|---|
| **Rules / backend** | `campus.py`, `analyze.py`, `check_rules.py` | Frontend (`data.js`) |
| **Simulation / breaking things** | `sim.py`, the planted faults, new ways for sensors to fail | Rules (a new test case or a new limit) |
| **Frontend / demo** | Dashboard, gate sign page, backup video | Pitch lead |
| **Pitch / hardware** | Interviews at the venue, slides, judge Q&A, the optional sensor node | Everyone (rehearsal) |

Team of 3: the pitch lead also owns the hardware plan, and the hardware stays a plan. Team of 2: skip
the hardware and the gate sign page, keep the simulator, analyzer and dashboard.

The simulation person has one extra job: think like a broken sensor. Every new failure either
becomes a case in `check_rules.py` or a line in the limits list in `SOLUTION.md`.

## Check-in questions (every 3 hours)

1. What runs end to end right now?
2. What is blocking you?
3. What can we cut?
