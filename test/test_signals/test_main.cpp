// Stop/turn decoder tests. Inputs are driven through the CLI overrides and the
// clock is synthetic (signalsUpdate takes `now`), so no wiring is needed.

#include "../helpers/signal_sim.h"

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
  hazardSwitch(3002, 3400);
  expectState(3400, 1, 1, 0, 0);       // a 200 ms on phase is within the lag allowance...
  hazardSwitch(3402, 3700);
  expectState(3700, 0, 0, 0, 0);       // ...but the next flash (due 3500) is overdue: over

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
  RUN_TEST(test_brake_just_after_indicator_is_brake);
  RUN_TEST(test_double_brake_tap_is_not_hazards);
  RUN_TEST(test_switch_left_to_right_indicator);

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
