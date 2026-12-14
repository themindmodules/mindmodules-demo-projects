// Pure logic for the tap tempo metronome. No Arduino calls in here, so every
// function can be checked on a PC (see firmware/test/logic_check.cpp).
//
// The sketch builds as C++11 (what the Arduino AVR core uses). The checks build as
// C++14, where these functions become constexpr and run inside the compiler.
#ifndef METRONOME_LOGIC_H
#define METRONOME_LOGIC_H

#include <stdint.h>

#if __cplusplus >= 201402L
#define ML_CX14 constexpr
#else
#define ML_CX14 inline
#endif

namespace metro {

// ---------------------------------------------------------------- limits
const uint16_t BPM_MIN = 30;
const uint16_t BPM_MAX = 300;
const uint16_t BPM_DEFAULT = 120;
const uint8_t BEATS_MIN = 1;      // beats per bar
const uint8_t BEATS_MAX = 9;
const uint8_t BEATS_DEFAULT = 4;
const uint8_t DIV_MIN = 1;        // clicks per beat: 1 plain, 2 eighths, 3 triplets, 4 sixteenths
const uint8_t DIV_MAX = 4;
const int16_t CAL_PPM_LIMIT = 20000;  // +-2 %, more than any working 16 MHz resonator needs

// Timer1 runs from 16 MHz / 1024 = 15625 ticks per second, 64 us per tick.
const uint32_t TICKS_PER_MINUTE = 937500UL;

ML_CX14 uint16_t clampBpm(int32_t bpm) {
  return bpm < BPM_MIN ? BPM_MIN : (bpm > BPM_MAX ? BPM_MAX : (uint16_t)bpm);
}

ML_CX14 uint8_t clampRange(int32_t v, uint8_t lo, uint8_t hi) {
  return v < lo ? lo : (v > hi ? hi : (uint8_t)v);
}

ML_CX14 int16_t clampCal(int32_t ppm) {
  return ppm < -CAL_PPM_LIMIT ? -CAL_PPM_LIMIT : (ppm > CAL_PPM_LIMIT ? CAL_PPM_LIMIT : (int16_t)ppm);
}

// Positive ppm means the board's clock runs fast, so a minute needs more ticks.
// 937500 / 1e6 = 15 / 16, which keeps the maths inside 32 bits.
ML_CX14 uint32_t calibratedTicksPerMinute(int16_t ppm) {
  return (uint32_t)((int32_t)TICKS_PER_MINUTE + ((int32_t)ppm * 15 + (ppm >= 0 ? 8 : -8)) / 16);
}

ML_CX14 uint16_t clicksPerMinute(uint16_t bpm, uint8_t div) {
  return (uint16_t)(clampBpm(bpm) * clampRange(div, DIV_MIN, DIV_MAX));
}

// ---------------------------------------------------------------- click timer
// Spreads a whole minute of ticks over the clicks in that minute. Each period is
// either base or base + 1 ticks, picked like a Bresenham line, so the error never
// grows past one tick (64 us) and the long run average is exact.
struct ClickTimer {
  uint16_t base;
  uint16_t rem;
  uint16_t den;
  uint16_t acc;

  ML_CX14 ClickTimer() : base(0), rem(0), den(1), acc(0) {}

  ML_CX14 void set(uint32_t ticksPerMinute, uint16_t clicksPerMin) {
    den = clicksPerMin ? clicksPerMin : 1;
    base = (uint16_t)(ticksPerMinute / den);
    rem = (uint16_t)(ticksPerMinute % den);
    acc = 0;
  }

  // Length of the next period in ticks.
  ML_CX14 uint16_t next() {
    acc = (uint16_t)(acc + rem);
    if (acc >= den) {
      acc = (uint16_t)(acc - den);
      return (uint16_t)(base + 1);
    }
    return base;
  }
};

// After a tempo change while running: the period already counting from the last
// click gets the new length. If the counter has already passed it, fire almost at once.
ML_CX14 uint16_t retargetCompare(uint16_t counterNow, uint16_t newPeriodTicks) {
  return (newPeriodTicks - 1 > counterNow + 1) ? (uint16_t)(newPeriodTicks - 1) : (uint16_t)(counterNow + 2);
}

// ---------------------------------------------------------------- bar position
enum ClickKind { CLICK_ACCENT = 0, CLICK_BEAT = 1, CLICK_DIV = 2 };

ML_CX14 uint8_t clickKind(uint8_t beat, uint8_t sub, uint8_t beatsPerBar) {
  return sub != 0 ? CLICK_DIV : ((beat == 0 && beatsPerBar > 1) ? CLICK_ACCENT : CLICK_BEAT);
}

struct Position {
  uint8_t beat;  // 0 .. beatsPerBar - 1
  uint8_t sub;   // 0 .. div - 1

  ML_CX14 Position() : beat(0), sub(0) {}

  ML_CX14 void advance(uint8_t beatsPerBar, uint8_t div) {
    if (++sub >= div) {
      sub = 0;
      if (++beat >= beatsPerBar) beat = 0;
    }
  }

  // Keeps the position valid after the bar or division was shortened.
  ML_CX14 void fit(uint8_t beatsPerBar, uint8_t div) {
    if (beat >= beatsPerBar) beat = 0;
    if (sub >= div) sub = 0;
  }
};

// ---------------------------------------------------------------- click sound
// Timer2 in CTC mode toggles OC2A (D11) at each compare. clk/64 gives 250 kHz,
// so the output frequency is 125000 / (OCR2A + 1).
struct ToneSpec {
  uint8_t ocr;
  uint16_t toggles;  // half cycles, always even so the pin ends low
};

ML_CX14 uint8_t ocr2ForHz(uint16_t hz) {
  return (uint8_t)((125000UL + hz / 2) / hz - 1);
}

ML_CX14 uint16_t togglesFor(uint8_t ocr, uint16_t ms) {
  return (uint16_t)(((uint32_t)ms * 250 / (ocr + 1)) & ~1UL);
}

constexpr uint16_t TONE_HZ[3] = {2000, 1000, 700};  // accent, beat, division
constexpr uint16_t TONE_MS[3] = {30, 25, 15};

ML_CX14 ToneSpec toneFor(uint8_t kind) {
  return ToneSpec{ocr2ForHz(TONE_HZ[kind > 2 ? 2 : kind]),
                  togglesFor(ocr2ForHz(TONE_HZ[kind > 2 ? 2 : kind]), TONE_MS[kind > 2 ? 2 : kind])};
}

// ---------------------------------------------------------------- buttons
// Takes an edge at once (so a tap is timed from the moment of contact), then
// ignores the pin for the lockout time while the contacts bounce.
const uint16_t DEBOUNCE_MS = 25;
enum ButtonEvent { BTN_NONE = 0, BTN_PRESS = 1, BTN_RELEASE = 2 };

struct Debounce {
  bool down;
  uint32_t changedAt;

  ML_CX14 Debounce() : down(false), changedAt(0) {}

  ML_CX14 uint8_t update(bool pressedNow, uint32_t nowMs) {
    if (pressedNow == down) return BTN_NONE;
    if (nowMs - changedAt < DEBOUNCE_MS) return BTN_NONE;
    down = pressedNow;
    changedAt = nowMs;
    return down ? BTN_PRESS : BTN_RELEASE;
  }
};

// Up and down buttons: one step on press, repeat after 400 ms every 100 ms,
// and steps of 5 once the button has been held for 2 s.
const uint16_t REPEAT_DELAY_MS = 400;
const uint16_t REPEAT_EVERY_MS = 100;
const uint16_t REPEAT_FAST_MS = 2000;

struct Repeater {
  bool held;
  uint32_t pressedAt;
  uint32_t nextAt;

  ML_CX14 Repeater() : held(false), pressedAt(0), nextAt(0) {}

  // Returns the step size to apply now: 0, 1 or 5.
  ML_CX14 uint8_t update(bool down, uint32_t nowMs) {
    if (!down) {
      held = false;
      return 0;
    }
    if (!held) {
      held = true;
      pressedAt = nowMs;
      nextAt = nowMs + REPEAT_DELAY_MS;
      return 1;
    }
    if ((int32_t)(nowMs - nextAt) < 0) return 0;
    nextAt += REPEAT_EVERY_MS;
    return (nowMs - pressedAt >= REPEAT_FAST_MS) ? 5 : 1;
  }
};

// ---------------------------------------------------------------- tap tempo
// Averages the last four intervals. A gap longer than the slowest tempo starts a
// new sequence, a tap closer than 200 ms (above 300 BPM) is ignored, and an
// interval more than 30 % away from the running average restarts the average,
// so a change of tempo is picked up after two taps.
const uint16_t TAP_MIN_MS = 200;
const uint16_t TAP_TIMEOUT_MS = 2100;
const uint8_t TAP_KEEP = 4;

struct TapTempo {
  uint32_t last;
  uint16_t iv[TAP_KEEP];
  uint8_t n;
  bool started;

  ML_CX14 TapTempo() : last(0), iv{0, 0, 0, 0}, n(0), started(false) {}

  ML_CX14 uint16_t average() const {
    uint32_t sum = 0;
    for (uint8_t i = 0; i < n; i++) sum += iv[i];
    return n ? (uint16_t)((sum + n / 2) / n) : 0;
  }

  // Returns the new tempo in BPM, or 0 when this tap does not give one yet.
  ML_CX14 uint16_t tap(uint32_t nowMs) {
    if (!started) {
      started = true;
      last = nowMs;
      n = 0;
      return 0;
    }
    uint32_t d = nowMs - last;
    if (d < TAP_MIN_MS) return 0;
    last = nowMs;
    if (d > TAP_TIMEOUT_MS) {
      n = 0;
      return 0;
    }
    if (n > 0) {
      uint32_t avg = average();
      if (d * 10 > avg * 13 || d * 10 < avg * 7) n = 0;
    }
    if (n == TAP_KEEP) {
      for (uint8_t i = 1; i < TAP_KEEP; i++) iv[i - 1] = iv[i];
      n--;
    }
    iv[n++] = (uint16_t)d;
    uint16_t a = average();
    return clampBpm((60000UL + a / 2) / a);
  }
};

// ---------------------------------------------------------------- settings
struct Settings {
  uint16_t bpm;
  uint8_t beats;
  uint8_t div;
  int16_t calPpm;
};

ML_CX14 Settings defaultSettings() {
  return Settings{BPM_DEFAULT, BEATS_DEFAULT, 1, 0};
}

// EEPROM record: magic, version, bpm (2), beats, div, cal (2), CRC-8.
const uint8_t REC_LEN = 9;
const uint8_t REC_MAGIC = 0xB7;
const uint8_t REC_VERSION = 1;

ML_CX14 uint8_t crc8(const uint8_t *p, uint8_t len) {
  uint8_t c = 0;
  for (uint8_t i = 0; i < len; i++) {
    c ^= p[i];
    for (uint8_t b = 0; b < 8; b++) c = (uint8_t)((c & 0x80) ? (c << 1) ^ 0x07 : (c << 1));
  }
  return c;
}

ML_CX14 void packSettings(const Settings &s, uint8_t *out) {
  out[0] = REC_MAGIC;
  out[1] = REC_VERSION;
  out[2] = (uint8_t)(s.bpm & 0xFF);
  out[3] = (uint8_t)(s.bpm >> 8);
  out[4] = s.beats;
  out[5] = s.div;
  out[6] = (uint8_t)((uint16_t)s.calPpm & 0xFF);
  out[7] = (uint8_t)((uint16_t)s.calPpm >> 8);
  out[8] = crc8(out, REC_LEN - 1);
}

// Returns false (and leaves s alone) if the record is blank, damaged or out of range.
ML_CX14 bool unpackSettings(const uint8_t *in, Settings &s) {
  if (in[0] != REC_MAGIC || in[1] != REC_VERSION || crc8(in, REC_LEN - 1) != in[8]) return false;
  uint16_t bpm = (uint16_t)(in[2] | (in[3] << 8));
  int16_t cal = (int16_t)(uint16_t)(in[6] | (in[7] << 8));
  if (bpm < BPM_MIN || bpm > BPM_MAX) return false;
  if (in[4] < BEATS_MIN || in[4] > BEATS_MAX || in[5] < DIV_MIN || in[5] > DIV_MAX) return false;
  if (cal < -CAL_PPM_LIMIT || cal > CAL_PPM_LIMIT) return false;
  s.bpm = bpm;
  s.beats = in[4];
  s.div = in[5];
  s.calPpm = cal;
  return true;
}

// ---------------------------------------------------------------- display
// TM1637 segment bits: bit 0 = a ... bit 6 = g.
constexpr uint8_t SEG_DIGIT[10] = {0x3F, 0x06, 0x5B, 0x4F, 0x66, 0x6D, 0x7D, 0x07, 0x7F, 0x6F};
const uint8_t SEG_BLANK = 0x00;
const uint8_t SEG_b = 0x7C;
const uint8_t SEG_d = 0x5E;
const uint8_t SEG_DASH = 0x40;

struct Seg4 {
  uint8_t d[4];
};

// Tempo view. Digit 0 shows the beat in the bar (1 to 9) while running, blank when stopped.
ML_CX14 Seg4 tempoView(uint16_t bpm, uint8_t beatShown) {
  return Seg4{{beatShown >= 1 && beatShown <= 9 ? SEG_DIGIT[beatShown] : SEG_BLANK,
               bpm >= 100 ? SEG_DIGIT[(bpm / 100) % 10] : SEG_BLANK,
               bpm >= 10 ? SEG_DIGIT[(bpm / 10) % 10] : SEG_BLANK,
               SEG_DIGIT[bpm % 10]}};
}

// "b  4" for beats per bar, "d  2" for clicks per beat.
ML_CX14 Seg4 letterView(uint8_t letter, uint8_t value) {
  return Seg4{{letter, SEG_BLANK, SEG_BLANK, value <= 9 ? SEG_DIGIT[value] : SEG_DASH}};
}

// ---------------------------------------------------------------- serial commands
// One letter, then an optional signed number: "t120", "b3", "d2", "c-1500", "g", "x", "?".
struct Command {
  char letter;
  bool hasValue;
  int32_t value;
};

ML_CX14 Command parseCommand(const char *s) {
  Command c{0, false, 0};
  while (*s == ' ') s++;
  if (!*s) return c;
  c.letter = *s++;
  while (*s == ' ') s++;
  bool neg = false;
  if (*s == '-' || *s == '+') neg = (*s++ == '-');
  uint8_t digits = 0;
  while (*s >= '0' && *s <= '9' && digits < 6) {
    c.value = c.value * 10 + (*s++ - '0');
    digits++;
  }
  while (*s == ' ' || *s == '\r') s++;
  if (*s != 0 || (digits == 0 && neg)) return Command{'!', false, 0};
  c.hasValue = digits > 0;
  if (neg) c.value = -c.value;
  return c;
}

}  // namespace metro

#endif
