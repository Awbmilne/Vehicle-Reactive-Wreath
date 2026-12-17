// Shared by the lights test suites: the decoded vehicle state is set directly and the LED
// arrays are checked; nothing is sent to the strings.
#pragma once
#include <Arduino.h>
#include <unity.h>
#include "config.h"
#include "lights.h"
#include "settings.h"
#include "signals.h"

static const uint32_t T0 = 100000;
static const uint32_t BOOT_LIT = BOOT_SPARKLE_MS + BOOT_TWINKLE_MS + BOOT_GROW_MS; // fully lit from here
static const uint32_t BOOT_TOTAL = BOOT_LIT + BOOT_HOLD_MS + BOOT_FADE_MS;

static uint32_t rgb(const CRGB &c) { return ((uint32_t)c.r << 16) | ((uint32_t)c.g << 8) | c.b; }

// Strings cost RAM on AVR (Unity keeps them there), so failures report just the LED index;
// the failing line identifies which range was checked.
static void assertRange(const CRGB *leds, uint8_t from, uint8_t to, uint32_t expected) {
  char msg[8];
  for (uint8_t i = from; i < to; i++) {
    snprintf(msg, sizeof(msg), "LED %u", i);
    TEST_ASSERT_EQUAL_HEX32_MESSAGE(expected, rgb(leds[i]), msg);
  }
}

// True if c is a brighter/dimmer copy of `base` (each channel within 2 of the ratio).
static bool hueOf(const CRGB &c, uint32_t base) {
  const CRGB b(base);
  const uint8_t m = max(c.r, max(c.g, c.b)), bm = max(b.r, max(b.g, b.b));
  if (!m) return true; // black has no hue
  for (uint8_t ch = 0; ch < 3; ch++) {
    const int16_t expected = ((uint16_t)b.raw[ch] * m + bm / 2) / bm;
    if (abs((int16_t)c.raw[ch] - expected) > 2) return false;
  }
  return true;
}

static uint16_t hueAt; // ms into the animation phase, for failure messages
static void assertHue(const CRGB *leds, uint32_t base) {
  char msg[32];
  for (uint8_t i = 0; i < LED_COUNT; i++) {
    snprintf(msg, sizeof(msg), "%c%u t%u %02X%02X%02X", leds == frontLeds ? 'F' : 'R', i, hueAt,
             leds[i].r, leds[i].g, leds[i].b);
    TEST_ASSERT_TRUE_MESSAGE(hueOf(leds[i], base), msg);
  }
}

// The tests set the inputs; the shown flash follows them (the flasher fit is tested in test_signals).
static void renderNormal() {
  vehicle.flashOn[SIDE_LEFT] = vehicle.in[IN_LEFT];
  vehicle.flashOn[SIDE_RIGHT] = vehicle.in[IN_RIGHT];
  lightsRender(0);                 // a vehicle-on change would start the startup animation here...
  lightsRender(BOOT_TOTAL + 1000); // ...so jump past it
  TEST_ASSERT_FALSE(lightsBooting());
  lightsRender(T0);
}

static uint8_t countLit(const CRGB *leds) {
  uint8_t n = 0;
  for (uint8_t i = 0; i < LED_COUNT; i++) n += leds[i] ? 1 : 0;
  return n;
}

void setUp() {
  settingsReset();
  settings.twinkleDepth = 0; // exact colours unless a test wants twinkle
  settings.frontMax = settings.rearMax = 255; // full scale unless a test sets a maximum
  memset(&vehicle, 0, sizeof(vehicle));
  lightsRender(0); // vehicle off: settle the on/off edge left by the previous test
  vehicle.in[IN_DRL] = true; // vehicle on unless a test says otherwise
  lightsRender(0); // settle the switch-on edge so it doesn't restart a test's own animation
}

static void assertAllDark() {
  assertRange(frontLeds, 0, LED_COUNT, 0);
  assertRange(rearLeds, 0, LED_COUNT, 0);
}
void tearDown() {}

// The rear while reversing, LEDs from..to: the reverse colour, with REVERSE_END_LEDS at
// each end of the string (the bottom of the wreath) dimmed to REVERSE_END_LEVEL (same hue).
static void assertReverse(uint8_t from, uint8_t to) {
  char msg[16];
  for (uint8_t i = from; i < to; i++) {
    const CRGB &c = rearLeds[i];
    snprintf(msg, sizeof(msg), "R%u %02X%02X%02X", i, c.r, c.g, c.b);
    if (i < 15 || i >= LED_COUNT - 15) { // 30% of 100, written out to check the config
      TEST_ASSERT_TRUE_MESSAGE(hueOf(c, DEF_COLOR_REVERSE), msg);
      TEST_ASSERT_UINT8_WITHIN_MESSAGE(1, REVERSE_END_LEVEL, c.r, msg); // r is the brightest channel
    } else {
      TEST_ASSERT_EQUAL_HEX32_MESSAGE(DEF_COLOR_REVERSE, rgb(c), msg);
    }
  }
}

// c scaled by level/255, rounded: what each string's maximum brightness should produce.
static uint32_t scaled(uint32_t c, uint8_t level) {
  uint32_t out = 0;
  for (int8_t shift = 16; shift >= 0; shift -= 8) {
    out |= ((((c >> shift) & 0xFF) * level + 127) / 255) << shift;
  }
  return out;
}
