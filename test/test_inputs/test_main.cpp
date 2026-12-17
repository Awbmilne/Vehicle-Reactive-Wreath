// Real input path tests: pins, pull-ups, the release filter and decoding of real
// signals on the pins, in real time.
//
// WIRING REQUIRED - four jumpers on the Nano, each driver next to its input:
//     D6 -> D5 (left)   D8 -> D7 (right)   D10 -> D9 (tail/DRL)   D12 -> D11 (reverse)
// (D3/D4 are the LED data pins and D13 has the on-board LED: keep jumpers off them.)
// A driver pin is only ever pulled LOW or left floating (never driven HIGH), just like
// an optocoupler, so this is safe with the optocouplers fitted too.

#include "../helpers/inputs_sim.h"

// ------------------------------------------------------------------- wiring ---

void test_each_jumper_drives_only_its_input() {
  static const uint8_t INPUT_PIN[IN_COUNT] = {LEFT_INPUT_PIN, RIGHT_INPUT_PIN, REVERSE_INPUT_PIN, DRL_INPUT_PIN};
  char msg[40];
  for (uint8_t i = 0; i < IN_COUNT; i++) {
    snprintf(msg, sizeof(msg), "D%u on with all jumpers released", INPUT_PIN[i]);
    TEST_ASSERT_FALSE_MESSAGE(vehicle.hw[i], msg);
  }
  for (uint8_t i = 0; i < IN_COUNT; i++) {
    energise(i);
    pump(3);
    for (uint8_t j = 0; j < IN_COUNT; j++) {
      // Fails on a missing jumper (i == j) or a crossed/shorted one (i != j)
      snprintf(msg, sizeof(msg), "D%u low: D%u reads %s", DRIVER[i], INPUT_PIN[j], vehicle.hw[j] ? "on" : "off");
      TEST_ASSERT_EQUAL_MESSAGE(i == j, vehicle.hw[j], msg);
    }
    release(i);
    pump(INPUT_RELEASE_MS + 5);
  }
}

// ------------------------------------------------------------------- filter ---

void test_input_on_immediately_off_after_release_delay() {
  energise(IN_DRL);
  signalsUpdate(millis());
  TEST_ASSERT_TRUE(vehicle.hw[IN_DRL]); // no debounce delay on switch-on

  release(IN_DRL);
  const uint32_t released = millis();
  while (vehicle.hw[IN_DRL] && millis() - released < 200) signalsUpdate(millis());
  const uint32_t offAfter = millis() - released;
  TEST_ASSERT_UINT32_WITHIN(3, INPUT_RELEASE_MS, offAfter);
}

// Some vehicles dim lamp circuits with PWM; the input must read steadily on.
static void pwmTest(uint16_t periodUs, uint16_t onUs) {
  bool everOn = false;
  uint8_t drops = 0;
  const uint32_t start = millis();
  while (millis() - start < 500) {
    (micros() % periodUs) < onUs ? energise(IN_DRL) : release(IN_DRL);
    signalsUpdate(millis());
    if (vehicle.hw[IN_DRL]) everOn = true;
    else if (everOn) drops++;
  }
  TEST_ASSERT_TRUE(everOn);
  TEST_ASSERT_EQUAL_UINT8(0, drops);
}
void test_pwm_200hz_20pct_reads_steady_on() { pwmTest(5000, 1000); }
void test_pwm_100hz_10pct_reads_steady_on() { pwmTest(10000, 1000); }

void setup() {
  delay(2000);
  releaseAll();
  signalsBegin();
  UNITY_BEGIN();
  RUN_TEST(test_each_jumper_drives_only_its_input);
  RUN_TEST(test_input_on_immediately_off_after_release_delay);
  RUN_TEST(test_pwm_200hz_20pct_reads_steady_on);
  RUN_TEST(test_pwm_100hz_10pct_reads_steady_on);
  UNITY_END();
  releaseAll();
}

void loop() {}
