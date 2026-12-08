// capacity_logic.h
// All decisions for the 18650 capacity tester. No hardware calls, so it can be
// unit tested on a PC and mirrored in tools/capacity_sim.py.
//
// Units: millivolts, milliamps, milliseconds, tenths of a degree C.
// Charge and energy are counted in whole micro-amp-hours and micro-watt-hours
// with an integer remainder, so nothing is lost to float rounding over a 16 hour run.
#ifndef CAPACITY_LOGIC_H
#define CAPACITY_LOGIC_H

#include <stdint.h>
#include <math.h>

namespace cap {

// ---------- hardware scaling (edit these after calibration, see docs/design-notes.md) ----------
const uint16_t OVERSAMPLE = 16;            // ADC reads summed per measurement
const uint32_t ADC_SUM_FULL = 1023UL * OVERSAMPLE;
const uint32_t DIV_TOP_OHM = 100000UL;     // R7
const uint32_t DIV_BOT_OHM = 27000UL;      // R8
const uint32_t NTC_SERIES_OHM = 100000UL;  // R10 from +5V
const uint32_t NTC_R25_OHM = 10000UL;
const float NTC_BETA = 3950.0f;
const uint16_t RAIL_MV = 5000;             // assumed +5V rail for the NTC divider

// PWM setpoint path: D9 (0..5 V) -> R5 10k / R6 2.7k -> about 1.063 V at 100 % duty
const uint32_t SET_TOP_OHM = 10000UL;
const uint32_t SET_BOT_OHM = 2700UL;

// ---------- limits ----------
const uint16_t NO_CELL_MV = 500;      // below this there is no cell in the holder
const uint16_t MIN_START_MV = 2500;   // refuse to discharge a cell that is already this flat
const uint16_t MAX_START_MV = 4350;   // above this it is not a normal Li-ion cell (or the divider is wrong)
const int16_t HOT_C10 = 700;          // 70.0 C on the heatsink stops the test
const uint8_t LOW_SAMPLES = 3;        // consecutive readings under cut-off before we stop
const uint32_t RINT_AT_MS = 2000;     // internal resistance is taken 2 s after load on
const uint32_t CURRENT_CHECK_MS = 3000;
const uint32_t MAX_RUN_MS = 16UL * 3600UL * 1000UL;  // 3500 mAh at 250 mA is 14 h
const int32_t KI = 16;                // regulator gain, duty/256 per mA of error per tick

const uint8_t N_CURRENTS = 3;
const uint16_t CURRENTS_MA[N_CURRENTS] = {250, 500, 1000};
const uint8_t N_CUTOFFS = 3;
const uint16_t CUTOFFS_MV[N_CUTOFFS] = {2800, 3000, 3200};

enum State : uint8_t { IDLE = 0, RUNNING, DONE, FAULT };

enum Reason : uint8_t {
  R_NONE = 0,
  R_CUTOFF,      // DONE: reached the cut-off voltage (the normal end)
  R_USER,        // DONE: stopped with the button
  R_TIMEOUT,     // DONE: 16 hour limit
  R_HOT,         // FAULT: heatsink too hot
  R_NO_CELL,     // FAULT: no cell, or it was pulled out
  R_OVERVOLT,    // FAULT: start refused, voltage too high
  R_TOO_LOW,     // FAULT: start refused, cell already flat
  R_NO_CURRENT   // FAULT: load does not reach half the target (fuse, MOSFET or wiring)
};

struct Sample {
  uint16_t batMv;
  uint16_t loadMa;
  int16_t tempC10;
};

struct Tester {
  State state;
  Reason reason;
  uint8_t curIdx;
  uint8_t cutIdx;
  uint32_t elapsedMs;
  uint32_t uAh;
  uint32_t remMaMs;   // remainder below 1 uAh (1 uAh = 3600 mA*ms)
  uint32_t uWh;
  uint32_t remMwMs;   // remainder below 1 uWh (1 uWh = 3600 mW*ms)
  uint16_t openMv;
  uint16_t rintMohm;
  bool rintDone;
  uint8_t lowCount;
  int32_t pwmAcc;     // duty * 256
  Sample last;
};

// ---------- conversions ----------
inline uint16_t sumToPinMv(uint32_t adcSum, uint16_t vrefMv) {
  return (uint16_t)((adcSum * vrefMv + ADC_SUM_FULL / 2) / ADC_SUM_FULL);
}

inline uint16_t sumToBatteryMv(uint32_t adcSum, uint16_t vrefMv) {
  // pin mV scaled back up by the divider ratio (127/27)
  uint32_t num = adcSum * vrefMv;                    // max 16368 * 1200, fits easily
  num = num / 16 * ((DIV_TOP_OHM + DIV_BOT_OHM) / 1000UL);
  uint32_t den = (ADC_SUM_FULL / 16) * (DIV_BOT_OHM / 1000UL);
  return (uint16_t)((num + den / 2) / den);
}

inline uint16_t sumToLoadMa(uint32_t adcSum, uint16_t vrefMv, uint16_t shuntMohm) {
  uint32_t pinMv = sumToPinMv(adcSum, vrefMv);
  return (uint16_t)((pinMv * 1000UL + shuntMohm / 2) / shuntMohm);
}

// NTC on the low side of a divider from +5V. Returns tenths of a degree.
// A saturated reading (cold, or NTC missing) returns -999 which never trips the hot limit.
inline int16_t sumToTempC10(uint32_t adcSum, uint16_t vrefMv) {
  uint32_t mv = sumToPinMv(adcSum, vrefMv);
  if (adcSum >= ADC_SUM_FULL - OVERSAMPLE || mv >= RAIL_MV) return -999;
  if (mv == 0) return 1500;  // shorted NTC: report very hot so the test stops
  float r = (float)NTC_SERIES_OHM * (float)mv / (float)(RAIL_MV - mv);
  float invT = 1.0f / 298.15f + logf(r / (float)NTC_R25_OHM) / NTC_BETA;
  float c = 1.0f / invT - 273.15f;
  if (c > 150.0f) c = 150.0f;
  return (int16_t)(c * 10.0f + (c >= 0 ? 0.5f : -0.5f));
}

// Duty (0..255) that should give roughly the wanted current with a 1 ohm shunt.
inline uint8_t feedForwardDuty(uint16_t ma, uint16_t shuntMohm) {
  // V_set = 5000 * d/255 * 2.7/12.7 must equal ma * shunt
  uint32_t mvNeeded = (uint32_t)ma * shuntMohm / 1000UL;
  uint32_t d = (mvNeeded * 255UL * (SET_TOP_OHM + SET_BOT_OHM) + (uint32_t)RAIL_MV * SET_BOT_OHM / 2)
               / ((uint32_t)RAIL_MV * SET_BOT_OHM);
  return d > 255 ? 255 : (uint8_t)d;
}

// ---------- tester ----------
inline void init(Tester &t) {
  t.state = IDLE;
  t.reason = R_NONE;
  t.curIdx = 1;   // 500 mA
  t.cutIdx = 1;   // 3.0 V
  t.elapsedMs = 0;
  t.uAh = t.remMaMs = t.uWh = t.remMwMs = 0;
  t.openMv = 0;
  t.rintMohm = 0;
  t.rintDone = false;
  t.lowCount = 0;
  t.pwmAcc = 0;
  t.last.batMv = 0;
  t.last.loadMa = 0;
  t.last.tempC10 = 0;
}

inline uint16_t targetMa(const Tester &t) { return CURRENTS_MA[t.curIdx]; }
inline uint16_t cutoffMv(const Tester &t) { return CUTOFFS_MV[t.cutIdx]; }
inline uint16_t capacityMah(const Tester &t) { return (uint16_t)(t.uAh / 1000UL); }
inline uint32_t energyMwh(const Tester &t) { return t.uWh / 1000UL; }
inline bool running(const Tester &t) { return t.state == RUNNING; }

// Settings only change while the load is off.
inline void nextCurrent(Tester &t) {
  if (t.state != RUNNING) t.curIdx = (uint8_t)((t.curIdx + 1) % N_CURRENTS);
}
inline void nextCutoff(Tester &t) {
  if (t.state != RUNNING) t.cutIdx = (uint8_t)((t.cutIdx + 1) % N_CUTOFFS);
}

inline void stop(Tester &t, Reason why) {
  t.reason = why;
  t.state = (why == R_CUTOFF || why == R_USER || why == R_TIMEOUT) ? DONE : FAULT;
  t.pwmAcc = 0;
}

// Call with the open-circuit voltage (load off). Returns R_NONE when the run started.
inline Reason start(Tester &t, uint16_t batMv, uint16_t shuntMohm) {
  if (t.state == RUNNING) return R_NONE;
  Reason bad = R_NONE;
  if (batMv < NO_CELL_MV) bad = R_NO_CELL;
  else if (batMv > MAX_START_MV) bad = R_OVERVOLT;
  else if (batMv < MIN_START_MV) bad = R_TOO_LOW;
  if (bad != R_NONE) {
    stop(t, bad);
    return bad;
  }
  t.state = RUNNING;
  t.reason = R_NONE;
  t.elapsedMs = 0;
  t.uAh = t.remMaMs = t.uWh = t.remMwMs = 0;
  t.openMv = batMv;
  t.rintMohm = 0;
  t.rintDone = false;
  t.lowCount = 0;
  t.pwmAcc = (int32_t)feedForwardDuty(targetMa(t), shuntMohm) << 8;
  return R_NONE;
}

// One control tick. s is what was measured during the last dtMs with the previous duty.
// Returns the PWM duty to apply now (0 = load off).
inline uint8_t step(Tester &t, const Sample &s, uint16_t dtMs) {
  t.last = s;
  if (t.state != RUNNING) return 0;

  // count charge and energy for the interval that just passed
  t.remMaMs += (uint32_t)s.loadMa * dtMs;
  t.uAh += t.remMaMs / 3600UL;
  t.remMaMs %= 3600UL;
  uint32_t mw = (uint32_t)s.batMv * s.loadMa / 1000UL;
  t.remMwMs += mw * dtMs;
  t.uWh += t.remMwMs / 3600UL;
  t.remMwMs %= 3600UL;
  t.elapsedMs += dtMs;

  if (!t.rintDone && t.elapsedMs >= RINT_AT_MS) {
    t.rintDone = true;
    if (s.loadMa > 50 && t.openMv > s.batMv)
      t.rintMohm = (uint16_t)((uint32_t)(t.openMv - s.batMv) * 1000UL / s.loadMa);
  }

  // stop conditions, most serious first
  if (s.tempC10 >= HOT_C10) { stop(t, R_HOT); return 0; }
  if (s.batMv < NO_CELL_MV) { stop(t, R_NO_CELL); return 0; }
  if (t.elapsedMs >= CURRENT_CHECK_MS && s.loadMa < targetMa(t) / 2) { stop(t, R_NO_CURRENT); return 0; }
  if (s.batMv < cutoffMv(t)) {
    if (++t.lowCount >= LOW_SAMPLES) { stop(t, R_CUTOFF); return 0; }
  } else {
    t.lowCount = 0;
  }
  if (t.elapsedMs >= MAX_RUN_MS) { stop(t, R_TIMEOUT); return 0; }

  // integral regulator on the measured current
  t.pwmAcc += ((int32_t)targetMa(t) - (int32_t)s.loadMa) * KI;
  if (t.pwmAcc < 0) t.pwmAcc = 0;
  if (t.pwmAcc > (255L << 8)) t.pwmAcc = 255L << 8;
  int32_t duty = (t.pwmAcc + 128) >> 8;
  return duty > 255 ? 255 : (uint8_t)duty;
}

// "hh:mm" for the LCD, buf needs 6 bytes. Caps at 99:59.
inline void formatHhMm(uint32_t ms, char *buf) {
  uint32_t min = ms / 60000UL;
  uint32_t h = min / 60;
  uint32_t m = min % 60;
  if (h > 99) { h = 99; m = 59; }
  buf[0] = (char)('0' + h / 10);
  buf[1] = (char)('0' + h % 10);
  buf[2] = ':';
  buf[3] = (char)('0' + m / 10);
  buf[4] = (char)('0' + m % 10);
  buf[5] = 0;
}

inline const char *reasonText(Reason r) {
  switch (r) {
    case R_CUTOFF: return "cutoff";
    case R_USER: return "stopped";
    case R_TIMEOUT: return "timeout";
    case R_HOT: return "too hot";
    case R_NO_CELL: return "no cell";
    case R_OVERVOLT: return "over 4.35V";
    case R_TOO_LOW: return "under 2.5V";
    case R_NO_CURRENT: return "no current";
    default: return "";
  }
}

}  // namespace cap

#endif
