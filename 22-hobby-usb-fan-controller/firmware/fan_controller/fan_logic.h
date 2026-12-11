// fan_logic.h
// All decisions for the USB fan speed controller. No hardware calls, so it compiles and runs on a PC too.
// Duty values are in permille: 0 = off, 1000 = full speed.
// The sketch calls tick() every 20 ms with three raw readings and writes the returned duty to the PWM.
#ifndef FAN_LOGIC_H
#define FAN_LOGIC_H

#include <stdint.h>
#include <math.h>

namespace fan {

// ---------- timing ----------
const uint16_t TICK_MS = 20;
const uint8_t KICK_TICKS = 25;        // 500 ms at full power when the fan starts from standstill
const uint8_t DEBOUNCE_TICKS = 3;     // button must be stable for 60 ms
const uint8_t BLINK_TICKS = 12;       // LED half period in fault blink, about 240 ms

// ---------- duty limits ----------
const uint16_t DUTY_MAX = 1000;
const uint16_t DUTY_MIN = 300;        // most small 5 V fans stall below about 25 percent
const uint16_t RAMP_UP = 20;          // permille per tick: 0 to full in 1 s
const uint16_t RAMP_DOWN = 10;        // permille per tick: full to 0 in 2 s

// ---------- pot ----------
const uint16_t POT_OFF_BELOW = 40;    // pot reading under this turns the fan off
const uint16_t POT_ON_ABOVE = 60;     // and it must pass this to turn on again (hysteresis)
const uint16_t ADC_MAX = 1023;

// ---------- NTC: 10k B3950 to GND, 10k pull-up to 5 V ----------
const float NTC_R25 = 10000.0f;
const float NTC_BETA = 3950.0f;
const float PULLUP_R = 10000.0f;
const uint16_t NTC_OPEN_ADC = 1010;   // above this the NTC is open or unplugged (colder than about -35 C)
const uint16_t NTC_SHORT_ADC = 15;    // below this it is shorted (hotter than about 150 C)
const int16_t TEMP_FAULT = -32000;

// ---------- auto curve, tenths of a degree C ----------
const int16_t T_ON_C10 = 280;         // fan starts at 28.0 C
const int16_t T_OFF_C10 = 260;        // and stops again under 26.0 C
const int16_t T_FULL_C10 = 400;       // full speed at 40.0 C and above

enum Mode : uint8_t { MANUAL = 0, AUTO = 1 };

struct Controller {
  uint8_t mode;
  uint16_t potFilt;     // smoothed pot reading, x4 fixed point
  bool potOn;           // pot hysteresis state
  bool autoOn;          // temperature hysteresis state
  uint16_t out;         // duty being applied now
  uint8_t kick;         // kick-start ticks left
  bool btnStable;       // debounced button level (true = pressed)
  uint8_t btnCount;
  uint8_t blink;
  bool ledPhase;
  bool fault;           // NTC open or shorted (only matters in AUTO)
  int16_t lastTempC10;
  uint16_t lastTarget;
};

inline void init(Controller &c, uint8_t mode) {
  c.mode = (mode == AUTO) ? AUTO : MANUAL;
  c.potFilt = 0;
  c.potOn = false;
  c.autoOn = false;
  c.out = 0;
  c.kick = 0;
  c.btnStable = false;
  c.btnCount = 0;
  c.blink = 0;
  c.ledPhase = false;
  c.fault = false;
  c.lastTempC10 = TEMP_FAULT;
  c.lastTarget = 0;
}

// Smooth the pot reading. Returns the filtered value in normal ADC units (0..1023).
inline uint16_t filterPot(Controller &c, uint16_t adc) {
  if (adc > ADC_MAX) adc = ADC_MAX;
  uint16_t target = (uint16_t)(adc * 4u);
  // first order filter, about 4 ticks time constant
  int32_t diff = (int32_t)target - (int32_t)c.potFilt;
  c.potFilt = (uint16_t)((int32_t)c.potFilt + diff / 4);
  if (diff != 0 && diff / 4 == 0) c.potFilt = target;  // finish the last few counts
  return (uint16_t)(c.potFilt / 4u);
}

// Pot position to duty. Bottom of the travel is OFF; the rest maps to DUTY_MIN..DUTY_MAX.
inline uint16_t potToDuty(Controller &c, uint16_t pot) {
  if (c.potOn && pot < POT_OFF_BELOW) c.potOn = false;
  else if (!c.potOn && pot > POT_ON_ABOVE) c.potOn = true;
  if (!c.potOn) return 0;
  if (pot <= POT_ON_ABOVE) return DUTY_MIN;
  uint32_t span = (uint32_t)(pot - POT_ON_ABOVE) * (DUTY_MAX - DUTY_MIN) / (ADC_MAX - POT_ON_ABOVE);
  return (uint16_t)(DUTY_MIN + span);
}

// NTC divider reading to temperature in tenths of a degree. TEMP_FAULT if the sensor is open or shorted.
inline int16_t adcToTempC10(uint16_t adc) {
  if (adc > NTC_OPEN_ADC || adc < NTC_SHORT_ADC) return TEMP_FAULT;
  float r = PULLUP_R * (float)adc / (float)(ADC_MAX - adc);
  float invT = 1.0f / 298.15f + logf(r / NTC_R25) / NTC_BETA;
  float c = 1.0f / invT - 273.15f;
  return (int16_t)lroundf(c * 10.0f);
}

// Temperature to duty with hysteresis. A sensor fault gives full speed (fail safe).
inline uint16_t tempToDuty(Controller &c, int16_t t10) {
  if (t10 == TEMP_FAULT) {
    c.fault = true;
    c.autoOn = true;
    return DUTY_MAX;
  }
  c.fault = false;
  if (c.autoOn && t10 < T_OFF_C10) c.autoOn = false;
  else if (!c.autoOn && t10 >= T_ON_C10) c.autoOn = true;
  if (!c.autoOn) return 0;
  if (t10 <= T_ON_C10) return DUTY_MIN;
  if (t10 >= T_FULL_C10) return DUTY_MAX;
  uint32_t span = (uint32_t)(t10 - T_ON_C10) * (DUTY_MAX - DUTY_MIN) / (uint32_t)(T_FULL_C10 - T_ON_C10);
  return (uint16_t)(DUTY_MIN + span);
}

// Move the output towards the target: kick-start from standstill, slew limit otherwise, instant stop.
inline uint16_t stepOutput(Controller &c, uint16_t target) {
  if (target == 0) {
    c.out = 0;
    c.kick = 0;
    return 0;
  }
  if (c.out == 0) {          // starting from standstill
    c.kick = KICK_TICKS;
    c.out = DUTY_MAX;
    return c.out;
  }
  if (c.kick > 0) {
    c.kick--;
    return c.out;            // hold full power until the kick is over
  }
  if (target > c.out) {
    uint16_t step = target - c.out;
    c.out += (step > RAMP_UP) ? RAMP_UP : step;
  } else if (target < c.out) {
    uint16_t step = c.out - target;
    c.out -= (step > RAMP_DOWN) ? RAMP_DOWN : step;
  }
  return c.out;
}

// Debounce. Returns true once per press, on the press edge.
inline bool buttonPressed(Controller &c, bool rawPressed) {
  if (rawPressed == c.btnStable) {
    c.btnCount = 0;
    return false;
  }
  if (++c.btnCount < DEBOUNCE_TICKS) return false;
  c.btnCount = 0;
  c.btnStable = rawPressed;
  return rawPressed;
}

// LED: off in MANUAL, on in AUTO, blinking if AUTO has a sensor fault.
inline bool ledOn(Controller &c) {
  if (c.mode == MANUAL) return false;
  if (!c.fault) return true;
  if (++c.blink >= BLINK_TICKS) {
    c.blink = 0;
    c.ledPhase = !c.ledPhase;
  }
  return c.ledPhase;
}

// One 20 ms step. Returns the duty to apply. Sets *modeChanged when the button switched the mode.
inline uint16_t tick(Controller &c, uint16_t potAdc, uint16_t ntcAdc, bool btnPressed, bool *modeChanged) {
  bool changed = false;
  if (buttonPressed(c, btnPressed)) {
    c.mode = (c.mode == MANUAL) ? AUTO : MANUAL;
    changed = true;
  }
  if (modeChanged) *modeChanged = changed;

  uint16_t pot = filterPot(c, potAdc);
  c.lastTempC10 = adcToTempC10(ntcAdc);
  uint16_t potDuty = potToDuty(c, pot);          // keep both hysteresis states current in either mode
  uint16_t autoDuty = tempToDuty(c, c.lastTempC10);
  c.lastTarget = (c.mode == AUTO) ? autoDuty : potDuty;
  return stepOutput(c, c.lastTarget);
}

// Duty in permille to the Timer1 compare value for a given TOP.
inline uint16_t dutyToCompare(uint16_t duty, uint16_t top) {
  if (duty >= DUTY_MAX) return top;
  return (uint16_t)(((uint32_t)duty * top + DUTY_MAX / 2) / DUTY_MAX);
}

}  // namespace fan

#endif
