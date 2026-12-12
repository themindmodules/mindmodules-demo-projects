// Minimal stand-in for the Arduino EEPROM library, only for compile checks.
#ifndef EEPROM_STUB_H
#define EEPROM_STUB_H
#include <stdint.h>

class EEPROMClass {
 public:
  uint8_t read(int addr);
  void update(int addr, uint8_t val);
};
extern EEPROMClass EEPROM;

#endif
