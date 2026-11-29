// Minimal stand-in for the Arduino Wire library, for compile checks only.
#ifndef WIRE_STUB_H
#define WIRE_STUB_H
#include "Arduino.h"

class TwoWire {
 public:
  void begin();
  void setClock(uint32_t hz);
  void beginTransmission(uint8_t addr);
  size_t write(uint8_t b);
  uint8_t endTransmission();
  uint8_t requestFrom(uint8_t addr, uint8_t qty);
  int available();
  int read();
};
extern TwoWire Wire;

#endif
