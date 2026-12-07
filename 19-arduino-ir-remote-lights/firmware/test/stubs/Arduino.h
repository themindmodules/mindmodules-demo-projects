// Minimal stand-in for the Arduino core, only for compile checks on a PC.
// It declares just what ir_lights.ino uses. Nothing here runs.
#ifndef ARDUINO_STUB_H
#define ARDUINO_STUB_H
#include <stdint.h>
#include <stddef.h>

#define HIGH 1
#define LOW 0
#define INPUT 0
#define OUTPUT 1
#define INPUT_PULLUP 2
#define CHANGE 1
#define DEC 10

class __FlashStringHelper;
#define F(s) (reinterpret_cast<const __FlashStringHelper *>(s))

unsigned long millis();
unsigned long micros();
void pinMode(uint8_t pin, uint8_t mode);
void digitalWrite(uint8_t pin, uint8_t val);
int digitalRead(uint8_t pin);
void analogWrite(uint8_t pin, int val);
void noInterrupts();
void interrupts();
void attachInterrupt(uint8_t num, void (*fn)(), int mode);
uint8_t digitalPinToInterrupt(uint8_t pin);

class Print {
 public:
  size_t print(const __FlashStringHelper *);
  size_t print(const char *);
  size_t print(unsigned int, int = DEC);
  size_t println(const __FlashStringHelper *);
  size_t println(const char *);
  size_t println(unsigned int, int = DEC);
  size_t println();
};

class HardwareSerial : public Print {
 public:
  void begin(unsigned long baud);
  int available();
  int read();
};
extern HardwareSerial Serial;

#endif
