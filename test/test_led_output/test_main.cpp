// Real LED output. Kept in its own small suite: FastLED.show() needs stack, and
// every Unity string costs RAM on the ATmega328.
//
// If the wreaths are connected they briefly light up (front warm white, rear dim red)
// and are switched off at the end.

#include <Arduino.h>
#include <unity.h>
#include "config.h"
#include "lights.h"
#include "settings.h"
#include "signals.h"

void setUp() {}
void tearDown() {}

static uint32_t msPer20Shows() {
  FastLED.show(); // first show may include setup
  const uint32_t ms0 = millis();
  for (uint8_t i = 0; i < 20; i++) FastLED.show();
  return millis() - ms0;
}

// Two 100-LED WS2811 strings take ~3 ms each to send (30 us per LED). FastLED blocks
// interrupts meanwhile and must correct millis(), which the flash-timing decoder
// relies on: if it did not, millis() would barely advance here.
void test_show_time_and_millis_correction() {
  vehicle.in[IN_DRL] = true;
  lightsStartBoot(0);
  lightsRender(100000); // past the startup animation: normal look
  const uint32_t ms = msPer20Shows(); // 20 shows: ms / 2 = tenths of a ms per show
  char msg[24];
  snprintf(msg, sizeof(msg), "%lu.%lu ms/show", ms / 20, (ms * 10 / 20) % 10);
  TEST_ASSERT_GREATER_OR_EQUAL_UINT32_MESSAGE(20 * 5, ms, msg);  // >= 5 ms: two strings sent, clock kept
  TEST_ASSERT_LESS_OR_EQUAL_UINT32_MESSAGE(20 * 9, ms, msg);     // <= 9 ms: fits well in a 20 ms frame
}

// A full main-loop frame (render + show) must fit in FRAME_MS so the refresh rate holds.
void test_frame_fits_budget() {
  settings.twinkleDepth = DEF_TWINKLE_DEPTH; // the noise twinkle is the costliest render
  const uint32_t ms0 = millis();
  for (uint8_t i = 0; i < 20; i++) {
    lightsRender(100000 + i * FRAME_MS);
    FastLED.show();
  }
  const uint32_t ms = millis() - ms0;
  char msg[24];
  snprintf(msg, sizeof(msg), "%lu ms/frame", ms / 20);
  TEST_ASSERT_LESS_THAN_UINT32_MESSAGE(20 * FRAME_MS, ms, msg);
}

void setup() {
  delay(2000);
  settingsReset();
  lightsBegin();
  UNITY_BEGIN();
  RUN_TEST(test_show_time_and_millis_correction);
  RUN_TEST(test_frame_fits_budget);
  UNITY_END();
  FastLED.clear(true);
}

void loop() {}
