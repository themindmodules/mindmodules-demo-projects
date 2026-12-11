// Minimal Arduino API stubs so the sketch can be syntax-checked without the Arduino toolchain.
// Only declarations: nothing here is meant to run.
#ifndef ARDUINO_STUB_H
#define ARDUINO_STUB_H
#include <stdint.h>
#include <math.h>

#define HIGH 1
#define LOW 0
#define INPUT 0
#define OUTPUT 1
#define INPUT_PULLUP 2
#define A0 14
#define A1 15
#define _BV(b) (1 << (b))
#define COM1A1 7
#define WGM11 1
#define WGM13 4
#define CS10 0

extern volatile uint8_t TCCR1A;
extern volatile uint8_t TCCR1B;
extern volatile uint16_t ICR1;
extern volatile uint16_t OCR1A;

void pinMode(uint8_t pin, uint8_t mode);
void digitalWrite(uint8_t pin, uint8_t val);
int digitalRead(uint8_t pin);
int analogRead(uint8_t pin);
unsigned long millis(void);

struct SerialStub {
  void begin(unsigned long baud);
  void print(const char *s);
  void print(char c);
  void print(int v);
  void print(unsigned int v);
  void print(unsigned long v);
  void println(const char *s);
  void println(void);
};
extern SerialStub Serial;

#endif
