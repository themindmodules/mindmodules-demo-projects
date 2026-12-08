// 18650 battery capacity tester, Arduino Nano
//
// D9  PWM setpoint for the constant current load (Timer1, about 31 kHz)
// A0  battery voltage through 100k / 27k
// A1  shunt voltage (1 ohm, so 1 mV = 1 mA)
// A2  NTC on the MOSFET heatsink
// D2  START / STOP button, D3 MODE button (both to GND, internal pull-ups)
// D6  piezo buzzer through 220R
// A4/A5  16x2 LCD with PCF8574 I2C backpack
//
// Libraries: Wire (built in) and LiquidCrystal_I2C (Frank de Brabander, Library Manager).
// All decisions are in capacity_logic.h.

#include <Wire.h>
#include <LiquidCrystal_I2C.h>
#include "capacity_logic.h"

// ---- calibration: measure and edit, see docs/design-notes.md ----
const uint16_t VREF_MV = 1100;      // voltage on the AREF pin with the internal reference on
const uint16_t SHUNT_MOHM = 1000;   // R1 in milliohms
const uint8_t LCD_ADDR = 0x27;      // some backpacks use 0x3F

const uint8_t PIN_START = 2;
const uint8_t PIN_MODE = 3;
const uint8_t PIN_BUZ = 6;
const uint8_t PIN_SET = 9;
const uint8_t PIN_VBAT = A0;
const uint8_t PIN_ISENSE = A1;
const uint8_t PIN_NTC = A2;

const uint16_t TICK_MS = 250;
const uint32_t LOG_EVERY_MS = 10000;
const uint16_t LONG_PRESS_MS = 1000;

LiquidCrystal_I2C lcd(LCD_ADDR, 16, 2);
cap::Tester tester;

uint32_t lastTick = 0;
uint32_t lastLog = 0;
uint8_t screen = 0;   // which summary page is shown after a run
uint8_t ticksSinceDraw = 0;

struct Button {
  uint8_t pin;
  bool down;
  bool longSent;
  uint32_t since;
};
Button btnStart = {PIN_START, false, false, 0};
Button btnMode = {PIN_MODE, false, false, 0};

// Returns 1 on a short press (at release), 2 once when held past LONG_PRESS_MS, else 0.
uint8_t readButton(Button &b, uint32_t now) {
  bool pressed = digitalRead(b.pin) == LOW;
  if (pressed && !b.down) {
    if (now - b.since < 30) return 0;   // debounce
    b.down = true;
    b.longSent = false;
    b.since = now;
  } else if (!pressed && b.down) {
    if (now - b.since < 30) return 0;
    b.down = false;
    uint32_t held = now - b.since;
    b.since = now;
    if (!b.longSent && held < LONG_PRESS_MS) return 1;
  } else if (pressed && b.down && !b.longSent && now - b.since >= LONG_PRESS_MS) {
    b.longSent = true;
    return 2;
  }
  return 0;
}

uint32_t readSum(uint8_t pin) {
  analogRead(pin);   // first read after switching channel is thrown away
  uint32_t sum = 0;
  for (uint16_t i = 0; i < cap::OVERSAMPLE; i++) sum += analogRead(pin);
  return sum;
}

cap::Sample measure() {
  cap::Sample s;
  s.batMv = cap::sumToBatteryMv(readSum(PIN_VBAT), VREF_MV);
  s.loadMa = cap::sumToLoadMa(readSum(PIN_ISENSE), VREF_MV, SHUNT_MOHM);
  s.tempC10 = cap::sumToTempC10(readSum(PIN_NTC), VREF_MV);
  return s;
}

void setLoad(uint8_t duty) {
  OCR1A = duty;
}

void beep(uint8_t times) {
  for (uint8_t i = 0; i < times; i++) {
    tone(PIN_BUZ, 2400, 150);
    delay(250);
  }
}

void printMv(uint16_t mv) {
  // 3712 -> "3.712"
  lcd.print(mv / 1000);
  lcd.print('.');
  uint16_t frac = mv % 1000;
  if (frac < 100) lcd.print('0');
  if (frac < 10) lcd.print('0');
  lcd.print(frac);
}

void printV2(uint16_t mv) {
  // 3712 -> "3.71" (two decimals keeps the running screen inside 16 columns)
  lcd.print(mv / 1000);
  lcd.print('.');
  uint16_t frac = (mv % 1000) / 10;
  if (frac < 10) lcd.print('0');
  lcd.print(frac);
}

void printTemp(int16_t c10) {
  if (c10 < 0) lcd.print(F("--"));   // below 0 C or NTC not connected
  else lcd.print(c10 / 10);
  lcd.print('C');
}

void logHeader() {
  Serial.println(F("t_s,mv,ma,mah,mwh,temp_c"));
}

void logRow() {
  Serial.print(tester.elapsedMs / 1000UL);
  Serial.print(',');
  Serial.print(tester.last.batMv);
  Serial.print(',');
  Serial.print(tester.last.loadMa);
  Serial.print(',');
  Serial.print(tester.uAh / 1000UL);
  Serial.print(',');
  Serial.print(cap::energyMwh(tester));
  Serial.print(',');
  Serial.print(tester.last.tempC10 / 10);
  Serial.println();
}

void logSummary() {
  Serial.print(F("# end reason="));
  Serial.print(cap::reasonText(tester.reason));
  Serial.print(F(" mah="));
  Serial.print(cap::capacityMah(tester));
  Serial.print(F(" mwh="));
  Serial.print(cap::energyMwh(tester));
  Serial.print(F(" open_mv="));
  Serial.print(tester.openMv);
  Serial.print(F(" rint_mohm="));
  Serial.print(tester.rintMohm);
  Serial.print(F(" target_ma="));
  Serial.print(cap::targetMa(tester));
  Serial.print(F(" cutoff_mv="));
  Serial.print(cap::cutoffMv(tester));
  Serial.println();
}

void drawScreen() {
  char hhmm[6];
  lcd.clear();
  lcd.setCursor(0, 0);
  if (tester.state == cap::RUNNING) {
    // "4.19V 1000mA 39C" and "2498mAh 05:00"
    printV2(tester.last.batMv);
    lcd.print(F("V "));
    lcd.print(tester.last.loadMa);
    lcd.print(F("mA "));
    printTemp(tester.last.tempC10);
    lcd.setCursor(0, 1);
    lcd.print(cap::capacityMah(tester));
    lcd.print(F("mAh "));
    cap::formatHhMm(tester.elapsedMs, hhmm);
    lcd.print(hhmm);
  } else if (tester.state == cap::IDLE) {
    lcd.print(F("Ready "));
    lcd.print(cap::targetMa(tester));
    lcd.print(F("mA"));
    lcd.setCursor(0, 1);
    lcd.print(F("Cut "));
    printMv(cap::cutoffMv(tester));
    lcd.print(F("V "));
    printMv(tester.last.batMv);
  } else if (tester.state == cap::FAULT && tester.elapsedMs == 0) {
    lcd.print(F("Not started"));
    lcd.setCursor(0, 1);
    lcd.print(cap::reasonText(tester.reason));
  } else if (screen == 0) {
    lcd.print(tester.state == cap::DONE ? F("DONE ") : F("FAULT "));
    lcd.print(cap::reasonText(tester.reason));
    lcd.setCursor(0, 1);
    lcd.print(cap::capacityMah(tester));
    lcd.print(F("mAh "));
    cap::formatHhMm(tester.elapsedMs, hhmm);
    lcd.print(hhmm);
  } else {
    lcd.print(cap::energyMwh(tester));
    lcd.print(F("mWh"));
    lcd.setCursor(0, 1);
    lcd.print(F("Ri "));
    lcd.print(tester.rintMohm);
    lcd.print(F("mR Voc "));
    lcd.print(tester.openMv / 100 / 10);
    lcd.print('.');
    lcd.print(tester.openMv / 100 % 10);
  }
}

void finishRun() {
  setLoad(0);
  logRow();
  logSummary();
  screen = 0;
  beep(tester.state == cap::DONE ? 2 : 5);
}

void setup() {
  pinMode(PIN_START, INPUT_PULLUP);
  pinMode(PIN_MODE, INPUT_PULLUP);
  pinMode(PIN_SET, OUTPUT);
  digitalWrite(PIN_SET, LOW);

  // Timer1, 8-bit phase correct PWM on OC1A (D9), no prescaler: 16 MHz / 510 = 31.4 kHz
  TCCR1A = _BV(COM1A1) | _BV(WGM10);
  TCCR1B = _BV(CS10);
  setLoad(0);

  analogReference(INTERNAL);
  for (uint8_t i = 0; i < 8; i++) analogRead(PIN_VBAT);   // let the reference settle

  Serial.begin(115200);
  lcd.init();
  lcd.backlight();
  cap::init(tester);
  tester.last = measure();
  drawScreen();
  Serial.println(F("# 18650 capacity tester ready"));
}

void loop() {
  uint32_t now = millis();

  uint8_t s = readButton(btnStart, now);
  if (s == 1) {
    if (tester.state == cap::RUNNING) {
      cap::stop(tester, cap::R_USER);
      finishRun();
    } else {
      setLoad(0);
      delay(50);
      cap::Sample open = measure();
      tester.last = open;
      if (cap::start(tester, open.batMv, SHUNT_MOHM) == cap::R_NONE) {
        logHeader();
        logRow();
        lastLog = now;
        lastTick = now;
        setLoad((uint8_t)(tester.pwmAcc >> 8));
        beep(1);
      } else {
        tester.elapsedMs = 0;
        beep(5);
      }
    }
    drawScreen();
  }

  uint8_t m = readButton(btnMode, now);
  if (m == 1) {
    if (tester.state == cap::DONE || tester.state == cap::FAULT) {
      if (tester.elapsedMs > 0 && screen == 0) {
        screen = 1;       // show the second summary page first
      } else {
        screen = 0;
        tester.state = cap::IDLE;   // back to ready, keeps the settings
      }
    } else {
      cap::nextCurrent(tester);
    }
    drawScreen();
  } else if (m == 2) {
    cap::nextCutoff(tester);
    drawScreen();
  }

  if (now - lastTick >= TICK_MS) {
    uint16_t dt = (uint16_t)(now - lastTick);
    lastTick = now;
    bool wasRunning = cap::running(tester);
    cap::Sample smp = measure();
    uint8_t duty = cap::step(tester, smp, dt);
    setLoad(duty);
    if (wasRunning && !cap::running(tester)) {
      finishRun();
    } else if (wasRunning && now - lastLog >= LOG_EVERY_MS) {
      lastLog = now;
      logRow();
    }
    // redraw about once a second so the LCD does not flicker
    if ((wasRunning || tester.state == cap::IDLE) && ++ticksSinceDraw >= 4) {
      ticksSinceDraw = 0;
      drawScreen();
    } else if (wasRunning && !cap::running(tester)) {
      drawScreen();
    }
  }
}
