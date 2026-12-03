// Pure logic for the SD card data logger. No Arduino or SD library calls in here,
// so it can be compile-checked on a PC and the checks in firmware/test run inside
// the compiler.
//
// Units: voltages in millivolts, times in milliseconds (uptime in the log is seconds).
// Integers only, no floats, no String class.
//
// Works as plain C++11 (what the Arduino AVR core uses). When built as C++14 or newer
// the functions become constexpr, so the test file can check them with static_assert.
#ifndef SDLOG_LOGIC_H
#define SDLOG_LOGIC_H

#include <stdint.h>

#if __cplusplus >= 201402L
#define LG_CONSTEXPR constexpr
#else
#define LG_CONSTEXPR inline
#endif

// ---------------------------------------------------------------- file names

// Files are LG0000.CSV to LG9999.CSV in the card's root folder (8.3 names, which the
// Arduino SD library needs). The index wraps from 9999 back to 0.
const uint16_t LOG_INDEX_COUNT = 10000;
const uint8_t LOG_NAME_LEN = 11;   // "LG0042.CSV" plus the terminating zero

LG_CONSTEXPR uint16_t indexNext(uint16_t i) {
  return (uint16_t)((i + 1u) % LOG_INDEX_COUNT);
}

// The index n steps behind i, with wrap. Used to find the file to delete.
LG_CONSTEXPR uint16_t indexBack(uint16_t i, uint16_t n) {
  return (uint16_t)((i + LOG_INDEX_COUNT - (n % LOG_INDEX_COUNT)) % LOG_INDEX_COUNT);
}

// out must have room for LOG_NAME_LEN chars.
LG_CONSTEXPR void makeFileName(uint16_t idx, char *out) {
  uint16_t v = (uint16_t)(idx % LOG_INDEX_COUNT);
  out[0] = 'L';
  out[1] = 'G';
  out[2] = (char)('0' + v / 1000);
  out[3] = (char)('0' + (v / 100) % 10);
  out[4] = (char)('0' + (v / 10) % 10);
  out[5] = (char)('0' + v % 10);
  out[6] = '.';
  out[7] = 'C';
  out[8] = 'S';
  out[9] = 'V';
  out[10] = 0;
}

// Where to start looking for a free file name after a reset. If the EEPROM record is
// good we continue after the last file we created. If not we start at 0 and the sketch
// skips names that already exist, so an old file is never overwritten.
LG_CONSTEXPR uint16_t firstIndexAfterBoot(bool nvValid, uint16_t lastIndex) {
  return nvValid ? indexNext(lastIndex) : (uint16_t)0;
}

// ---------------------------------------------------------------- rotation and flush

// Start a new file when the next line would push this one past maxBytes.
// An empty file always takes the line, so a tiny maxBytes cannot cause a loop.
LG_CONSTEXPR bool needRotate(uint32_t fileBytes, uint16_t nextLen, uint32_t maxBytes) {
  return fileBytes > 0 && fileBytes + nextLen > maxBytes;
}

struct FlushState {
  uint32_t lastFlushMs;
  uint16_t pendingBytes;   // written to the file object but not flushed yet
};

LG_CONSTEXPR FlushState flushInit(uint32_t nowMs) {
  FlushState s = {nowMs, 0};
  return s;
}

LG_CONSTEXPR void flushAddBytes(FlushState &s, uint16_t n) {
  uint32_t t = (uint32_t)s.pendingBytes + n;
  s.pendingBytes = t > 0xFFFFu ? (uint16_t)0xFFFFu : (uint16_t)t;
}

// Flush when there is something pending and either the interval has passed or enough
// bytes have piled up. The subtraction is unsigned, so it keeps working when millis()
// wraps after about 49.7 days.
LG_CONSTEXPR bool flushDue(const FlushState &s, uint32_t nowMs, uint32_t intervalMs, uint16_t maxPending) {
  return s.pendingBytes > 0 &&
         ((uint32_t)(nowMs - s.lastFlushMs) >= intervalMs || s.pendingBytes >= maxPending);
}

LG_CONSTEXPR void flushDone(FlushState &s, uint32_t nowMs) {
  s.lastFlushMs = nowMs;
  s.pendingBytes = 0;
}

// ---------------------------------------------------------------- ADC and supply

// 10-bit ADC. The datasheet transfer function is V = raw * Vref / 1024, rounded here.
LG_CONSTEXPR uint16_t adcToMv(uint16_t raw, uint16_t vrefMv) {
  return (uint16_t)(((uint32_t)raw * vrefMv + 512u) / 1024u);
}

// Undo a resistor divider: input = pin * (rTop + rBot) / rBot. Resistors in ohms.
// Saturates at 65535 mV.
LG_CONSTEXPR uint16_t dividerInputMv(uint16_t pinMv, uint32_t rTop, uint32_t rBot) {
  uint32_t v = ((uint32_t)pinMv * (rTop + rBot) + rBot / 2) / rBot;
  return v > 0xFFFFu ? (uint16_t)0xFFFFu : (uint16_t)v;
}

// If VIN reads below this at boot there is no supply on the sense input (running from
// USB on the bench), so power fail detection is switched off for this boot.
const uint16_t VIN_PRESENT_MV = 3000;

LG_CONSTEXPR bool vinSensePresent(uint16_t vinMv) {
  return vinMv >= VIN_PRESENT_MV;
}

enum PowerEvent { PEV_NONE = 0, PEV_FAIL = 1, PEV_RECOVER = 2 };
enum PowerStateId { PWR_OK = 0, PWR_LOW = 1 };

struct PowerMon {
  uint8_t state;
  uint8_t lowCount;      // readings in a row below lowMv
  uint8_t goodRunning;   // 1 while VIN has stayed at or above okMv
  uint32_t goodSinceMs;
};

LG_CONSTEXPR PowerMon powerMonInit() {
  PowerMon p = {PWR_OK, 0, 0, 0};
  return p;
}

// Call with every VIN reading. Two readings in a row below lowMv is a failure (one
// reading alone could be noise). Recovery needs VIN at or above okMv for okHoldMs
// without a dip, so a supply that bounces does not start and stop files many times.
LG_CONSTEXPR uint8_t powerMonUpdate(PowerMon &p, uint16_t vinMv, uint32_t nowMs,
                                    uint16_t lowMv, uint16_t okMv, uint32_t okHoldMs) {
  if (p.state == PWR_OK) {
    if (vinMv < lowMv) {
      if (p.lowCount < 255) p.lowCount++;
      if (p.lowCount >= 2) {
        p.state = PWR_LOW;
        p.goodRunning = 0;
        return PEV_FAIL;
      }
    } else {
      p.lowCount = 0;
    }
    return PEV_NONE;
  }
  if (vinMv >= okMv) {
    if (!p.goodRunning) {
      p.goodRunning = 1;
      p.goodSinceMs = nowMs;
    } else if ((uint32_t)(nowMs - p.goodSinceMs) >= okHoldMs) {
      p.state = PWR_OK;
      p.lowCount = 0;
      p.goodRunning = 0;
      return PEV_RECOVER;
    }
  } else {
    p.goodRunning = 0;
  }
  return PEV_NONE;
}

// ---------------------------------------------------------------- text building

// All put* helpers append at pos and return the new position, or LG_OVERFLOW if the
// text plus a terminating zero does not fit in cap. Once LG_OVERFLOW is returned,
// passing it on keeps it, so a chain of calls only needs one check at the end.
const uint8_t LG_OVERFLOW = 0xFF;

LG_CONSTEXPR uint8_t putChar(char *buf, uint8_t pos, uint8_t cap, char c) {
  if (pos == LG_OVERFLOW || (uint16_t)pos + 2 > cap) return LG_OVERFLOW;
  buf[pos] = c;
  buf[pos + 1] = 0;
  return (uint8_t)(pos + 1);
}

LG_CONSTEXPR uint8_t putStr(char *buf, uint8_t pos, uint8_t cap, const char *s) {
  while (*s && pos != LG_OVERFLOW) {
    pos = putChar(buf, pos, cap, *s);
    s++;
  }
  return pos;
}

LG_CONSTEXPR uint8_t putUint(char *buf, uint8_t pos, uint8_t cap, uint32_t v) {
  char tmp[10] = {};
  uint8_t n = 0;
  do {
    tmp[n++] = (char)('0' + v % 10);
    v /= 10;
  } while (v > 0);
  while (n > 0 && pos != LG_OVERFLOW) {
    n--;
    pos = putChar(buf, pos, cap, tmp[n]);
  }
  return pos;
}

LG_CONSTEXPR char hexDigit(uint8_t v) {
  return (char)(v < 10 ? '0' + v : 'A' + (v - 10));
}

// XOR of n bytes. The line checksum covers everything before the last comma.
LG_CONSTEXPR uint8_t xorSum(const char *s, uint8_t n) {
  uint8_t x = 0;
  for (uint8_t i = 0; i < n; i++) x ^= (uint8_t)s[i];
  return x;
}

// One data line: seq,uptime_s,ch0_mv,...,vin_mv,CK followed by CR LF.
// CK is the XOR checksum of all bytes before the last comma, as two upper case hex
// digits. Returns the length without the terminating zero, or 0 if it did not fit.
LG_CONSTEXPR uint8_t formatLine(char *buf, uint8_t cap, uint32_t seq, uint32_t uptimeS,
                                const uint16_t *chMv, uint8_t nCh, uint16_t vinMv) {
  uint8_t p = 0;
  p = putUint(buf, p, cap, seq);
  p = putChar(buf, p, cap, ',');
  p = putUint(buf, p, cap, uptimeS);
  for (uint8_t i = 0; i < nCh; i++) {
    p = putChar(buf, p, cap, ',');
    p = putUint(buf, p, cap, chMv[i]);
  }
  p = putChar(buf, p, cap, ',');
  p = putUint(buf, p, cap, vinMv);
  p = putChar(buf, p, cap, ',');
  if (p == LG_OVERFLOW) return 0;
  uint8_t ck = xorSum(buf, (uint8_t)(p - 1));
  p = putChar(buf, p, cap, hexDigit((uint8_t)(ck >> 4)));
  p = putChar(buf, p, cap, hexDigit((uint8_t)(ck & 0x0F)));
  p = putStr(buf, p, cap, "\r\n");
  return p == LG_OVERFLOW ? (uint8_t)0 : p;
}

// First line of every file, for example: # boot 12 file LG0042.CSV vin_sense on
LG_CONSTEXPR uint8_t formatFileHeader(char *buf, uint8_t cap, uint16_t boot, uint16_t idx, bool vinSense) {
  char name[LOG_NAME_LEN] = {};
  makeFileName(idx, name);
  uint8_t p = 0;
  p = putStr(buf, p, cap, "# boot ");
  p = putUint(buf, p, cap, boot);
  p = putStr(buf, p, cap, " file ");
  p = putStr(buf, p, cap, name);
  p = putStr(buf, p, cap, vinSense ? " vin_sense on\r\n" : " vin_sense off\r\n");
  return p == LG_OVERFLOW ? (uint8_t)0 : p;
}

// ---------------------------------------------------------------- EEPROM record

// Six bytes at EEPROM address 0: magic, boot count (2), last file index (2), CRC-8.
// A blank EEPROM (all 0xFF) or a half written record fails the check and the sketch
// falls back to scanning the card.
const uint8_t NV_MAGIC = 0xA7;
const uint8_t NV_SIZE = 6;

// CRC-8, polynomial 0x31, init 0xFF (same as Sensirion parts). 0xBE 0xEF gives 0x92.
LG_CONSTEXPR uint8_t crc8(const uint8_t *d, uint8_t n) {
  uint8_t crc = 0xFF;
  for (uint8_t i = 0; i < n; i++) {
    crc ^= d[i];
    for (uint8_t b = 0; b < 8; b++) {
      crc = (crc & 0x80) ? (uint8_t)((crc << 1) ^ 0x31) : (uint8_t)(crc << 1);
    }
  }
  return crc;
}

LG_CONSTEXPR void nvPack(uint16_t boots, uint16_t lastIndex, uint8_t *out) {
  out[0] = NV_MAGIC;
  out[1] = (uint8_t)(boots & 0xFF);
  out[2] = (uint8_t)(boots >> 8);
  out[3] = (uint8_t)(lastIndex & 0xFF);
  out[4] = (uint8_t)(lastIndex >> 8);
  out[5] = crc8(out, 5);
}

LG_CONSTEXPR bool nvUnpack(const uint8_t *in, uint16_t &boots, uint16_t &lastIndex) {
  if (in[0] != NV_MAGIC || crc8(in, 5) != in[5]) return false;
  uint16_t idx = (uint16_t)(in[3] | (in[4] << 8));
  if (idx >= LOG_INDEX_COUNT) return false;
  boots = (uint16_t)(in[1] | (in[2] << 8));
  lastIndex = idx;
  return true;
}

// ---------------------------------------------------------------- button

struct Button {
  uint8_t raw;          // last raw reading (1 = pressed)
  uint8_t stable;       // debounced state
  uint32_t changedMs;   // when raw last changed
};

LG_CONSTEXPR Button buttonInit() {
  Button b = {0, 0, 0};
  return b;
}

// Returns true once per press, on the debounced press edge.
LG_CONSTEXPR bool buttonPressed(Button &b, bool pressedNow, uint32_t nowMs, uint32_t debounceMs) {
  uint8_t r = pressedNow ? 1 : 0;
  if (r != b.raw) {
    b.raw = r;
    b.changedMs = nowMs;
    return false;
  }
  if (r != b.stable && (uint32_t)(nowMs - b.changedMs) >= debounceMs) {
    b.stable = r;
    return r == 1;
  }
  return false;
}

#endif
