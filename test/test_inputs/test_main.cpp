// Real input path tests: pins, pull-ups, the release filter and decoding of real
// signals on the pins, in real time.
//
// WIRING REQUIRED - four jumpers on the Nano:
//     D6 -> D2 (left)   D7 -> D3 (right)   D8 -> D4 (reverse)   D9 -> D5 (tail/DRL)
// A driver pin is only ever pulled LOW or left floating (never driven HIGH), just like
// an optocoupler, so this is safe with the optocouplers fitted too.

#include <Arduino.h>
#include <unity.h>
#include "config.h"
#include "lights.h"
#include "signals.h"

static const uint8_t DRIVER[IN_COUNT] = {6, 7, 8, 9}; // jumpered to LEFT, RIGHT, REVERSE, DRL inputs

static void energise(uint8_t i) {
  digitalWrite(DRIVER[i], LOW); // no pull-up while an input; LOW once an output
  pinMode(DRIVER[i], OUTPUT);
}
static void release(uint8_t i) { pinMode(DRIVER[i], INPUT); }
static void releaseAll() {
  for (uint8_t i = 0; i < IN_COUNT; i++) release(i);
}

// Run the input side of the main loop for `ms` of real time.
static void pump(uint32_t ms) {
  const uint32_t start = millis();
  while (millis() - start < ms) signalsUpdate(millis());
}

// Flash the given inputs (bitmask of 1 << IN_x) 350 ms on / 350 ms off for `ms`,
// optionally holding others steadily on.
static void flashFor(uint8_t flashMask, uint8_t steadyMask, uint32_t ms) {
  const uint32_t start = millis();
  while (millis() - start < ms) {
    const bool on = ((millis() - start) / 350) % 2 == 0;
    for (uint8_t i = 0; i < IN_COUNT; i++) {
      const bool energised = (steadyMask & (1 << i)) || ((flashMask & (1 << i)) && on);
      energised ? energise(i) : release(i);
    }
    signalsUpdate(millis());
  }
}

void setUp() {
  releaseAll();
  delay(INPUT_RELEASE_MS + 10);
  signalsReset();
  pump(5);
}
void tearDown() { releaseAll(); }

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

// ------------------------------------------------------ decoding, real pins ---

void test_real_left_indicator() {
  flashFor(1 << IN_LEFT, 0, 1600);
  TEST_ASSERT_TRUE(vehicle.indicating[SIDE_LEFT]);
  TEST_ASSERT_FALSE(vehicle.indicating[SIDE_RIGHT]);
  TEST_ASSERT_FALSE(vehicle.brake[SIDE_LEFT]);
  TEST_ASSERT_FALSE(vehicle.brake[SIDE_RIGHT]);
}

void test_real_brake() {
  energise(IN_LEFT);
  energise(IN_RIGHT);
  pump(300);
  TEST_ASSERT_TRUE(vehicle.brake[SIDE_LEFT]);
  TEST_ASSERT_TRUE(vehicle.brake[SIDE_RIGHT]);
  TEST_ASSERT_FALSE(vehicle.indicating[SIDE_LEFT]);
  TEST_ASSERT_FALSE(vehicle.indicating[SIDE_RIGHT]);
}

void test_real_right_indicator_while_braking() {
  flashFor(1 << IN_RIGHT, 1 << IN_LEFT, 1600);
  TEST_ASSERT_TRUE(vehicle.brake[SIDE_LEFT]);
  TEST_ASSERT_TRUE(vehicle.indicating[SIDE_RIGHT]);
  TEST_ASSERT_FALSE(vehicle.brake[SIDE_RIGHT]);
}

void test_real_hazards() {
  flashFor((1 << IN_LEFT) | (1 << IN_RIGHT), 0, 2500);
  TEST_ASSERT_TRUE(vehicle.indicating[SIDE_LEFT]);
  TEST_ASSERT_TRUE(vehicle.indicating[SIDE_RIGHT]);
}

void test_real_reverse_and_tail() {
  energise(IN_REVERSE);
  energise(IN_DRL);
  pump(5);
  TEST_ASSERT_TRUE(vehicle.in[IN_REVERSE]);
  TEST_ASSERT_TRUE(vehicle.in[IN_DRL]);
  signalsSetOverride(IN_DRL, OV_OFF); // CLI override beats the real input
  pump(5);
  TEST_ASSERT_FALSE(vehicle.in[IN_DRL]);
  TEST_ASSERT_TRUE(vehicle.hw[IN_DRL]);
}

void test_real_brake_skips_startup_animation() {
  lightsStartBoot(millis());
  pump(200);
  lightsRender(millis());
  TEST_ASSERT_TRUE(lightsBooting());
  energise(IN_LEFT);
  energise(IN_RIGHT);
  pump(5);
  lightsRender(millis());
  TEST_ASSERT_FALSE(lightsBooting());
}

void setup() {
  delay(2000);
  releaseAll();
  signalsBegin();
  UNITY_BEGIN();
  RUN_TEST(test_each_jumper_drives_only_its_input);
  RUN_TEST(test_input_on_immediately_off_after_release_delay);
  RUN_TEST(test_pwm_200hz_20pct_reads_steady_on);
  RUN_TEST(test_pwm_100hz_10pct_reads_steady_on);
  RUN_TEST(test_real_left_indicator);
  RUN_TEST(test_real_brake);
  RUN_TEST(test_real_right_indicator_while_braking);
  RUN_TEST(test_real_hazards);
  RUN_TEST(test_real_reverse_and_tail);
  RUN_TEST(test_real_brake_skips_startup_animation);
  UNITY_END();
  releaseAll();
}

void loop() {}
