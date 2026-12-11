// Stop/turn decoder tests. Inputs are driven through the CLI overrides and the
// clock is synthetic (signalsUpdate takes `now`), so no wiring is needed.

#include <Arduino.h>
#include <unity.h>
#include "config.h"
#include "signals.h"

static const uint32_t T0 = 100000; // synthetic clock offset (away from 0)
static const int8_t X = -1;        // "don't care" in expectations

typedef void (*Scenario)(uint32_t t, bool &l, bool &r);

static bool flash(uint32_t t, uint32_t start) {
  return t >= start && ((t - start) / 350) % 2 == 0;
}

// Simulate the main loop every 2 ms from t up to `until` (inclusive).
static void runTo(Scenario s, uint32_t &t, uint32_t until) {
  for (; t <= until; t += 2) {
    bool l, r;
    s(t, l, r);
    signalsSetOverride(IN_LEFT, l ? OV_ON : OV_OFF);
    signalsSetOverride(IN_RIGHT, r ? OV_ON : OV_OFF);
    signalsUpdate(T0 + t);
  }
}

static void expectState(uint32_t t, int8_t indL, int8_t indR, int8_t brkL, int8_t brkR) {
  char msg[24];
  snprintf(msg, sizeof(msg), "at t=%lu", (unsigned long)t);
  if (indL != X) TEST_ASSERT_EQUAL_MESSAGE(indL, vehicle.indicating[SIDE_LEFT], msg);
  if (indR != X) TEST_ASSERT_EQUAL_MESSAGE(indR, vehicle.indicating[SIDE_RIGHT], msg);
  if (brkL != X) TEST_ASSERT_EQUAL_MESSAGE(brkL, vehicle.brake[SIDE_LEFT], msg);
  if (brkR != X) TEST_ASSERT_EQUAL_MESSAGE(brkR, vehicle.brake[SIDE_RIGHT], msg);
}

// Run the scenario and check the state at each checkpoint time.
struct Check { uint32_t t; int8_t indL, indR, brkL, brkR; };
static void play(Scenario s, const Check *checks, uint8_t n) {
  uint32_t t = 0;
  for (uint8_t i = 0; i < n; i++) {
    runTo(s, t, checks[i].t);
    expectState(checks[i].t, checks[i].indL, checks[i].indR, checks[i].brkL, checks[i].brkR);
  }
}

void setUp() { signalsReset(); }
void tearDown() {}

// ------------------------------------------------------------------ scenarios ---

static void brakeHold(uint32_t t, bool &l, bool &r) { l = t >= 100; r = t >= 105; }
void test_brake_hold() {
  const Check c[] = {{150, 0, 0, 1, 1}, {3000, 0, 0, 1, 1}};
  play(brakeHold, c, 2);
}

static void leftIndicator(uint32_t t, bool &l, bool &r) { l = flash(t, 100) && t < 3000; r = false; }
void test_left_indicator() {
  const Check c[] = {{300, 1, 0, 0, 0}, {600, 1, 0, 0, 0}, {2900, 1, 0, 0, 0}, {4200, 0, 0, 0, 0}};
  play(leftIndicator, c, 4);
}

static void rightIndicator(uint32_t t, bool &l, bool &r) { l = false; r = flash(t, 100); }
void test_right_indicator() {
  const Check c[] = {{300, 0, 1, 0, 0}, {2000, 0, 1, 0, 0}};
  play(rightIndicator, c, 2);
}

static void brakeThenLeft(uint32_t t, bool &l, bool &r) {
  l = (t >= 1000 && t < 4000) ? flash(t, 1000) : t >= 100;
  r = t >= 100;
}
void test_brake_then_left_indicator() {
  const Check c[] = {{500, 0, 0, 1, 1}, {1500, 1, 0, 0, 1}, {3900, 1, 0, X, 1}, {5500, 0, 0, 1, 1}};
  play(brakeThenLeft, c, 4);
}

static void leftThenBrake(uint32_t t, bool &l, bool &r) { l = flash(t, 100); r = t >= 1230; }
void test_left_indicator_then_brake() {
  const Check c[] = {{1100, 1, 0, 0, 0}, {1400, 1, 0, 0, 1}, {3000, 1, 0, 0, 1}};
  play(leftThenBrake, c, 3);
}

static void hazards(uint32_t t, bool &l, bool &r) { l = r = flash(t, 100); }
void test_hazards_detected_by_third_flash() {
  const Check c[] = {{1500, 1, 1, 0, 0}, {1600, 1, 1, 0, 0}, {3000, 1, 1, 0, 0}};
  play(hazards, c, 3);
}

static void brakeAfterIndicator(uint32_t t, bool &l, bool &r) {
  if (t < 1900) { l = flash(t, 100) && t < 1500; r = false; }
  else { l = r = true; }
}
void test_brake_just_after_indicator_is_brake() {
  const Check c[] = {{1950, 0, 0, 1, 1}, {2500, 0, 0, 1, 1}};
  play(brakeAfterIndicator, c, 2);
}

static void doubleTap(uint32_t t, bool &l, bool &r) { l = r = (t >= 100 && t < 400) || (t >= 700 && t < 1500); }
void test_double_brake_tap_is_not_hazards() {
  const Check c[] = {{800, 0, 0, 1, 1}, {1300, 0, 0, 1, 1}};
  play(doubleTap, c, 2);
}

static void leftToRight(uint32_t t, bool &l, bool &r) { l = flash(t, 100) && t < 2200; r = flash(t, 2300); }
void test_switch_left_to_right_indicator() {
  const Check c[] = {{3300, 0, 1, X, X}};
  play(leftToRight, c, 1);
}

// --------------------------------------------------- hazard rhythm consistency ---

// Both sides follow a table of phase lengths (on, off, on, off, ...) from t = 100.
static const uint16_t *sched;
static uint8_t schedLen;
static void scheduled(uint32_t t, bool &l, bool &r) {
  bool on = false;
  if (t >= 100) {
    on = true;
    uint32_t edge = 100;
    for (uint8_t i = 0;; i = (i + 1) % schedLen) {
      if (t < edge + sched[i]) break;
      edge += sched[i];
      on = !on;
    }
  }
  l = r = on;
}

// Every phase is flasher-length, but no on (or off) time repeats the previous one.
static const uint16_t IRREGULAR[] = {300, 450, 250, 600, 350, 200, 500, 300, 700, 250, 400, 550};
void test_irregular_flashing_is_not_hazards() {
  sched = IRREGULAR;
  schedLen = sizeof(IRREGULAR) / sizeof(IRREGULAR[0]);
  for (uint32_t t = 0; t <= 8000; t += 100) {
    uint32_t from = t;
    runTo(scheduled, from, t + 98);
    expectState(t, 0, 0, X, X);
  }
}

// A real flasher wobbles a little: +-20 ms is still steady.
static const uint16_t JITTERY[] = {340, 330, 360, 370, 350, 345, 365, 335};
void test_hazards_with_small_jitter() {
  sched = JITTERY;
  schedLen = sizeof(JITTERY) / sizeof(JITTERY[0]);
  const Check c[] = {{1600, 1, 1, 0, 0}, {4000, 1, 1, 0, 0}, {6000, 1, 1, X, X}};
  play(scheduled, c, 3);
}

static void hazardsThenOff(uint32_t t, bool &l, bool &r) { l = r = t < 2900 && flash(t, 100); }
void test_hazards_off_clears_without_hold() {
  // The last flash ends at 2550. Once the off time overruns 350 ms + allowance (~2952)
  // hazards are over, instead of waiting INDICATOR_HOLD_MS (1 s) to 3550.
  const Check c[] = {{2900, 1, 1, 0, 0}, {3000, 0, 0, 0, 0}};
  play(hazardsThenOff, c, 2);
}

static void rateChange(uint32_t t, bool &l, bool &r) {
  if (t < 2200) l = flash(t, 100);                        // 350 ms on/off
  else l = ((t - 2200) / 200) % 2 == 0;                   // then 200 ms on/off
  r = l;
}
void test_hazard_rate_change_resets_then_relocks() {
  const Check c[] = {
    {2100, 1, 1, 0, 0},  // locked at 350 ms
    {2450, 0, 0, X, X},  // 200 ms on time breaks the rhythm: reset at once
    {3100, 1, 1, 0, 0},  // two matching 200 ms phases: locked again
  };
  play(rateChange, c, 3);
}

static void brakeDuringHazards(uint32_t t, bool &l, bool &r) { l = r = t < 2200 ? flash(t, 100) : true; }
void test_brake_held_during_hazards() {
  // From 2200 both circuits stay lit: the on time overruns 350 ms + allowance -> brake.
  const Check c[] = {{2400, 1, 1, 0, 0}, {2650, 0, 0, 1, 1}, {4000, 0, 0, 1, 1}};
  play(brakeDuringHazards, c, 3);
}

// ------------------------------------------------------------------ overrides ---

void test_flash_override_simulates_hazards() {
  signalsSetOverride(IN_LEFT, OV_FLASH);
  signalsSetOverride(IN_RIGHT, OV_FLASH);
  for (uint32_t t = 0; t <= 2500; t += 2) signalsUpdate(T0 + t);
  expectState(2500, 1, 1, 0, 0);
}

// CLI hazards/indicators are known intent: indicating from the very first update,
// even in the flasher's off phase, with no decoding delay.
void test_simulated_flash_is_immediate() {
  signalsSetOverride(IN_LEFT, OV_FLASH);
  signalsSetOverride(IN_RIGHT, OV_FLASH);
  signalsUpdate(T0);
  expectState(0, 1, 1, 0, 0);
}

void test_simulated_flash_off_clears_at_once() {
  signalsSetOverride(IN_LEFT, OV_FLASH);
  signalsSetOverride(IN_RIGHT, OV_FLASH);
  for (uint32_t t = 0; t <= 1000; t += 2) signalsUpdate(T0 + t);
  signalsSetOverride(IN_LEFT, OV_ON); // hazards off while braking
  signalsSetOverride(IN_RIGHT, OV_ON);
  signalsUpdate(T0 + 1002);
  expectState(1002, 0, 0, 1, 1);
}

// The simulated hazard switch only flashes the inputs: the decoder must recognise it like
// real hazards (3rd flash), and it ends the way real hazards do.
static void hazardSwitch(uint32_t from, uint32_t to) {
  for (uint32_t t = from; t <= to; t += 2) signalsUpdate(T0 + t);
}
void test_hazard_switch_goes_through_decoding() {
  signalsSetOverride(IN_LEFT, OV_HAZARD);
  signalsSetOverride(IN_RIGHT, OV_HAZARD);
  hazardSwitch(0, 100);
  TEST_ASSERT_TRUE(vehicle.in[IN_LEFT] && vehicle.in[IN_RIGHT]); // starts with a full on phase
  expectState(100, 0, 0, 1, 1);                                  // 1st flash: not known yet
  hazardSwitch(102, 1300);
  expectState(1300, 0, 0, 0, 0);                                 // still not hazards
  hazardSwitch(1302, 1402);
  expectState(1402, 1, 1, 0, 0);                                 // 3rd flash (1400): hazards
  hazardSwitch(1404, 3000);
  expectState(3000, 1, 1, 0, 0);
  signalsSetOverride(IN_LEFT, OV_OFF); // switch off mid-flash (on phase 2800-3150)
  signalsSetOverride(IN_RIGHT, OV_OFF);
  hazardSwitch(3002, 3010);
  expectState(3010, 0, 0, 0, 0);       // short on phase breaks the rhythm: over at once

  // Switching on again restarts the flasher with an on phase, whatever the time.
  signalsSetOverride(IN_LEFT, OV_HAZARD);
  signalsSetOverride(IN_RIGHT, OV_HAZARD);
  hazardSwitch(5123, 5123);
  TEST_ASSERT_TRUE(vehicle.in[IN_LEFT] && vehicle.in[IN_RIGHT]);
}

void test_on_override_and_auto() {
  signalsSetOverride(IN_DRL, OV_ON);
  signalsSetOverride(IN_REVERSE, OV_ON);
  signalsUpdate(T0);
  TEST_ASSERT_TRUE(vehicle.in[IN_DRL]);
  TEST_ASSERT_TRUE(vehicle.in[IN_REVERSE]);
  signalsClearOverrides();
  signalsUpdate(T0 + 2);
  TEST_ASSERT_EQUAL(vehicle.hw[IN_DRL], vehicle.in[IN_DRL]);
  TEST_ASSERT_EQUAL(vehicle.hw[IN_REVERSE], vehicle.in[IN_REVERSE]);
}

void test_update_reports_changes() {
  signalsUpdate(T0);
  TEST_ASSERT_FALSE(signalsUpdate(T0 + 2)); // nothing changed
  signalsSetOverride(IN_DRL, OV_ON);
  TEST_ASSERT_TRUE(signalsUpdate(T0 + 4));
}

// ---------------------------------------------------------------- real inputs ---

// With no trailer circuit energised the pull-ups hold every input HIGH = off.
void test_idle_inputs_read_off() {
  for (uint32_t t = 0; t < 100; t += 2) signalsUpdate(millis());
  for (uint8_t i = 0; i < IN_COUNT; i++) {
    TEST_ASSERT_FALSE_MESSAGE(vehicle.hw[i], "input reads energised - is a trailer circuit live?");
  }
}

void setup() {
  delay(2000); // let the test runner open the port after reset
  signalsBegin(); // pull-ups on, as in the firmware; floating inputs read random values
  UNITY_BEGIN();
  RUN_TEST(test_brake_hold);
  RUN_TEST(test_left_indicator);
  RUN_TEST(test_right_indicator);
  RUN_TEST(test_brake_then_left_indicator);
  RUN_TEST(test_left_indicator_then_brake);
  RUN_TEST(test_hazards_detected_by_third_flash);
  RUN_TEST(test_brake_just_after_indicator_is_brake);
  RUN_TEST(test_double_brake_tap_is_not_hazards);
  RUN_TEST(test_switch_left_to_right_indicator);
  RUN_TEST(test_irregular_flashing_is_not_hazards);
  RUN_TEST(test_hazards_with_small_jitter);
  RUN_TEST(test_hazards_off_clears_without_hold);
  RUN_TEST(test_hazard_rate_change_resets_then_relocks);
  RUN_TEST(test_brake_held_during_hazards);
  RUN_TEST(test_flash_override_simulates_hazards);
  RUN_TEST(test_simulated_flash_is_immediate);
  RUN_TEST(test_simulated_flash_off_clears_at_once);
  RUN_TEST(test_hazard_switch_goes_through_decoding);
  RUN_TEST(test_on_override_and_auto);
  RUN_TEST(test_update_reports_changes);
  RUN_TEST(test_idle_inputs_read_off);
  UNITY_END();
}

void loop() {}
