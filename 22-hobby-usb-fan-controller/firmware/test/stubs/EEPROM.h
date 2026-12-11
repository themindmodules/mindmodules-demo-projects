// EEPROM stub for the syntax check. Declarations only.
#ifndef EEPROM_STUB_H
#define EEPROM_STUB_H
#include <stdint.h>
struct EEPROMStub {
  uint8_t read(int addr);
  void update(int addr, uint8_t val);
};
extern EEPROMStub EEPROM;
#endif
