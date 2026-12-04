# Team roles (3 or 4 people)

| Role | Owns | Hands off to |
|---|---|---|
| **Rules / backend** | `advisor.py`, `analyze.py`, `check_rules.py` | Frontend (`data.js`) |
| **Field model / breaking things** | `farm.py`, `sim.py`, the planted faults, new ways for probes to fail | Rules (a new test case or a new limit) |
| **Frontend / demo** | Dashboard, a one-screen morning message for the farmer, backup video | Pitch lead |
| **Pitch / hardware** | Talking to farmers, slides, judge Q&A, the optional sensor node | Everyone (rehearsal) |

Team of 3: the pitch lead also owns the hardware plan, and the hardware stays a plan. Team of 2: skip
the hardware and the morning message page, keep the simulator, analyzer and dashboard.

The field model person has one extra job: think like a broken probe and a muddy field. Every new
failure either becomes a case in `check_rules.py` or a line in the limits list in `SOLUTION.md`.

## Check-in questions (every 3 hours)

1. What runs end to end right now?
2. What is blocking you?
3. What can we cut?
