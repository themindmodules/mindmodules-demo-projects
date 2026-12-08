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
#define INTERNAL 3
#define A0 14
#define A1 15
#define A2 16
#define _BV(b) (1 << (b))
#define COM1A1 7
#define WGM10 0
#define CS10 0
#define F(s) (s)

extern volatile uint8_t TCCR1A;
extern volatile uint8_t TCCR1B;
extern volatile uint16_t OCR1A;

void pinMode(uint8_t pin, uint8_t mode);
void digitalWrite(uint8_t pin, uint8_t val);
int digitalRead(uint8_t pin);
int analogRead(uint8_t pin);
void analogReference(uint8_t mode);
void tone(uint8_t pin, unsigned int freq, unsigned long ms);
void delay(unsigned long ms);
unsigned long millis(void);

struct SerialStub {
  void begin(unsigned long baud);
  void print(const char *s);
  void print(char c);
  void print(int v);
  void print(unsigned int v);
  void print(long v);
  void print(unsigned long v);
  void println(const char *s);
  void println(void);
};
extern SerialStub Serial;

#endif
