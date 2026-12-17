// CLI line editing and the LED pause while typing. Split from test_cli so each test
// program fits the Nano's RAM (Unity keeps its strings there).

#include "../helpers/cli_sim.h"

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
  RUN_TEST(test_backspace_and_overflow);
  RUN_TEST(test_typing_pauses_leds_until_enter);
  RUN_TEST(test_crlf_does_not_pause_leds);
  RUN_TEST(test_wake_newline_pauses_then_times_out);
  UNITY_END();
}

void loop() {}
