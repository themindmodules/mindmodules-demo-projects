// Minimal stand-in for the Arduino SPI library, only for compile checks.
#ifndef SPI_STUB_H
#define SPI_STUB_H
#include <stdint.h>

#define SPI_MODE0 0x00

class SPISettings {
 public:
  SPISettings(uint32_t clock, uint8_t bitOrder, uint8_t dataMode);
};

class SPIClass {
 public:
  static void begin();
  static void beginTransaction(SPISettings settings);
  static uint8_t transfer(uint8_t data);
  static void endTransaction();
};
extern SPIClass SPI;

#endif
