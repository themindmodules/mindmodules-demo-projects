// Minimal stand-in for the Arduino EEPROM library, for compile checks only.
#ifndef EEPROM_STUB_H
#define EEPROM_STUB_H
#include "Arduino.h"

class EEPROMClass {
 public:
  uint8_t read(int addr);
  void update(int addr, uint8_t val);
};
extern EEPROMClass EEPROM;

#endif
