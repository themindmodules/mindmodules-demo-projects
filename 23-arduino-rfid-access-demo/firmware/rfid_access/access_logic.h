// Pure logic for the RFID access demo. No Arduino calls in here, so it can be
// compile-checked on a PC and the checks in firmware/test run inside the compiler.
//
// Parts:
//   1. ISO 14443A helpers: CRC_A, BCC, building a UID from the cascade levels
//   2. UID and the allow-list
//   3. EEPROM record with magic, version and CRC-8
//   4. Repeat filter (a card left on the reader only counts once)
//   5. Lockout after too many unknown cards
//   6. Solenoid heat budget
//   7. Door state machine (with or without a reed switch)
//   8. Debounced inputs and the exit button
//   9. Controller: modes, decisions, everything wired together
//  10. LED and buzzer patterns
//
// Units: milliseconds. Times come from millis() and every comparison is written as
// (now - then) so the 49.7 day wrap of millis() does no harm.
// Integers only, no floats, no String class, no heap.
//
// Works as plain C++11 (what the Arduino AVR core uses). When built as C++14 or newer
// the functions become constexpr, so the test file can check them with static_assert.
#ifndef ACCESS_LOGIC_H
#define ACCESS_LOGIC_H

#include <stdint.h>

#if __cplusplus >= 201402L
#define AC_CONSTEXPR constexpr
#else
#define AC_CONSTEXPR inline
#endif

// ------------------------------------------------------------ 1. ISO 14443A helpers

// CRC_A from ISO/IEC 14443-3 Annex B: CRC-16/CCITT, reflected, start value 0x6363.
// It is sent low byte first. Reference values from the standard:
//   00 00 -> A0 1E (0x1EA0),  12 34 -> 26 CF (0xCF26).  HLTA 50 00 -> 57 CD.
AC_CONSTEXPR uint16_t crcA(const uint8_t *d, uint8_t n) {
  uint16_t c = 0x6363;
  for (uint8_t i = 0; i < n; i++) {
    uint8_t x = (uint8_t)(d[i] ^ (uint8_t)(c & 0xFF));
    x = (uint8_t)(x ^ (uint8_t)(x << 4));
    c = (uint16_t)((c >> 8) ^ ((uint16_t)x << 8) ^ ((uint16_t)x << 3) ^ (uint16_t)(x >> 4));
  }
  return c;
}

// Appends CRC_A after n bytes. Returns the new length (n + 2).
AC_CONSTEXPR uint8_t crcAppend(uint8_t *buf, uint8_t n) {
  uint16_t c = crcA(buf, n);
  buf[n] = (uint8_t)(c & 0xFF);
  buf[n + 1] = (uint8_t)(c >> 8);
  return (uint8_t)(n + 2);
}

// True if the last two of n bytes are a correct CRC_A over the bytes before them.
AC_CONSTEXPR bool crcOk(const uint8_t *buf, uint8_t n) {
  if (n < 3) return false;
  uint16_t c = crcA(buf, (uint8_t)(n - 2));
  return buf[n - 2] == (uint8_t)(c & 0xFF) && buf[n - 1] == (uint8_t)(c >> 8);
}

// An anticollision answer is 4 UID bytes and a BCC byte, which is their XOR.
AC_CONSTEXPR bool bccOk(const uint8_t *five) {
  return (uint8_t)(five[0] ^ five[1] ^ five[2] ^ five[3]) == five[4];
}

const uint8_t CASCADE_TAG = 0x88;   // first byte of a cascade level that is not the last
const uint8_t SAK_MORE = 0x04;      // SAK bit: UID not complete, go to the next level
const uint8_t CMD_REQA = 0x26, CMD_HLTA = 0x50;
const uint8_t CMD_SEL_CL1 = 0x93, CMD_SEL_CL2 = 0x95;

// ------------------------------------------------------------ 2. UID and allow-list

// Cards have 4, 7 or 10 byte UIDs. This project stores 4 and 7 byte ones, which covers
// MIFARE Classic, Ultralight and NTAG tags. 10 byte UIDs are rare and are refused.
const uint8_t UID_MAX = 7;

struct Uid {
  uint8_t len = 0;
  uint8_t b[UID_MAX] = {0, 0, 0, 0, 0, 0, 0};
};

AC_CONSTEXPR bool uidValid(const Uid &u) { return u.len == 4 || u.len == 7; }

AC_CONSTEXPR bool uidEq(const Uid &a, const Uid &b) {
  if (a.len != b.len) return false;
  for (uint8_t i = 0; i < a.len && i < UID_MAX; i++)
    if (a.b[i] != b.b[i]) return false;
  return true;
}

AC_CONSTEXPR Uid uidMake4(uint8_t a, uint8_t b, uint8_t c, uint8_t d) {
  Uid u{};
  u.len = 4;
  u.b[0] = a; u.b[1] = b; u.b[2] = c; u.b[3] = d;
  return u;
}

AC_CONSTEXPR Uid uidMake7(uint8_t a, uint8_t b, uint8_t c, uint8_t d, uint8_t e, uint8_t f,
                          uint8_t g) {
  Uid u{};
  u.len = 7;
  u.b[0] = a; u.b[1] = b; u.b[2] = c; u.b[3] = d; u.b[4] = e; u.b[5] = f; u.b[6] = g;
  return u;
}

// Building a UID one cascade level at a time.
// five = the anticollision answer for this level, sak = the SELECT answer.
enum CascadeStep : uint8_t { CASCADE_BAD = 0, CASCADE_MORE, CASCADE_DONE };

AC_CONSTEXPR CascadeStep uidAddLevel(Uid &u, const uint8_t *five, uint8_t sak) {
  if (!bccOk(five)) return CASCADE_BAD;
  if (sak & SAK_MORE) {
    // Only the first level may point to a next one: a third level means a 10 byte UID.
    if (five[0] != CASCADE_TAG || u.len != 0) return CASCADE_BAD;
    for (uint8_t i = 1; i < 4; i++) u.b[u.len++] = five[i];
    return CASCADE_MORE;
  }
  if (u.len + 4 > UID_MAX) return CASCADE_BAD;
  for (uint8_t i = 0; i < 4; i++) u.b[u.len++] = five[i];
  return uidValid(u) ? CASCADE_DONE : CASCADE_BAD;
}

const uint8_t MAX_CARDS = 20;

enum AddResult : uint8_t { ADD_OK = 0, ADD_EXISTS, ADD_FULL, ADD_INVALID };

struct CardList {
  uint8_t count = 0;
  Uid cards[MAX_CARDS] = {};

  AC_CONSTEXPR int8_t find(const Uid &u) const {
    for (uint8_t i = 0; i < count; i++)
      if (uidEq(cards[i], u)) return (int8_t)i;
    return -1;
  }
  AC_CONSTEXPR AddResult add(const Uid &u) {
    if (!uidValid(u)) return ADD_INVALID;
    if (find(u) >= 0) return ADD_EXISTS;
    if (count >= MAX_CARDS) return ADD_FULL;
    cards[count++] = u;
    return ADD_OK;
  }
  // Removes one entry and keeps the order of the rest, so the list printed on serial
  // keeps its numbering apart from the removed line.
  AC_CONSTEXPR bool removeAt(uint8_t i) {
    if (i >= count) return false;
    for (uint8_t k = i; k + 1 < count; k++) cards[k] = cards[k + 1];
    count--;
    cards[count] = Uid{};
    return true;
  }
  AC_CONSTEXPR bool remove(const Uid &u) {
    int8_t i = find(u);
    return i >= 0 && removeAt((uint8_t)i);
  }
  AC_CONSTEXPR void clear() {
    for (uint8_t i = 0; i < MAX_CARDS; i++) cards[i] = Uid{};
    count = 0;
  }
};

struct Store {
  Uid master{};       // len 0 = no master card yet (setup mode)
  CardList list{};
};

// ------------------------------------------------------------ 3. EEPROM record

// Layout (173 bytes from address 0):
//   0 'R'  1 'A'  2 version  3 card count
//   4..11  master card: length byte then 7 UID bytes
//   12..171  20 cards, 8 bytes each, same format
//   172  CRC-8 over bytes 0..171
// A fresh chip reads 0xFF everywhere, which fails the magic check, so the first boot
// starts in setup mode with an empty list.
const uint8_t NV_MAGIC0 = 'R', NV_MAGIC1 = 'A', NV_VERSION = 1;
const uint8_t NV_SLOT = 1 + UID_MAX;
const uint8_t NV_HEADER = 4;
const uint8_t NV_BODY = NV_HEADER + NV_SLOT + MAX_CARDS * NV_SLOT;
const uint8_t NV_SIZE = NV_BODY + 1;

// CRC-8, polynomial 0x07, start 0xFF.
AC_CONSTEXPR uint8_t crc8(const uint8_t *d, uint8_t n) {
  uint8_t c = 0xFF;
  for (uint8_t i = 0; i < n; i++) {
    c = (uint8_t)(c ^ d[i]);
    for (uint8_t k = 0; k < 8; k++) c = (uint8_t)((c & 0x80) ? (uint8_t)(c << 1) ^ 0x07 : (uint8_t)(c << 1));
  }
  return c;
}

AC_CONSTEXPR void nvPutUid(uint8_t *out, const Uid &u) {
  out[0] = u.len;
  for (uint8_t i = 0; i < UID_MAX; i++) out[1 + i] = u.b[i];
}

AC_CONSTEXPR bool nvGetUid(const uint8_t *in, Uid &u, bool allowEmpty) {
  u = Uid{};
  if (in[0] == 0) return allowEmpty;
  if (in[0] != 4 && in[0] != 7) return false;
  u.len = in[0];
  for (uint8_t i = 0; i < u.len; i++) u.b[i] = in[1 + i];
  return true;
}

AC_CONSTEXPR void nvPack(const Store &s, uint8_t *out) {
  for (uint8_t i = 0; i < NV_SIZE; i++) out[i] = 0;
  out[0] = NV_MAGIC0;
  out[1] = NV_MAGIC1;
  out[2] = NV_VERSION;
  out[3] = s.list.count;
  nvPutUid(out + NV_HEADER, s.master);
  for (uint8_t i = 0; i < s.list.count; i++)
    nvPutUid(out + NV_HEADER + NV_SLOT + i * NV_SLOT, s.list.cards[i]);
  out[NV_BODY] = crc8(out, NV_BODY);
}

// Returns false (and leaves s empty) if the record is missing or damaged.
AC_CONSTEXPR bool nvUnpack(const uint8_t *in, Store &s) {
  s = Store{};
  if (in[0] != NV_MAGIC0 || in[1] != NV_MAGIC1 || in[2] != NV_VERSION) return false;
  if (in[3] > MAX_CARDS) return false;
  if (crc8(in, NV_BODY) != in[NV_BODY]) return false;
  Store t{};
  if (!nvGetUid(in + NV_HEADER, t.master, true)) return false;
  for (uint8_t i = 0; i < in[3]; i++) {
    Uid u{};
    if (!nvGetUid(in + NV_HEADER + NV_SLOT + i * NV_SLOT, u, false)) return false;
    if (t.list.add(u) != ADD_OK) return false;   // duplicates also count as damage
  }
  s = t;
  return true;
}

// ------------------------------------------------------------ 4. repeat filter

// The reader is polled every 100 ms. A card is halted after each read so it stays
// quiet while it lies on the reader, but a card at the edge of the field can drop out
// and come back. This filter ignores the same UID until it has been away for 1.5 s.
const uint32_t REPEAT_MS = 1500;

struct RepeatFilter {
  Uid last{};
  uint32_t at = 0;
  bool has = false;

  // True if this read should be acted on.
  AC_CONSTEXPR bool fresh(const Uid &u, uint32_t now) {
    if (has && uidEq(u, last) && now - at < REPEAT_MS) {
      at = now;                 // still there: keep pushing the window out
      return false;
    }
    last = u;
    at = now;
    has = true;
    return true;
  }
};

// ------------------------------------------------------------ 5. lockout

// Five unknown cards within 30 s locks card reading for 60 s. It slows down someone
// trying a stack of cards. It is a demo feature, not real security (see safety.md).
const uint8_t DENY_LIMIT = 5;
const uint32_t DENY_WINDOW_MS = 30000;
const uint32_t LOCKOUT_MS = 60000;

struct Lockout {
  uint32_t times[DENY_LIMIT] = {0, 0, 0, 0, 0};
  uint8_t n = 0;
  bool active = false;
  uint32_t since = 0;

  AC_CONSTEXPR bool locked(uint32_t now) {
    if (active && now - since >= LOCKOUT_MS) active = false;
    return active;
  }
  AC_CONSTEXPR uint32_t remaining(uint32_t now) {
    return locked(now) ? LOCKOUT_MS - (now - since) : 0;
  }
  // Records a refused card. Returns true if this one started a lockout.
  AC_CONSTEXPR bool deny(uint32_t now) {
    uint8_t k = 0;
    for (uint8_t i = 0; i < n; i++)
      if (now - times[i] < DENY_WINDOW_MS) times[k++] = times[i];
    n = k;
    times[n++] = now;
    if (n >= DENY_LIMIT) {
      active = true;
      since = now;
      n = 0;
      return true;
    }
    return false;
  }
  AC_CONSTEXPR void reset() { n = 0; active = false; }
};

// ------------------------------------------------------------ 6. solenoid heat budget

// Small 5 V solenoid locks are made for short pulses. Held on for long they get very
// hot. The budget counts on-time up and lets it drain at a quarter of that rate while
// off, so the long term duty can not go above 20 %. From cold the lock can open four
// times back to back (4 x 3 s = 12 s); after that each opening needs 12 s of rest.
const uint32_t OPEN_MS = 3000;
const uint32_t HEAT_MAX_MS = 12000;
const uint8_t COOL_DIV = 4;

struct HeatBudget {
  uint32_t heat = 0;
  uint32_t rem = 0;

  AC_CONSTEXPR void step(bool on, uint32_t dt) {
    if (on) {
      heat += dt;
      if (heat > 2 * HEAT_MAX_MS) heat = 2 * HEAT_MAX_MS;
      rem = 0;
    } else {
      uint32_t total = dt + rem;
      uint32_t drop = total / COOL_DIV;
      rem = total % COOL_DIV;
      heat = heat > drop ? heat - drop : 0;
    }
  }
  AC_CONSTEXPR bool canRun(uint32_t ms) const { return heat + ms <= HEAT_MAX_MS; }
};

// ------------------------------------------------------------ 7. door state machine

// Without a reed switch: unlock = solenoid on for OPEN_MS, then off.
// With a reed switch (closed = door shut):
//   - the solenoid drops 300 ms after the door opens, so it is not held on for nothing
//   - if nobody opens the door within OPEN_MS it simply locks again
//   - a door left open for 30 s raises a "held open" alarm until it is shut
//   - a door that opens while locked raises a "forced" alarm until it is shut
const uint32_t RELEASE_AFTER_OPEN_MS = 300;
const uint32_t HELD_OPEN_MS = 30000;

enum DoorState : uint8_t { DOOR_LOCKED = 0, DOOR_RELEASED, DOOR_OPEN };
enum Alarm : uint8_t { ALARM_NONE = 0, ALARM_HELD, ALARM_FORCED };

struct Door {
  bool sensor = false;          // reed switch fitted
  DoorState state = DOOR_LOCKED;
  Alarm alarm = ALARM_NONE;
  uint32_t t0 = 0;              // when RELEASED or OPEN started
  uint32_t openedAt = 0;        // when the door was seen open during RELEASED
  bool openSeen = false;

  AC_CONSTEXPR bool solenoid() const { return state == DOOR_RELEASED; }
  // Starts (or restarts) an opening. The caller checks the heat budget first.
  AC_CONSTEXPR void unlock(uint32_t now) {
    if (state == DOOR_OPEN) return;   // already open, nothing to release
    state = DOOR_RELEASED;
    t0 = now;
    openSeen = false;
  }
  // closed: reed switch reading (ignored when no sensor is fitted).
  AC_CONSTEXPR void tick(uint32_t now, bool closed) {
    if (!sensor) closed = true;
    switch (state) {
      case DOOR_LOCKED:
        if (!closed) alarm = ALARM_FORCED;
        else if (alarm == ALARM_FORCED) alarm = ALARM_NONE;
        break;
      case DOOR_RELEASED:
        if (!closed && !openSeen) { openSeen = true; openedAt = now; }
        if (openSeen && now - openedAt >= RELEASE_AFTER_OPEN_MS) {
          state = DOOR_OPEN;
          t0 = openedAt;
        } else if (now - t0 >= OPEN_MS) {
          state = closed ? DOOR_LOCKED : DOOR_OPEN;
          if (!closed) t0 = openSeen ? openedAt : now;
        }
        break;
      case DOOR_OPEN:
        if (closed) {
          state = DOOR_LOCKED;
          alarm = ALARM_NONE;
        } else if (now - t0 >= HELD_OPEN_MS) {
          alarm = ALARM_HELD;
        }
        break;
    }
  }
};

// ------------------------------------------------------------ 8. inputs

// A level must stay the same for DEBOUNCE_MS before it is believed.
const uint16_t DEBOUNCE_MS = 30;
const uint32_t SETUP_HOLD_MS = 8000;   // exit button held this long = setup mode

struct Debounce {
  bool stable = false;
  bool raw = false;
  uint32_t changedAt = 0;

  // Returns true when the stable level changes.
  AC_CONSTEXPR bool update(bool level, uint32_t now) {
    if (level != raw) {
      raw = level;
      changedAt = now;
    }
    if (raw != stable && now - changedAt >= DEBOUNCE_MS) {
      stable = raw;
      return true;
    }
    return false;
  }
};

enum ButtonEvent : uint8_t { BTN_NONE = 0, BTN_PRESS, BTN_LONG };

struct ExitButton {
  Debounce db{};
  uint32_t downAt = 0;
  bool longSent = false;

  // pressed: true while the contact is closed (pin reads LOW with the pull-up).
  AC_CONSTEXPR ButtonEvent update(bool pressed, uint32_t now) {
    if (db.update(pressed, now) && db.stable) {
      downAt = now;
      longSent = false;
      return BTN_PRESS;
    }
    if (db.stable && !longSent && now - downAt >= SETUP_HOLD_MS) {
      longSent = true;
      return BTN_LONG;
    }
    return BTN_NONE;
  }
};

// ------------------------------------------------------------ 9. controller

const uint32_t ENROLL_TIMEOUT_MS = 15000;   // enrol mode ends after 15 s with no card
const uint32_t SETUP_TIMEOUT_MS = 30000;    // setup ends after 30 s if a master exists

enum Mode : uint8_t { MODE_SETUP = 0, MODE_NORMAL, MODE_ENROLL };

enum Outcome : uint8_t {
  OUT_NONE = 0,
  OUT_GRANTED,      // known card or exit button: door released
  OUT_DENIED,       // unknown card
  OUT_LOCKOUT,      // card ignored, or this denial started the lockout
  OUT_HOT,          // allowed, but the solenoid needs to cool first
  OUT_REPEAT,       // same card still on the reader, ignored (silent)
  OUT_MASTER_SET,   // setup mode: this card is now the master
  OUT_ENROLL_ON,    // master card: enrol mode started
  OUT_ENROLL_OFF,   // master card again or timeout: back to normal
  OUT_ADDED,        // enrol mode: card added
  OUT_REMOVED,      // enrol mode: card removed
  OUT_FULL,         // enrol mode: list is full
  OUT_SETUP,        // exit button held: waiting for a new master card
  OUT_BAD_UID,      // unsupported UID length
  OUT_COUNT
};

struct Controller {
  Store st{};
  Lockout lock{};
  RepeatFilter rep{};
  HeatBudget heat{};
  Door door{};
  Mode mode = MODE_SETUP;
  uint32_t modeAt = 0;
  uint32_t lastTick = 0;
  bool wasOn = false;          // solenoid state since the last tick, for the heat budget
  bool dirty = false;          // store changed, save to EEPROM

  AC_CONSTEXPR void begin(const Store &s, bool sensor, uint32_t now) {
    st = s;
    door.sensor = sensor;
    mode = uidValid(st.master) ? MODE_NORMAL : MODE_SETUP;
    modeAt = now;
    lastTick = now;
  }

  AC_CONSTEXPR Outcome release(uint32_t now) {
    if (door.state == DOOR_OPEN) return OUT_GRANTED;
    heat.step(wasOn, now - lastTick);   // settle the budget up to this moment
    lastTick = now;
    if (!heat.canRun(OPEN_MS)) return OUT_HOT;
    door.unlock(now);
    wasOn = true;
    return OUT_GRANTED;
  }

  AC_CONSTEXPR Outcome card(const Uid &u, uint32_t now) {
    if (!rep.fresh(u, now)) return OUT_REPEAT;
    if (!uidValid(u)) return OUT_BAD_UID;
    switch (mode) {
      case MODE_SETUP:
        st.list.remove(u);           // the master is never also a normal card
        st.master = u;
        mode = MODE_NORMAL;
        modeAt = now;
        lock.reset();
        dirty = true;
        return OUT_MASTER_SET;
      case MODE_ENROLL: {
        modeAt = now;
        if (uidEq(u, st.master)) { mode = MODE_NORMAL; return OUT_ENROLL_OFF; }
        if (st.list.remove(u)) { dirty = true; return OUT_REMOVED; }
        AddResult r = st.list.add(u);
        if (r == ADD_OK) { dirty = true; return OUT_ADDED; }
        return r == ADD_FULL ? OUT_FULL : OUT_BAD_UID;
      }
      case MODE_NORMAL:
      default:
        if (lock.locked(now)) return OUT_LOCKOUT;
        if (uidEq(u, st.master)) {
          mode = MODE_ENROLL;
          modeAt = now;
          return OUT_ENROLL_ON;
        }
        if (st.list.find(u) >= 0) {
          lock.reset();
          return release(now);
        }
        return lock.deny(now) ? OUT_LOCKOUT : OUT_DENIED;
    }
  }

  AC_CONSTEXPR Outcome button(ButtonEvent e, uint32_t now) {
    if (e == BTN_PRESS) return release(now);   // exit button works in every mode
    if (e == BTN_LONG) {
      mode = MODE_SETUP;
      modeAt = now;
      return OUT_SETUP;
    }
    return OUT_NONE;
  }

  // Call often (every 10 ms is plenty). closed = reed switch reading.
  AC_CONSTEXPR Outcome tick(uint32_t now, bool closed) {
    uint32_t dt = now - lastTick;
    lastTick = now;
    heat.step(wasOn, dt);
    door.tick(now, closed);
    wasOn = door.solenoid();
    if (mode == MODE_ENROLL && now - modeAt >= ENROLL_TIMEOUT_MS) {
      mode = MODE_NORMAL;
      return OUT_ENROLL_OFF;
    }
    if (mode == MODE_SETUP && uidValid(st.master) && now - modeAt >= SETUP_TIMEOUT_MS) {
      mode = MODE_NORMAL;
      return OUT_ENROLL_OFF;
    }
    return OUT_NONE;
  }
};

// ------------------------------------------------------------ 10. LED and buzzer patterns

// Output bits for the green LED, red LED and buzzer.
const uint8_t LED_G = 1, LED_R = 2, BUZZ = 4;

struct Step {
  uint16_t ms;
  uint8_t out;
};

// Each feedback pattern is a short list of steps. They are small enough to keep in RAM.
constexpr Step PAT_GRANTED[] = {{60, LED_G | BUZZ}, {OPEN_MS - 60, LED_G}};
constexpr Step PAT_DENIED[] = {{400, LED_R | BUZZ}, {600, LED_R}};
constexpr Step PAT_LOCKOUT[] = {{80, LED_R | BUZZ}, {80, 0}, {80, LED_R | BUZZ}, {80, 0},
                                {80, LED_R | BUZZ}, {300, LED_R}};
constexpr Step PAT_HOT[] = {{60, LED_G | LED_R | BUZZ}, {140, 0}, {60, LED_G | LED_R | BUZZ},
                            {500, LED_R}};
constexpr Step PAT_MODE[] = {{60, LED_G | BUZZ}, {60, 0}, {60, LED_G | BUZZ}};
constexpr Step PAT_ADDED[] = {{60, LED_G | BUZZ}, {60, LED_G}, {60, LED_G | BUZZ}, {500, LED_G}};
constexpr Step PAT_REMOVED[] = {{250, LED_R | BUZZ}, {500, LED_R}};
constexpr Step PAT_SETUP[] = {{150, LED_G | LED_R | BUZZ}, {150, 0}, {150, LED_G | LED_R | BUZZ}};

struct Pattern {
  const Step *steps;
  uint8_t n;
};

AC_CONSTEXPR Pattern patternFor(Outcome o) {
  switch (o) {
    case OUT_GRANTED: return Pattern{PAT_GRANTED, 2};
    case OUT_DENIED:
    case OUT_BAD_UID: return Pattern{PAT_DENIED, 2};
    case OUT_LOCKOUT: return Pattern{PAT_LOCKOUT, 6};
    case OUT_HOT:
    case OUT_FULL: return Pattern{PAT_HOT, 4};
    case OUT_MASTER_SET:
    case OUT_ADDED: return Pattern{PAT_ADDED, 4};
    case OUT_ENROLL_ON:
    case OUT_ENROLL_OFF: return Pattern{PAT_MODE, 3};
    case OUT_REMOVED: return Pattern{PAT_REMOVED, 2};
    case OUT_SETUP: return Pattern{PAT_SETUP, 3};
    default: return Pattern{nullptr, 0};
  }
}

AC_CONSTEXPR uint32_t patternLength(Pattern p) {
  uint32_t t = 0;
  for (uint8_t i = 0; i < p.n; i++) t += p.steps[i].ms;
  return t;
}

// What the pattern shows `elapsed` ms after it started. Returns 0xFF once it is over.
AC_CONSTEXPR uint8_t patternAt(Pattern p, uint32_t elapsed) {
  for (uint8_t i = 0; i < p.n; i++) {
    if (elapsed < p.steps[i].ms) return p.steps[i].out;
    elapsed -= p.steps[i].ms;
  }
  return 0xFF;
}

// Background when no pattern is playing:
//   alarm: buzzer chirps once a second, red on
//   lockout: red blinks fast       setup: red and green alternate
//   enrol: green blinks slow       normal: both off
AC_CONSTEXPR uint8_t background(const Controller &c, uint32_t now) {
  uint32_t ph = now % 1000;
  if (c.door.alarm != ALARM_NONE) return (uint8_t)(LED_R | (ph < 100 ? BUZZ : 0));
  if (c.lock.active && now - c.lock.since < LOCKOUT_MS) return ph % 250 < 125 ? LED_R : 0;
  if (c.mode == MODE_SETUP) return ph < 500 ? LED_R : LED_G;
  if (c.mode == MODE_ENROLL) return ph < 500 ? LED_G : 0;
  return 0;
}

struct Indicator {
  Pattern p{nullptr, 0};
  uint32_t start = 0;

  AC_CONSTEXPR void play(Outcome o, uint32_t now) {
    Pattern q = patternFor(o);
    if (q.n) { p = q; start = now; }
  }
  AC_CONSTEXPR uint8_t output(const Controller &c, uint32_t now) {
    if (p.n) {
      uint8_t v = patternAt(p, now - start);
      if (v != 0xFF) return v;
      p = Pattern{nullptr, 0};
    }
    return background(c, now);
  }
};

#endif
