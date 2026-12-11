// Host unit tests for fan_logic.h
// Build and run on a PC:  g++ -std=c++11 logic_check.cpp -I../fan_controller -o logic_check && ./logic_check
#include <stdio.h>
#include <stdlib.h>
#include "fan_logic.h"

using namespace fan;

static int failures = 0;

#define CHECK(cond)                                              \
  do {                                                           \
    if (!(cond)) {                                               \
      printf("FAIL line %d: %s\n", __LINE__, #cond);             \
      failures++;                                                \
    }                                                            \
  } while (0)

static bool near(long a, long b, long tol) { return labs(a - b) <= tol; }

static void test_ntc() {
  CHECK(near(adcToTempC10(512), 250, 3));        // 10k at 25 C
  CHECK(near(adcToTempC10(478), 280, 3));        // about 28 C
  CHECK(near(adcToTempC10(355), 400, 3));        // about 40 C
  CHECK(adcToTempC10(1023) == TEMP_FAULT);       // open
  CHECK(adcToTempC10(0) == TEMP_FAULT);          // shorted
  CHECK(adcToTempC10(1010) != TEMP_FAULT);
  CHECK(adcToTempC10(15) != TEMP_FAULT);
}

static void test_pot() {
  Controller c;
  init(c, MANUAL);
  CHECK(potToDuty(c, 0) == 0);
  CHECK(potToDuty(c, 50) == 0);                  // inside the hysteresis band, still off
  CHECK(potToDuty(c, 61) == DUTY_MIN);           // turns on
  CHECK(potToDuty(c, 50) == DUTY_MIN);           // stays on inside the band
  CHECK(potToDuty(c, 39) == 0);                  // turns off
  CHECK(potToDuty(c, 1023) == DUTY_MAX);
  CHECK(near(potToDuty(c, 542), 650, 2));        // about half way along the active travel
}

static void test_auto_curve() {
  Controller c;
  init(c, AUTO);
  CHECK(tempToDuty(c, 270) == 0);                // below start
  CHECK(tempToDuty(c, 280) == DUTY_MIN);         // starts at 28 C
  CHECK(tempToDuty(c, 265) == DUTY_MIN);         // still on until it drops under 26 C
  CHECK(tempToDuty(c, 259) == 0);
  CHECK(tempToDuty(c, 340) == 650);              // half way: 34 C
  CHECK(tempToDuty(c, 450) == DUTY_MAX);
  CHECK(!c.fault);
  CHECK(tempToDuty(c, TEMP_FAULT) == DUTY_MAX);  // fail safe
  CHECK(c.fault);
}

static void test_output() {
  Controller c;
  init(c, MANUAL);
  CHECK(stepOutput(c, 400) == DUTY_MAX);         // kick from standstill
  for (int i = 0; i < KICK_TICKS; i++) CHECK(stepOutput(c, 400) == DUTY_MAX);
  CHECK(stepOutput(c, 400) == DUTY_MAX - RAMP_DOWN);
  for (int i = 0; i < 200; i++) stepOutput(c, 400);
  CHECK(c.out == 400);
  CHECK(stepOutput(c, 1000) == 400 + RAMP_UP);   // slew limited going up
  CHECK(stepOutput(c, 0) == 0);                  // stop is instant
  CHECK(stepOutput(c, 300) == DUTY_MAX);         // and the next start kicks again
}

static void test_button() {
  Controller c;
  init(c, MANUAL);
  CHECK(!buttonPressed(c, true));
  CHECK(!buttonPressed(c, false));               // a 20 ms glitch is ignored
  int edges = 0;
  for (int i = 0; i < 10; i++) edges += buttonPressed(c, true) ? 1 : 0;
  CHECK(edges == 1);
  for (int i = 0; i < 10; i++) edges += buttonPressed(c, false) ? 1 : 0;
  CHECK(edges == 1);                             // release does not count
}

static void test_tick_and_led() {
  Controller c;
  init(c, MANUAL);
  bool changed = false;
  for (int i = 0; i < 50; i++) tick(c, 20, 512, false, &changed);
  CHECK(c.out == 0);
  CHECK(!ledOn(c));
  for (int i = 0; i < 5; i++) tick(c, 20, 512, true, &changed);
  CHECK(c.mode == AUTO);
  CHECK(ledOn(c));                               // AUTO, sensor fine
  for (int i = 0; i < 5; i++) tick(c, 20, 1023, false, &changed);
  CHECK(c.fault && c.out == DUTY_MAX);
  int toggles = 0;
  bool prev = ledOn(c);
  for (int i = 0; i < 100; i++) {
    bool now = ledOn(c);
    if (now != prev) toggles++;
    prev = now;
  }
  CHECK(toggles >= 7 && toggles <= 9);           // blinking
}

static void test_compare() {
  CHECK(dutyToCompare(0, 320) == 0);
  CHECK(dutyToCompare(500, 320) == 160);
  CHECK(dutyToCompare(1000, 320) == 320);
  CHECK(dutyToCompare(300, 320) == 96);
}

int main() {
  test_ntc();
  test_pot();
  test_auto_curve();
  test_output();
  test_button();
  test_tick_and_led();
  test_compare();
  if (failures) {
    printf("%d check(s) failed\n", failures);
    return 1;
  }
  printf("all logic checks passed\n");
  return 0;
}
