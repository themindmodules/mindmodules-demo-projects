// Minimal stand-in for the Adafruit GFX API used by the sketch, for compile checks only.
#ifndef ADAFRUIT_GFX_STUB_H
#define ADAFRUIT_GFX_STUB_H
#include "Arduino.h"

class Adafruit_GFX : public Print {
 public:
  void setTextSize(uint8_t s);
  void setTextColor(uint16_t c);
  void setCursor(int16_t x, int16_t y);
  int16_t getCursorX() const;
  void drawCircle(int16_t x0, int16_t y0, int16_t r, uint16_t color);
  void fillTriangle(int16_t x0, int16_t y0, int16_t x1, int16_t y1, int16_t x2, int16_t y2, uint16_t color);
  void fillRect(int16_t x, int16_t y, int16_t w, int16_t h, uint16_t color);
  void drawFastHLine(int16_t x, int16_t y, int16_t w, uint16_t color);
};

#endif
