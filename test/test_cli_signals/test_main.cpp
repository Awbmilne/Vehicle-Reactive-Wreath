// CLI signal commands (overrides, indicators, hazard switch). Split from test_cli so each
// test program fits the Nano's RAM (Unity keeps its strings there).

#include "../helpers/cli_sim.h"

void test_signal_overrides() {
  run("left flash");
  run("drl on");
  run("rev off");
  TEST_ASSERT_EQUAL(OV_FLASH, signalsGetOverride(IN_LEFT));
  TEST_ASSERT_EQUAL(OV_ON, signalsGetOverride(IN_DRL));
  TEST_ASSERT_EQUAL(OV_OFF, signalsGetOverride(IN_REVERSE));
  run("auto");
  for (uint8_t i = 0; i < IN_COUNT; i++) TEST_ASSERT_EQUAL(OV_AUTO, signalsGetOverride(i));
}

void test_brake_keeps_flashing_side() {
  run("left flash");
  run("brake on");
  TEST_ASSERT_EQUAL(OV_FLASH, signalsGetOverride(IN_LEFT));
  TEST_ASSERT_EQUAL(OV_ON, signalsGetOverride(IN_RIGHT));
  run("brake off");
  TEST_ASSERT_EQUAL(OV_FLASH, signalsGetOverride(IN_LEFT));
  TEST_ASSERT_EQUAL(OV_AUTO, signalsGetOverride(IN_RIGHT));
}

void test_hazard() {
  run("hazard on");
  TEST_ASSERT_EQUAL(OV_HAZARD, signalsGetOverride(IN_LEFT));
  TEST_ASSERT_EQUAL(OV_HAZARD, signalsGetOverride(IN_RIGHT));
  run("brake on"); // the hazard switch keeps flashing
  TEST_ASSERT_EQUAL(OV_HAZARD, signalsGetOverride(IN_LEFT));
  TEST_ASSERT_EQUAL(OV_HAZARD, signalsGetOverride(IN_RIGHT));
  run("brake off");
  run("hazard off");
  TEST_ASSERT_EQUAL(OV_AUTO, signalsGetOverride(IN_LEFT));
  TEST_ASSERT_EQUAL(OV_AUTO, signalsGetOverride(IN_RIGHT));
}

void test_one_indicator_at_a_time() {
  run("left flash");
  run("right flash");
  TEST_ASSERT_EQUAL(OV_AUTO, signalsGetOverride(IN_LEFT));
  TEST_ASSERT_EQUAL(OV_FLASH, signalsGetOverride(IN_RIGHT));
  run("left flash");
  TEST_ASSERT_EQUAL(OV_FLASH, signalsGetOverride(IN_LEFT));
  TEST_ASSERT_EQUAL(OV_AUTO, signalsGetOverride(IN_RIGHT));
}

void test_switching_indicator_keeps_brake() {
  run("brake on");
  run("left flash");
  run("right flash"); // left goes back to brake, not off
  TEST_ASSERT_EQUAL(OV_ON, signalsGetOverride(IN_LEFT));
  TEST_ASSERT_EQUAL(OV_FLASH, signalsGetOverride(IN_RIGHT));
}

void test_indicator_ends_hazards() {
  run("hazard on");
  run("left flash");
  TEST_ASSERT_EQUAL(OV_FLASH, signalsGetOverride(IN_LEFT));
  TEST_ASSERT_EQUAL(OV_AUTO, signalsGetOverride(IN_RIGHT));
}

void test_hazard_off_keeps_brake() {
  run("brake on");
  run("hazard on");
  run("hazard off");
  TEST_ASSERT_EQUAL(OV_ON, signalsGetOverride(IN_LEFT));
  TEST_ASSERT_EQUAL(OV_ON, signalsGetOverride(IN_RIGHT));
}

void setup() {
  delay(2000);
  UNITY_BEGIN();
  RUN_TEST(test_signal_overrides);
  RUN_TEST(test_brake_keeps_flashing_side);
  RUN_TEST(test_hazard);
  RUN_TEST(test_one_indicator_at_a_time);
  RUN_TEST(test_switching_indicator_keeps_brake);
  RUN_TEST(test_indicator_ends_hazards);
  RUN_TEST(test_hazard_off_keeps_brake);
  UNITY_END();
}

void loop() {}
