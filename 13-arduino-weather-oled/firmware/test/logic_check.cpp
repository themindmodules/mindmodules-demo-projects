// Checks for weather_logic.h.
//
// Built as C++14 or newer, every check below is a static_assert, so the compiler
// itself runs them: if this file compiles, they all passed. check_syntax.sh does
// exactly that with -fsyntax-only, which works with a cross compiler too.
//
// Built as C++11, or if you want to see them run, compile it on a PC:
//   g++ -std=c++14 -I../weather_oled logic_check.cpp -o logic_check && ./logic_check
#include "weather_logic.h"
#include <stdio.h>

// ------------------------------------------------------------- SHT31

WX_CONSTEXPR bool testCrcDatasheet() {
  const uint8_t a[2] = {0xBE, 0xEF};
  return sht31Crc8(a, 2) == 0x92;
}

WX_CONSTEXPR bool testConversion() {
  return sht31RawToCentiC(0) == -4500 &&
         sht31RawToCentiC(65535) == 13000 &&
         sht31RawToCentiC(26214) == 2500 &&      // 0x6666 is exactly 25.00 C
         sht31RawToCentiC(12345) == -1203 &&     // -12.035 C rounds to -12.03
         sht31RawToCentiRH(0) == 0 &&
         sht31RawToCentiRH(65535) == 10000 &&
         sht31RawToCentiRH(26214) == 4000 &&
         sht31RawToCentiRH(32768) == 5000;
}

WX_CONSTEXPR bool testParseGood() {
  uint8_t f[6] = {0x66, 0x66, 0, 0x80, 0x00, 0};
  f[2] = sht31Crc8(f, 2);
  f[5] = sht31Crc8(f + 3, 2);
  Reading r = sht31Parse(f);
  return r.ok && r.tempC100 == 2500 && r.rh100 == 5000;
}

WX_CONSTEXPR bool testParseBadCrc() {
  uint8_t f[6] = {0x66, 0x66, 0, 0x80, 0x00, 0};
  f[2] = sht31Crc8(f, 2);
  f[5] = (uint8_t)(sht31Crc8(f + 3, 2) ^ 0x01);   // corrupt the RH crc
  Reading r1 = sht31Parse(f);
  f[5] = sht31Crc8(f + 3, 2);
  f[1] = 0x67;                                     // corrupt a T data byte
  Reading r2 = sht31Parse(f);
  return !r1.ok && !r2.ok && r1.tempC100 == 0;
}

// ------------------------------------------------------------- min / max

WX_CONSTEXPR bool testMinMax() {
  MinMax m = MinMax();
  if (m.valid) return false;
  minMaxUpdate(m, 2100);
  if (!(m.valid && m.lo == 2100 && m.hi == 2100)) return false;
  minMaxUpdate(m, -350);
  minMaxUpdate(m, 2890);
  minMaxUpdate(m, 1500);
  if (!(m.lo == -350 && m.hi == 2890)) return false;
  minMaxReset(m);
  if (m.valid) return false;
  minMaxUpdate(m, 1800);
  return m.lo == 1800 && m.hi == 1800;
}

// ------------------------------------------------------------- trend

const uint32_t TEN_MIN = 600000UL;

WX_CONSTEXPR bool testDivRound() {
  return divRound(5, 2) == 3 && divRound(-5, 2) == -3 &&
         divRound(4, 3) == 1 && divRound(-4, 3) == -1 && divRound(0, 7) == 0;
}

// Readings every 2 s. Temperature rises 0.1 C every 10 minutes.
WX_CONSTEXPR bool testTrendUp() {
  TrendState s = TrendState();
  uint32_t t = 0;
  int16_t v = 2000;
  for (int block = 0; block <= 6; block++) {
    for (int i = 0; i < 300; i++) {               // 300 x 2 s = 10 min
      trendAdd(s, v, t, TEN_MIN);
      t += 2000;
    }
    if (block < 5 && trendGet(s, 50) != TREND_UNKNOWN) return false;
    v = (int16_t)(v + 10);
  }
  // 7 slots now: 2000 first, then the averages of each 10 minute block.
  return s.count == TREND_SLOTS && trendGet(s, 50) == TREND_UP && trendDelta(s) >= 50;
}

WX_CONSTEXPR bool testTrendDownAndSteady() {
  TrendState d = TrendState();
  TrendState st = TrendState();
  uint32_t t = 0;
  for (int k = 0; k < 7 * 300 + 1; k++) {
    int16_t fall = (int16_t)(6000 - (int32_t)k * 600 / 300);   // RH falls 6 %RH per 10 min
    int16_t flat = (int16_t)(2200 + (k % 2 ? 4 : -4));        // noise of +-0.04 C
    trendAdd(d, fall, t, TEN_MIN);
    trendAdd(st, flat, t, TEN_MIN);
    t += 2000;
  }
  return trendGet(d, 300) == TREND_DOWN && trendGet(st, 50) == TREND_STEADY &&
         trendChar(TREND_DOWN) == 'v' && trendChar(TREND_UNKNOWN) == '?';
}

// The first slot lands at the start of the window, so the buffer fills at 60 minutes.
WX_CONSTEXPR bool testTrendWarmUp() {
  TrendState s = TrendState();
  uint32_t t = 1000;
  for (int i = 0; i < 6 * 300; i++) { trendAdd(s, 2000, t, TEN_MIN); t += 2000; }
  bool notYet = trendGet(s, 50) == TREND_UNKNOWN && s.count == 6;
  trendAdd(s, 2000, t, TEN_MIN);                 // t is now 3 600 000 ms after the first
  return notYet && s.count == 7 && trendGet(s, 50) == TREND_STEADY;
}

// millis() rolls over from 0xFFFFFFFF to 0. Slots must keep coming every 10 minutes.
WX_CONSTEXPR bool testTrendRollover() {
  TrendState s = TrendState();
  uint32_t t = 0xFFFFFFFFUL - 15UL * 60000UL;    // 15 minutes before rollover
  for (int i = 0; i < 300 * 3; i++) { trendAdd(s, 2000, t, TEN_MIN); t += 2000; }
  return s.count == 3;                           // about 30 min of data: start slot + 2 blocks
}

// ------------------------------------------------------------- button

WX_CONSTEXPR bool testButtonShort() {
  Button b = Button();
  uint32_t t = 0;
  BtnEvent seen = BTN_NONE;
  // bounce for 10 ms, then held for 300 ms, then released with bounce
  for (int i = 0; i < 10; i++) { if (buttonStep(b, i % 2 == 0, t, 30, 2000) != BTN_NONE) return false; t++; }
  for (int i = 0; i < 300; i++) { if (buttonStep(b, true, t, 30, 2000) != BTN_NONE) return false; t++; }
  for (int i = 0; i < 6; i++) { if (buttonStep(b, i % 2 == 1, t, 30, 2000) != BTN_NONE) return false; t++; }
  for (int i = 0; i < 40; i++) {
    BtnEvent e = buttonStep(b, false, t, 30, 2000);
    if (e != BTN_NONE) { if (seen != BTN_NONE) return false; seen = e; }
    t++;
  }
  return seen == BTN_SHORT;
}

WX_CONSTEXPR bool testButtonLong() {
  Button b = Button();
  uint32_t t = 500;
  int longs = 0, shorts = 0;
  for (int i = 0; i < 3000; i++) {               // held for 3 s
    BtnEvent e = buttonStep(b, true, t, 30, 2000);
    if (e == BTN_LONG) longs++;
    if (e == BTN_SHORT) shorts++;
    t++;
  }
  for (int i = 0; i < 100; i++) {                // released
    if (buttonStep(b, false, t, 30, 2000) == BTN_SHORT) shorts++;
    t++;
  }
  return longs == 1 && shorts == 0;
}

WX_CONSTEXPR bool testButtonGlitch() {
  Button b = Button();
  uint32_t t = 0;
  for (int i = 0; i < 20; i++) { buttonStep(b, true, t, 30, 2000); t++; }   // 20 ms spike only
  for (int i = 0; i < 100; i++) { if (buttonStep(b, false, t, 30, 2000) != BTN_NONE) return false; t++; }
  return !b.stable;
}

// ------------------------------------------------------------- health and display

WX_CONSTEXPR bool testHealth() {
  SensorHealth h = SensorHealth();
  bool a = sensorUpdate(h, false, 3);   // 1 bad
  bool b = sensorUpdate(h, false, 3);   // 2 bad
  bool c = sensorUpdate(h, false, 3);   // 3 bad -> unhealthy
  bool d = sensorUpdate(h, true, 3);    // recovered
  return a && b && !c && d && h.totalBad == 3 && h.badInRow == 0;
}

WX_CONSTEXPR bool testComfort() {
  return comfortFromRh(2999) == COMFORT_DRY && comfortFromRh(3000) == COMFORT_OK &&
         comfortFromRh(6000) == COMFORT_OK && comfortFromRh(6001) == COMFORT_HUMID;
}

WX_CONSTEXPR bool sameText(const char *a, const char *b) {
  while (*a && *a == *b) { a++; b++; }
  return *a == *b;
}

WX_CONSTEXPR bool fmtIs(int16_t v, const char *want) {
  char buf[8] = {};
  formatCenti1(v, buf);
  return sameText(buf, want);
}

WX_CONSTEXPR bool testFormat() {
  return fmtIs(2345, "23.5") && fmtIs(2344, "23.4") && fmtIs(0, "0.0") &&
         fmtIs(-4, "0.0") && fmtIs(-5, "-0.1") && fmtIs(-1203, "-12.0") &&
         fmtIs(-1255, "-12.6") && fmtIs(13000, "130.0") && fmtIs(10000, "100.0") &&
         fmtIs(95, "1.0");
}

#if __cplusplus >= 201402L
static_assert(testCrcDatasheet(), "CRC does not match the datasheet example");
static_assert(testConversion(), "raw to C or %RH conversion is wrong");
static_assert(testParseGood(), "good frame not parsed");
static_assert(testParseBadCrc(), "bad CRC not rejected");
static_assert(testMinMax(), "min/max tracking is wrong");
static_assert(testDivRound(), "rounded division is wrong");
static_assert(testTrendUp(), "rising trend not detected");
static_assert(testTrendDownAndSteady(), "falling or steady trend wrong");
static_assert(testTrendWarmUp(), "trend warm-up is not 60 minutes");
static_assert(testTrendRollover(), "trend breaks at millis() rollover");
static_assert(testButtonShort(), "short press not detected once");
static_assert(testButtonLong(), "long press wrong or followed by a short");
static_assert(testButtonGlitch(), "button glitch accepted");
static_assert(testHealth(), "sensor health counter wrong");
static_assert(testComfort(), "comfort bands wrong");
static_assert(testFormat(), "number formatting wrong");
#endif

int main() {
  struct { const char *name; bool pass; } r[] = {
    {"crc datasheet", testCrcDatasheet()}, {"conversion", testConversion()},
    {"parse good", testParseGood()}, {"parse bad crc", testParseBadCrc()},
    {"min max", testMinMax()}, {"div round", testDivRound()},
    {"trend up", testTrendUp()}, {"trend down/steady", testTrendDownAndSteady()},
    {"trend warm-up", testTrendWarmUp()}, {"trend rollover", testTrendRollover()},
    {"button short", testButtonShort()}, {"button long", testButtonLong()},
    {"button glitch", testButtonGlitch()}, {"health", testHealth()},
    {"comfort", testComfort()}, {"format", testFormat()},
  };
  int failures = 0;
  for (unsigned i = 0; i < sizeof(r) / sizeof(r[0]); i++) {
    printf("%-18s %s\n", r[i].name, r[i].pass ? "ok" : "FAIL");
    if (!r[i].pass) failures++;
  }
  printf(failures ? "FAILED: %d\n" : "ALL PASS\n", failures);
  return failures;
}
