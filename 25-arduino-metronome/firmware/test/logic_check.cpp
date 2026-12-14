// Logic checks for metronome_logic.h. Every check is a static_assert, so they all
// run inside the compiler: if this file compiles as C++14, every check passed.
// It also builds as a normal PC program (main returns 0) if you want an executable.
#include "metronome_logic.h"

using namespace metro;

// ---- clamps and calibration
static_assert(clampBpm(10) == 30 && clampBpm(400) == 300 && clampBpm(97) == 97, "bpm clamp");
static_assert(clampRange(0, 1, 9) == 1 && clampRange(12, 1, 9) == 9 && clampRange(5, 1, 9) == 5, "range clamp");
static_assert(clampCal(-30000) == -20000 && clampCal(25000) == 20000 && clampCal(-150) == -150, "cal clamp");
static_assert(calibratedTicksPerMinute(0) == 937500UL, "no calibration");
static_assert(calibratedTicksPerMinute(1000) == 938438UL, "+1000 ppm adds 937.5 ticks, rounded");
static_assert(calibratedTicksPerMinute(-1000) == 936562UL, "-1000 ppm");
static_assert(calibratedTicksPerMinute(20000) == 956250UL, "+2 % exactly");
static_assert(clicksPerMinute(120, 1) == 120 && clicksPerMinute(300, 4) == 1200 && clicksPerMinute(120, 9) == 480, "clicks per minute");

// ---- click timer: whole minute must add up exactly, every period within one tick
constexpr uint32_t sumPeriods(uint32_t tpm, uint16_t cpm, uint16_t count) {
  ClickTimer t;
  t.set(tpm, cpm);
  uint32_t sum = 0;
  for (uint16_t i = 0; i < count; i++) sum += t.next();
  return sum;
}
constexpr bool periodsWithinOneTick(uint32_t tpm, uint16_t cpm) {
  ClickTimer t;
  t.set(tpm, cpm);
  for (uint16_t i = 0; i < cpm; i++) {
    uint16_t p = t.next();
    if (p != tpm / cpm && p != tpm / cpm + 1) return false;
  }
  return true;
}
// Largest gap between where click i lands and where it should land, in millionths of a tick.
constexpr uint32_t worstPhaseError(uint32_t tpm, uint16_t cpm) {
  ClickTimer t;
  t.set(tpm, cpm);
  uint64_t at = 0;
  uint32_t worst = 0;
  for (uint16_t i = 1; i <= cpm; i++) {
    at += t.next();
    uint64_t ideal = (uint64_t)tpm * i * 1000000ULL / cpm;
    uint64_t got = at * 1000000ULL;
    uint32_t e = (uint32_t)(got > ideal ? got - ideal : ideal - got);
    if (e > worst) worst = e;
  }
  return worst;
}
static_assert(sumPeriods(937500UL, 120, 120) == 937500UL, "120 BPM: one minute of ticks");
static_assert(sumPeriods(937500UL, 7 * 3, 21) == 937500UL, "21 clicks per minute: odd divisor still exact");
static_assert(sumPeriods(937500UL, 97, 97) == 937500UL, "97 BPM: remainder spread over the minute");
static_assert(sumPeriods(937500UL, 1200, 1200) == 937500UL, "300 BPM sixteenths");
static_assert(sumPeriods(937500UL, 30, 30) == 937500UL, "30 BPM");
static_assert(sumPeriods(936562UL, 133, 133 * 3) == 936562UL * 3, "three minutes, calibrated");
static_assert(periodsWithinOneTick(937500UL, 97) && periodsWithinOneTick(937500UL, 1199), "periods base or base + 1");
static_assert(worstPhaseError(937500UL, 97) < 1000000UL, "97 BPM: every click within one tick of ideal");
static_assert(worstPhaseError(937500UL, 1117) < 1000000UL, "1117 cpm: every click within one tick");
static_assert(sumPeriods(937500UL, 30, 1) <= 65536UL, "slowest period fits Timer1");
static_assert(sumPeriods(956250UL, 30, 1) <= 65536UL, "slowest period with +2 % calibration fits Timer1");
static_assert(sumPeriods(937500UL, 1200, 1) == 781, "fastest period");

// ---- retargeting a running period
static_assert(retargetCompare(100, 7813) == 7812, "counter early: use new period");
static_assert(retargetCompare(9000, 7813) == 9002, "counter already past: fire almost at once");
static_assert(retargetCompare(7811, 7813) == 7813, "counter right at the edge");

// ---- bar position and click kinds
static_assert(clickKind(0, 0, 4) == CLICK_ACCENT && clickKind(2, 0, 4) == CLICK_BEAT && clickKind(0, 1, 4) == CLICK_DIV, "kinds");
static_assert(clickKind(0, 0, 1) == CLICK_BEAT, "one beat per bar: no accent");
constexpr uint16_t kindsInBar(uint8_t beats, uint8_t div) {  // packs counts: accents*10000 + beats*100 + divs
  Position p;
  uint16_t a = 0, b = 0, d = 0;
  for (uint8_t i = 0; i < beats * div; i++) {
    uint8_t k = clickKind(p.beat, p.sub, beats);
    if (k == CLICK_ACCENT) a++;
    else if (k == CLICK_BEAT) b++;
    else d++;
    p.advance(beats, div);
  }
  return (uint16_t)(a * 10000 + b * 100 + d) + (p.beat == 0 && p.sub == 0 ? 0 : 1);
}
static_assert(kindsInBar(4, 1) == 10300, "4/4: 1 accent, 3 beats, back to start");
static_assert(kindsInBar(3, 3) == 10206, "3 beats of triplets");
static_assert(kindsInBar(7, 2) == 10607, "7 beats of eighths");
constexpr bool fitWorks() {
  Position p;
  p.beat = 6;
  p.sub = 3;
  p.fit(4, 2);
  return p.beat == 0 && p.sub == 0;
}
static_assert(fitWorks(), "shortened bar resets position");

// ---- tone settings for Timer2
static_assert(ocr2ForHz(1000) == 124, "1000 Hz exact");
static_assert(ocr2ForHz(2000) == 62, "2000 Hz becomes 1984 Hz");
static_assert(toneFor(CLICK_ACCENT).toggles == 118 && toneFor(CLICK_BEAT).toggles == 50 && toneFor(CLICK_DIV).toggles == 20, "click lengths");
static_assert(toneFor(CLICK_ACCENT).toggles % 2 == 0 && toneFor(CLICK_DIV).toggles % 2 == 0, "even toggles");
static_assert(toneFor(9).ocr == toneFor(CLICK_DIV).ocr, "bad kind falls back to division sound");

// ---- debounce
constexpr uint8_t bounceEvents() {  // press at 1000, bounces, release at 1300
  Debounce d;
  uint8_t presses = 0, releases = 0;
  const uint32_t t[] = {1000, 1003, 1006, 1010, 1300, 1302, 1305, 1330};
  const bool v[] = {true, false, true, false, false, true, false, false};
  for (uint8_t i = 0; i < 8; i++) {
    uint8_t e = d.update(v[i], t[i]);
    if (e == BTN_PRESS) presses++;
    if (e == BTN_RELEASE) releases++;
  }
  return (uint8_t)(presses * 10 + releases + (d.down ? 100 : 0));
}
static_assert(bounceEvents() == 11, "one press and one release, ends up");

// ---- repeat
constexpr uint16_t repeatSteps(uint32_t holdMs) {
  Repeater r;
  uint16_t total = 0;
  for (uint32_t t = 0; t <= holdMs; t += 10) total += r.update(true, 1000 + t);
  total += r.update(false, 1000 + holdMs + 10);
  return total;
}
static_assert(repeatSteps(0) == 1 && repeatSteps(390) == 1, "single step on a short press");
static_assert(repeatSteps(400) == 2 && repeatSteps(1000) == 8, "repeat every 100 ms after 400 ms");
static_assert(repeatSteps(2000) == 1 + 16 + 5, "steps of 5 from 2 s");

// ---- tap tempo
constexpr uint16_t tapSequence(const uint32_t *t, uint8_t n) {
  TapTempo tt;
  uint16_t last = 0;
  for (uint8_t i = 0; i < n; i++) {
    uint16_t r = tt.tap(t[i]);
    if (r) last = r;
  }
  return last;
}
constexpr uint32_t T120[] = {1000, 1500, 2000, 2500, 3000};
constexpr uint32_t TJITTER[] = {0, 495, 1003, 1497, 2004, 2500, 2998};
constexpr uint32_t TCHANGE[] = {0, 500, 1000, 1500, 1800, 2100};
constexpr uint32_t TBOUNCE[] = {0, 40, 600, 620, 1200};
constexpr uint32_t TGAP[] = {0, 500, 5000, 5750};
constexpr uint32_t TSLOW[] = {0, 2000};
constexpr uint32_t TFAST[] = {0, 200, 400};
static_assert(tapSequence(T120, 1) == 0, "one tap gives no tempo");
static_assert(tapSequence(T120, 2) == 120 && tapSequence(T120, 5) == 120, "steady 120");
static_assert(tapSequence(TJITTER, 7) == 120, "a few ms of jitter averages out");
static_assert(tapSequence(TCHANGE, 6) == 200, "jump to 200 BPM picked up after two short gaps");
static_assert(tapSequence(TBOUNCE, 5) == 100, "taps 40 and 20 ms apart ignored");
static_assert(tapSequence(TGAP, 4) == 80, "long pause starts again");
static_assert(tapSequence(TSLOW, 2) == 30 && tapSequence(TFAST, 3) == 300, "range ends");
constexpr uint16_t tapWrapAround() {  // millis() rolls over after about 49.7 days
  TapTempo tt;
  tt.tap(0xFFFFFF00UL);
  return tt.tap(0xFFFFFF00UL + 750);
}
static_assert(tapWrapAround() == 80, "works across the millis() rollover");

// ---- settings record
constexpr bool recordRoundTrip(Settings s) {
  uint8_t rec[REC_LEN] = {};
  packSettings(s, rec);
  Settings back = defaultSettings();
  return unpackSettings(rec, back) && back.bpm == s.bpm && back.beats == s.beats && back.div == s.div && back.calPpm == s.calPpm;
}
constexpr bool recordRejects(uint8_t index, uint8_t value, bool fixCrc) {
  uint8_t rec[REC_LEN] = {};
  packSettings(defaultSettings(), rec);
  rec[index] = value;
  if (fixCrc) rec[8] = crc8(rec, REC_LEN - 1);
  Settings s = defaultSettings();
  s.bpm = 77;
  return !unpackSettings(rec, s) && s.bpm == 77;
}
constexpr bool blankRejected() {
  uint8_t rec[REC_LEN] = {0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF};
  Settings s = defaultSettings();
  return !unpackSettings(rec, s);
}
constexpr uint8_t CRC_TEXT[] = {'1', '2', '3', '4', '5', '6', '7', '8', '9'};
static_assert(crc8(CRC_TEXT, 9) == 0xF4, "CRC-8 check value for poly 0x07");
static_assert(recordRoundTrip(Settings{97, 7, 3, -1234}) && recordRoundTrip(Settings{300, 1, 4, 20000}), "round trip");
static_assert(recordRejects(2, 0x2D, false), "flipped byte caught by CRC");
static_assert(recordRejects(2, 10, true) && recordRejects(4, 0, true) && recordRejects(5, 5, true), "out of range rejected even with good CRC");
static_assert(blankRejected(), "erased EEPROM rejected");

// ---- display
static_assert(tempoView(120, 0).d[0] == SEG_BLANK && tempoView(120, 0).d[1] == 0x06 && tempoView(120, 0).d[3] == 0x3F, "' 120'");
static_assert(tempoView(96, 3).d[0] == 0x4F && tempoView(96, 3).d[1] == SEG_BLANK && tempoView(96, 3).d[2] == 0x6F, "'3 96'");
static_assert(letterView(SEG_b, 7).d[0] == 0x7C && letterView(SEG_b, 7).d[3] == 0x07 && letterView(SEG_d, 12).d[3] == SEG_DASH, "letters");

// ---- serial commands
static_assert(parseCommand("t120").letter == 't' && parseCommand("t120").value == 120 && parseCommand("t120").hasValue, "t120");
static_assert(parseCommand(" c -1500\r").value == -1500 && parseCommand("c-1500").letter == 'c', "negative with spaces");
static_assert(parseCommand("g").letter == 'g' && !parseCommand("g").hasValue, "letter only");
static_assert(parseCommand("t12x").letter == '!' && parseCommand("c-").letter == '!', "junk rejected");
static_assert(parseCommand("").letter == 0, "empty line");

int main() { return 0; }
