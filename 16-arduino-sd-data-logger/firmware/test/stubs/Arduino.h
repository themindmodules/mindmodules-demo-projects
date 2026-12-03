// Minimal stand-in for the Arduino core, only for compile checks on a PC.
// It declares just what sd_logger.ino uses. Nothing here runs.
#ifndef ARDUINO_STUB_H
#define ARDUINO_STUB_H
#include <stdint.h>
#include <stddef.h>

#define HIGH 1
#define LOW 0
#define INPUT 0
#define OUTPUT 1
#define INPUT_PULLUP 2
#define DEC 10

static const uint8_t A0 = 14;
static const uint8_t A1 = 15;
static const uint8_t A2 = 16;
static const uint8_t A3 = 17;

class __FlashStringHelper;
#define F(s) (reinterpret_cast<const __FlashStringHelper *>(s))

unsigned long millis();
void delay(unsigned long ms);
void pinMode(uint8_t pin, uint8_t mode);
void digitalWrite(uint8_t pin, uint8_t val);
int digitalRead(uint8_t pin);
int analogRead(uint8_t pin);

class Print {
 public:
  size_t write(const uint8_t *buf, size_t n);
  size_t print(const __FlashStringHelper *);
  size_t print(const char *);
  size_t print(int, int = DEC);
  size_t print(unsigned int, int = DEC);
  size_t print(unsigned long, int = DEC);
  size_t println(const __FlashStringHelper *);
  size_t println(const char *);
  size_t println();
};

class HardwareSerial : public Print {
 public:
  void begin(unsigned long baud);
};
extern HardwareSerial Serial;

#endif
