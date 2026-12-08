// Stub with the parts of LiquidCrystal_I2C that the sketch uses. Declarations only.
#ifndef LCD_I2C_STUB_H
#define LCD_I2C_STUB_H
#include <stdint.h>

class LiquidCrystal_I2C {
 public:
  LiquidCrystal_I2C(uint8_t addr, uint8_t cols, uint8_t rows);
  void init();
  void backlight();
  void clear();
  void setCursor(uint8_t col, uint8_t row);
  void print(const char *s);
  void print(char c);
  void print(int v);
  void print(unsigned int v);
  void print(long v);
  void print(unsigned long v);
};

#endif
