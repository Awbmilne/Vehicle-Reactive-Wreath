// Serial CLI tests: commands are fed one character at a time, as received.
// Command replies ("ok", errors) appear in the test log; the runner ignores them.

#include "../helpers/cli_sim.h"
#include "lights.h"


void test_set_colour_hex_forms() {
  run("set front_turn #112233");
  TEST_ASSERT_EQUAL_HEX32(0x112233, rgb(settings.color[C_FRONT_TURN]));
  run("set front_turn 0xA0B0C0");
  TEST_ASSERT_EQUAL_HEX32(0xA0B0C0, rgb(settings.color[C_FRONT_TURN]));
  run("set front_turn 0a0b0c");
  TEST_ASSERT_EQUAL_HEX32(0x0A0B0C, rgb(settings.color[C_FRONT_TURN]));
}

void test_set_colour_rgb() {
  run("set brake 1 2 3");
  TEST_ASSERT_EQUAL_HEX32(0x010203, rgb(settings.color[C_BRAKE]));
}

void test_set_colour_rejects_bad_values() {
  run("set brake 300 0 0");
  run("set brake 1 2");
  run("set brake #12345");
  run("set nosuch #123456");
  TEST_ASSERT_EQUAL_HEX32(DEF_COLOR_BRAKE, rgb(settings.color[C_BRAKE]));
}

void test_commands_are_case_insensitive() {
  run("BRIGHT 50");
  TEST_ASSERT_EQUAL(50, settings.frontMax);
  run("Set Rear #FF00ff");
  TEST_ASSERT_EQUAL_HEX32(0xFF00FF, rgb(settings.color[C_REAR]));
}

void test_bright_twinkle_swap_defaults() {
  run("bright 100");
  run("twinkle 10 20");
  run("swap front");
  TEST_ASSERT_EQUAL(100, settings.frontMax);
  TEST_ASSERT_EQUAL(10, settings.twinkleDepth);
  TEST_ASSERT_EQUAL(20, settings.twinkleSpeed);
  TEST_ASSERT_EQUAL(!DEF_FRONT_SWAP, settings.frontSwap);
  run("twinkle 5 0"); // speed 0 rejected
  TEST_ASSERT_EQUAL(10, settings.twinkleDepth);
  run("bright 256");
  TEST_ASSERT_EQUAL(100, settings.frontMax);
  run("defaults");
  TEST_ASSERT_EQUAL(DEF_FRONT_MAX, settings.frontMax);
  TEST_ASSERT_EQUAL(DEF_FRONT_SWAP, settings.frontSwap);
}

void test_bright_per_string() {
  run("bright 100"); // both
  TEST_ASSERT_EQUAL(100, settings.frontMax);
  TEST_ASSERT_EQUAL(100, settings.rearMax);
  run("bright front 40");
  run("bright rear 200");
  TEST_ASSERT_EQUAL(40, settings.frontMax);
  TEST_ASSERT_EQUAL(200, settings.rearMax);
  run("bright rear");     // missing value: rejected
  run("bright side 10");  // unknown string: rejected
  TEST_ASSERT_EQUAL(40, settings.frontMax);
  TEST_ASSERT_EQUAL(200, settings.rearMax);
  run("defaults");
  TEST_ASSERT_EQUAL(DEF_REAR_MAX, settings.rearMax);
}

void test_halves_on_off() {
  run("halves on");
  TEST_ASSERT_TRUE(lightsHalves());
  run("halves maybe"); // rejected: unchanged
  TEST_ASSERT_TRUE(lightsHalves());
  run("halves off");
  TEST_ASSERT_FALSE(lightsHalves());
}
void setup() {
  delay(2000);
  UNITY_BEGIN();
  RUN_TEST(test_set_colour_hex_forms);
  RUN_TEST(test_set_colour_rgb);
  RUN_TEST(test_set_colour_rejects_bad_values);
  RUN_TEST(test_commands_are_case_insensitive);
  RUN_TEST(test_bright_twinkle_swap_defaults);
  RUN_TEST(test_bright_per_string);
  RUN_TEST(test_halves_on_off);
  UNITY_END();
}

void loop() {}
