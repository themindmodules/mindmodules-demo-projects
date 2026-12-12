// RFID access demo: Arduino Nano, MFRC522 reader, 5 V solenoid lock on a MOSFET.
//
// The MFRC522 is driven directly over SPI with the few registers this needs, no
// reader library. Card handling, the allow-list, lockout, heat budget, door logic and
// feedback patterns all live in access_logic.h, which has no Arduino calls and is
// checked by firmware/test.
//
// Pins (Arduino Nano):
//   D13 SCK, D11 MOSI, D10 SS, D9 RST  -> 1k/2k dividers -> MFRC522 (3.3 V part)
//   D12 MISO                           <- MFRC522 MISO (direct)
//   D6  solenoid MOSFET gate (100 ohm series, 10k pull-down)
//   D4  green LED, D5 red LED (330 ohm each)
//   D7  buzzer transistor base (1k)
//   D2  exit button to GND (internal pull-up)
//   D3  door reed switch to GND, closed = door shut (optional, see HAS_DOOR_SENSOR)
//
// Serial at 115200: l = list cards, s = status, d<n> = delete card n,
// X twice within 5 s = delete all normal cards (the master stays).
#include <SPI.h>
#include <EEPROM.h>
#include "access_logic.h"

// Set to true once a reed switch is fitted on D3. Without one D3 is ignored.
const bool HAS_DOOR_SENSOR = false;

const uint8_t PIN_SS = 10, PIN_RST = 9;
const uint8_t PIN_SOLENOID = 6, PIN_GREEN = 4, PIN_RED = 5, PIN_BUZZ = 7;
const uint8_t PIN_EXIT = 2, PIN_DOOR = 3;

const uint16_t POLL_MS = 100;        // card poll period
const uint16_t HEALTH_MS = 10000;    // reader version check period

// ------------------------------------------------------------ MFRC522 registers

const uint8_t REG_COMMAND = 0x01, REG_COMIRQ = 0x04, REG_ERROR = 0x06, REG_FIFODATA = 0x09,
              REG_FIFOLEVEL = 0x0A, REG_CONTROL = 0x0C, REG_BITFRAMING = 0x0D, REG_COLL = 0x0E,
              REG_MODE = 0x11, REG_TXCONTROL = 0x14, REG_TXASK = 0x15, REG_TMODE = 0x2A,
              REG_TPRESCALER = 0x2B, REG_TRELOADH = 0x2C, REG_TRELOADL = 0x2D,
              REG_VERSION = 0x37;
const uint8_t PCD_IDLE = 0x00, PCD_TRANSCEIVE = 0x0C, PCD_SOFTRESET = 0x0F;

// 1 MHz keeps clean edges through the resistor dividers (see design-notes.md).
const SPISettings RC522_SPI(1000000, MSBFIRST, SPI_MODE0);

void rcWrite(uint8_t reg, uint8_t val) {
  SPI.beginTransaction(RC522_SPI);
  digitalWrite(PIN_SS, LOW);
  SPI.transfer((uint8_t)((reg << 1) & 0x7E));
  SPI.transfer(val);
  digitalWrite(PIN_SS, HIGH);
  SPI.endTransaction();
}

uint8_t rcRead(uint8_t reg) {
  SPI.beginTransaction(RC522_SPI);
  digitalWrite(PIN_SS, LOW);
  SPI.transfer((uint8_t)(((reg << 1) & 0x7E) | 0x80));
  uint8_t v = SPI.transfer(0);
  digitalWrite(PIN_SS, HIGH);
  SPI.endTransaction();
  return v;
}

void rcSetBits(uint8_t reg, uint8_t mask) { rcWrite(reg, (uint8_t)(rcRead(reg) | mask)); }
void rcClearBits(uint8_t reg, uint8_t mask) { rcWrite(reg, (uint8_t)(rcRead(reg) & ~mask)); }

uint8_t rcVersion = 0;

bool rcInit() {
  digitalWrite(PIN_RST, LOW);
  delay(2);
  digitalWrite(PIN_RST, HIGH);
  delay(50);
  rcWrite(REG_COMMAND, PCD_SOFTRESET);
  delay(50);
  // Timer: 13.56 MHz / (2 * 169 + 1) = 40 kHz, 25 us per tick. Reload 400 gives a
  // 10 ms reply timeout, long enough for any answer here and short when no card is near.
  rcWrite(REG_TMODE, 0x80);           // timer starts automatically after each send
  rcWrite(REG_TPRESCALER, 0xA9);
  rcWrite(REG_TRELOADH, 0x01);
  rcWrite(REG_TRELOADL, 0x90);
  rcWrite(REG_TXASK, 0x40);           // 100 % ASK, needed for ISO 14443A
  rcWrite(REG_MODE, 0x3D);            // CRC preset 0x6363 (CRC itself is done in software)
  rcSetBits(REG_TXCONTROL, 0x03);     // antenna drivers on
  rcVersion = rcRead(REG_VERSION);
  return rcVersion != 0x00 && rcVersion != 0xFF;
}

// Sends n bytes (the last one only txBits bits long if txBits is not 0) and reads the
// answer into rx. Returns the number of bytes received, 0 on timeout, -1 on error.
int8_t rcTransceive(const uint8_t *tx, uint8_t n, uint8_t txBits, uint8_t *rx, uint8_t rxMax) {
  rcWrite(REG_COMMAND, PCD_IDLE);
  rcWrite(REG_COMIRQ, 0x7F);          // clear all interrupt flags
  rcWrite(REG_FIFOLEVEL, 0x80);       // flush the FIFO
  for (uint8_t i = 0; i < n; i++) rcWrite(REG_FIFODATA, tx[i]);
  rcWrite(REG_BITFRAMING, txBits);
  rcWrite(REG_COMMAND, PCD_TRANSCEIVE);
  rcSetBits(REG_BITFRAMING, 0x80);    // StartSend
  uint32_t t = millis();
  uint8_t irq = 0;
  for (;;) {
    irq = rcRead(REG_COMIRQ);
    if (irq & 0x30) break;            // RxIRq or IdleIRq: answer received
    if (irq & 0x01) return 0;         // TimerIRq: nobody answered
    if (millis() - t > 30) return 0;  // safety net if the chip stops responding
  }
  rcClearBits(REG_BITFRAMING, 0x80);
  uint8_t err = rcRead(REG_ERROR);
  if (err & 0x1B) return -1;          // buffer overflow, collision, parity or protocol error
  uint8_t len = rcRead(REG_FIFOLEVEL);
  if (len > rxMax) return -1;
  for (uint8_t i = 0; i < len; i++) rx[i] = rcRead(REG_FIFODATA);
  return (int8_t)len;
}

// One full read: REQA, then anticollision and SELECT for each cascade level, then HLTA
// so the card stays quiet while it lies on the reader. Two cards in the field at once
// cause a collision error and are skipped; this demo does not resolve collisions.
bool readCard(Uid &out) {
  uint8_t buf[9];
  uint8_t rx[5];
  out = Uid{};
  buf[0] = CMD_REQA;
  if (rcTransceive(buf, 1, 7, rx, sizeof(rx)) != 2) return false;   // ATQA is 2 bytes
  rcClearBits(REG_COLL, 0x80);
  const uint8_t level[2] = {CMD_SEL_CL1, CMD_SEL_CL2};
  for (uint8_t L = 0; L < 2; L++) {
    uint8_t five[5];
    buf[0] = level[L];
    buf[1] = 0x20;                                                // anticollision, no UID bits yet
    if (rcTransceive(buf, 2, 0, five, sizeof(five)) != 5) return false;
    buf[1] = 0x70;                                                // SELECT with the full 40 bits
    for (uint8_t i = 0; i < 5; i++) buf[2 + i] = five[i];
    uint8_t n = crcAppend(buf, 7);
    uint8_t sak[3];
    if (rcTransceive(buf, n, 0, sak, sizeof(sak)) != 3 || !crcOk(sak, 3)) return false;
    CascadeStep st = uidAddLevel(out, five, sak[0]);
    if (st == CASCADE_BAD) return false;
    if (st == CASCADE_DONE) {
      buf[0] = CMD_HLTA;
      buf[1] = 0x00;
      n = crcAppend(buf, 2);
      rcTransceive(buf, n, 0, rx, sizeof(rx));   // a halted card does not answer
      return true;
    }
  }
  return false;   // 10 byte UID, not supported
}

// ------------------------------------------------------------ storage

void saveStore(const Store &s) {
  uint8_t img[NV_SIZE];
  nvPack(s, img);
  for (uint8_t i = 0; i < NV_SIZE; i++) EEPROM.update(i, img[i]);   // only changed bytes are written
}

bool loadStore(Store &s) {
  uint8_t img[NV_SIZE];
  for (uint8_t i = 0; i < NV_SIZE; i++) img[i] = EEPROM.read(i);
  return nvUnpack(img, s);
}

// ------------------------------------------------------------ serial output

Controller ctl;
Indicator ind;
ExitButton exitBtn;
Debounce doorIn;

void printHex(uint8_t v) {
  if (v < 0x10) Serial.print('0');
  Serial.print(v, HEX);
}

void printUid(const Uid &u) {
  for (uint8_t i = 0; i < u.len; i++) {
    if (i) Serial.print(':');
    printHex(u.b[i]);
  }
}

const char *outcomeName(Outcome o) {
  switch (o) {
    case OUT_GRANTED: return "granted";
    case OUT_DENIED: return "denied";
    case OUT_LOCKOUT: return "locked out";
    case OUT_HOT: return "solenoid cooling, try again shortly";
    case OUT_MASTER_SET: return "master card set";
    case OUT_ENROLL_ON: return "enrol mode on";
    case OUT_ENROLL_OFF: return "enrol mode off";
    case OUT_ADDED: return "card added";
    case OUT_REMOVED: return "card removed";
    case OUT_FULL: return "list full";
    case OUT_SETUP: return "setup: show the new master card";
    case OUT_BAD_UID: return "unsupported card";
    default: return "";
  }
}

void printStatus() {
  static const char *modes[] = {"setup", "normal", "enrol"};
  static const char *doors[] = {"locked", "released", "open"};
  static const char *alarms[] = {"none", "held open", "forced"};
  Serial.print(F("mode "));
  Serial.print(modes[ctl.mode]);
  Serial.print(F(", door "));
  Serial.print(doors[ctl.door.state]);
  Serial.print(F(", alarm "));
  Serial.print(alarms[ctl.door.alarm]);
  Serial.print(F(", cards "));
  Serial.print(ctl.st.list.count);
  Serial.print('/');
  Serial.print(MAX_CARDS);
  Serial.print(F(", heat "));
  Serial.print(ctl.heat.heat);
  Serial.print('/');
  Serial.print(HEAT_MAX_MS);
  Serial.print(F(" ms, lockout "));
  Serial.print(ctl.lock.remaining(millis()) / 1000);
  Serial.print(F(" s, reader 0x"));
  printHex(rcVersion);
  Serial.println();
}

void listCards() {
  Serial.print(F("master "));
  if (uidValid(ctl.st.master)) printUid(ctl.st.master);
  else Serial.print(F("(none)"));
  Serial.println();
  for (uint8_t i = 0; i < ctl.st.list.count; i++) {
    Serial.print(i);
    Serial.print(F("  "));
    printUid(ctl.st.list.cards[i]);
    Serial.println();
  }
}

void report(Outcome o, const Uid *u) {
  if (o == OUT_NONE || o == OUT_REPEAT) return;
  ind.play(o, millis());
  if (u) {
    printUid(*u);
    Serial.print(F("  "));
  }
  Serial.println(outcomeName(o));
}

// Serial commands. Numbers after 'd' are collected until a non-digit arrives.
uint32_t clearArmedAt = 0;
bool clearArmed = false;
int16_t delIndex = -1;

void handleSerial(uint32_t now) {
  while (Serial.available()) {
    char c = (char)Serial.read();
    if (delIndex >= 0) {
      if (c >= '0' && c <= '9' && delIndex < 100) {
        delIndex = (int16_t)(delIndex * 10 + (c - '0'));
        continue;
      }
      if (ctl.st.list.removeAt((uint8_t)delIndex)) {
        ctl.dirty = true;
        Serial.println(F("deleted"));
      } else {
        Serial.println(F("no such card"));
      }
      delIndex = -1;
    }
    if (c == 'l') listCards();
    else if (c == 's') printStatus();
    else if (c == 'd') delIndex = 0;
    else if (c == 'X') {
      if (clearArmed && now - clearArmedAt < 5000) {
        ctl.st.list.clear();
        ctl.dirty = true;
        clearArmed = false;
        Serial.println(F("all cards deleted"));
      } else {
        clearArmed = true;
        clearArmedAt = now;
        Serial.println(F("send X again within 5 s to delete all cards"));
      }
    }
  }
}

// ------------------------------------------------------------ setup and loop

uint32_t lastPoll = 0, lastHealth = 0;

void setup() {
  pinMode(PIN_SOLENOID, OUTPUT);
  digitalWrite(PIN_SOLENOID, LOW);
  pinMode(PIN_GREEN, OUTPUT);
  pinMode(PIN_RED, OUTPUT);
  pinMode(PIN_BUZZ, OUTPUT);
  pinMode(PIN_EXIT, INPUT_PULLUP);
  pinMode(PIN_DOOR, INPUT_PULLUP);
  pinMode(PIN_SS, OUTPUT);
  digitalWrite(PIN_SS, HIGH);
  pinMode(PIN_RST, OUTPUT);
  Serial.begin(115200);
  SPI.begin();

  Store s;
  bool loaded = loadStore(s);
  ctl.begin(s, HAS_DOOR_SENSOR, millis());
  Serial.println(F("RFID access demo"));
  if (!loaded) Serial.println(F("no saved cards, starting empty"));
  if (!rcInit()) Serial.println(F("reader not found, check wiring and 3.3 V"));
  if (ctl.mode == MODE_SETUP) Serial.println(F("setup: show the card that will be the master"));
  printStatus();
}

void loop() {
  uint32_t now = millis();

  report(ctl.button(exitBtn.update(digitalRead(PIN_EXIT) == LOW, now), now), nullptr);

  doorIn.update(digitalRead(PIN_DOOR) == LOW, now);
  bool closed = HAS_DOOR_SENSOR ? doorIn.stable : true;
  Alarm before = ctl.door.alarm;
  report(ctl.tick(now, closed), nullptr);
  if (ctl.door.alarm != before && ctl.door.alarm != ALARM_NONE)
    Serial.println(ctl.door.alarm == ALARM_HELD ? F("alarm: door held open") : F("alarm: door forced"));

  if (now - lastPoll >= POLL_MS) {
    lastPoll = now;
    Uid u;
    if (rcVersion != 0x00 && rcVersion != 0xFF && readCard(u)) report(ctl.card(u, now), &u);
  }

  if (now - lastHealth >= HEALTH_MS) {
    lastHealth = now;
    // Some reader modules lock up after a brown-out. If the version register stops
    // reading back, start the chip again.
    uint8_t v = rcRead(REG_VERSION);
    if (v == 0x00 || v == 0xFF || v != rcVersion) {
      if (!rcInit()) Serial.println(F("reader not responding"));
      else Serial.println(F("reader restarted"));
    }
  }

  if (ctl.dirty) {
    ctl.dirty = false;
    saveStore(ctl.st);
  }

  handleSerial(now);

  digitalWrite(PIN_SOLENOID, ctl.door.solenoid() ? HIGH : LOW);
  uint8_t o = ind.output(ctl, now);
  digitalWrite(PIN_GREEN, (o & LED_G) ? HIGH : LOW);
  digitalWrite(PIN_RED, (o & LED_R) ? HIGH : LOW);
  digitalWrite(PIN_BUZZ, (o & BUZZ) ? HIGH : LOW);
}
