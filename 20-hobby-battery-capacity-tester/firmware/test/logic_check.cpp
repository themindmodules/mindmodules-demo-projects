// Host unit tests for capacity_logic.h
// Build and run on a PC:  g++ -std=c++11 logic_check.cpp -I../capacity_tester -o logic_check && ./logic_check
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "capacity_logic.h"

using namespace cap;

static int failures = 0;

#define CHECK(cond)                                              \
  do {                                                           \
    if (!(cond)) {                                               \
      printf("FAIL line %d: %s\n", __LINE__, #cond);             \
      failures++;                                                \
    }                                                            \
  } while (0)

static bool near(long a, long b, long tol) { return labs(a - b) <= tol; }

static Sample smp(uint16_t mv, uint16_t ma, int16_t t10) {
  Sample s;
  s.batMv = mv;
  s.loadMa = ma;
  s.tempC10 = t10;
  return s;
}

static void test_conversions() {
  CHECK(near(sumToBatteryMv(13286, 1100), 4200, 3));
  CHECK(near(sumToBatteryMv(9490, 1100), 3000, 3));
  CHECK(sumToBatteryMv(0, 1100) == 0);
  CHECK(near(sumToLoadMa(7440, 1100, 1000), 500, 1));
  CHECK(near(sumToLoadMa(7440, 1100, 1020), 490, 1));   // shunt measured at 1.02 ohm
  CHECK(near(sumToTempC10(6763, 1100), 250, 5));        // 25 C
  CHECK(near(sumToTempC10(1287, 1100), 700, 10));       // 70 C
  CHECK(sumToTempC10(ADC_SUM_FULL, 1100) == -999);      // saturated, cold or open NTC
  CHECK(sumToTempC10(0, 1100) >= HOT_C10);              // shorted NTC counts as hot
  CHECK(near(feedForwardDuty(1000, 1000), 240, 1));
  CHECK(near(feedForwardDuty(500, 1000), 120, 1));
  CHECK(near(feedForwardDuty(250, 1000), 60, 1));
}

static void test_start_checks() {
  Tester t;
  init(t);
  CHECK(start(t, 200, 1000) == R_NO_CELL && t.state == FAULT);
  init(t);
  CHECK(start(t, 4400, 1000) == R_OVERVOLT && t.state == FAULT);
  init(t);
  CHECK(start(t, 2300, 1000) == R_TOO_LOW && t.state == FAULT);
  init(t);
  CHECK(start(t, 4150, 1000) == R_NONE && t.state == RUNNING);
  CHECK(t.openMv == 4150);
  CHECK((t.pwmAcc >> 8) == feedForwardDuty(500, 1000));
}

static void test_settings() {
  Tester t;
  init(t);
  CHECK(targetMa(t) == 500 && cutoffMv(t) == 3000);
  nextCurrent(t);
  CHECK(targetMa(t) == 1000);
  nextCurrent(t);
  CHECK(targetMa(t) == 250);
  nextCutoff(t);
  CHECK(cutoffMv(t) == 3200);
  start(t, 4000, 1000);
  nextCurrent(t);   // ignored while running
  CHECK(targetMa(t) == 250);
}

static void test_counting() {
  Tester t;
  init(t);
  start(t, 3800, 1000);
  for (int i = 0; i < 14400; i++) step(t, smp(3700, 500, 300), 250);   // one hour
  CHECK(t.state == RUNNING);
  CHECK(t.uAh == 500000UL);
  CHECK(capacityMah(t) == 500);
  CHECK(t.uWh == 1850000UL);
  CHECK(energyMwh(t) == 1850);
  CHECK(t.elapsedMs == 3600000UL);
}

static void test_rint() {
  Tester t;
  init(t);
  start(t, 4100, 1000);
  for (int i = 0; i < 8; i++) step(t, smp(4060, 500, 250), 250);
  CHECK(t.rintDone);
  CHECK(t.rintMohm == 80);
}

static void test_cutoff_needs_three() {
  Tester t;
  init(t);
  start(t, 3500, 1000);
  for (int i = 0; i < 20; i++) step(t, smp(3400, 500, 300), 250);
  step(t, smp(2990, 500, 300), 250);
  step(t, smp(2990, 500, 300), 250);
  step(t, smp(3010, 500, 300), 250);   // one good reading resets the count
  CHECK(t.state == RUNNING);
  step(t, smp(2990, 500, 300), 250);
  step(t, smp(2990, 500, 300), 250);
  CHECK(t.state == RUNNING);
  uint8_t d = step(t, smp(2990, 500, 300), 250);
  CHECK(t.state == DONE && t.reason == R_CUTOFF && d == 0);
}

static void test_faults() {
  Tester t;
  init(t);
  start(t, 4000, 1000);
  step(t, smp(3900, 500, 705), 250);
  CHECK(t.state == FAULT && t.reason == R_HOT);

  init(t);
  start(t, 4000, 1000);
  step(t, smp(100, 0, 300), 250);
  CHECK(t.state == FAULT && t.reason == R_NO_CELL);

  init(t);
  start(t, 4000, 1000);
  for (int i = 0; i < 11; i++) step(t, smp(4000, 0, 300), 250);   // 2.75 s, still allowed
  CHECK(t.state == RUNNING);
  step(t, smp(4000, 0, 300), 250);                                // 3.0 s with no current
  CHECK(t.state == FAULT && t.reason == R_NO_CURRENT);

  init(t);
  start(t, 4000, 1000);
  stop(t, R_USER);
  CHECK(t.state == DONE);
  CHECK(step(t, smp(4000, 0, 300), 250) == 0);
}

static void test_regulator() {
  Tester t;
  init(t);
  start(t, 4000, 1000);
  uint8_t d0 = (uint8_t)(t.pwmAcc >> 8);
  uint8_t d1 = step(t, smp(4000, 450, 300), 250);   // reading low, duty must rise
  CHECK(d1 > d0);
  uint8_t d2 = step(t, smp(4000, 560, 300), 250);   // reading high, duty must fall
  CHECK(d2 < d1);
  for (int i = 0; i < 200; i++) step(t, smp(4000, 1100, 300), 250);
  CHECK(t.pwmAcc == 0);                              // clamps at zero, never negative
}

static void test_format() {
  char b[6];
  formatHhMm(0, b);
  CHECK(strcmp(b, "00:00") == 0);
  formatHhMm(5UL * 3600000UL + 7UL * 60000UL + 59000UL, b);
  CHECK(strcmp(b, "05:07") == 0);
  formatHhMm(200UL * 3600000UL, b);
  CHECK(strcmp(b, "99:59") == 0);
  CHECK(strcmp(reasonText(R_CUTOFF), "cutoff") == 0);
}

int main() {
  test_conversions();
  test_start_checks();
  test_settings();
  test_counting();
  test_rint();
  test_cutoff_needs_three();
  test_faults();
  test_regulator();
  test_format();
  if (failures) {
    printf("%d check(s) failed\n", failures);
    return 1;
  }
  printf("all logic checks passed\n");
  return 0;
}
