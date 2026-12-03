// Minimal stand-in for the Arduino SD library, for compile checks only.
// Only the calls sd_logger.ino makes are declared, with the same signatures.
#ifndef SD_STUB_H
#define SD_STUB_H
#include "Arduino.h"

#define FILE_READ 0x01
#define FILE_WRITE 0x13

class File {
 public:
  size_t write(const uint8_t *buf, size_t size);
  void flush();
  void close();
  uint32_t size();
  operator bool();
};

class SDClass {
 public:
  bool begin(uint8_t csPin);
  void end();
  File open(const char *name, uint8_t mode = FILE_READ);
  bool exists(const char *name);
  bool remove(const char *name);
};
extern SDClass SD;

#endif
