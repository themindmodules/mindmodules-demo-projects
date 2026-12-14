// Minimal stand-in for the Arduino EEPROM library, only for compile checks on a PC.
#ifndef EEPROM_STUB_H
#define EEPROM_STUB_H
#include <stdint.h>

struct EEPROMClass {
  uint8_t read(int idx);
  void update(int idx, uint8_t val);
};
extern EEPROMClass EEPROM;

#endif
