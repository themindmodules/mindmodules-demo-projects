// Checks for sdlog_logic.h.
//
// Built as C++14 or newer, every check below is a static_assert, so the compiler
// itself runs them: if this file compiles, they all passed. check_syntax.sh does
// exactly that with -fsyntax-only, which works with a cross compiler too.
//
// To see them run as a normal program on a PC:
//   g++ -std=c++14 -I../sd_logger logic_check.cpp -o logic_check && ./logic_check
#include "sdlog_logic.h"
#include <stdio.h>

LG_CONSTEXPR bool sameText(const char *a, const char *b) {
  while (*a && *a == *b) { a++; b++; }
  return *a == *b;
}

// ------------------------------------------------------------- file names

LG_CONSTEXPR bool nameIs(uint16_t idx, const char *want) {
  char n[LOG_NAME_LEN] = {};
  makeFileName(idx, n);
  return sameText(n, want);
}

LG_CONSTEXPR bool testFileNames() {
  return nameIs(0, "LG0000.CSV") && nameIs(42, "LG0042.CSV") &&
         nameIs(9999, "LG9999.CSV") && nameIs(10042, "LG0042.CSV");
}

LG_CONSTEXPR bool testIndexWrap() {
  return indexNext(0) == 1 && indexNext(9999) == 0 &&
         indexBack(600, 500) == 100 && indexBack(100, 500) == 9600 &&
         indexBack(0, 1) == 9999 && indexBack(5, 0) == 5;
}

LG_CONSTEXPR bool testBootIndex() {
  return firstIndexAfterBoot(true, 41) == 42 && firstIndexAfterBoot(true, 9999) == 0 &&
         firstIndexAfterBoot(false, 1234) == 0 &&
         indexNext(indexBack(firstIndexAfterBoot(false, 0), 1)) == 0;   // what the sketch does
}

// ------------------------------------------------------------- rotation and flush

LG_CONSTEXPR bool testRotate() {
  return !needRotate(0, 40, 1000000UL) &&        // empty file always takes the line
         !needRotate(0, 200, 100) &&             // even if the line alone is too big
         !needRotate(999960, 40, 1000000UL) &&   // lands exactly on the limit
         needRotate(999961, 40, 1000000UL);
}

LG_CONSTEXPR bool testFlush() {
  FlushState s = flushInit(1000);
  if (flushDue(s, 999999, 5000, 1024)) return false;   // nothing pending, never flush
  flushAddBytes(s, 37);
  if (flushDue(s, 5999, 5000, 1024)) return false;     // 4.999 s
  if (!flushDue(s, 6000, 5000, 1024)) return false;    // 5 s
  flushDone(s, 6000);
  flushAddBytes(s, 1000);
  if (flushDue(s, 6001, 5000, 1024)) return false;
  flushAddBytes(s, 24);
  return flushDue(s, 6002, 5000, 1024) && s.pendingBytes == 1024;   // byte limit
}

LG_CONSTEXPR bool testFlushWrap() {
  FlushState s = flushInit(0xFFFFF000UL);   // just before millis() wraps
  flushAddBytes(s, 10);
  return !flushDue(s, 0xFFFFFFFFUL, 5000, 1024) && flushDue(s, 904, 5000, 1024);
}

LG_CONSTEXPR bool testFlushSaturate() {
  FlushState s = flushInit(0);
  flushAddBytes(s, 60000);
  flushAddBytes(s, 60000);
  return s.pendingBytes == 0xFFFF;
}

// ------------------------------------------------------------- ADC and supply

LG_CONSTEXPR bool testAdc() {
  return adcToMv(0, 5000) == 0 && adcToMv(1023, 5000) == 4995 &&
         adcToMv(512, 5000) == 2500 && adcToMv(1, 5000) == 5 &&
         adcToMv(205, 4980) == 997;   // 205 * 4980 / 1024 = 996.97
}

LG_CONSTEXPR bool testDivider() {
  // 47k / 10k: 12 V in gives 2105 mV at the pin
  return dividerInputMv(2105, 47000, 10000) == 11999 &&
         dividerInputMv(1316, 47000, 10000) == 7501 &&
         dividerInputMv(0, 47000, 10000) == 0 &&
         dividerInputMv(5000, 47000, 10000) == 28500 &&
         dividerInputMv(60000, 100000, 1000) == 0xFFFF;   // saturates
}

LG_CONSTEXPR bool testVinPresent() {
  return !vinSensePresent(0) && !vinSensePresent(2999) && vinSensePresent(3000) && vinSensePresent(12000);
}

LG_CONSTEXPR bool testPowerFail() {
  PowerMon p = powerMonInit();
  if (powerMonUpdate(p, 12000, 0, 7500, 8500, 2000) != PEV_NONE) return false;
  if (powerMonUpdate(p, 7000, 1, 7500, 8500, 2000) != PEV_NONE) return false;   // one low reading: noise
  if (powerMonUpdate(p, 12000, 2, 7500, 8500, 2000) != PEV_NONE) return false;  // and back up
  if (powerMonUpdate(p, 7400, 3, 7500, 8500, 2000) != PEV_NONE) return false;
  if (powerMonUpdate(p, 7300, 4, 7500, 8500, 2000) != PEV_FAIL) return false;   // two in a row
  if (powerMonUpdate(p, 0, 5, 7500, 8500, 2000) != PEV_NONE) return false;      // only one event
  return p.state == PWR_LOW;
}

LG_CONSTEXPR bool testPowerRecover() {
  PowerMon p = powerMonInit();
  powerMonUpdate(p, 5000, 0, 7500, 8500, 2000);
  powerMonUpdate(p, 5000, 1, 7500, 8500, 2000);
  if (p.state != PWR_LOW) return false;
  if (powerMonUpdate(p, 8000, 100, 7500, 8500, 2000) != PEV_NONE) return false;   // in the hysteresis band
  if (powerMonUpdate(p, 9000, 200, 7500, 8500, 2000) != PEV_NONE) return false;   // good run starts
  if (powerMonUpdate(p, 9000, 1500, 7500, 8500, 2000) != PEV_NONE) return false;
  if (powerMonUpdate(p, 8400, 1600, 7500, 8500, 2000) != PEV_NONE) return false;  // dip resets the run
  if (powerMonUpdate(p, 9000, 1700, 7500, 8500, 2000) != PEV_NONE) return false;
  if (powerMonUpdate(p, 9000, 3699, 7500, 8500, 2000) != PEV_NONE) return false;  // 1.999 s
  if (powerMonUpdate(p, 9000, 3700, 7500, 8500, 2000) != PEV_RECOVER) return false;
  return p.state == PWR_OK && p.lowCount == 0;
}

// ------------------------------------------------------------- text

LG_CONSTEXPR bool testPutUint() {
  char b[12] = {};
  uint8_t p = putUint(b, 0, sizeof(b), 0);
  if (!(p == 1 && sameText(b, "0"))) return false;
  p = putUint(b, 0, sizeof(b), 4294967295UL);
  if (!(p == 10 && sameText(b, "4294967295"))) return false;
  char small[4] = {};
  p = putUint(small, 0, sizeof(small), 1234);   // needs 5 bytes with the zero
  return p == LG_OVERFLOW && putChar(small, p, sizeof(small), 'x') == LG_OVERFLOW;
}

LG_CONSTEXPR bool testLine() {
  char b[64] = {};
  const uint16_t mv[3] = {1000, 2500, 4995};
  uint8_t n = formatLine(b, sizeof(b), 12, 34, mv, 3, 12034);
  // checksum 1B was worked out separately with tools/check_log.py's own code,
  // so this also checks that the PC tool and the firmware agree
  return n == 31 && sameText(b, "12,34,1000,2500,4995,12034,1B\r\n");
}

LG_CONSTEXPR bool testLineZeros() {
  char b[64] = {};
  const uint16_t mv[3] = {0, 0, 0};
  uint8_t n = formatLine(b, sizeof(b), 0, 0, mv, 3, 0);
  return n == 16 && sameText(b, "0,0,0,0,0,0,2C\r\n");
}

LG_CONSTEXPR bool testLineLongest() {
  char b[64] = {};
  const uint16_t mv[3] = {65535, 65535, 65535};
  uint8_t n = formatLine(b, sizeof(b), 4294967295UL, 4294967295UL, mv, 3, 65535);
  char tiny[20] = {};
  uint8_t m = formatLine(tiny, sizeof(tiny), 4294967295UL, 4294967295UL, mv, 3, 65535);
  return n == 50 && b[48] == '\r' && b[49] == '\n' && m == 0;   // 64 byte buffer is enough
}

LG_CONSTEXPR bool testHeader() {
  char b[64] = {};
  uint8_t n = formatFileHeader(b, sizeof(b), 12, 42, true);
  char c[64] = {};
  uint8_t m = formatFileHeader(c, sizeof(c), 1, 0, false);
  return n == 40 && sameText(b, "# boot 12 file LG0042.CSV vin_sense on\r\n") &&
         m == 40 && sameText(c, "# boot 1 file LG0000.CSV vin_sense off\r\n");
}

// ------------------------------------------------------------- EEPROM record

LG_CONSTEXPR bool testCrc() {
  const uint8_t a[2] = {0xBE, 0xEF};
  return crc8(a, 2) == 0x92;
}

LG_CONSTEXPR bool testNvRoundTrip() {
  uint8_t r[NV_SIZE] = {};
  nvPack(513, 9876, r);
  uint16_t boots = 0, last = 0;
  bool ok = nvUnpack(r, boots, last);
  return ok && boots == 513 && last == 9876 && r[0] == NV_MAGIC;
}

LG_CONSTEXPR bool testNvRejects() {
  uint8_t blank[NV_SIZE] = {0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF};
  uint16_t boots = 7, last = 7;
  if (nvUnpack(blank, boots, last)) return false;
  uint8_t r[NV_SIZE] = {};
  nvPack(1, 2, r);
  r[3] ^= 0x10;                          // one flipped bit
  if (nvUnpack(r, boots, last)) return false;
  uint8_t big[NV_SIZE] = {NV_MAGIC, 0, 0, 0x10, 0x27, 0};   // index 10000, out of range
  big[5] = crc8(big, 5);
  if (nvUnpack(big, boots, last)) return false;
  return boots == 7 && last == 7;        // outputs untouched on failure
}

// ------------------------------------------------------------- button

LG_CONSTEXPR bool testButton() {
  Button b = buttonInit();
  int presses = 0;
  uint32_t t = 0;
  for (int i = 0; i < 100; i++) { if (buttonPressed(b, true, t, 30)) presses++; t++; }    // held 100 ms
  for (int i = 0; i < 100; i++) { if (buttonPressed(b, false, t, 30)) presses++; t++; }
  for (int i = 0; i < 10; i++) { if (buttonPressed(b, true, t, 30)) presses++; t++; }     // 10 ms glitch
  for (int i = 0; i < 100; i++) { if (buttonPressed(b, false, t, 30)) presses++; t++; }
  return presses == 1;
}

#if __cplusplus >= 201402L
static_assert(testFileNames(), "file names");
static_assert(testIndexWrap(), "index wrap");
static_assert(testBootIndex(), "boot index");
static_assert(testRotate(), "rotate");
static_assert(testFlush(), "flush");
static_assert(testFlushWrap(), "flush across millis wrap");
static_assert(testFlushSaturate(), "flush counter saturates");
static_assert(testAdc(), "adc");
static_assert(testDivider(), "divider");
static_assert(testVinPresent(), "vin present");
static_assert(testPowerFail(), "power fail");
static_assert(testPowerRecover(), "power recover");
static_assert(testPutUint(), "putUint");
static_assert(testLine(), "line format");
static_assert(testLineZeros(), "line zeros");
static_assert(testLineLongest(), "longest line");
static_assert(testHeader(), "file header");
static_assert(testCrc(), "crc8");
static_assert(testNvRoundTrip(), "nv round trip");
static_assert(testNvRejects(), "nv rejects bad records");
static_assert(testButton(), "button");
#endif

int main() {
  struct { const char *name; bool ok; } t[] = {
    {"file names", testFileNames()},       {"index wrap", testIndexWrap()},
    {"boot index", testBootIndex()},       {"rotate", testRotate()},
    {"flush", testFlush()},                {"flush wrap", testFlushWrap()},
    {"flush saturate", testFlushSaturate()}, {"adc", testAdc()},
    {"divider", testDivider()},            {"vin present", testVinPresent()},
    {"power fail", testPowerFail()},       {"power recover", testPowerRecover()},
    {"putUint", testPutUint()},            {"line", testLine()},
    {"line zeros", testLineZeros()},       {"line longest", testLineLongest()},
    {"header", testHeader()},              {"crc8", testCrc()},
    {"nv round trip", testNvRoundTrip()},  {"nv rejects", testNvRejects()},
    {"button", testButton()},
  };
  int bad = 0;
  for (unsigned i = 0; i < sizeof(t) / sizeof(t[0]); i++) {
    printf("%-16s %s\n", t[i].name, t[i].ok ? "ok" : "FAIL");
    if (!t[i].ok) bad++;
  }
  printf("%d failed\n", bad);
  return bad ? 1 : 0;
}
