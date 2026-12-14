// Minimal stand-in for the Arduino core and the AVR register headers, only for
// compile checks on a PC. It declares just what metronome.ino uses. Nothing here runs.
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

#define _BV(bit) (1 << (bit))
#define ISR(vector) extern "C" void vector(void); extern "C" void vector(void)
void noInterrupts();
void interrupts();

// Timer1
extern volatile uint8_t TCCR1A, TCCR1B, TIMSK1, TIFR1;
extern volatile uint16_t TCNT1, OCR1A;
#define WGM12 3
#define CS12 2
#define CS10 0
#define OCIE1A 1
#define OCF1A 1
// Timer2
extern volatile uint8_t TCCR2A, TCCR2B, TCNT2, OCR2A, TIMSK2, TIFR2;
#define COM2A0 6
#define WGM21 1
#define CS22 2
#define OCIE2A 1
#define OCF2A 1

class __FlashStringHelper;
#define F(s) (reinterpret_cast<const __FlashStringHelper *>(s))

unsigned long millis();
void delayMicroseconds(unsigned int us);
void pinMode(uint8_t pin, uint8_t mode);
void digitalWrite(uint8_t pin, uint8_t val);
int digitalRead(uint8_t pin);

class Print {
 public:
  size_t print(const __FlashStringHelper *);
  size_t print(const char *);
  size_t print(int, int = DEC);
  size_t print(unsigned int, int = DEC);
  size_t print(long, int = DEC);
  size_t print(unsigned long, int = DEC);
  size_t println(const __FlashStringHelper *);
  size_t println(const char *);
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
