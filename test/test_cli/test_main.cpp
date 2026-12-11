// Serial CLI tests: commands are fed one character at a time, as received.
// Command replies ("ok", errors) appear in the test log; the runner ignores them.

#include <Arduino.h>
#include <unity.h>
#include "cli.h"
#include "config.h"
#include "settings.h"
#include "signals.h"

static uint32_t clock_ = 100000;

// Command strings live in flash (PSTR): as plain literals they would be copied to RAM,
// and this suite links the whole firmware plus Unity into 2 KB.
static void typeP(PGM_P s) {
  for (char c; (c = pgm_read_byte(s)); s++) cliHandleChar(c, clock_);
}
static void runP(PGM_P line) {
  typeP(line);
  cliHandleChar('\n', clock_);
}
#define type(s) typeP(PSTR(s))
#define run(s) runP(PSTR(s))

static uint32_t rgb(const CRGB &c) { return ((uint32_t)c.r << 16) | ((uint32_t)c.g << 8) | c.b; }

void setUp() {
  settingsReset();
  signalsReset();
  clock_ += 5000; // let any typing pause from the previous test expire
  run("auto");    // also forgets a held brake
}
void tearDown() { Serial.flush(); }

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

void test_backspace_and_overflow() {
  type("bright 12");
  cliHandleChar('\b', clock_);
  run("3"); // "bright 13"
  TEST_ASSERT_EQUAL(13, settings.frontMax);
  for (uint8_t i = 0; i < CLI_BUF_LEN + 5; i++) cliHandleChar('x', clock_);
  run(""); // overflowing line is rejected whole
  run("bright 14"); // and the next line works
  TEST_ASSERT_EQUAL(14, settings.frontMax);
}

// LED refresh pauses while a command is typed, and resumes when it is entered.
void test_typing_pauses_leds_until_enter() {
  TEST_ASSERT_FALSE(cliHoldLeds(clock_));
  type("bri");
  TEST_ASSERT_TRUE(cliHoldLeds(clock_));
  type("ght 20\n");
  TEST_ASSERT_FALSE(cliHoldLeds(clock_));
}

void test_crlf_does_not_pause_leds() {
  type("bright 21\r\n");
  TEST_ASSERT_EQUAL(21, settings.frontMax);
  TEST_ASSERT_FALSE(cliHoldLeds(clock_));
}

void test_wake_newline_pauses_then_times_out() {
  type("\n");
  TEST_ASSERT_TRUE(cliHoldLeds(clock_));
  TEST_ASSERT_TRUE(cliHoldLeds(clock_ + CLI_TYPING_HOLD_MS - 1));
  TEST_ASSERT_FALSE(cliHoldLeds(clock_ + CLI_TYPING_HOLD_MS));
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
  RUN_TEST(test_signal_overrides);
  RUN_TEST(test_brake_keeps_flashing_side);
  RUN_TEST(test_hazard);
  RUN_TEST(test_one_indicator_at_a_time);
  RUN_TEST(test_switching_indicator_keeps_brake);
  RUN_TEST(test_indicator_ends_hazards);
  RUN_TEST(test_hazard_off_keeps_brake);
  RUN_TEST(test_backspace_and_overflow);
  RUN_TEST(test_typing_pauses_leds_until_enter);
  RUN_TEST(test_crlf_does_not_pause_leds);
  RUN_TEST(test_wake_newline_pauses_then_times_out);
  UNITY_END();
}

void loop() {}
