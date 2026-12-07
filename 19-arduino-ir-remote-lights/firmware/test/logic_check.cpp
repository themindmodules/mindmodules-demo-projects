// Checks for irlights_logic.h.
//
// Built as C++14 or newer, every check below is a static_assert, so the compiler
// itself runs them: if this file compiles, they all passed. check_syntax.sh does
// exactly that with -fsyntax-only, which works with a cross compiler too.
//
// To see them run as a normal program on a PC:
//   g++ -std=c++14 -I../ir_lights logic_check.cpp -o logic_check && ./logic_check
#include "irlights_logic.h"
#include "sample_frames.h"
#include <stdio.h>

// ------------------------------------------------------------- helpers

// Feeds a complete NEC frame. markAdd and spaceAdd shift every mark and space (a real
// receiver stretches marks and shortens spaces). pct scales all times (remote clock error).
IR_CONSTEXPR uint16_t tm(uint32_t us, int16_t add, uint16_t pct) {
  return (uint16_t)((int32_t)(us * pct / 100) + add);
}

IR_CONSTEXPR uint8_t sendFrame(NecDecoder &d, uint32_t raw, int16_t markAdd = 0,
                               int16_t spaceAdd = 0, uint16_t pct = 100) {
  uint8_t last = NEC_NONE;
  last = d.feed(30000, false);                              // idle before the frame
  last = d.feed(tm(9000, markAdd, pct), true);
  last = d.feed(tm(4500, spaceAdd, pct), false);
  for (uint8_t i = 0; i < 32; i++) {
    last = d.feed(tm(562, markAdd, pct), true);
    last = d.feed(tm(((raw >> i) & 1) ? 1687 : 562, spaceAdd, pct), false);
  }
  last = d.feed(tm(562, markAdd, pct), true);                // stop mark
  return last;
}

IR_CONSTEXPR uint8_t sendRepeat(NecDecoder &d) {
  d.feed(30000, false);
  d.feed(9000, true);
  d.feed(2250, false);
  return d.feed(562, true);
}

// ------------------------------------------------------------- edges and codes

IR_CONSTEXPR bool testEdges() {
  return edgeUs(packEdge(562, true)) == 562 && edgeIsMark(packEdge(562, true)) &&
         !edgeIsMark(packEdge(4500, false)) && edgeUs(packEdge(100000, false)) == EDGE_MAX_US &&
         edgeIsMark(packEdge(100000, true));
}

IR_CONSTEXPR bool testCodes() {
  return necMake(0x00, 0x45) == 0xBA45FF00u && necValid(necMake(0x12, 0x34)) &&
         necCommand(necMake(0x12, 0x34)) == 0x34 && necAddress(necMake(0x12, 0x34)) == 0x12 &&
         !necValid(0) && !necValid(0x00450000u) &&
         necAddress(0xBA451234u) == 0x1234;   // extended NEC: 16 bit address
}

// ------------------------------------------------------------- decoder

IR_CONSTEXPR bool testDecodeNominal() {
  NecDecoder d{};
  uint32_t raw = necMake(0x00, DEFAULT_CMD[A_CH1]);
  return sendFrame(d, raw) == NEC_FRAME && d.lastFrame == raw && d.errors == 0 &&
         d.state == NS_IDLE;
}

IR_CONSTEXPR bool testDecodeStretched() {
  NecDecoder d{};
  uint32_t raw = necMake(0x7F, 0xA5);
  return sendFrame(d, raw, 150, -150) == NEC_FRAME && d.lastFrame == raw;
}

IR_CONSTEXPR bool testDecodeClockError() {
  NecDecoder a{}, b{};
  uint32_t raw = necMake(0x00, 0x5E);
  return sendFrame(a, raw, 0, 0, 108) == NEC_FRAME && a.lastFrame == raw &&
         sendFrame(b, raw, 0, 0, 92) == NEC_FRAME && b.lastFrame == raw;
}

IR_CONSTEXPR bool testDecodeRepeat() {
  NecDecoder d{};
  return sendRepeat(d) == NEC_REPEAT && d.errors == 0;
}

IR_CONSTEXPR bool testDecodeBadCheck() {
  NecDecoder d{};
  return sendFrame(d, 0x0045FF00u) == NEC_ERROR && d.errors == 1 && d.state == NS_IDLE;
}

IR_CONSTEXPR bool testDecodeExtended() {
  NecDecoder d{};
  return sendFrame(d, 0xBA451234u) == NEC_FRAME && necAddress(d.lastFrame) == 0x1234 &&
         necCommand(d.lastFrame) == 0x45;
}

// A 1100 us space fits neither a 0 nor a 1. The frame is dropped and the next one works.
IR_CONSTEXPR bool testDecodeRecover() {
  NecDecoder d{};
  d.feed(9000, true);
  d.feed(4500, false);
  for (uint8_t i = 0; i < 10; i++) { d.feed(562, true); d.feed(562, false); }
  d.feed(562, true);
  bool broke = d.feed(1100, false) == NEC_ERROR;
  uint32_t raw = necMake(0x00, 0x18);
  return broke && d.errors == 1 && sendFrame(d, raw) == NEC_FRAME && d.lastFrame == raw;
}

// A leader mark in the middle of a frame (the first frame was cut short) starts a new
// frame at once instead of losing it.
IR_CONSTEXPR bool testDecodeLeaderRestart() {
  NecDecoder d{};
  d.feed(9000, true);
  d.feed(4500, false);
  for (uint8_t i = 0; i < 5; i++) { d.feed(562, true); d.feed(1687, false); }
  bool err = d.feed(9000, true) == NEC_ERROR && d.state == NS_LEADER_SPACE;
  uint32_t raw = necMake(0x00, 0x07);
  d.feed(4500, false);
  uint8_t r = NEC_NONE;
  for (uint8_t i = 0; i < 32; i++) {
    d.feed(562, true);
    r = d.feed(((raw >> i) & 1) ? 1687 : 562, false);
  }
  r = d.feed(562, true);
  return err && r == NEC_FRAME && d.lastFrame == raw;
}

// Short glitches while idle are ignored and not counted as errors.
IR_CONSTEXPR bool testIdleNoise() {
  NecDecoder d{};
  uint8_t r1 = d.feed(200, true), r2 = d.feed(5000, false), r3 = d.feed(1500, true);
  return r1 == NEC_NONE && r2 == NEC_NONE && r3 == NEC_NONE && d.errors == 0 && d.state == NS_IDLE;
}

// The same lines that tools/nec_tool.py decodes from tools/sample/capture.txt.
template <unsigned N>
IR_CONSTEXPR uint8_t feedLine(NecDecoder &d, const int16_t (&p)[N]) {
  uint8_t last = d.feed(30000, false);
  for (unsigned i = 0; i < N; i++)
    last = p[i] > 0 ? d.feed((uint16_t)p[i], true) : d.feed((uint16_t)(-p[i]), false);
  return last;
}

IR_CONSTEXPR bool testSampleLines() {
  NecDecoder d{};
  bool good = feedLine(d, SAMPLE_LINE4) == NEC_FRAME && d.lastFrame == 0xF30CFF00u;
  NecDecoder e{};
  feedLine(e, SAMPLE_LINE10);
  return good && e.errors == 1 && e.lastFrame == 0;   // damaged line: one error, no frame
}

// ------------------------------------------------------------- key tracker

IR_CONSTEXPR bool testKeyHold() {
  KeyTracker k{};
  uint32_t c = necMake(0, 0x15);
  bool ok = k.onFrame(c, 1000).kind == KEY_PRESS;
  // repeats at 108 ms spacing: 1108 and 1216 are inside the 350 ms hold delay
  ok = ok && k.onRepeat(1108).kind == KEY_NONE && k.onRepeat(1216).kind == KEY_NONE;
  KeyEvent e = k.onRepeat(1324);
  KeyEvent f = k.onRepeat(1432);
  return ok && e.kind == KEY_NONE && f.kind == KEY_HOLD && f.code == c;
}

IR_CONSTEXPR bool testKeyOrphanRepeat() {
  KeyTracker k{};
  bool a = k.onRepeat(500).kind == KEY_NONE;          // nothing pressed yet
  k.onFrame(necMake(0, 1), 1000);
  bool b = k.onRepeat(1300).kind == KEY_NONE && !k.down;   // gap 300 ms: key was let go
  bool c = k.onRepeat(1400).kind == KEY_NONE;
  return a && b && c;
}

IR_CONSTEXPR bool testKeyFullFrameRepeat() {
  KeyTracker k{};
  uint32_t c = necMake(0, 0x07);
  bool ok = k.onFrame(c, 0).kind == KEY_PRESS;
  uint8_t kinds[4] = {};
  for (uint8_t i = 0; i < 4; i++) kinds[i] = k.onFrame(c, 110u * (i + 1)).kind;
  bool newPress = k.onFrame(c, 2000).kind == KEY_PRESS;       // let go and pressed again
  bool other = k.onFrame(necMake(0, 0x15), 2100).kind == KEY_PRESS;   // different key
  return ok && kinds[0] == KEY_NONE && kinds[1] == KEY_NONE && kinds[2] == KEY_NONE &&
         kinds[3] == KEY_HOLD && newPress && other;
}

IR_CONSTEXPR bool testKeyMillisWrap() {
  KeyTracker k{};
  uint32_t c = necMake(0, 0x15);
  k.onFrame(c, 0xFFFFFF00u);
  k.onRepeat(0xFFFFFF00u + 108);
  k.onRepeat(0xFFFFFF00u + 216);
  k.onRepeat(0xFFFFFF00u + 324);
  return k.onRepeat(0x000000B0u).kind == KEY_HOLD;   // 0xFFFFFF00 + 432, after the wrap
}

// ------------------------------------------------------------- actions and lights

IR_CONSTEXPR bool testActions() {
  uint32_t codes[ACTION_COUNT] = {};
  loadDefaultCodes(codes);
  bool all = true;
  for (uint8_t i = 0; i < ACTION_COUNT; i++)
    all = all && necValid(codes[i]) && findAction(codes, codes[i]) == i;
  return all && findAction(codes, necMake(0, 0x45)) == A_NONE &&
         findAction(codes, necMake(0x01, DEFAULT_CMD[A_CH1])) == A_NONE &&
         actionRepeats(A_UP) && actionRepeats(A_DOWN) && !actionRepeats(A_CH1) &&
         !actionRepeats(A_ALL);
}

IR_CONSTEXPR bool testGamma() {
  for (uint8_t i = 1; i < LEVELS; i++)
    if (GAMMA[i] <= GAMMA[i - 1]) return false;
  return GAMMA[0] == 1 && GAMMA[LEVELS - 1] == 255;
}

IR_CONSTEXPR bool testToggleSelect() {
  Lights l{};
  bool a = l.apply(A_CH2, false) && l.on[1] && l.selected == 1 && l.target(1) == GAMMA[7];
  bool b = l.apply(A_CH2, false) && !l.on[1] && l.target(1) == 0;
  bool c = !l.apply(A_CH3, true) && !l.on[2];     // held toggle key does nothing
  return a && b && c;
}

IR_CONSTEXPR bool testUpDown() {
  Lights l{};
  l.selected = 2;
  bool fromOff = l.apply(A_UP, false) && l.on[2] && l.level[2] == 1;
  for (uint8_t i = 0; i < 20; i++) l.apply(A_UP, true);
  bool top = l.level[2] == LEVELS && !l.apply(A_UP, true) && l.target(2) == 255;
  for (uint8_t i = 0; i < 20; i++) l.apply(A_DOWN, true);
  bool bottom = l.level[2] == 1 && l.on[2] && !l.apply(A_DOWN, false);
  Lights m{};
  bool downOff = !m.apply(A_DOWN, false) && !m.on[0];
  return fromOff && top && bottom && downOff;
}

IR_CONSTEXPR bool testAllFullNight() {
  Lights l{};
  l.level[1] = 5;
  bool on = l.apply(A_ALL, false) && l.on[0] && l.on[1] && l.on[2] && l.level[1] == 5;
  l.on[0] = false;
  bool off = l.apply(A_ALL, false) && !l.anyOn() && l.level[1] == 5;
  bool full = l.apply(A_FULL, false) && l.target(0) == 255 && l.target(2) == 255;
  bool night = l.apply(A_NIGHT, false) && l.on[0] && l.level[0] == NIGHT_LEVEL && !l.on[1] &&
               !l.on[2] && l.level[1] == LEVELS && l.target(0) == GAMMA[NIGHT_LEVEL - 1];
  return on && off && full && night && !l.apply(A_NONE, false) && !l.apply(ACTION_COUNT, false);
}

IR_CONSTEXPR bool testFade() {
  uint8_t v = 0;
  uint8_t ticks = 0;
  while (v != 255 && ticks < 100) {
    uint8_t n = fadeStep(v, 255);
    if (n <= v) return false;
    v = n;
    ticks++;
  }
  bool up = v == 255 && ticks <= 40;
  ticks = 0;
  while (v != 0 && ticks < 100) {
    uint8_t n = fadeStep(v, 0);
    if (n >= v) return false;
    v = n;
    ticks++;
  }
  return up && v == 0 && ticks <= 40 && fadeStep(12, 12) == 12 && fadeStep(12, 13) == 13 &&
         fadeStep(13, 12) == 12;
}

// ------------------------------------------------------------- learn

IR_CONSTEXPR bool testLearn() {
  LearnSession s{};
  bool idle = s.offer(necMake(0, 1), 0) == LR_NONE;
  s.start(1000);
  bool first = s.offer(necMake(0x20, 1), 1500) == LR_ACCEPTED;
  bool dup = s.offer(necMake(0x20, 1), 1600) == LR_DUPLICATE && s.step == 1;
  bool junk = s.offer(0x12345678u, 1700) == LR_NONE;
  uint8_t r = LR_NONE;
  for (uint8_t i = 2; i <= ACTION_COUNT; i++) r = s.offer(necMake(0x20, i), 2000u + i * 100u);
  return idle && first && dup && junk && r == LR_DONE && !s.active &&
         s.codes[0] == necMake(0x20, 1) && s.codes[ACTION_COUNT - 1] == necMake(0x20, ACTION_COUNT);
}

IR_CONSTEXPR bool testLearnTimeout() {
  LearnSession s{};
  s.start(0);
  s.offer(necMake(0, 9), 10000);   // resets the step timer
  bool early = s.poll(10000 + LEARN_STEP_TIMEOUT_MS) == LR_NONE;
  bool late = s.poll(10001 + LEARN_STEP_TIMEOUT_MS) == LR_TIMEOUT && !s.active;
  return early && late && s.poll(90000) == LR_NONE;
}

// ------------------------------------------------------------- EEPROM record

IR_CONSTEXPR bool testCrc() {
  uint8_t s[9] = {'1', '2', '3', '4', '5', '6', '7', '8', '9'};
  return crc8(s, 9) == 0xF7 && crc8(s, 0) == 0xFF;
}

IR_CONSTEXPR bool testNvRoundTrip() {
  Lights a{};
  a.on[0] = true; a.on[2] = true; a.level[0] = 3; a.level[1] = 16; a.level[2] = 1; a.selected = 2;
  uint32_t codes[ACTION_COUNT] = {};
  loadDefaultCodes(codes);
  codes[A_NIGHT] = 0xBA451234u;
  uint8_t b[NV_SIZE] = {};
  nvPack(a, codes, b);
  Lights c{};
  uint32_t back[ACTION_COUNT] = {};
  bool ok = nvUnpack(b, c, back);
  for (uint8_t i = 0; i < ACTION_COUNT; i++) ok = ok && back[i] == codes[i];
  return ok && c.on[0] && !c.on[1] && c.on[2] && c.level[0] == 3 && c.level[1] == 16 &&
         c.level[2] == 1 && c.selected == 2;
}

IR_CONSTEXPR bool testNvRejects() {
  Lights a{};
  uint32_t codes[ACTION_COUNT] = {};
  loadDefaultCodes(codes);
  uint8_t b[NV_SIZE] = {};
  nvPack(a, codes, b);

  uint8_t blank[NV_SIZE] = {};
  for (uint8_t i = 0; i < NV_SIZE; i++) blank[i] = 0xFF;   // a new chip reads all 0xFF

  uint8_t flip[NV_SIZE] = {};
  for (uint8_t i = 0; i < NV_SIZE; i++) flip[i] = b[i];
  flip[20] ^= 0x04;

  uint8_t level0[NV_SIZE] = {};   // CRC correct, but a level of 0 is out of range
  for (uint8_t i = 0; i < NV_SIZE; i++) level0[i] = b[i];
  level0[3] = 0;
  level0[NV_SIZE - 1] = crc8(level0, NV_SIZE - 1);

  uint8_t badCode[NV_SIZE] = {};  // CRC correct, but a key code fails the NEC check
  for (uint8_t i = 0; i < NV_SIZE; i++) badCode[i] = b[i];
  badCode[7 + 3] ^= 0x01;
  badCode[NV_SIZE - 1] = crc8(badCode, NV_SIZE - 1);

  Lights l{};
  l.level[0] = 9;
  uint32_t out[ACTION_COUNT] = {};
  bool rej = !nvUnpack(blank, l, out) && !nvUnpack(flip, l, out) && !nvUnpack(level0, l, out) &&
             !nvUnpack(badCode, l, out);
  return rej && l.level[0] == 9 && out[0] == 0;   // nothing was touched
}

IR_CONSTEXPR bool testSaveTimer() {
  SaveTimer s{};
  bool idle = !s.due(100000);
  s.touch(1000);
  s.touch(3000);   // a second change restarts the wait
  return idle && !s.due(7999) && s.due(8000) && !s.due(9000);
}

// ------------------------------------------------------------- button

IR_CONSTEXPR bool testButton() {
  Button b{};
  // bounce: pressed for 10 ms, released, pressed again
  bool quiet = b.update(true, 0) == BTN_NONE && b.update(false, 10) == BTN_NONE &&
               b.update(true, 20) == BTN_NONE && b.update(true, 45) == BTN_NONE;
  bool down = b.update(true, 50) == BTN_NONE && b.stable;
  bool shortPress = b.update(false, 300) == BTN_NONE && b.update(false, 330) == BTN_SHORT;
  // hold: long fires once, no short on release
  b.update(true, 1000);
  b.update(true, 1030);
  bool notYet = b.update(true, 3029) == BTN_NONE;
  bool longPress = b.update(true, 3030) == BTN_LONG && b.update(true, 4000) == BTN_NONE;
  b.update(false, 5000);
  bool noShort = b.update(false, 5030) == BTN_NONE;
  return quiet && down && shortPress && notYet && longPress && noShort;
}

#if __cplusplus >= 201402L
static_assert(testEdges(), "edge packing");
static_assert(testCodes(), "nec codes");
static_assert(testDecodeNominal(), "decode nominal");
static_assert(testDecodeStretched(), "decode stretched marks");
static_assert(testDecodeClockError(), "decode with clock error");
static_assert(testDecodeRepeat(), "decode repeat");
static_assert(testDecodeBadCheck(), "reject bad check byte");
static_assert(testDecodeExtended(), "extended address");
static_assert(testDecodeRecover(), "recover after bad bit");
static_assert(testDecodeLeaderRestart(), "restart on leader");
static_assert(testIdleNoise(), "idle noise");
static_assert(testSampleLines(), "sample capture lines");
static_assert(testKeyHold(), "key hold");
static_assert(testKeyOrphanRepeat(), "orphan repeat");
static_assert(testKeyFullFrameRepeat(), "full frame repeat");
static_assert(testKeyMillisWrap(), "millis wrap");
static_assert(testActions(), "action table");
static_assert(testGamma(), "gamma table");
static_assert(testToggleSelect(), "toggle and select");
static_assert(testUpDown(), "up and down");
static_assert(testAllFullNight(), "all, full, night");
static_assert(testFade(), "fade");
static_assert(testLearn(), "learn");
static_assert(testLearnTimeout(), "learn timeout");
static_assert(testCrc(), "crc8");
static_assert(testNvRoundTrip(), "nv round trip");
static_assert(testNvRejects(), "nv rejects bad records");
static_assert(testSaveTimer(), "save timer");
static_assert(testButton(), "button");
#endif

int main() {
  struct { const char *name; bool ok; } t[] = {
    {"edges", testEdges()},                 {"codes", testCodes()},
    {"decode nominal", testDecodeNominal()}, {"decode stretched", testDecodeStretched()},
    {"decode clock", testDecodeClockError()}, {"decode repeat", testDecodeRepeat()},
    {"bad check", testDecodeBadCheck()},     {"extended", testDecodeExtended()},
    {"recover", testDecodeRecover()},        {"leader restart", testDecodeLeaderRestart()},
    {"idle noise", testIdleNoise()},         {"sample lines", testSampleLines()},
    {"key hold", testKeyHold()},
    {"orphan repeat", testKeyOrphanRepeat()}, {"full frame rpt", testKeyFullFrameRepeat()},
    {"millis wrap", testKeyMillisWrap()},    {"actions", testActions()},
    {"gamma", testGamma()},                  {"toggle select", testToggleSelect()},
    {"up down", testUpDown()},               {"all full night", testAllFullNight()},
    {"fade", testFade()},                    {"learn", testLearn()},
    {"learn timeout", testLearnTimeout()},   {"crc8", testCrc()},
    {"nv round trip", testNvRoundTrip()},    {"nv rejects", testNvRejects()},
    {"save timer", testSaveTimer()},         {"button", testButton()},
  };
  int bad = 0;
  for (unsigned i = 0; i < sizeof(t) / sizeof(t[0]); i++) {
    printf("%-16s %s\n", t[i].name, t[i].ok ? "ok" : "FAIL");
    if (!t[i].ok) bad++;
  }
  printf("%d failed\n", bad);
  return bad ? 1 : 0;
}
