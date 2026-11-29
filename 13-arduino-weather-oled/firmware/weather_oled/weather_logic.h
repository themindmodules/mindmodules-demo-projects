// Pure logic for the weather station. No Arduino calls in here, so it can be
// compile-checked on a PC and the checks in firmware/test run inside the compiler.
//
// Units used everywhere: temperature in hundredths of a degree C (2345 = 23.45 C),
// humidity in hundredths of a percent (4512 = 45.12 %RH). Integers only, no floats.
//
// Works as plain C++11 (what the Arduino AVR core uses). When built as C++14 or
// newer the functions become constexpr, which lets the test file check them
// with static_assert.
#ifndef WEATHER_LOGIC_H
#define WEATHER_LOGIC_H

#include <stdint.h>

#if __cplusplus >= 201402L
#define WX_CONSTEXPR constexpr
#else
#define WX_CONSTEXPR inline
#endif

// ---------------------------------------------------------------- SHT31 frame

// CRC-8 used by the SHT3x: polynomial 0x31, init 0xFF, no reflection, no final XOR.
// Datasheet example: CRC of 0xBE 0xEF is 0x92.
WX_CONSTEXPR uint8_t sht31Crc8(const uint8_t *data, uint8_t len) {
  uint8_t crc = 0xFF;
  for (uint8_t i = 0; i < len; i++) {
    crc ^= data[i];
    for (uint8_t b = 0; b < 8; b++) {
      crc = (crc & 0x80) ? (uint8_t)((crc << 1) ^ 0x31) : (uint8_t)(crc << 1);
    }
  }
  return crc;
}

// T = -45 + 175 * raw / 65535, returned in hundredths of a degree, rounded.
// 17500 * 65535 fits in 32 bits, so this is safe on an 8-bit AVR.
WX_CONSTEXPR int16_t sht31RawToCentiC(uint16_t raw) {
  int32_t t = (17500L * (int32_t)raw + 32767L) / 65535L;
  return (int16_t)(t - 4500);
}

// RH = 100 * raw / 65535, returned in hundredths of a percent, rounded.
WX_CONSTEXPR int16_t sht31RawToCentiRH(uint16_t raw) {
  int32_t h = (10000L * (int32_t)raw + 32767L) / 65535L;
  if (h > 10000) h = 10000;
  return (int16_t)h;
}

struct Reading {
  bool ok = false;
  int16_t tempC100 = 0;
  int16_t rh100 = 0;
};

// Parse the 6 byte answer: T msb, T lsb, T crc, RH msb, RH lsb, RH crc.
// ok is false if either CRC is wrong. Values are left at 0 in that case.
WX_CONSTEXPR Reading sht31Parse(const uint8_t *f) {
  Reading r = Reading();
  if (sht31Crc8(f, 2) != f[2]) return r;
  if (sht31Crc8(f + 3, 2) != f[5]) return r;
  uint16_t rawT = (uint16_t)(((uint16_t)f[0] << 8) | f[1]);
  uint16_t rawH = (uint16_t)(((uint16_t)f[3] << 8) | f[4]);
  r.tempC100 = sht31RawToCentiC(rawT);
  r.rh100 = sht31RawToCentiRH(rawH);
  r.ok = true;
  return r;
}

// ---------------------------------------------------------------- min / max

struct MinMax {
  bool valid = false;
  int16_t lo = 0;
  int16_t hi = 0;
};

WX_CONSTEXPR void minMaxReset(MinMax &m) {
  m.valid = false;
  m.lo = 0;
  m.hi = 0;
}

WX_CONSTEXPR void minMaxUpdate(MinMax &m, int16_t v) {
  if (!m.valid) {
    m.valid = true;
    m.lo = v;
    m.hi = v;
    return;
  }
  if (v < m.lo) m.lo = v;
  if (v > m.hi) m.hi = v;
}

// ---------------------------------------------------------------- trend

// The trend compares the average of the newest 10 minute block with the block
// from 60 minutes earlier. 7 slots, 10 minutes apart, cover 60 minutes.
enum : uint8_t { TREND_SLOTS = 7 };

enum Trend : uint8_t { TREND_UNKNOWN = 0, TREND_DOWN = 1, TREND_STEADY = 2, TREND_UP = 3 };

struct TrendState {
  int16_t slot[TREND_SLOTS] = {};
  uint8_t head = 0;        // next slot to write; when full it also points at the oldest
  uint8_t count = 0;       // filled slots, up to TREND_SLOTS
  int32_t accSum = 0;      // running sum of readings in the current block
  uint16_t accN = 0;       // readings in the current block
  uint32_t lastStoreMs = 0;
  bool started = false;
};

// Signed division rounded half away from zero.
WX_CONSTEXPR int32_t divRound(int32_t n, int32_t d) {
  return (n >= 0) ? (n + d / 2) / d : -((-n + d / 2) / d);
}

WX_CONSTEXPR void trendStore(TrendState &s, int16_t v) {
  s.slot[s.head] = v;
  s.head = (uint8_t)((s.head + 1) % TREND_SLOTS);
  if (s.count < TREND_SLOTS) s.count++;
}

// Feed every good reading. The very first reading is stored straight away so the
// trend is ready after 60 minutes instead of 70. After that, one averaged slot is
// stored every intervalMs. Unsigned subtraction keeps this correct when millis()
// rolls over after about 49 days.
WX_CONSTEXPR void trendAdd(TrendState &s, int16_t v, uint32_t now, uint32_t intervalMs) {
  if (!s.started) {
    s.started = true;
    s.lastStoreMs = now;
    trendStore(s, v);
    return;
  }
  s.accSum += v;
  if (s.accN < 0xFFFF) s.accN++;
  if ((uint32_t)(now - s.lastStoreMs) >= intervalMs) {
    trendStore(s, (int16_t)divRound(s.accSum, (int32_t)s.accN));
    s.accSum = 0;
    s.accN = 0;
    s.lastStoreMs = now;
  }
}

// Newest slot minus oldest slot. Only meaningful when the buffer is full.
WX_CONSTEXPR int16_t trendDelta(const TrendState &s) {
  if (s.count < TREND_SLOTS) return 0;
  int16_t newest = s.slot[(s.head + TREND_SLOTS - 1) % TREND_SLOTS];
  int16_t oldest = s.slot[s.head];
  return (int16_t)(newest - oldest);
}

WX_CONSTEXPR Trend trendGet(const TrendState &s, int16_t threshold) {
  if (s.count < TREND_SLOTS) return TREND_UNKNOWN;
  int16_t d = trendDelta(s);
  if (d >= threshold) return TREND_UP;
  if (d <= -threshold) return TREND_DOWN;
  return TREND_STEADY;
}

WX_CONSTEXPR char trendChar(Trend t) {
  return t == TREND_UP ? '^' : t == TREND_DOWN ? 'v' : t == TREND_STEADY ? '-' : '?';
}

// ---------------------------------------------------------------- button

enum BtnEvent : uint8_t { BTN_NONE = 0, BTN_SHORT = 1, BTN_LONG = 2 };

struct Button {
  bool stable = false;     // debounced state, true = pressed
  bool lastRaw = false;
  uint32_t changeMs = 0;   // when the raw input last changed
  uint32_t pressMs = 0;    // when the debounced press started
  bool longFired = false;
};

// Call often with the raw pin state (true = pressed). A short press is reported on
// release. A long press is reported once, while the button is still held, and then
// the release is ignored so you never get both events from one press.
WX_CONSTEXPR BtnEvent buttonStep(Button &b, bool pressed, uint32_t now,
                                 uint16_t debounceMs, uint16_t longMs) {
  if (pressed != b.lastRaw) {
    b.lastRaw = pressed;
    b.changeMs = now;
  }
  BtnEvent ev = BTN_NONE;
  if ((uint32_t)(now - b.changeMs) >= debounceMs && b.stable != b.lastRaw) {
    b.stable = b.lastRaw;
    if (b.stable) {
      b.pressMs = now;
      b.longFired = false;
    } else if (!b.longFired) {
      ev = BTN_SHORT;
    }
  }
  if (b.stable && !b.longFired && (uint32_t)(now - b.pressMs) >= longMs) {
    b.longFired = true;
    ev = BTN_LONG;
  }
  return ev;
}

// ---------------------------------------------------------------- sensor health

struct SensorHealth {
  uint8_t badInRow = 0;
  uint16_t totalBad = 0;
};

// Returns true while the sensor counts as healthy (fewer than 'limit' bad reads in a row).
WX_CONSTEXPR bool sensorUpdate(SensorHealth &h, bool ok, uint8_t limit) {
  if (ok) {
    h.badInRow = 0;
  } else {
    if (h.badInRow < 0xFF) h.badInRow++;
    if (h.totalBad < 0xFFFF) h.totalBad++;
  }
  return h.badInRow < limit;
}

// ---------------------------------------------------------------- display helpers

enum Comfort : uint8_t { COMFORT_DRY = 0, COMFORT_OK = 1, COMFORT_HUMID = 2 };

// Simple indoor bands: below 30 %RH feels dry, above 60 %RH feels humid.
WX_CONSTEXPR Comfort comfortFromRh(int16_t rh100) {
  return rh100 < 3000 ? COMFORT_DRY : rh100 > 6000 ? COMFORT_HUMID : COMFORT_OK;
}

// Write a hundredths value with one decimal, rounded half away from zero,
// into out (at least 8 bytes). Never prints "-0.0". Returns the length.
WX_CONSTEXPR uint8_t formatCenti1(int16_t c100, char *out) {
  int32_t v = c100;
  bool neg = v < 0;
  if (neg) v = -v;
  int32_t tenths = (v + 5) / 10;
  if (tenths == 0) neg = false;
  int32_t whole = tenths / 10;
  char digits[6] = {};
  uint8_t nd = 0;
  do {
    digits[nd++] = (char)('0' + (whole % 10));
    whole /= 10;
  } while (whole > 0 && nd < 5);
  uint8_t n = 0;
  if (neg) out[n++] = '-';
  while (nd > 0) out[n++] = digits[--nd];
  out[n++] = '.';
  out[n++] = (char)('0' + (tenths % 10));
  out[n] = '\0';
  return n;
}

#endif
