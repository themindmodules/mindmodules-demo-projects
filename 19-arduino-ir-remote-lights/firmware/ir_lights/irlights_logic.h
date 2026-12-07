// Pure logic for the IR remote light controller. No Arduino calls in here, so it can
// be compile-checked on a PC and the checks in firmware/test run inside the compiler.
//
// Parts:
//   1. Edge packing (what the interrupt stores in the ring buffer)
//   2. NEC decoder, fed one mark or space at a time
//   3. Key tracker: press, hold and repeat handling
//   4. Action table and default codes
//   5. Light state: three channels, 16 levels, gamma, fades
//   6. Learn session
//   7. EEPROM record with CRC
//   8. Push button with debounce and long press
//
// Units: microseconds for IR timing, milliseconds for everything else.
// Integers only, no floats, no String class.
//
// Works as plain C++11 (what the Arduino AVR core uses). When built as C++14 or newer
// the functions become constexpr, so the test file can check them with static_assert.
#ifndef IRLIGHTS_LOGIC_H
#define IRLIGHTS_LOGIC_H

#include <stdint.h>

#if __cplusplus >= 201402L
#define IR_CONSTEXPR constexpr
#else
#define IR_CONSTEXPR inline
#endif

// ------------------------------------------------------------ 1. edge packing

// The interrupt stores one 16 bit word per edge: bit 15 says the period that just
// ended was a mark (IR burst, receiver output low), bits 0 to 14 hold its length in
// microseconds, clipped at 32767. Anything that long is idle time anyway.
const uint16_t EDGE_MAX_US = 0x7FFF;

IR_CONSTEXPR uint16_t packEdge(uint32_t us, bool mark) {
  return (uint16_t)((us > EDGE_MAX_US ? EDGE_MAX_US : us) | (mark ? 0x8000u : 0u));
}
IR_CONSTEXPR uint16_t edgeUs(uint16_t e) { return (uint16_t)(e & EDGE_MAX_US); }
IR_CONSTEXPR bool edgeIsMark(uint16_t e) { return (e & 0x8000u) != 0; }

// ------------------------------------------------------------ 2. NEC decoder

// NEC timing (nominal): leader 9000 us mark + 4500 us space, then 32 bits sent LSB first.
// Every bit is a 562 us mark followed by a 562 us space (0) or a 1687 us space (1).
// A 562 us stop mark ends the frame. While a key is held the remote sends a repeat
// frame every 108 ms: 9000 us mark, 2250 us space, 562 us stop mark.
//
// The windows below are wide on purpose. Cheap receivers stretch marks by up to about
// 100 us, cheap remotes run their clock a few percent off, and micros() on a 16 MHz
// AVR has 4 us steps.
const uint16_t LEADER_MARK_MIN = 7000, LEADER_MARK_MAX = 11000;
const uint16_t LEADER_SPACE_MIN = 3500, LEADER_SPACE_MAX = 5500;
const uint16_t REPEAT_SPACE_MIN = 1700, REPEAT_SPACE_MAX = 2800;
const uint16_t BIT_MARK_MIN = 300, BIT_MARK_MAX = 900;
const uint16_t ZERO_SPACE_MIN = 300, ZERO_SPACE_MAX = 900;
const uint16_t ONE_SPACE_MIN = 1300, ONE_SPACE_MAX = 2100;

enum NecEvent : uint8_t { NEC_NONE = 0, NEC_FRAME, NEC_REPEAT, NEC_ERROR };

enum NecState : uint8_t {
  NS_IDLE = 0,       // waiting for a leader mark
  NS_LEADER_SPACE,   // got the leader mark, waiting for 4500 or 2250 us space
  NS_BIT_MARK,       // waiting for a bit mark (or the stop mark after bit 32)
  NS_BIT_SPACE,      // waiting for the space that says 0 or 1
  NS_REPEAT_STOP     // got a repeat space, waiting for the stop mark
};

IR_CONSTEXPR bool inRange(uint16_t v, uint16_t lo, uint16_t hi) { return v >= lo && v <= hi; }

// A 32 bit NEC frame is valid when byte 3 is the inverse of byte 2 (the command).
// The address may be 8 bit (byte 1 = inverse of byte 0) or 16 bit ("extended NEC");
// both are accepted. The value 0 can never pass this check, so 0 means "no code".
IR_CONSTEXPR bool necValid(uint32_t raw) {
  return (((raw >> 16) ^ (raw >> 24)) & 0xFFu) == 0xFFu;
}
IR_CONSTEXPR uint8_t necCommand(uint32_t raw) { return (uint8_t)(raw >> 16); }
IR_CONSTEXPR uint16_t necAddress(uint32_t raw) {
  return (((raw ^ (raw >> 8)) & 0xFFu) == 0xFFu) ? (uint16_t)(raw & 0xFFu)
                                                  : (uint16_t)(raw & 0xFFFFu);
}
IR_CONSTEXPR uint32_t necMake(uint8_t addr, uint8_t cmd) {
  return (uint32_t)addr | ((uint32_t)(uint8_t)~addr << 8) | ((uint32_t)cmd << 16) |
         ((uint32_t)(uint8_t)~cmd << 24);
}

struct NecDecoder {
  uint8_t state = NS_IDLE;
  uint8_t bits = 0;
  uint32_t data = 0;
  uint32_t lastFrame = 0;   // valid after NEC_FRAME
  uint16_t errors = 0;      // frames that started but did not finish cleanly

  IR_CONSTEXPR void reset() { state = NS_IDLE; bits = 0; data = 0; }

  // Called when a frame breaks. If the period that broke it is itself a leader mark,
  // start over from there instead of losing the next frame too.
  IR_CONSTEXPR uint8_t fail(uint16_t us, bool mark) {
    errors++;
    reset();
    if (mark && inRange(us, LEADER_MARK_MIN, LEADER_MARK_MAX)) state = NS_LEADER_SPACE;
    return NEC_ERROR;
  }

  // Feed one period: its length and whether it was a mark. Returns what, if anything,
  // that period completed.
  IR_CONSTEXPR uint8_t feed(uint16_t us, bool mark) {
    switch (state) {
      case NS_IDLE:
        if (mark && inRange(us, LEADER_MARK_MIN, LEADER_MARK_MAX)) state = NS_LEADER_SPACE;
        return NEC_NONE;   // noise while idle is not counted as an error
      case NS_LEADER_SPACE:
        if (mark) return fail(us, mark);
        if (inRange(us, LEADER_SPACE_MIN, LEADER_SPACE_MAX)) {
          state = NS_BIT_MARK; bits = 0; data = 0;
          return NEC_NONE;
        }
        if (inRange(us, REPEAT_SPACE_MIN, REPEAT_SPACE_MAX)) { state = NS_REPEAT_STOP; return NEC_NONE; }
        return fail(us, mark);
      case NS_BIT_MARK:
        if (!mark || !inRange(us, BIT_MARK_MIN, BIT_MARK_MAX)) return fail(us, mark);
        if (bits == 32) {
          uint32_t got = data;
          reset();
          if (!necValid(got)) { errors++; return NEC_ERROR; }
          lastFrame = got;
          return NEC_FRAME;
        }
        state = NS_BIT_SPACE;
        return NEC_NONE;
      case NS_BIT_SPACE:
        if (mark) return fail(us, mark);
        if (inRange(us, ONE_SPACE_MIN, ONE_SPACE_MAX)) data |= (uint32_t)1 << bits;
        else if (!inRange(us, ZERO_SPACE_MIN, ZERO_SPACE_MAX)) return fail(us, mark);
        bits++;
        state = NS_BIT_MARK;
        return NEC_NONE;
      case NS_REPEAT_STOP:
        if (!mark || !inRange(us, BIT_MARK_MIN, BIT_MARK_MAX)) return fail(us, mark);
        reset();
        return NEC_REPEAT;
      default:
        reset();
        return NEC_NONE;
    }
  }

  IR_CONSTEXPR uint8_t feedPacked(uint16_t e) { return feed(edgeUs(e), edgeIsMark(e)); }
};

// ------------------------------------------------------------ 3. key tracker

// Turns decoder events into key events.
//   KEY_PRESS: a new key went down.
//   KEY_HOLD:  the same key is still held, after an initial delay, about every 108 ms.
// Repeat frames that arrive with no key down (missed first frame) are ignored, so a
// stray repeat never acts on an old key. Some remotes resend the full frame instead of
// repeat frames while held; a full frame with the same code that arrives within the
// repeat gap is treated as a hold, not a new press.
const uint16_t REPEAT_GAP_MAX_MS = 160;   // nominal gap is 108 ms
const uint16_t HOLD_DELAY_MS = 350;       // no auto-repeat before this

enum KeyKind : uint8_t { KEY_NONE = 0, KEY_PRESS, KEY_HOLD };

struct KeyEvent {
  uint8_t kind;
  uint32_t code;
};

struct KeyTracker {
  uint32_t code = 0;
  uint32_t startMs = 0;
  uint32_t lastMs = 0;
  bool down = false;

  IR_CONSTEXPR bool stillDown(uint32_t now) const {
    return down && (uint32_t)(now - lastMs) <= REPEAT_GAP_MAX_MS;
  }

  IR_CONSTEXPR KeyEvent hold(uint32_t now) {
    lastMs = now;
    KeyEvent e{KEY_NONE, code};
    if ((uint32_t)(now - startMs) >= HOLD_DELAY_MS) e.kind = KEY_HOLD;
    return e;
  }

  IR_CONSTEXPR KeyEvent onFrame(uint32_t raw, uint32_t now) {
    if (stillDown(now) && raw == code) return hold(now);
    code = raw; startMs = now; lastMs = now; down = true;
    return KeyEvent{KEY_PRESS, raw};
  }

  IR_CONSTEXPR KeyEvent onRepeat(uint32_t now) {
    if (!stillDown(now)) { down = false; return KeyEvent{KEY_NONE, 0}; }
    return hold(now);
  }
};

// ------------------------------------------------------------ 4. actions

enum Action : uint8_t {
  A_CH1 = 0, A_CH2, A_CH3,   // toggle a channel and select it for up/down
  A_UP, A_DOWN,              // brightness of the selected channel, auto-repeat when held
  A_ALL,                     // anything on: all off. Everything off: all back on
  A_FULL,                    // all channels on at full brightness
  A_NIGHT,                   // channel 1 at level 2, the others off
  ACTION_COUNT,
  A_NONE = 0xFF
};

// Defaults for the common 21 key "Car MP3" remote (address 0x00). Keys 1, 2, 3, +, -,
// play/pause, EQ, 0. Batches differ, so check the serial monitor or use learn mode.
constexpr uint8_t DEFAULT_CMD[ACTION_COUNT] = {0x0C, 0x18, 0x5E, 0x15, 0x07, 0x43, 0x09, 0x16};

IR_CONSTEXPR void loadDefaultCodes(uint32_t *codes) {
  for (uint8_t i = 0; i < ACTION_COUNT; i++) codes[i] = necMake(0x00, DEFAULT_CMD[i]);
}

IR_CONSTEXPR uint8_t findAction(const uint32_t *codes, uint32_t raw) {
  for (uint8_t i = 0; i < ACTION_COUNT; i++)
    if (codes[i] == raw) return i;
  return A_NONE;
}

// Only up and down act on KEY_HOLD. A held toggle key must not flicker the lights.
IR_CONSTEXPR bool actionRepeats(uint8_t a) { return a == A_UP || a == A_DOWN; }

// ------------------------------------------------------------ 5. light state

const uint8_t CHANNELS = 3;
const uint8_t LEVELS = 16;          // levels 1 to 16; off is a separate flag
const uint8_t NIGHT_LEVEL = 2;

// 255 x (level / 16) ^ 2.2, rounded, with level 1 forced to at least 1. The eye sees
// brightness roughly on a power law, so equal steps here look like equal steps.
constexpr uint8_t GAMMA[LEVELS] = {1, 3, 6, 12, 20, 29, 41, 55, 72, 91, 112, 135, 161, 190, 221, 255};

struct Lights {
  bool on[CHANNELS] = {false, false, false};
  uint8_t level[CHANNELS] = {8, 8, 8};
  uint8_t selected = 0;

  IR_CONSTEXPR bool anyOn() const { return on[0] || on[1] || on[2]; }

  IR_CONSTEXPR uint8_t target(uint8_t ch) const {
    return on[ch] ? GAMMA[level[ch] - 1] : 0;
  }

  // Returns true if anything that is saved or shown changed.
  IR_CONSTEXPR bool apply(uint8_t action, bool isHold) {
    if (action >= ACTION_COUNT) return false;
    if (isHold && !actionRepeats(action)) return false;
    switch (action) {
      case A_CH1: case A_CH2: case A_CH3: {
        uint8_t ch = (uint8_t)(action - A_CH1);
        on[ch] = !on[ch];
        selected = ch;
        return true;
      }
      case A_UP: {
        uint8_t ch = selected;
        if (!on[ch]) { on[ch] = true; level[ch] = 1; return true; }
        if (level[ch] < LEVELS) { level[ch]++; return true; }
        return false;
      }
      case A_DOWN: {
        uint8_t ch = selected;
        if (on[ch] && level[ch] > 1) { level[ch]--; return true; }
        return false;   // down never switches a channel off; use its own key
      }
      case A_ALL: {
        bool turnOn = !anyOn();
        for (uint8_t i = 0; i < CHANNELS; i++) on[i] = turnOn;
        return true;
      }
      case A_FULL:
        for (uint8_t i = 0; i < CHANNELS; i++) { on[i] = true; level[i] = LEVELS; }
        return true;
      case A_NIGHT:
        on[0] = true; level[0] = NIGHT_LEVEL; on[1] = false; on[2] = false; selected = 0;
        return true;
      default:
        return false;
    }
  }
};

// One fade tick (the sketch runs one every 10 ms). Moves an eighth of the way with a
// minimum of 1, so big changes are quick and the end is smooth. Never overshoots.
IR_CONSTEXPR uint8_t fadeStep(uint8_t cur, uint8_t target) {
  if (cur == target) return cur;
  uint8_t diff = cur < target ? (uint8_t)(target - cur) : (uint8_t)(cur - target);
  uint8_t step = (uint8_t)(diff / 8);
  if (step == 0) step = 1;
  return cur < target ? (uint8_t)(cur + step) : (uint8_t)(cur - step);
}

// ------------------------------------------------------------ 6. learn session

// Learn mode walks through the actions in order. Each one waits for a key press (not a
// repeat). A code that is already used by an earlier action is refused, so two
// actions never share a key. The sketch saves the table only when all are done.
const uint16_t LEARN_STEP_TIMEOUT_MS = 15000;

enum LearnResult : uint8_t { LR_NONE = 0, LR_ACCEPTED, LR_DUPLICATE, LR_DONE, LR_TIMEOUT };

struct LearnSession {
  bool active = false;
  uint8_t step = 0;
  uint32_t stepStartMs = 0;
  uint32_t codes[ACTION_COUNT] = {};

  IR_CONSTEXPR void start(uint32_t now) {
    active = true; step = 0; stepStartMs = now;
    for (uint8_t i = 0; i < ACTION_COUNT; i++) codes[i] = 0;
  }

  IR_CONSTEXPR uint8_t offer(uint32_t raw, uint32_t now) {
    if (!active || !necValid(raw)) return LR_NONE;
    for (uint8_t i = 0; i < step; i++)
      if (codes[i] == raw) return LR_DUPLICATE;
    codes[step++] = raw;
    stepStartMs = now;
    if (step == ACTION_COUNT) { active = false; return LR_DONE; }
    return LR_ACCEPTED;
  }

  IR_CONSTEXPR uint8_t poll(uint32_t now) {
    if (active && (uint32_t)(now - stepStartMs) > LEARN_STEP_TIMEOUT_MS) {
      active = false;
      return LR_TIMEOUT;
    }
    return LR_NONE;
  }
};

// ------------------------------------------------------------ 7. EEPROM record

// Layout (40 bytes at EEPROM address 0):
//   0 magic 0xA7, 1 version, 2..4 levels, 5 on bits, 6 selected channel,
//   7..38 the 8 key codes (little endian), 39 CRC-8 over bytes 0..38.
// The sketch writes it with EEPROM.update, which skips unchanged bytes, so a brightness
// change only wears the few bytes that changed. Saves wait for 5 s of quiet.
const uint8_t NV_MAGIC = 0xA7;
const uint8_t NV_VERSION = 1;
const uint8_t NV_SIZE = 40;
const uint16_t SAVE_QUIET_MS = 5000;

// CRC-8, polynomial 0x31 (x^8 + x^5 + x^4 + 1), init 0xFF, no reflection.
IR_CONSTEXPR uint8_t crc8(const uint8_t *p, uint8_t n) {
  uint8_t c = 0xFF;
  for (uint8_t i = 0; i < n; i++) {
    c ^= p[i];
    for (uint8_t b = 0; b < 8; b++) c = (c & 0x80) ? (uint8_t)((c << 1) ^ 0x31) : (uint8_t)(c << 1);
  }
  return c;
}

IR_CONSTEXPR void nvPack(const Lights &l, const uint32_t *codes, uint8_t *b) {
  b[0] = NV_MAGIC;
  b[1] = NV_VERSION;
  for (uint8_t i = 0; i < CHANNELS; i++) b[2 + i] = l.level[i];
  b[5] = (uint8_t)((l.on[0] ? 1 : 0) | (l.on[1] ? 2 : 0) | (l.on[2] ? 4 : 0));
  b[6] = l.selected;
  for (uint8_t a = 0; a < ACTION_COUNT; a++)
    for (uint8_t k = 0; k < 4; k++) b[7 + a * 4 + k] = (uint8_t)(codes[a] >> (8 * k));
  b[NV_SIZE - 1] = crc8(b, NV_SIZE - 1);
}

// Returns false (and leaves l and codes alone) if the record is blank, damaged or from
// another version. Every field is range checked, not just the CRC.
IR_CONSTEXPR bool nvUnpack(const uint8_t *b, Lights &l, uint32_t *codes) {
  if (b[0] != NV_MAGIC || b[1] != NV_VERSION) return false;
  if (crc8(b, NV_SIZE - 1) != b[NV_SIZE - 1]) return false;
  for (uint8_t i = 0; i < CHANNELS; i++)
    if (b[2 + i] < 1 || b[2 + i] > LEVELS) return false;
  if (b[5] > 7 || b[6] >= CHANNELS) return false;
  uint32_t c[ACTION_COUNT] = {};
  for (uint8_t a = 0; a < ACTION_COUNT; a++) {
    for (uint8_t k = 0; k < 4; k++) c[a] |= (uint32_t)b[7 + a * 4 + k] << (8 * k);
    if (!necValid(c[a])) return false;
  }
  for (uint8_t i = 0; i < CHANNELS; i++) { l.level[i] = b[2 + i]; l.on[i] = (b[5] >> i) & 1; }
  l.selected = b[6];
  for (uint8_t a = 0; a < ACTION_COUNT; a++) codes[a] = c[a];
  return true;
}

struct SaveTimer {
  bool dirty = false;
  uint32_t changedMs = 0;
  IR_CONSTEXPR void touch(uint32_t now) { dirty = true; changedMs = now; }
  IR_CONSTEXPR bool due(uint32_t now) {
    if (dirty && (uint32_t)(now - changedMs) >= SAVE_QUIET_MS) { dirty = false; return true; }
    return false;
  }
};

// ------------------------------------------------------------ 8. button

// Push button to GND with the internal pull-up. Short press = A_ALL (works without the
// remote). Hold for 2 s = learn mode. Debounced by requiring a stable level for 30 ms.
const uint16_t BTN_DEBOUNCE_MS = 30;
const uint16_t BTN_LONG_MS = 2000;

enum ButtonEvent : uint8_t { BTN_NONE = 0, BTN_SHORT, BTN_LONG };

struct Button {
  bool rawLast = false;
  bool stable = false;
  bool longSent = false;
  uint32_t rawChangedMs = 0;
  uint32_t pressedMs = 0;

  IR_CONSTEXPR uint8_t update(bool pressed, uint32_t now) {
    if (pressed != rawLast) { rawLast = pressed; rawChangedMs = now; }
    if (pressed != stable && (uint32_t)(now - rawChangedMs) >= BTN_DEBOUNCE_MS) {
      stable = pressed;
      if (stable) { pressedMs = now; longSent = false; return BTN_NONE; }
      return longSent ? BTN_NONE : BTN_SHORT;
    }
    if (stable && !longSent && (uint32_t)(now - pressedMs) >= BTN_LONG_MS) {
      longSent = true;
      return BTN_LONG;
    }
    return BTN_NONE;
  }
};

#endif
