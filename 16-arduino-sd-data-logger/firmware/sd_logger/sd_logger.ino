// SD card data logger for Arduino Nano / Uno.
//
// Logs three analog inputs (A0 to A2) and the supply voltage once a second to CSV
// files on a microSD card. Files rotate at about 1 MB, the oldest are deleted so the
// card never fills, and every line carries a checksum so a line cut short by a power
// loss can be spotted later. A voltage divider on A3 watches the raw supply and the
// sketch closes the file as soon as it starts to drop.
//
// Pins:  SD module CS D10, MOSI D11, MISO D12, SCK D13
//        status LED D7 (through 330 ohm), button D2 to GND
//        VIN sense A3 (47k / 10k divider from the supply input)
//
// LED:   short blink on every write  = logging
//        solid on                    = file closed, safe to remove the card
//        fast blink                  = no card or card error, retrying every 5 s
//        slow blink                  = supply low, waiting for it to come back
//
// Button: press to stop logging and close the file (LED goes solid). Press again to
//         start a new file.

#include <SPI.h>
#include <SD.h>
#include <EEPROM.h>
#include <string.h>
#include "sdlog_logic.h"

// ---------------------------------------------------------------- settings

const uint8_t PIN_SD_CS = 10;
const uint8_t PIN_LED = 7;
const uint8_t PIN_BTN = 2;
const uint8_t PIN_VIN = A3;
const uint8_t CH_COUNT = 3;
const uint8_t CH_PINS[CH_COUNT] = {A0, A1, A2};

const uint16_t VREF_MV = 5000;           // measure your 5V pin and put the real value here
const uint32_t VIN_R_TOP = 47000;        // ohms
const uint32_t VIN_R_BOT = 10000;
const uint16_t VIN_LOW_MV = 7500;        // close the file below this
const uint16_t VIN_OK_MV = 8500;         // resume above this ...
const uint32_t VIN_OK_HOLD_MS = 2000;    // ... once it has held for this long

const uint32_t SAMPLE_MS = 1000;
const uint32_t MAX_FILE_BYTES = 1000000UL;
const uint16_t KEEP_FILES = 500;         // below the 512 entry root folder limit of FAT16
const uint32_t FLUSH_MS = 5000;
const uint16_t FLUSH_BYTES = 1024;
const uint32_t RETRY_MS = 5000;
const uint32_t DEBOUNCE_MS = 30;
const uint16_t MAX_SCAN = LOG_INDEX_COUNT;

// ---------------------------------------------------------------- state

enum State { ST_NO_CARD, ST_LOGGING, ST_SAFE_STOP, ST_POWER_LOW };

State state = ST_NO_CARD;
File logFile;
uint16_t fileIndex = 0;
uint16_t bootCount = 0;
bool nvValid = false;
bool sdBegun = false;
bool vinSense = false;
uint32_t seq = 0;
uint32_t lastSampleMs = 0;
uint32_t lastRetryMs = 0;
uint32_t ledOffMs = 0;
uint32_t writeErrors = 0;
FlushState flushState = flushInit(0);
PowerMon power = powerMonInit();
Button button = buttonInit();
char line[64];

// ---------------------------------------------------------------- helpers

uint16_t readMv(uint8_t pin) {
  analogRead(pin);   // first read after switching the mux settles the sample cap
  return adcToMv((uint16_t)analogRead(pin), VREF_MV);
}

uint16_t readVinMv() {
  return dividerInputMv(readMv(PIN_VIN), VIN_R_TOP, VIN_R_BOT);
}

void nvSave() {
  uint8_t rec[NV_SIZE];
  nvPack(bootCount, fileIndex, rec);
  for (uint8_t i = 0; i < NV_SIZE; i++) EEPROM.update(i, rec[i]);   // update skips unchanged bytes
}

void nvLoad() {
  uint8_t rec[NV_SIZE];
  for (uint8_t i = 0; i < NV_SIZE; i++) rec[i] = EEPROM.read(i);
  uint16_t boots = 0;
  uint16_t last = 0;
  nvValid = nvUnpack(rec, boots, last);
  bootCount = nvValid ? (uint16_t)(boots + 1) : (uint16_t)1;
  // openNextFile() always starts one step after fileIndex
  fileIndex = indexBack(firstIndexAfterBoot(nvValid, last), 1);
  nvSave();   // store the new boot count even if no file gets opened this boot
}

bool writeText(const char *s, uint8_t n) {
  if (logFile.write((const uint8_t *)s, n) != n) return false;
  flushAddBytes(flushState, n);
  return true;
}

void closeFile() {
  if (logFile) {
    logFile.flush();
    logFile.close();
  }
  flushState = flushInit(millis());
}

// Open the next free file name, write its header, delete the file KEEP_FILES behind it.
bool openNextFile() {
  char name[LOG_NAME_LEN];
  uint16_t idx = indexNext(fileIndex);
  uint16_t tries = 0;
  makeFileName(idx, name);
  while (SD.exists(name)) {          // never append to or overwrite an old file
    if (++tries >= MAX_SCAN) return false;
    idx = indexNext(idx);
    makeFileName(idx, name);
  }
  logFile = SD.open(name, FILE_WRITE);
  if (!logFile) return false;
  fileIndex = idx;
  nvSave();

  char old[LOG_NAME_LEN];
  makeFileName(indexBack(idx, KEEP_FILES), old);
  if (SD.exists(old)) SD.remove(old);

  flushState = flushInit(millis());
  uint8_t n = formatFileHeader(line, sizeof(line), bootCount, fileIndex, vinSense);
  const char *cols = "seq,uptime_s,a0_mv,a1_mv,a2_mv,vin_mv,ck\r\n";
  if (n == 0 || !writeText(line, n) || !writeText(cols, (uint8_t)strlen(cols))) return false;
  logFile.flush();                   // header and directory entry on the card right away
  flushDone(flushState, millis());
  Serial.print(F("# new file "));
  Serial.println(name);
  return true;
}

bool startCard() {
  if (sdBegun) SD.end();   // a card that was pulled and pushed back needs a fresh begin
  sdBegun = SD.begin(PIN_SD_CS);
  if (!sdBegun) {
    Serial.println(F("# card not found"));
    return false;
  }
  if (!openNextFile()) {
    Serial.println(F("# could not open a log file"));
    return false;
  }
  return true;
}

void enterState(State s) {
  state = s;
  if (s == ST_SAFE_STOP) Serial.println(F("# stopped, safe to remove the card"));
  if (s == ST_POWER_LOW) Serial.println(F("# supply low, file closed"));
}

void cardFailed() {
  writeErrors++;
  closeFile();
  lastRetryMs = millis();
  enterState(ST_NO_CARD);
  Serial.println(F("# write failed, will retry"));
}

void logSample(uint32_t now) {
  uint16_t mv[CH_COUNT];
  for (uint8_t i = 0; i < CH_COUNT; i++) mv[i] = readMv(CH_PINS[i]);
  uint16_t vin = vinSense ? readVinMv() : (uint16_t)0;
  uint8_t n = formatLine(line, sizeof(line), seq, now / 1000, mv, CH_COUNT, vin);
  if (n == 0) return;
  seq++;
  Serial.write((const uint8_t *)line, n);

  if (needRotate(logFile.size(), n, MAX_FILE_BYTES)) {
    closeFile();
    if (!openNextFile()) {
      cardFailed();
      return;
    }
  }
  if (!writeText(line, n)) {
    cardFailed();
    return;
  }
  if (flushDue(flushState, now, FLUSH_MS, FLUSH_BYTES)) {
    logFile.flush();
    flushDone(flushState, now);
  }
  digitalWrite(PIN_LED, HIGH);
  ledOffMs = now + 30;
}

void updateLed(uint32_t now) {
  switch (state) {
    case ST_LOGGING:
      if ((int32_t)(now - ledOffMs) >= 0) digitalWrite(PIN_LED, LOW);
      break;
    case ST_SAFE_STOP:
      digitalWrite(PIN_LED, HIGH);
      break;
    case ST_NO_CARD:
      digitalWrite(PIN_LED, (now / 100) % 2 ? HIGH : LOW);
      break;
    case ST_POWER_LOW:
      digitalWrite(PIN_LED, (now / 1000) % 2 ? HIGH : LOW);
      break;
  }
}

// ---------------------------------------------------------------- setup / loop

void setup() {
  pinMode(PIN_LED, OUTPUT);
  pinMode(PIN_BTN, INPUT_PULLUP);
  pinMode(PIN_SD_CS, OUTPUT);
  digitalWrite(PIN_SD_CS, HIGH);
  Serial.begin(115200);

  nvLoad();
  vinSense = vinSensePresent(readVinMv());
  Serial.print(F("# sd logger boot "));
  Serial.print(bootCount);
  Serial.println(vinSense ? F(" vin_sense on") : F(" vin_sense off (USB only)"));

  if (startCard()) enterState(ST_LOGGING);
  lastRetryMs = millis();
  lastSampleMs = millis();
}

void loop() {
  uint32_t now = millis();

  if (vinSense) {
    uint8_t ev = powerMonUpdate(power, readVinMv(), now, VIN_LOW_MV, VIN_OK_MV, VIN_OK_HOLD_MS);
    if (ev == PEV_FAIL) {
      if (state == ST_LOGGING) {
        closeFile();                      // close first, print after
        enterState(ST_POWER_LOW);
      } else if (state == ST_NO_CARD) {
        enterState(ST_POWER_LOW);         // stop retrying until the supply is back
      }                                   // ST_SAFE_STOP stays stopped
    } else if (ev == PEV_RECOVER && state == ST_POWER_LOW) {
      if (startCard()) {
        enterState(ST_LOGGING);
      } else {
        lastRetryMs = now;
        enterState(ST_NO_CARD);
      }
    }
  }

  if (buttonPressed(button, digitalRead(PIN_BTN) == LOW, now, DEBOUNCE_MS)) {
    if (state == ST_LOGGING) {
      closeFile();
      enterState(ST_SAFE_STOP);
    } else if (state == ST_SAFE_STOP || state == ST_NO_CARD) {
      lastRetryMs = now;
      if (startCard()) enterState(ST_LOGGING);
      else enterState(ST_NO_CARD);
    }
  }

  if (state == ST_NO_CARD && (uint32_t)(now - lastRetryMs) >= RETRY_MS) {
    lastRetryMs = now;
    if (startCard()) enterState(ST_LOGGING);
  }

  if ((uint32_t)(now - lastSampleMs) >= SAMPLE_MS) {
    lastSampleMs += SAMPLE_MS;
    if ((uint32_t)(now - lastSampleMs) >= SAMPLE_MS) lastSampleMs = now;   // fell behind, do not burst
    if (state == ST_LOGGING) logSample(now);
  }

  updateLed(now);
}
