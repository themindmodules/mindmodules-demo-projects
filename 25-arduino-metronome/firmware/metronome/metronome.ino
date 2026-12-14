// Tap tempo metronome for the Arduino Nano (ATmega328P, 16 MHz).
//
// Timer1 times the clicks (CTC mode, clk/1024, 64 us ticks). Each compare interrupt
// is a click: it loads the next period and starts the click sound on Timer2, which
// toggles D11 in hardware for a set number of half cycles. Nothing in loop() can
// delay a click.
//
// Buttons (to GND, internal pull-ups): TAP D2, START/STOP D3, UP D4, DOWN D5, MODE D6.
// LEDs: accent D7, beat D8. TM1637 4 digit display: CLK D9, DIO D10. Piezo: D11.
// No extra libraries are needed. Serial at 115200 baud, send "h" for the commands.

#include <EEPROM.h>
#include "metronome_logic.h"

using namespace metro;

const uint8_t PIN_TAP = 2;
const uint8_t PIN_RUN = 3;
const uint8_t PIN_UP = 4;
const uint8_t PIN_DOWN = 5;
const uint8_t PIN_MODE = 6;
const uint8_t PIN_LED_ACCENT = 7;
const uint8_t PIN_LED_BEAT = 8;
const uint8_t PIN_TM_CLK = 9;
const uint8_t PIN_TM_DIO = 10;
const uint8_t PIN_PIEZO = 11;  // OC2A, fixed by the hardware

const uint16_t LED_ON_MS = 60;
const uint32_t VIEW_TIMEOUT_MS = 5000;
const uint32_t SAVE_DELAY_MS = 5000;
const uint8_t TM_BRIGHTNESS = 3;  // 0 to 7
const int EEPROM_ADDR = 0;

enum View { VIEW_TEMPO = 0, VIEW_BEATS = 1, VIEW_DIV = 2 };

// ---- shared with the interrupts
volatile uint8_t g_beats = BEATS_DEFAULT;
volatile uint8_t g_div = 1;
volatile uint8_t g_clickCount = 0;
volatile uint8_t g_lastBeat = 0;
volatile uint8_t g_lastKind = CLICK_BEAT;
volatile uint16_t g_toggles = 0;
volatile bool g_steady = false;  // test tone for calibration: Timer2 never stops
Position g_pos;      // next click; changed by the ISR, or by loop() with interrupts off
ClickTimer g_timer;  // same rule

// ---- loop() only
Settings settings;
TapTempo tapper;
Debounce btnTap, btnRun, btnUp, btnDown, btnMode;
Repeater repUp, repDown;
bool running = false;
uint8_t view = VIEW_TEMPO;
uint32_t viewChangedAt = 0;
bool dirty = false;
uint32_t dirtySince = 0;
uint8_t seenClicks = 0;
uint32_t lastClickMs = 0;
bool ledsOn = false;
bool showNeeded = true;
char line[16];
uint8_t lineLen = 0;

// ------------------------------------------------------------------ click output

// Starts one click. Called from the Timer1 interrupt, or with interrupts off.
static void playClick() {
  uint8_t kind = clickKind(g_pos.beat, g_pos.sub, g_beats);
  ToneSpec t = toneFor(kind);
  TCCR2B = 0;                       // stop Timer2 while it is set up
  TIMSK2 = 0;
  TCCR2A = 0;
  digitalWrite(PIN_PIEZO, LOW);     // pin level while the timer is disconnected
  TCNT2 = 0;
  OCR2A = t.ocr;
  g_toggles = t.toggles;
  TIFR2 = _BV(OCF2A);
  TCCR2A = _BV(COM2A0) | _BV(WGM21);  // CTC, toggle OC2A on compare
  TIMSK2 = _BV(OCIE2A);
  TCCR2B = _BV(CS22);                 // clk/64, 250 kHz
  g_lastKind = kind;
  g_lastBeat = g_pos.beat;
  g_clickCount = (uint8_t)(g_clickCount + 1);
  g_pos.advance(g_beats, g_div);
}

ISR(TIMER1_COMPA_vect) {
  OCR1A = (uint16_t)(g_timer.next() - 1);  // CTC: the period is OCR1A + 1 ticks
  playClick();
}

ISR(TIMER2_COMPA_vect) {
  if (!g_steady && --g_toggles == 0) {
    TCCR2B = 0;
    TCCR2A = 0;  // OC2A off: D11 goes back to its PORT level, which is LOW
    TIMSK2 = 0;
  }
}

static void stopTestTone();

static void startMetronome() {
  stopTestTone();
  noInterrupts();
  TCCR1B = 0;
  TCCR1A = 0;
  TIMSK1 = 0;
  TCNT1 = 0;
  g_beats = settings.beats;
  g_div = settings.div;
  g_timer.set(calibratedTicksPerMinute(settings.calPpm), clicksPerMinute(settings.bpm, settings.div));
  g_pos = Position();
  OCR1A = (uint16_t)(g_timer.next() - 1);
  TIFR1 = _BV(OCF1A);
  TIMSK1 = _BV(OCIE1A);
  TCCR1B = _BV(WGM12) | _BV(CS12) | _BV(CS10);  // CTC on OCR1A, clk/1024
  playClick();                                   // the first click is now
  interrupts();
  running = true;
}

static void stopMetronome() {
  noInterrupts();
  TCCR1B = 0;
  TIMSK1 = 0;
  interrupts();
  running = false;
  digitalWrite(PIN_LED_ACCENT, LOW);
  digitalWrite(PIN_LED_BEAT, LOW);
  ledsOn = false;
}

// Steady 1000 Hz on D11 from the same clock as the clicks. A frequency meter on D11
// then shows how far the board's clock is off: 1000.80 Hz means +800 ppm.
static void startTestTone() {
  stopMetronome();
  noInterrupts();
  TCCR2B = 0;
  TIMSK2 = 0;
  TCCR2A = 0;
  digitalWrite(PIN_PIEZO, LOW);
  TCNT2 = 0;
  OCR2A = ocr2ForHz(1000);
  g_steady = true;
  TCCR2A = _BV(COM2A0) | _BV(WGM21);
  TCCR2B = _BV(CS22);
  interrupts();
}

static void stopTestTone() {
  if (!g_steady) return;
  noInterrupts();
  g_steady = false;
  TCCR2B = 0;
  TCCR2A = 0;
  TIMSK2 = 0;
  interrupts();
}

// New tempo, bar or division while running, without restarting the bar.
static void retimeRunning() {
  if (!running) return;
  noInterrupts();
  g_beats = settings.beats;
  g_div = settings.div;
  g_pos.fit(settings.beats, settings.div);
  g_timer.set(calibratedTicksPerMinute(settings.calPpm), clicksPerMinute(settings.bpm, settings.div));
  OCR1A = retargetCompare(TCNT1, g_timer.next());
  interrupts();
}

// ------------------------------------------------------------------ TM1637 display
// Two wire bus with open drain lines: a line is pulled low by making the pin an
// output (its PORT bit stays LOW), and released by making it an input. The
// display module's own pull-up resistors take released lines high.

static void tmLine(uint8_t pin, bool high) {
  pinMode(pin, high ? INPUT : OUTPUT);
  delayMicroseconds(5);
}

static void tmStart() {
  tmLine(PIN_TM_DIO, true);
  tmLine(PIN_TM_CLK, true);
  tmLine(PIN_TM_DIO, false);
}

static void tmStop() {
  tmLine(PIN_TM_CLK, false);
  tmLine(PIN_TM_DIO, false);
  tmLine(PIN_TM_CLK, true);
  tmLine(PIN_TM_DIO, true);
}

static bool tmWrite(uint8_t b) {
  for (uint8_t i = 0; i < 8; i++) {  // LSB first
    tmLine(PIN_TM_CLK, false);
    tmLine(PIN_TM_DIO, (b >> i) & 1);
    tmLine(PIN_TM_CLK, true);
  }
  tmLine(PIN_TM_CLK, false);  // ninth clock: the chip pulls DIO low to acknowledge
  tmLine(PIN_TM_DIO, true);
  tmLine(PIN_TM_CLK, true);
  bool ack = digitalRead(PIN_TM_DIO) == LOW;
  tmLine(PIN_TM_CLK, false);
  return ack;
}

static bool tmShow(const Seg4 &s) {
  tmStart();
  bool ok = tmWrite(0x40);  // write data, address auto increment
  tmStop();
  tmStart();
  ok = tmWrite(0xC0) && ok;  // start at digit 0
  for (uint8_t i = 0; i < 4; i++) ok = tmWrite(s.d[i]) && ok;
  tmStop();
  tmStart();
  ok = tmWrite((uint8_t)(0x88 | TM_BRIGHTNESS)) && ok;  // display on
  tmStop();
  return ok;
}

static void showView() {
  if (view == VIEW_BEATS) {
    tmShow(letterView(SEG_b, settings.beats));
  } else if (view == VIEW_DIV) {
    tmShow(letterView(SEG_d, settings.div));
  } else {
    tmShow(tempoView(settings.bpm, running ? (uint8_t)(g_lastBeat + 1) : 0));
  }
  showNeeded = false;
}

// ------------------------------------------------------------------ settings

static void loadSettings() {
  uint8_t rec[REC_LEN];
  for (uint8_t i = 0; i < REC_LEN; i++) rec[i] = EEPROM.read(EEPROM_ADDR + i);
  settings = defaultSettings();
  if (!unpackSettings(rec, settings)) Serial.println(F("No saved settings, using defaults"));
}

static void saveSettings() {
  uint8_t rec[REC_LEN];
  packSettings(settings, rec);
  for (uint8_t i = 0; i < REC_LEN; i++) EEPROM.update(EEPROM_ADDR + i, rec[i]);  // writes only changed bytes
  dirty = false;
}

static void changed(uint32_t now) {
  dirty = true;
  dirtySince = now;
  showNeeded = true;
  retimeRunning();
}

static void printStatus() {
  Serial.print(F("tempo "));
  Serial.print(settings.bpm);
  Serial.print(F(" BPM, "));
  Serial.print(settings.beats);
  Serial.print(F(" beats per bar, "));
  Serial.print(settings.div);
  Serial.print(F(" clicks per beat, cal "));
  Serial.print(settings.calPpm);
  Serial.print(F(" ppm, "));
  Serial.println(running ? F("running") : F("stopped"));
}

static void printHelp() {
  Serial.println(F("t<30-300> tempo, b<1-9> beats per bar, d<1-4> clicks per beat"));
  Serial.println(F("g start, x stop, c<ppm> clock correction, f 1000 Hz test tone, r defaults, ? status"));
}

// ------------------------------------------------------------------ input

static void stepValue(int8_t dir, uint8_t size, uint32_t now) {
  if (view == VIEW_BEATS) {
    settings.beats = clampRange(settings.beats + dir, BEATS_MIN, BEATS_MAX);
  } else if (view == VIEW_DIV) {
    settings.div = clampRange(settings.div + dir, DIV_MIN, DIV_MAX);
  } else {
    settings.bpm = clampBpm((int32_t)settings.bpm + dir * (int32_t)size);
  }
  viewChangedAt = now;
  changed(now);
}

static void handleButtons(uint32_t now) {
  if (btnTap.update(digitalRead(PIN_TAP) == LOW, now) == BTN_PRESS) {
    view = VIEW_TEMPO;
    uint16_t bpm = tapper.tap(now);
    if (bpm) {
      settings.bpm = bpm;
      changed(now);
      if (running) startMetronome();  // line the bar up with this tap
    }
    showNeeded = true;
  }
  if (btnRun.update(digitalRead(PIN_RUN) == LOW, now) == BTN_PRESS) {
    if (running) stopMetronome();
    else startMetronome();
    showNeeded = true;
  }
  if (btnMode.update(digitalRead(PIN_MODE) == LOW, now) == BTN_PRESS) {
    view = (uint8_t)((view + 1) % 3);
    viewChangedAt = now;
    showNeeded = true;
  }
  btnUp.update(digitalRead(PIN_UP) == LOW, now);
  btnDown.update(digitalRead(PIN_DOWN) == LOW, now);
  uint8_t up = repUp.update(btnUp.down, now);
  uint8_t down = repDown.update(btnDown.down, now);
  if (up) stepValue(1, up, now);
  if (down) stepValue(-1, down, now);

  if (view != VIEW_TEMPO && now - viewChangedAt >= VIEW_TIMEOUT_MS) {
    view = VIEW_TEMPO;
    showNeeded = true;
  }
}

static void runCommand(const Command &c, uint32_t now) {
  switch (c.letter) {
    case 't':
      if (!c.hasValue) break;
      settings.bpm = clampBpm(c.value);
      changed(now);
      break;
    case 'b':
      if (!c.hasValue) break;
      settings.beats = clampRange(c.value, BEATS_MIN, BEATS_MAX);
      changed(now);
      break;
    case 'd':
      if (!c.hasValue) break;
      settings.div = clampRange(c.value, DIV_MIN, DIV_MAX);
      changed(now);
      break;
    case 'c':
      if (!c.hasValue) break;
      settings.calPpm = clampCal(c.value);
      changed(now);
      break;
    case 'r':
      settings = defaultSettings();
      changed(now);
      break;
    case 'g':
      if (!running) startMetronome();
      showNeeded = true;
      break;
    case 'f':
      if (g_steady) stopTestTone();
      else startTestTone();
      Serial.println(g_steady ? F("1000 Hz test tone on D11, send f to stop") : F("test tone off"));
      return;
    case 'x':
      stopTestTone();
      stopMetronome();
      showNeeded = true;
      break;
    case '?':
      break;
    case 'h':
      printHelp();
      return;
    case 0:
      return;
    default:
      Serial.println(F("? unknown command, send h for help"));
      return;
  }
  printStatus();
}

static void handleSerial(uint32_t now) {
  while (Serial.available() > 0) {
    char ch = (char)Serial.read();
    if (ch == '\n') {
      line[lineLen] = 0;
      runCommand(parseCommand(line), now);
      lineLen = 0;
    } else if (lineLen < sizeof(line) - 1) {
      line[lineLen++] = ch;
    }
  }
}

// ------------------------------------------------------------------ setup and loop

void setup() {
  pinMode(PIN_TAP, INPUT_PULLUP);
  pinMode(PIN_RUN, INPUT_PULLUP);
  pinMode(PIN_UP, INPUT_PULLUP);
  pinMode(PIN_DOWN, INPUT_PULLUP);
  pinMode(PIN_MODE, INPUT_PULLUP);
  pinMode(PIN_LED_ACCENT, OUTPUT);
  pinMode(PIN_LED_BEAT, OUTPUT);
  pinMode(PIN_PIEZO, OUTPUT);
  digitalWrite(PIN_PIEZO, LOW);
  digitalWrite(PIN_TM_CLK, LOW);  // PORT bits stay LOW for the open drain bus
  digitalWrite(PIN_TM_DIO, LOW);
  pinMode(PIN_TM_CLK, INPUT);
  pinMode(PIN_TM_DIO, INPUT);

  Serial.begin(115200);
  Serial.println(F("Tap tempo metronome"));
  loadSettings();
  if (!tmShow(tempoView(settings.bpm, 0))) Serial.println(F("Display did not answer, check CLK D9 and DIO D10"));
  printStatus();
  printHelp();
}

void loop() {
  uint32_t now = millis();
  handleButtons(now);
  handleSerial(now);

  // The LEDs are set here, not in the interrupt. Up to a millisecond late does not
  // show, and loop() is then the only place that switches them.
  uint8_t clicks = g_clickCount;
  if (clicks != seenClicks && running) {
    seenClicks = clicks;
    uint8_t kind = g_lastKind;
    digitalWrite(PIN_LED_ACCENT, kind == CLICK_ACCENT ? HIGH : LOW);
    digitalWrite(PIN_LED_BEAT, kind == CLICK_BEAT ? HIGH : LOW);
    lastClickMs = now;
    ledsOn = kind != CLICK_DIV;
    if (view == VIEW_TEMPO) showNeeded = true;  // beat number on digit 0
  }
  if (ledsOn && now - lastClickMs >= LED_ON_MS) {
    digitalWrite(PIN_LED_ACCENT, LOW);
    digitalWrite(PIN_LED_BEAT, LOW);
    ledsOn = false;
  }
  if (showNeeded) showView();
  if (dirty && now - dirtySince >= SAVE_DELAY_MS) saveSettings();
}
