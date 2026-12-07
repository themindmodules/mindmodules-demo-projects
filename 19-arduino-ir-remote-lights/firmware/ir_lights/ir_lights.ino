// IR remote light controller for Arduino Nano / Uno.
//
// Three dimmable 12 V LED channels driven by logic level MOSFETs, controlled by any NEC
// remote. The NEC decoding is done here without an IR library: an interrupt on D2 time
// stamps every edge from the receiver, and the main loop feeds those times to the
// decoder in irlights_logic.h.
//
// Pins:
//   D2   IR receiver output (INT0)
//   D4   push button to GND (short: all on/off, hold 2 s: learn mode)
//   D9   channel 1 MOSFET gate (Timer1, about 490 Hz)
//   D10  channel 2 MOSFET gate (Timer1, about 490 Hz)
//   D11  channel 3 MOSFET gate (Timer2, about 490 Hz)
//   D13  status LED (onboard)
//
// Serial at 115200: every key is printed with its address and command.
// Send 's' for status, 'r' to toggle raw timing dump, 'l' to start learn mode,
// 'd' to go back to the default key codes.
#include <EEPROM.h>
#include "irlights_logic.h"

const uint8_t PIN_IR = 2;
const uint8_t PIN_BUTTON = 4;
const uint8_t PIN_CH[CHANNELS] = {9, 10, 11};
const uint8_t PIN_LED = 13;

const uint8_t FADE_TICK_MS = 10;
const uint16_t RAW_GAP_US = 20000;   // raw dump starts a new line after this much idle

// ------------------------------------------------------------ interrupt side

const uint8_t RING_SIZE = 128;   // power of two; one NEC frame is 67 periods
const uint8_t RING_MASK = RING_SIZE - 1;

volatile uint16_t ring[RING_SIZE];
volatile uint8_t ringHead = 0;
volatile uint8_t ringTail = 0;
volatile uint8_t ringOverflows = 0;
volatile uint32_t lastEdgeUs = 0;

// Runs on every edge of the receiver output. The receiver pulls its output low while
// it sees a 38 kHz burst, so if the pin is high now, the period that just ended was a mark.
void onIrEdge() {
  uint32_t now = micros();
  uint32_t len = now - lastEdgeUs;
  lastEdgeUs = now;
  bool wasMark = digitalRead(PIN_IR) == HIGH;
  uint8_t next = (uint8_t)((ringHead + 1) & RING_MASK);
  if (next == ringTail) {
    if (ringOverflows < 255) ringOverflows++;
    return;
  }
  ring[ringHead] = packEdge(len, wasMark);
  ringHead = next;
}

bool ringPop(uint16_t &e) {
  bool got = false;
  noInterrupts();
  if (ringTail != ringHead) {
    e = ring[ringTail];
    ringTail = (uint8_t)((ringTail + 1) & RING_MASK);
    got = true;
  }
  interrupts();
  return got;
}

// ------------------------------------------------------------ main side state

NecDecoder decoder;
KeyTracker keys;
Lights lights;
LearnSession learn;
SaveTimer saver;
Button button;

uint32_t codes[ACTION_COUNT];
uint8_t pwmNow[CHANNELS] = {0, 0, 0};
bool rawDump = false;
uint32_t lastFadeMs = 0;
uint32_t ledOffMs = 0;

const char *const ACTION_NAMES[ACTION_COUNT] = {
  "channel 1", "channel 2", "channel 3", "brighter", "dimmer", "all on/off", "full", "night"
};

void printHex(uint32_t v, uint8_t digits) {
  static const char hex[] = "0123456789ABCDEF";
  char buf[9];
  for (uint8_t i = 0; i < digits; i++) buf[i] = hex[(v >> (4 * (digits - 1 - i))) & 0xF];
  buf[digits] = 0;
  Serial.print(F("0x"));
  Serial.print(buf);
}

void blinkLed(uint16_t ms) {
  digitalWrite(PIN_LED, HIGH);
  ledOffMs = millis() + ms;
}

// ------------------------------------------------------------ EEPROM

void saveNow() {
  uint8_t b[NV_SIZE];
  nvPack(lights, codes, b);
  for (uint8_t i = 0; i < NV_SIZE; i++) EEPROM.update(i, b[i]);   // only changed bytes are written
  Serial.println(F("# saved"));
}

void loadSettings() {
  uint8_t b[NV_SIZE];
  for (uint8_t i = 0; i < NV_SIZE; i++) b[i] = EEPROM.read(i);
  if (nvUnpack(b, lights, codes)) {
    Serial.println(F("# settings loaded from EEPROM"));
  } else {
    loadDefaultCodes(codes);
    Serial.println(F("# no valid settings, using default keys"));
  }
}

// ------------------------------------------------------------ actions and learn

void printStatus() {
  for (uint8_t i = 0; i < CHANNELS; i++) {
    Serial.print(F("ch"));
    Serial.print((unsigned)(i + 1));
    Serial.print(lights.on[i] ? F(" on  level ") : F(" off level "));
    Serial.print((unsigned)lights.level[i]);
    Serial.println(i == lights.selected ? F("  <- selected") : F(""));
  }
  Serial.print(F("errors "));
  Serial.print((unsigned)decoder.errors);
  Serial.print(F("  overflows "));
  Serial.println((unsigned)ringOverflows);
  for (uint8_t a = 0; a < ACTION_COUNT; a++) {
    Serial.print(F("  "));
    Serial.print(ACTION_NAMES[a]);
    Serial.print(F(": addr "));
    printHex(necAddress(codes[a]), 4);
    Serial.print(F(" cmd "));
    printHex(necCommand(codes[a]), 2);
    Serial.println();
  }
}

void doAction(uint8_t action, bool isHold) {
  if (lights.apply(action, isHold)) saver.touch(millis());
}

void learnPrompt() {
  Serial.print(F("# learn: press the key for '"));
  Serial.print(ACTION_NAMES[learn.step]);
  Serial.println(F("'"));
}

void startLearn() {
  learn.start(millis());
  Serial.println(F("# learn mode, 15 s per key, button press cancels"));
  learnPrompt();
}

void handleLearnResult(uint8_t r) {
  if (r == LR_ACCEPTED) {
    blinkLed(150);
    learnPrompt();
  } else if (r == LR_DUPLICATE) {
    Serial.println(F("# that key is already used, press another one"));
  } else if (r == LR_DONE) {
    for (uint8_t a = 0; a < ACTION_COUNT; a++) codes[a] = learn.codes[a];
    saveNow();
    Serial.println(F("# learn done"));
  } else if (r == LR_TIMEOUT) {
    Serial.println(F("# learn timed out, old keys kept"));
  }
}

// ------------------------------------------------------------ IR events

void onKey(const KeyEvent &ev) {
  if (ev.kind == KEY_NONE) return;
  if (ev.kind == KEY_PRESS) {
    blinkLed(30);
    Serial.print(F("key addr "));
    printHex(necAddress(ev.code), 4);
    Serial.print(F(" cmd "));
    printHex(necCommand(ev.code), 2);
  }
  if (learn.active) {
    if (ev.kind == KEY_PRESS) {
      Serial.println();
      handleLearnResult(learn.offer(ev.code, millis()));
    }
    return;
  }
  uint8_t a = findAction(codes, ev.code);
  if (ev.kind == KEY_PRESS) {
    Serial.print(F(" -> "));
    Serial.println(a == A_NONE ? "not assigned" : ACTION_NAMES[a]);
  }
  if (a != A_NONE) doAction(a, ev.kind == KEY_HOLD);
}

void serviceIr() {
  uint16_t e;
  while (ringPop(e)) {
    if (rawDump) {
      if (edgeUs(e) >= RAW_GAP_US) {
        Serial.println();
      } else {
        Serial.print(edgeIsMark(e) ? F("+") : F("-"));
        Serial.print((unsigned)edgeUs(e));
        Serial.print(F(" "));
      }
    }
    uint8_t r = decoder.feedPacked(e);
    uint32_t now = millis();
    if (r == NEC_FRAME) onKey(keys.onFrame(decoder.lastFrame, now));
    else if (r == NEC_REPEAT) onKey(keys.onRepeat(now));
  }
}

// ------------------------------------------------------------ serial commands

void serviceSerial() {
  while (Serial.available() > 0) {
    int c = Serial.read();
    if (c == 's') printStatus();
    else if (c == 'r') {
      rawDump = !rawDump;
      Serial.println(rawDump ? F("# raw dump on") : F("# raw dump off"));
    } else if (c == 'l') startLearn();
    else if (c == 'd') {
      loadDefaultCodes(codes);
      saveNow();
      Serial.println(F("# default keys restored"));
    }
  }
}

// ------------------------------------------------------------ setup and loop

void setup() {
  for (uint8_t i = 0; i < CHANNELS; i++) {
    digitalWrite(PIN_CH[i], LOW);
    pinMode(PIN_CH[i], OUTPUT);
  }
  pinMode(PIN_LED, OUTPUT);
  pinMode(PIN_BUTTON, INPUT_PULLUP);
  pinMode(PIN_IR, INPUT);   // the receiver has its own pull-up

  Serial.begin(115200);
  Serial.println(F("# IR light controller"));
  loadSettings();

  lastEdgeUs = micros();
  attachInterrupt(digitalPinToInterrupt(PIN_IR), onIrEdge, CHANGE);
}

void loop() {
  uint32_t now = millis();

  serviceIr();
  serviceSerial();

  uint8_t b = button.update(digitalRead(PIN_BUTTON) == LOW, now);
  if (b == BTN_SHORT) {
    if (learn.active) {
      learn.active = false;
      Serial.println(F("# learn cancelled, old keys kept"));
    } else {
      doAction(A_ALL, false);
    }
  } else if (b == BTN_LONG && !learn.active) {
    startLearn();
  }

  handleLearnResult(learn.poll(now));

  if ((uint32_t)(now - lastFadeMs) >= FADE_TICK_MS) {
    lastFadeMs = now;
    for (uint8_t i = 0; i < CHANNELS; i++) {
      uint8_t t = lights.target(i);
      if (pwmNow[i] != t) {
        pwmNow[i] = fadeStep(pwmNow[i], t);
        analogWrite(PIN_CH[i], pwmNow[i]);
      }
    }
  }

  if (saver.due(now)) saveNow();

  // Status LED: slow blink while learning, otherwise short flashes on each key.
  if (learn.active) digitalWrite(PIN_LED, (now / 250) & 1 ? HIGH : LOW);
  else if (ledOffMs != 0 && (int32_t)(now - ledOffMs) >= 0) {
    digitalWrite(PIN_LED, LOW);
    ledOffMs = 0;
  }
}
