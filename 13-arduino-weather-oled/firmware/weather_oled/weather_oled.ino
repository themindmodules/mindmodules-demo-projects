// Arduino weather station: SHT31 temperature and humidity sensor, 128x64 SSD1306
// OLED, min/max since reset and 1 hour trend arrows.
//
// Libraries (Library Manager): "Adafruit SSD1306" and "Adafruit GFX Library".
// The SHT31 is read directly over Wire, no sensor library needed.
//
// Button on D2 to GND:  short press = next page,  hold 2 s = reset min/max.
// Serial 115200: ms,temp_c,rh_pct,trend_t,trend_rh,bad_reads

#include <Wire.h>
#include <Adafruit_GFX.h>
#include <Adafruit_SSD1306.h>
#include "weather_logic.h"

// ---------------------------------------------------------------- settings
const uint8_t  SHT31_ADDR        = 0x44;     // 0x45 if the ADDR pin is tied high
const uint8_t  OLED_ADDR         = 0x3C;     // some modules use 0x3D
const uint8_t  BUTTON_PIN        = 2;
const uint32_t SAMPLE_MS         = 2000;     // one reading every 2 s
const uint32_t TREND_INTERVAL_MS = 600000UL; // one trend slot every 10 min
const int16_t  TREND_T_THRESH    = 50;       // 0.50 C per hour counts as a change
const int16_t  TREND_RH_THRESH   = 300;      // 3.00 %RH per hour counts as a change
const uint8_t  BAD_READ_LIMIT    = 3;        // bad reads in a row before "SENSOR?"
const uint16_t DEBOUNCE_MS       = 30;
const uint16_t LONG_PRESS_MS     = 2000;
const uint8_t  PAGE_COUNT        = 3;

// ---------------------------------------------------------------- state
Adafruit_SSD1306 oled(128, 64, &Wire, -1);
bool oledOk = false;

Reading      last;
MinMax       mmT, mmH;
TrendState   trT, trH;
Button       btn;
SensorHealth health;
bool         sensorOk = false;
uint8_t      page = 0;
uint32_t     lastSampleMs = 0;
bool         firstSample = true;
bool         redraw = true;

// ---------------------------------------------------------------- sensor
// Single shot, high repeatability, clock stretching off (command 0x2400).
// Max conversion time is 15.5 ms, so wait 16 ms before reading 6 bytes.
bool sht31Read(Reading &out) {
  Wire.beginTransmission(SHT31_ADDR);
  Wire.write((uint8_t)0x24);
  Wire.write((uint8_t)0x00);
  if (Wire.endTransmission() != 0) return false;
  delay(16);
  if (Wire.requestFrom(SHT31_ADDR, (uint8_t)6) != 6) return false;
  uint8_t f[6];
  for (uint8_t i = 0; i < 6; i++) f[i] = (uint8_t)Wire.read();
  Reading r = sht31Parse(f);
  if (!r.ok) return false;
  out = r;
  return true;
}

// ---------------------------------------------------------------- drawing
void drawTrend(int16_t x, int16_t y, Trend t) {
  if (t == TREND_UP) {
    oled.fillTriangle(x, y + 8, x + 8, y + 8, x + 4, y, SSD1306_WHITE);
  } else if (t == TREND_DOWN) {
    oled.fillTriangle(x, y, x + 8, y, x + 4, y + 8, SSD1306_WHITE);
  } else if (t == TREND_STEADY) {
    oled.fillRect(x, y + 3, 9, 3, SSD1306_WHITE);
  } else {
    oled.setTextSize(1);
    oled.setCursor(x + 2, y + 1);
    oled.print('?');
  }
}

void printCenti(int16_t v) {
  char buf[8];
  formatCenti1(v, buf);
  oled.print(buf);
}

void drawMain() {
  char buf[8];
  formatCenti1(last.tempC100, buf);
  oled.setTextSize(3);
  oled.setCursor(0, 4);
  oled.print(buf);
  int16_t x = oled.getCursorX();
  oled.drawCircle(x + 4, 6, 2, SSD1306_WHITE);   // degree sign
  oled.setTextSize(2);
  oled.setCursor(x + 9, 4);
  oled.print('C');
  drawTrend(118, 10, trendGet(trT, TREND_T_THRESH));

  oled.drawFastHLine(0, 34, 128, SSD1306_WHITE);

  formatCenti1(last.rh100, buf);
  oled.setTextSize(2);
  oled.setCursor(0, 42);
  oled.print(buf);
  oled.print('%');
  oled.setTextSize(1);
  oled.setCursor(84, 46);
  Comfort c = comfortFromRh(last.rh100);
  oled.print(c == COMFORT_DRY ? F("DRY") : c == COMFORT_HUMID ? F("HUMID") : F("OK"));
  drawTrend(118, 46, trendGet(trH, TREND_RH_THRESH));
}

void drawMinMax() {
  oled.setTextSize(1);
  oled.setCursor(0, 0);
  oled.print(F("MIN / MAX since reset"));
  oled.setCursor(0, 16);
  oled.print(F("Temp C  "));
  if (mmT.valid) { printCenti(mmT.lo); oled.print(F(" / ")); printCenti(mmT.hi); }
  else oled.print(F("--"));
  oled.setCursor(0, 30);
  oled.print(F("RH %    "));
  if (mmH.valid) { printCenti(mmH.lo); oled.print(F(" / ")); printCenti(mmH.hi); }
  else oled.print(F("--"));
  oled.setCursor(0, 54);
  oled.print(F("Hold button 2s: reset"));
}

void drawStatus() {
  oled.setTextSize(1);
  oled.setCursor(0, 0);
  oled.print(F("STATUS"));
  oled.setCursor(0, 14);
  oled.print(F("Uptime min: "));
  oled.print(millis() / 60000UL);
  oled.setCursor(0, 26);
  oled.print(F("Bad reads:  "));
  oled.print(health.totalBad);
  oled.setCursor(0, 38);
  oled.print(F("Trend slots: "));
  oled.print(trT.count);
  oled.print('/');
  oled.print((uint8_t)TREND_SLOTS);
  oled.setCursor(0, 50);
  oled.print(F("dT/h "));
  printCenti(trendDelta(trT));
  oled.print(F("  dRH/h "));
  printCenti(trendDelta(trH));
}

void draw() {
  oled.clearDisplay();
  oled.setTextColor(SSD1306_WHITE);
  if (!sensorOk && page == 0) {
    oled.setTextSize(2);
    oled.setCursor(10, 16);
    oled.print(F("SENSOR?"));
    oled.setTextSize(1);
    oled.setCursor(10, 44);
    oled.print(F("check SDA/SCL wiring"));
  } else if (page == 0) {
    drawMain();
  } else if (page == 1) {
    drawMinMax();
  } else {
    drawStatus();
  }
  oled.display();
}

// ---------------------------------------------------------------- sampling
void printCentiSerial(int16_t v) {
  char buf[8];
  formatCenti1(v, buf);
  Serial.print(buf);
}

void sample(uint32_t now) {
  Reading r;
  bool ok = sht31Read(r);
  sensorOk = sensorUpdate(health, ok, BAD_READ_LIMIT);
  if (ok) {
    last = r;
    minMaxUpdate(mmT, r.tempC100);
    minMaxUpdate(mmH, r.rh100);
    trendAdd(trT, r.tempC100, now, TREND_INTERVAL_MS);
    trendAdd(trH, r.rh100, now, TREND_INTERVAL_MS);
  }
  Serial.print(now);
  Serial.print(',');
  if (ok) {
    printCentiSerial(r.tempC100);
    Serial.print(',');
    printCentiSerial(r.rh100);
  } else {
    Serial.print(F("nan,nan"));
  }
  Serial.print(',');
  Serial.print(trendChar(trendGet(trT, TREND_T_THRESH)));
  Serial.print(',');
  Serial.print(trendChar(trendGet(trH, TREND_RH_THRESH)));
  Serial.print(',');
  Serial.println(health.totalBad);
  redraw = true;
}

// ---------------------------------------------------------------- setup / loop
void setup() {
  pinMode(BUTTON_PIN, INPUT_PULLUP);
  Serial.begin(115200);
  Wire.begin();
  Wire.setClock(100000UL);   // 100 kHz is plenty and tolerant of long sensor wires

  oledOk = oled.begin(SSD1306_SWITCHCAPVCC, OLED_ADDR);
  if (!oledOk) Serial.println(F("# OLED not found, serial output only"));

  Serial.println(F("ms,temp_c,rh_pct,trend_t,trend_rh,bad_reads"));
}

void loop() {
  uint32_t now = millis();

  BtnEvent ev = buttonStep(btn, digitalRead(BUTTON_PIN) == LOW, now, DEBOUNCE_MS, LONG_PRESS_MS);
  if (ev == BTN_SHORT) {
    page = (uint8_t)((page + 1) % PAGE_COUNT);
    redraw = true;
  } else if (ev == BTN_LONG) {
    minMaxReset(mmT);
    minMaxReset(mmH);
    Serial.println(F("# min/max reset"));
    redraw = true;
  }

  if (firstSample || (uint32_t)(now - lastSampleMs) >= SAMPLE_MS) {
    firstSample = false;
    lastSampleMs = now;
    sample(now);
  }

  if (redraw && oledOk) {
    draw();
    redraw = false;
  }
}
