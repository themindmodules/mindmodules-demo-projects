// Checks for access_logic.h.
//
// Built as C++14 or newer, every check below is a static_assert, so the compiler
// itself runs them: if this file compiles, they all passed. check_syntax.sh does
// exactly that with -fsyntax-only, which works with a cross compiler too.
//
// To see them run as a normal program on a PC:
//   g++ -std=c++14 -I../rfid_access logic_check.cpp -o logic_check && ./logic_check
#include "access_logic.h"
#include <stdio.h>

// ------------------------------------------------------------- helpers

constexpr Uid CARD_A = uidMake4(0xDE, 0xAD, 0xBE, 0xEF);
constexpr Uid CARD_B = uidMake4(0x11, 0x22, 0x33, 0x44);
constexpr Uid CARD_C = uidMake7(0x04, 0xA2, 0x3B, 0x1A, 0x5C, 0x6E, 0x80);
constexpr Uid MASTER = uidMake4(0xA1, 0xB2, 0xC3, 0xD4);

AC_CONSTEXPR Uid cardN(uint8_t n) { return uidMake4(0x50, 0x60, 0x70, n); }

// A controller with a master card and cards A and B, as after a normal setup.
AC_CONSTEXPR Controller ready(bool sensor) {
  Store s{};
  s.master = MASTER;
  s.list.add(CARD_A);
  s.list.add(CARD_B);
  Controller c{};
  c.begin(s, sensor, 0);
  return c;
}

// Runs the controller tick every 10 ms from `from` up to (not including) `to`.
AC_CONSTEXPR void run(Controller &c, uint32_t from, uint32_t to, bool closed) {
  for (uint32_t t = from; t < to; t += 10) c.tick(t, closed);
}

// ------------------------------------------------------------- 1. ISO 14443A

AC_CONSTEXPR bool testCrcReference() {
  // Values printed in ISO/IEC 14443-3 Annex B, plus the HLTA frame every reader sends.
  uint8_t a[2] = {0x00, 0x00};
  uint8_t b[2] = {0x12, 0x34};
  uint8_t h[2] = {CMD_HLTA, 0x00};
  return crcA(a, 2) == 0x1EA0 && crcA(b, 2) == 0xCF26 && crcA(h, 2) == 0xCD57;
}

AC_CONSTEXPR bool testCrcAppendCheck() {
  uint8_t sel[9] = {CMD_SEL_CL1, 0x70, 0xDE, 0xAD, 0xBE, 0xEF, 0x22, 0, 0};
  uint8_t n = crcAppend(sel, 7);
  bool good = n == 9 && sel[7] == 0xB9 && sel[8] == 0x9C && crcOk(sel, 9);
  sel[4] ^= 0x01;                      // one flipped bit must be caught
  bool caught = !crcOk(sel, 9);
  // SAK answers as a card sends them: 08 B6 DD (MIFARE Classic 1K), 04 DA 17 (cascade).
  uint8_t sak1[3] = {0x08, 0xB6, 0xDD};
  uint8_t sak2[3] = {0x04, 0xDA, 0x17};
  uint8_t shortOne[2] = {0x08, 0xB6};
  return good && caught && crcOk(sak1, 3) && crcOk(sak2, 3) && !crcOk(shortOne, 2);
}

AC_CONSTEXPR bool testBcc() {
  uint8_t good[5] = {0xDE, 0xAD, 0xBE, 0xEF, 0x22};
  uint8_t bad[5] = {0xDE, 0xAD, 0xBE, 0xEF, 0x23};
  return bccOk(good) && !bccOk(bad);
}

AC_CONSTEXPR bool testCascade4() {
  Uid u{};
  uint8_t cl1[5] = {0xDE, 0xAD, 0xBE, 0xEF, 0x22};
  return uidAddLevel(u, cl1, 0x08) == CASCADE_DONE && uidEq(u, CARD_A);
}

AC_CONSTEXPR bool testCascade7() {
  Uid u{};
  uint8_t cl1[5] = {CASCADE_TAG, 0x04, 0xA2, 0x3B, 0x15};
  uint8_t cl2[5] = {0x1A, 0x5C, 0x6E, 0x80, 0xA8};
  return uidAddLevel(u, cl1, 0x04) == CASCADE_MORE && u.len == 3 &&
         uidAddLevel(u, cl2, 0x00) == CASCADE_DONE && uidEq(u, CARD_C);
}

AC_CONSTEXPR bool testCascadeBad() {
  uint8_t badBcc[5] = {0xDE, 0xAD, 0xBE, 0xEF, 0x00};
  uint8_t noTag[5] = {0x04, 0xA2, 0x3B, 0x1A, 0x04 ^ 0xA2 ^ 0x3B ^ 0x1A};
  uint8_t cl1[5] = {CASCADE_TAG, 0x04, 0xA2, 0x3B, 0x15};
  uint8_t cl2more[5] = {CASCADE_TAG, 0x5C, 0x6E, 0x80, CASCADE_TAG ^ 0x5C ^ 0x6E ^ 0x80};
  Uid a{}, b{}, c{};
  bool r1 = uidAddLevel(a, badBcc, 0x08) == CASCADE_BAD;
  bool r2 = uidAddLevel(b, noTag, 0x04) == CASCADE_BAD;      // says "more" without the tag
  uidAddLevel(c, cl1, 0x04);
  bool r3 = uidAddLevel(c, cl2more, 0x04) == CASCADE_BAD;    // 10 byte UID: refused
  return r1 && r2 && r3;
}

// ------------------------------------------------------------- 2. allow-list

AC_CONSTEXPR bool testListBasics() {
  CardList l{};
  bool ok = l.add(CARD_A) == ADD_OK && l.add(CARD_C) == ADD_OK && l.add(CARD_A) == ADD_EXISTS;
  ok = ok && l.count == 2 && l.find(CARD_C) == 1 && l.find(CARD_B) == -1;
  Uid bad{};
  bad.len = 5;
  ok = ok && l.add(bad) == ADD_INVALID;
  // 4 byte and 7 byte UIDs that share leading bytes are different cards
  Uid shortC = uidMake4(0x04, 0xA2, 0x3B, 0x1A);
  return ok && l.find(shortC) == -1;
}

AC_CONSTEXPR bool testListRemoveOrder() {
  CardList l{};
  for (uint8_t i = 0; i < 5; i++) l.add(cardN(i));
  bool ok = l.remove(cardN(1)) && l.count == 4;
  ok = ok && uidEq(l.cards[0], cardN(0)) && uidEq(l.cards[1], cardN(2)) &&
       uidEq(l.cards[3], cardN(4)) && l.cards[4].len == 0;
  ok = ok && !l.remove(cardN(1)) && !l.removeAt(4) && l.removeAt(3) && l.count == 3;
  l.clear();
  return ok && l.count == 0 && l.find(cardN(0)) == -1;
}

AC_CONSTEXPR bool testListFull() {
  CardList l{};
  for (uint8_t i = 0; i < MAX_CARDS; i++)
    if (l.add(cardN(i)) != ADD_OK) return false;
  return l.add(cardN(200)) == ADD_FULL && l.count == MAX_CARDS && l.find(cardN(19)) == 19;
}

// ------------------------------------------------------------- 3. EEPROM record

AC_CONSTEXPR bool testNvSize() { return NV_SIZE == 173 && NV_SIZE <= 1024; }

AC_CONSTEXPR bool testNvRoundTrip() {
  Store s{};
  s.master = MASTER;
  s.list.add(CARD_A);
  s.list.add(CARD_C);
  uint8_t img[NV_SIZE] = {};
  nvPack(s, img);
  Store t{};
  bool ok = nvUnpack(img, t);
  return ok && uidEq(t.master, MASTER) && t.list.count == 2 && uidEq(t.list.cards[0], CARD_A) &&
         uidEq(t.list.cards[1], CARD_C);
}

AC_CONSTEXPR bool testNvRejects() {
  Store s{};
  s.master = MASTER;
  s.list.add(CARD_A);
  uint8_t img[NV_SIZE] = {};
  nvPack(s, img);
  bool ok = true;
  // a fresh chip (all 0xFF)
  uint8_t blank[NV_SIZE] = {};
  for (uint8_t i = 0; i < NV_SIZE; i++) blank[i] = 0xFF;
  Store t{};
  ok = ok && !nvUnpack(blank, t) && t.list.count == 0 && t.master.len == 0;
  // one flipped bit anywhere in the body
  uint8_t a[NV_SIZE] = {};
  for (uint8_t i = 0; i < NV_SIZE; i++) a[i] = img[i];
  a[20] ^= 0x10;
  ok = ok && !nvUnpack(a, t);
  // wrong version
  for (uint8_t i = 0; i < NV_SIZE; i++) a[i] = img[i];
  a[2] = 2;
  a[NV_BODY] = crc8(a, NV_BODY);
  ok = ok && !nvUnpack(a, t);
  // count too large, even with a fixed-up CRC
  for (uint8_t i = 0; i < NV_SIZE; i++) a[i] = img[i];
  a[3] = MAX_CARDS + 1;
  a[NV_BODY] = crc8(a, NV_BODY);
  ok = ok && !nvUnpack(a, t);
  // a slot with an impossible length
  for (uint8_t i = 0; i < NV_SIZE; i++) a[i] = img[i];
  a[NV_HEADER + NV_SLOT] = 5;
  a[NV_BODY] = crc8(a, NV_BODY);
  return ok && !nvUnpack(a, t);
}

AC_CONSTEXPR bool testNvEmptyMaster() {
  Store s{};
  uint8_t img[NV_SIZE] = {};
  nvPack(s, img);
  Store t{};
  return nvUnpack(img, t) && t.master.len == 0 && t.list.count == 0;
}

// ------------------------------------------------------------- 4. repeat filter

AC_CONSTEXPR bool testRepeat() {
  RepeatFilter r{};
  bool ok = r.fresh(CARD_A, 1000);
  ok = ok && !r.fresh(CARD_A, 1100) && !r.fresh(CARD_A, 2500);   // 2500 - 1100 < 1500
  ok = ok && r.fresh(CARD_A, 4100);                               // away for 1.6 s
  ok = ok && r.fresh(CARD_B, 4200) && r.fresh(CARD_A, 4300);      // a different card resets it
  return ok;
}

AC_CONSTEXPR bool testRepeatWrap() {
  RepeatFilter r{};
  bool ok = r.fresh(CARD_A, 0xFFFFFF00u);
  ok = ok && !r.fresh(CARD_A, 0x00000100u);   // 512 ms later, across the millis() wrap
  return ok && r.fresh(CARD_A, 0x00000800u);
}

// ------------------------------------------------------------- 5. lockout

AC_CONSTEXPR bool testLockout() {
  Lockout l{};
  bool ok = true;
  for (uint32_t i = 0; i < 4; i++) ok = ok && !l.deny(i * 5000);
  ok = ok && !l.locked(20000) && l.deny(21000) && l.locked(21000);
  ok = ok && l.remaining(31000) == 50000;
  return ok && l.locked(80999) && !l.locked(81000);
}

AC_CONSTEXPR bool testLockoutWindow() {
  Lockout l{};
  bool ok = true;
  // four denials, then a long pause: the old ones fall out of the window
  for (uint32_t i = 0; i < 4; i++) ok = ok && !l.deny(i * 1000);
  ok = ok && !l.deny(40000) && !l.locked(40000);
  return ok && l.n == 1;
}

// ------------------------------------------------------------- 6. heat budget

AC_CONSTEXPR bool testHeatBudget() {
  HeatBudget h{};
  bool ok = true;
  for (uint8_t i = 0; i < 4; i++) {
    ok = ok && h.canRun(OPEN_MS);
    h.step(true, OPEN_MS);
  }
  ok = ok && h.heat == HEAT_MAX_MS && !h.canRun(OPEN_MS);
  for (uint16_t i = 0; i < 1199; i++) h.step(false, 10);         // 11.99 s off
  ok = ok && !h.canRun(OPEN_MS);
  h.step(false, 10);                                             // 12 s off
  ok = ok && h.canRun(OPEN_MS) && h.heat == HEAT_MAX_MS - OPEN_MS;
  // short off-steps must not lose time to rounding
  HeatBudget g{};
  g.step(true, 1000);
  for (uint16_t i = 0; i < 400; i++) g.step(false, 1);
  return ok && g.heat == 900;
}

// ------------------------------------------------------------- 7. door

AC_CONSTEXPR bool testDoorNoSensor() {
  Door d{};
  d.unlock(1000);
  d.tick(1000, false);                 // reed input ignored without a sensor
  bool ok = d.solenoid() && d.alarm == ALARM_NONE;
  d.tick(3999, false);
  ok = ok && d.solenoid();
  d.tick(4000, false);
  return ok && !d.solenoid() && d.state == DOOR_LOCKED;
}

AC_CONSTEXPR bool testDoorSensorEntry() {
  Door d{};
  d.sensor = true;
  d.unlock(0);
  d.tick(500, true);
  d.tick(800, false);                  // door pulled open
  bool ok = d.solenoid();
  d.tick(1099, false);
  ok = ok && d.solenoid();
  d.tick(1100, false);                 // 300 ms after opening: solenoid off
  ok = ok && !d.solenoid() && d.state == DOOR_OPEN && d.alarm == ALARM_NONE;
  d.tick(20000, false);
  ok = ok && d.alarm == ALARM_NONE;
  d.tick(25000, true);                 // shut again
  return ok && d.state == DOOR_LOCKED && d.alarm == ALARM_NONE;
}

AC_CONSTEXPR bool testDoorHeldOpen() {
  Door d{};
  d.sensor = true;
  d.unlock(0);
  d.tick(100, false);
  d.tick(400, false);
  d.tick(30099, false);
  bool ok = d.alarm == ALARM_NONE;
  d.tick(30100, false);                // 30 s after the door opened
  ok = ok && d.alarm == ALARM_HELD;
  d.tick(31000, true);
  return ok && d.alarm == ALARM_NONE && d.state == DOOR_LOCKED;
}

AC_CONSTEXPR bool testDoorNobodyCame() {
  Door d{};
  d.sensor = true;
  d.unlock(0);
  d.tick(2999, true);
  bool ok = d.solenoid();
  d.tick(3000, true);
  return ok && !d.solenoid() && d.state == DOOR_LOCKED;
}

AC_CONSTEXPR bool testDoorForced() {
  Door d{};
  d.sensor = true;
  d.tick(100, false);
  bool ok = d.alarm == ALARM_FORCED && !d.solenoid();
  d.unlock(200);                       // a valid card does not clear it by itself
  d.tick(3200, false);
  ok = ok && d.state == DOOR_OPEN && d.alarm == ALARM_FORCED;
  d.tick(3300, true);
  return ok && d.alarm == ALARM_NONE && d.state == DOOR_LOCKED;
}

// ------------------------------------------------------------- 8. inputs

AC_CONSTEXPR bool testDebounce() {
  Debounce d{};
  bool ok = !d.update(true, 0) && !d.update(false, 10) && !d.update(true, 20);   // bounce
  ok = ok && !d.update(true, 49) && d.update(true, 50) && d.stable;
  return ok && !d.update(true, 60);
}

AC_CONSTEXPR bool testExitButton() {
  ExitButton b{};
  bool ok = b.update(true, 0) == BTN_NONE;
  ok = ok && b.update(true, 30) == BTN_PRESS;
  ok = ok && b.update(true, 8029) == BTN_NONE && b.update(true, 8030) == BTN_LONG;
  ok = ok && b.update(true, 9000) == BTN_NONE;                // long fires once
  ok = ok && b.update(false, 9100) == BTN_NONE && b.update(false, 9130) == BTN_NONE;
  return ok && b.update(true, 10000) == BTN_NONE && b.update(true, 10030) == BTN_PRESS;
}

// ------------------------------------------------------------- 9. controller

AC_CONSTEXPR bool testFirstBoot() {
  Controller c{};
  c.begin(Store{}, false, 0);
  bool ok = c.mode == MODE_SETUP;
  ok = ok && c.card(MASTER, 100) == OUT_MASTER_SET && c.dirty && c.mode == MODE_NORMAL;
  ok = ok && uidEq(c.st.master, MASTER);
  run(c, 0, 100000, true);             // no timeout back into setup
  return ok && c.mode == MODE_NORMAL;
}

AC_CONSTEXPR bool testGrantDeny() {
  Controller c = ready(false);
  bool ok = c.card(CARD_A, 100) == OUT_GRANTED && c.door.solenoid();
  run(c, 0, 3200, true);
  ok = ok && !c.door.solenoid();
  ok = ok && c.card(CARD_C, 4000) == OUT_DENIED && !c.door.solenoid();
  return ok && !c.dirty;
}

AC_CONSTEXPR bool testHeldCardOnce() {
  Controller c = ready(false);
  bool ok = c.card(CARD_A, 0) == OUT_GRANTED;
  for (uint32_t t = 100; t < 10000; t += 100) {
    c.tick(t, true);
    ok = ok && c.card(CARD_A, t) == OUT_REPEAT;
  }
  return ok && !c.door.solenoid();     // one 3 s opening, not ten seconds of it
}

AC_CONSTEXPR bool testEnrolAddRemove() {
  Controller c = ready(false);
  bool ok = c.card(MASTER, 0) == OUT_ENROLL_ON && c.mode == MODE_ENROLL;
  ok = ok && c.card(CARD_C, 2000) == OUT_ADDED && c.dirty && c.st.list.count == 3;
  c.dirty = false;
  ok = ok && c.card(CARD_A, 4000) == OUT_REMOVED && c.dirty && c.st.list.count == 2;
  ok = ok && c.card(MASTER, 6000) == OUT_ENROLL_OFF && c.mode == MODE_NORMAL;
  ok = ok && c.card(CARD_A, 8000) == OUT_DENIED && c.card(CARD_C, 8100) == OUT_GRANTED;
  return ok && c.door.solenoid();
}

AC_CONSTEXPR bool testEnrolHeldCard() {
  // A card held on the reader in enrol mode must be added once, not added and removed.
  Controller c = ready(false);
  c.card(MASTER, 0);
  bool ok = c.card(CARD_C, 2000) == OUT_ADDED;
  for (uint32_t t = 2100; t < 5000; t += 100) ok = ok && c.card(CARD_C, t) == OUT_REPEAT;
  return ok && c.st.list.find(CARD_C) >= 0;
}

AC_CONSTEXPR bool testEnrolTimeout() {
  Controller c = ready(false);
  c.card(MASTER, 0);
  c.card(CARD_C, 5000);                // activity pushes the timeout out
  uint8_t seen = 0;
  for (uint32_t t = 5000; t <= 21000; t += 10)
    if (c.tick(t, true) == OUT_ENROLL_OFF) seen = (uint8_t)(seen + 1);
  return seen == 1 && c.mode == MODE_NORMAL;
}

AC_CONSTEXPR bool testEnrolFull() {
  Store s{};
  s.master = MASTER;
  for (uint8_t i = 0; i < MAX_CARDS; i++) s.list.add(cardN(i));
  Controller c{};
  c.begin(s, false, 0);
  c.card(MASTER, 0);
  return c.card(CARD_C, 2000) == OUT_FULL && !c.dirty;
}

AC_CONSTEXPR bool testLockoutFlow() {
  Controller c = ready(false);
  bool ok = true;
  for (uint8_t i = 0; i < 4; i++) ok = ok && c.card(cardN(i), 2000u * i) == OUT_DENIED;
  ok = ok && c.card(cardN(9), 8000) == OUT_LOCKOUT;
  ok = ok && c.card(CARD_A, 10000) == OUT_LOCKOUT && !c.door.solenoid();
  ok = ok && c.button(BTN_PRESS, 11000) == OUT_GRANTED;   // exit button still works
  run(c, 11000, 68000, true);
  return ok && c.card(CARD_B, 68000) == OUT_GRANTED;     // 60 s after the lockout began
}

AC_CONSTEXPR bool testMasterNotLockedOut() {
  // The master card while locked out is still refused: lockout is checked first, so a
  // stolen master can not be used to dodge it either. Setup through the exit button can.
  Controller c = ready(false);
  for (uint8_t i = 0; i < 5; i++) c.card(cardN(i), 2000u * i);
  bool ok = c.card(MASTER, 9000) == OUT_LOCKOUT;
  ok = ok && c.button(BTN_LONG, 10000) == OUT_SETUP && c.mode == MODE_SETUP;
  return ok && c.card(CARD_C, 11000) == OUT_MASTER_SET && !c.lock.locked(11000);
}

AC_CONSTEXPR bool testHotSolenoid() {
  Controller c = ready(false);
  bool ok = true;
  uint32_t t = 0;
  for (uint8_t i = 0; i < 4; i++) {
    ok = ok && c.button(BTN_PRESS, t) == OUT_GRANTED;
    run(c, t, t + OPEN_MS + 10, true);
    t += OPEN_MS + 10;
  }
  ok = ok && c.button(BTN_PRESS, t) == OUT_HOT && !c.door.solenoid();
  run(c, t, t + 13000, true);
  t += 13000;
  return ok && c.button(BTN_PRESS, t) == OUT_GRANTED;
}

AC_CONSTEXPR bool testSetupTimeout() {
  Controller c = ready(false);
  c.button(BTN_LONG, 0);
  run(c, 0, 29990, true);
  bool ok = c.mode == MODE_SETUP;
  run(c, 29990, 30010, true);
  return ok && c.mode == MODE_NORMAL && uidEq(c.st.master, MASTER);
}

AC_CONSTEXPR bool testNewMasterLeavesList() {
  Controller c = ready(false);
  c.button(BTN_LONG, 0);
  bool ok = c.card(CARD_A, 100) == OUT_MASTER_SET;   // A was a normal card
  return ok && c.st.list.find(CARD_A) == -1 && c.st.list.count == 1 && uidEq(c.st.master, CARD_A);
}

AC_CONSTEXPR bool testSensorFlow() {
  Controller c = ready(true);
  bool ok = c.card(CARD_A, 0) == OUT_GRANTED;
  run(c, 0, 1000, true);
  run(c, 1000, 1400, false);           // door opened at 1000 ms
  ok = ok && !c.door.solenoid() && c.door.state == DOOR_OPEN;
  run(c, 1400, 2000, true);
  return ok && c.door.state == DOOR_LOCKED && c.heat.heat < 1400;
}

// ------------------------------------------------------------- 10. patterns

AC_CONSTEXPR bool testPatterns() {
  bool ok = patternLength(patternFor(OUT_GRANTED)) == OPEN_MS;
  ok = ok && patternAt(patternFor(OUT_GRANTED), 0) == (LED_G | BUZZ);
  ok = ok && patternAt(patternFor(OUT_GRANTED), 60) == LED_G;
  ok = ok && patternAt(patternFor(OUT_GRANTED), OPEN_MS) == 0xFF;
  ok = ok && patternFor(OUT_REPEAT).n == 0 && patternFor(OUT_NONE).n == 0;
  // every outcome the user should notice has a pattern, and none of them is silent at the start
  for (uint8_t o = OUT_GRANTED; o < OUT_COUNT; o++) {
    if (o == OUT_REPEAT) continue;
    Pattern p = patternFor((Outcome)o);
    if (p.n == 0 || !(patternAt(p, 0) & BUZZ)) return false;
  }
  return ok;
}

AC_CONSTEXPR bool testIndicator() {
  Controller c = ready(false);
  Indicator ind{};
  bool ok = ind.output(c, 0) == 0;                           // normal, idle: dark
  ind.play(OUT_DENIED, 1000);
  ok = ok && ind.output(c, 1000) == (LED_R | BUZZ) && ind.output(c, 1500) == LED_R;
  ok = ok && ind.output(c, 2000) == 0;                       // pattern over
  c.mode = MODE_ENROLL;
  ok = ok && ind.output(c, 3100) == LED_G && ind.output(c, 3600) == 0;
  ind.play(OUT_REPEAT, 4000);                                // silent outcome: no change
  ok = ok && ind.output(c, 4100) == LED_G;
  c.door.alarm = ALARM_HELD;
  return ok && ind.output(c, 5050) == (LED_R | BUZZ) && ind.output(c, 5500) == LED_R;
}

// ------------------------------------------------------------- run them

#if __cplusplus >= 201402L
static_assert(testCrcReference(), "CRC_A reference values");
static_assert(testCrcAppendCheck(), "CRC_A append and check");
static_assert(testBcc(), "BCC");
static_assert(testCascade4(), "4 byte UID");
static_assert(testCascade7(), "7 byte UID");
static_assert(testCascadeBad(), "bad cascade answers");
static_assert(testListBasics(), "list basics");
static_assert(testListRemoveOrder(), "list remove keeps order");
static_assert(testListFull(), "list full");
static_assert(testNvSize(), "nv size");
static_assert(testNvRoundTrip(), "nv round trip");
static_assert(testNvRejects(), "nv rejects bad records");
static_assert(testNvEmptyMaster(), "nv empty store");
static_assert(testRepeat(), "repeat filter");
static_assert(testRepeatWrap(), "repeat filter across millis wrap");
static_assert(testLockout(), "lockout");
static_assert(testLockoutWindow(), "lockout window");
static_assert(testHeatBudget(), "heat budget");
static_assert(testDoorNoSensor(), "door without sensor");
static_assert(testDoorSensorEntry(), "door entry with sensor");
static_assert(testDoorHeldOpen(), "door held open");
static_assert(testDoorNobodyCame(), "door released, nobody came");
static_assert(testDoorForced(), "door forced");
static_assert(testDebounce(), "debounce");
static_assert(testExitButton(), "exit button");
static_assert(testFirstBoot(), "first boot");
static_assert(testGrantDeny(), "grant and deny");
static_assert(testHeldCardOnce(), "held card opens once");
static_assert(testEnrolAddRemove(), "enrol add and remove");
static_assert(testEnrolHeldCard(), "enrol with a held card");
static_assert(testEnrolTimeout(), "enrol timeout");
static_assert(testEnrolFull(), "enrol full");
static_assert(testLockoutFlow(), "lockout flow");
static_assert(testMasterNotLockedOut(), "master during lockout");
static_assert(testHotSolenoid(), "hot solenoid");
static_assert(testSetupTimeout(), "setup timeout");
static_assert(testNewMasterLeavesList(), "new master leaves list");
static_assert(testSensorFlow(), "sensor flow");
static_assert(testPatterns(), "patterns");
static_assert(testIndicator(), "indicator");
#endif

int main() {
  struct { const char *name; bool ok; } t[] = {
    {"crc reference", testCrcReference()},  {"crc append", testCrcAppendCheck()},
    {"bcc", testBcc()},                     {"uid 4", testCascade4()},
    {"uid 7", testCascade7()},              {"cascade bad", testCascadeBad()},
    {"list basics", testListBasics()},      {"list remove", testListRemoveOrder()},
    {"list full", testListFull()},          {"nv size", testNvSize()},
    {"nv round trip", testNvRoundTrip()},   {"nv rejects", testNvRejects()},
    {"nv empty", testNvEmptyMaster()},      {"repeat", testRepeat()},
    {"repeat wrap", testRepeatWrap()},      {"lockout", testLockout()},
    {"lockout window", testLockoutWindow()}, {"heat", testHeatBudget()},
    {"door no sensor", testDoorNoSensor()}, {"door entry", testDoorSensorEntry()},
    {"door held", testDoorHeldOpen()},      {"door nobody", testDoorNobodyCame()},
    {"door forced", testDoorForced()},      {"debounce", testDebounce()},
    {"exit button", testExitButton()},      {"first boot", testFirstBoot()},
    {"grant deny", testGrantDeny()},        {"held card", testHeldCardOnce()},
    {"enrol", testEnrolAddRemove()},        {"enrol held", testEnrolHeldCard()},
    {"enrol timeout", testEnrolTimeout()},  {"enrol full", testEnrolFull()},
    {"lockout flow", testLockoutFlow()},    {"master locked", testMasterNotLockedOut()},
    {"hot solenoid", testHotSolenoid()},    {"setup timeout", testSetupTimeout()},
    {"new master", testNewMasterLeavesList()}, {"sensor flow", testSensorFlow()},
    {"patterns", testPatterns()},           {"indicator", testIndicator()},
  };
  int bad = 0;
  for (unsigned i = 0; i < sizeof(t) / sizeof(t[0]); i++) {
    printf("%-16s %s\n", t[i].name, t[i].ok ? "ok" : "FAIL");
    if (!t[i].ok) bad++;
  }
  printf("%d failed\n", bad);
  return bad ? 1 : 0;
}
