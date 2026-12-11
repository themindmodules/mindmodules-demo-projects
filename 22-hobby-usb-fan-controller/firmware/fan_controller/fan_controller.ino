// USB fan speed controller
// Arduino Nano, one 5 V fan switched low side by a logic level MOSFET, 25 kHz PWM on D9.
//   MANUAL mode: the pot sets the speed. Bottom of the travel is off.
//   AUTO mode:   an NTC sets the speed. Off under 26 C, starts at 28 C, full speed at 40 C.
// Short press on the button switches mode. The mode is kept in EEPROM.
// LED: off = MANUAL, on = AUTO, blinking = AUTO with the NTC open or shorted (fan runs at full speed).
// Serial 115200: one CSV line per second.
//
// Pins: D9 PWM to MOSFET gate, D3 button to GND, D5 LED, A0 pot wiper, A1 NTC divider.

#include <EEPROM.h>
#include "fan_logic.h"

const uint8_t PIN_PWM = 9;     // OC1A
const uint8_t PIN_BTN = 3;
const uint8_t PIN_LED = 5;
const uint8_t PIN_POT = A0;
const uint8_t PIN_NTC = A1;

const uint16_t PWM_TOP = 320;  // 16 MHz / (2 * 1 * 320) = 25 kHz, phase correct
const int EE_MODE = 0;
const uint8_t EE_MAGIC = 0xA5;
const int EE_MAGIC_ADDR = 1;

fan::Controller ctl;
unsigned long lastTick = 0;
uint8_t reportCount = 0;

void pwmBegin() {
  // Timer1, mode 10: phase correct PWM, TOP = ICR1, no prescaler. Non inverting output on OC1A (D9).
  pinMode(PIN_PWM, OUTPUT);
  TCCR1A = 0;
  TCCR1B = 0;
  ICR1 = PWM_TOP;
  OCR1A = 0;
  TCCR1A = _BV(COM1A1) | _BV(WGM11);
  TCCR1B = _BV(WGM13) | _BV(CS10);
}

void pwmWrite(uint16_t duty) {
  OCR1A = fan::dutyToCompare(duty, PWM_TOP);
}

uint8_t loadMode() {
  if (EEPROM.read(EE_MAGIC_ADDR) != EE_MAGIC) return fan::MANUAL;
  return EEPROM.read(EE_MODE) == fan::AUTO ? fan::AUTO : fan::MANUAL;
}

void saveMode(uint8_t mode) {
  EEPROM.update(EE_MODE, mode);
  EEPROM.update(EE_MAGIC_ADDR, EE_MAGIC);
}

void report() {
  Serial.print(millis() / 1000UL);
  Serial.print(',');
  Serial.print(ctl.mode == fan::AUTO ? "auto" : "manual");
  Serial.print(',');
  Serial.print((unsigned int)(ctl.potFilt / 4u));
  Serial.print(',');
  if (ctl.lastTempC10 == fan::TEMP_FAULT) {
    Serial.print("fault");
  } else {
    Serial.print((int)ctl.lastTempC10);
  }
  Serial.print(',');
  Serial.print((unsigned int)ctl.lastTarget);
  Serial.print(',');
  Serial.print((unsigned int)ctl.out);
  Serial.println();
}

void setup() {
  pwmBegin();                      // gate low before anything else
  pinMode(PIN_BTN, INPUT_PULLUP);
  pinMode(PIN_LED, OUTPUT);
  digitalWrite(PIN_LED, LOW);
  Serial.begin(115200);
  fan::init(ctl, loadMode());
  Serial.println("t_s,mode,pot,temp_c10,target_pm,duty_pm");
  lastTick = millis();
}

void loop() {
  unsigned long now = millis();
  if (now - lastTick < fan::TICK_MS) return;
  lastTick += fan::TICK_MS;

  uint16_t pot = (uint16_t)analogRead(PIN_POT);
  uint16_t ntc = (uint16_t)analogRead(PIN_NTC);
  bool pressed = digitalRead(PIN_BTN) == LOW;

  bool modeChanged = false;
  uint16_t duty = fan::tick(ctl, pot, ntc, pressed, &modeChanged);
  pwmWrite(duty);
  digitalWrite(PIN_LED, fan::ledOn(ctl) ? HIGH : LOW);
  if (modeChanged) saveMode(ctl.mode);

  if (++reportCount >= 1000 / fan::TICK_MS) {
    reportCount = 0;
    report();
  }
}
