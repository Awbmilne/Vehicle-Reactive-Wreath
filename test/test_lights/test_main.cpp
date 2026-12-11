// Rendering, startup animation and settings tests. The decoded vehicle state is
// set directly and the LED arrays are checked; nothing is sent to the strings
// (see test_led_output for that).

#include <Arduino.h>
#include <unity.h>
#include "config.h"
#include "lights.h"
#include "settings.h"
#include "signals.h"

static const uint32_t T0 = 100000;
static const uint32_t BOOT_TOTAL = BOOT_SPARKLE_MS + BOOT_HOLD_MS + BOOT_FADE_MS;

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

static void renderNormal() {
  lightsStartBoot(0);
  lightsRender(BOOT_TOTAL + 1000); // jump past the startup animation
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
  memset(&vehicle, 0, sizeof(vehicle));
}
void tearDown() {}

// ----------------------------------------------------------------------- rear ---

void test_rear_tail_lights_set_minimum() {
  vehicle.in[IN_DRL] = true;
  renderNormal();
  assertRange(rearLeds, 0, LED_COUNT, DEF_COLOR_REAR);
  vehicle.in[IN_DRL] = false;
  renderNormal();
  assertRange(rearLeds, 0, LED_COUNT, DEF_COLOR_REAR_OFF);
}

void test_rear_brake_both_sides() {
  vehicle.in[IN_LEFT] = vehicle.in[IN_RIGHT] = true;
  vehicle.brake[SIDE_LEFT] = vehicle.brake[SIDE_RIGHT] = true;
  renderNormal();
  assertRange(rearLeds, 0, LED_COUNT, DEF_COLOR_BRAKE);
}

void test_rear_indicator_beats_brake() {
  // Left flashing (currently off) while braking: left half drops to the tail level.
  vehicle.in[IN_DRL] = true;
  vehicle.indicating[SIDE_LEFT] = true;
  vehicle.in[IN_RIGHT] = true;
  vehicle.brake[SIDE_RIGHT] = true;
  renderNormal();
  assertRange(rearLeds, 0, LED_HALF, DEF_COLOR_REAR);
  assertRange(rearLeds, LED_HALF, LED_COUNT, DEF_COLOR_BRAKE);

  vehicle.in[IN_LEFT] = true; // flash on
  renderNormal();
  assertRange(rearLeds, 0, LED_HALF, DEF_COLOR_REAR_TURN);
}

void test_rear_hazards_use_front_indicator_colour() {
  vehicle.in[IN_DRL] = true;
  vehicle.indicating[SIDE_LEFT] = vehicle.indicating[SIDE_RIGHT] = true;
  vehicle.in[IN_LEFT] = vehicle.in[IN_RIGHT] = true; // flash on
  renderNormal();
  assertRange(rearLeds, 0, LED_COUNT, DEF_COLOR_FRONT_TURN);
  assertRange(frontLeds, 0, LED_COUNT, DEF_COLOR_FRONT_TURN);
  vehicle.in[IN_LEFT] = vehicle.in[IN_RIGHT] = false; // flash off: tail-light level
  renderNormal();
  assertRange(rearLeds, 0, LED_COUNT, DEF_COLOR_REAR);
}

void test_rear_reverse_beats_brake() {
  vehicle.in[IN_DRL] = true;
  vehicle.in[IN_REVERSE] = true;
  renderNormal();
  assertRange(rearLeds, 0, LED_COUNT, DEF_COLOR_REVERSE);

  vehicle.in[IN_LEFT] = vehicle.in[IN_RIGHT] = true;
  vehicle.brake[SIDE_LEFT] = vehicle.brake[SIDE_RIGHT] = true;
  renderNormal();
  assertRange(rearLeds, 0, LED_COUNT, DEF_COLOR_REVERSE);
}

// Reversing with an indicator: the flash still shows, and between flashes it drops to reverse.
void test_rear_indicator_flashes_through_reverse() {
  vehicle.in[IN_DRL] = true;
  vehicle.in[IN_REVERSE] = true;
  vehicle.indicating[SIDE_LEFT] = true;
  vehicle.in[IN_LEFT] = true; // flash on
  renderNormal();
  assertRange(rearLeds, 0, LED_HALF, DEF_COLOR_REAR_TURN);
  assertRange(rearLeds, LED_HALF, LED_COUNT, DEF_COLOR_REVERSE);
  vehicle.in[IN_LEFT] = false; // flash off
  renderNormal();
  assertRange(rearLeds, 0, LED_COUNT, DEF_COLOR_REVERSE);
}

void test_rear_hazards_flash_through_reverse() {
  vehicle.in[IN_DRL] = true;
  vehicle.in[IN_REVERSE] = true;
  vehicle.indicating[SIDE_LEFT] = vehicle.indicating[SIDE_RIGHT] = true;
  vehicle.in[IN_LEFT] = vehicle.in[IN_RIGHT] = true; // flash on
  renderNormal();
  assertRange(rearLeds, 0, LED_COUNT, DEF_COLOR_FRONT_TURN);
  vehicle.in[IN_LEFT] = vehicle.in[IN_RIGHT] = false; // flash off: reverse lights
  renderNormal();
  assertRange(rearLeds, 0, LED_COUNT, DEF_COLOR_REVERSE);
}

void test_rear_swap_moves_left_to_second_half() {
  settings.rearSwap = true;
  vehicle.in[IN_LEFT] = true;
  vehicle.indicating[SIDE_LEFT] = true;
  renderNormal();
  assertRange(rearLeds, 0, LED_HALF, DEF_COLOR_REAR_OFF);
  assertRange(rearLeds, LED_HALF, LED_COUNT, DEF_COLOR_REAR_TURN);
}

// ---------------------------------------------------------------------- front ---

void test_front_base_colours() {
  vehicle.in[IN_DRL] = true;
  renderNormal();
  assertRange(frontLeds, 0, LED_COUNT, DEF_COLOR_FRONT);
  vehicle.in[IN_DRL] = false;
  renderNormal();
  assertRange(frontLeds, 0, LED_COUNT, DEF_COLOR_FRONT_OFF);
}

void test_front_indicator_flashes_its_half_only() {
  vehicle.in[IN_DRL] = true;
  vehicle.in[IN_RIGHT] = true;
  vehicle.indicating[SIDE_RIGHT] = true;
  renderNormal();
  assertRange(frontLeds, 0, LED_HALF, DEF_COLOR_FRONT);
  assertRange(frontLeds, LED_HALF, LED_COUNT, DEF_COLOR_FRONT_TURN);

  vehicle.in[IN_RIGHT] = false; // flash off phase
  renderNormal();
  assertRange(frontLeds, LED_HALF, LED_COUNT, DEF_COLOR_FRONT);
}

void test_front_ignores_brake() {
  vehicle.in[IN_LEFT] = vehicle.in[IN_RIGHT] = true;
  vehicle.brake[SIDE_LEFT] = vehicle.brake[SIDE_RIGHT] = true;
  renderNormal();
  assertRange(frontLeds, 0, LED_COUNT, DEF_COLOR_FRONT_OFF);
}

void test_front_twinkle_is_faint_and_moves() {
  settings.twinkleDepth = DEF_TWINKLE_DEPTH;
  vehicle.in[IN_DRL] = true;
  renderNormal();
  const CRGB base = CRGB(DEF_COLOR_FRONT);
  // Faintest allowed: base scaled by (255 - depth)/255, with a little rounding slack.
  const uint8_t minRed = ((uint16_t)base.r * (255 - DEF_TWINKLE_DEPTH)) / 255 - 2;
  uint16_t dimmed = 0;
  for (uint32_t t = 0; t < 20000; t += 100) {
    lightsRender(T0 + t);
    for (uint8_t i = 0; i < LED_COUNT; i++) {
      TEST_ASSERT_TRUE(frontLeds[i].r <= base.r && frontLeds[i].g <= base.g && frontLeds[i].b <= base.b);
      TEST_ASSERT_GREATER_OR_EQUAL_UINT8(minRed, frontLeds[i].r);
      if (rgb(frontLeds[i]) != DEF_COLOR_FRONT) dimmed++;
    }
    assertHue(frontLeds, DEF_COLOR_FRONT);
  }
  // Some LEDs twinkle, but most of the wreath is steady at any moment.
  TEST_ASSERT_GREATER_THAN_UINT16(0, dimmed);
  TEST_ASSERT_LESS_THAN_UINT16(200UL * LED_COUNT / 2, dimmed);
}

// --------------------------------------------------------------------- startup ---

void test_boot_sparkles_build_up_then_fade_to_normal() {
  vehicle.in[IN_DRL] = true;
  lightsStartBoot(T0);
  uint8_t early = 0, late = 0;
  for (uint32_t t = 0; t <= 400; t += FRAME_MS) lightsRender(T0 + t);
  early = countLit(frontLeds) + countLit(rearLeds);
  for (uint32_t t = 400; t <= BOOT_SPARKLE_MS - 200; t += FRAME_MS) lightsRender(T0 + t);
  late = countLit(frontLeds) + countLit(rearLeds);
  TEST_ASSERT_TRUE(lightsBooting());
  TEST_ASSERT_LESS_THAN_UINT8(LED_COUNT / 2, early);   // a few sparkles
  TEST_ASSERT_GREATER_THAN_UINT8(early, late);         // many sparkles

  lightsRender(T0 + BOOT_SPARKLE_MS + BOOT_HOLD_MS / 2); // fully lit
  assertRange(frontLeds, 0, LED_COUNT, DEF_COLOR_BOOT);
  assertRange(rearLeds, 0, LED_COUNT, DEF_COLOR_BOOT);

  lightsRender(T0 + BOOT_SPARKLE_MS + BOOT_HOLD_MS + BOOT_FADE_MS / 2); // fading
  TEST_ASSERT_TRUE(lightsBooting());
  TEST_ASSERT_TRUE(rgb(rearLeds[0]) != DEF_COLOR_BOOT && rgb(rearLeds[0]) != DEF_COLOR_REAR);

  lightsRender(T0 + BOOT_TOTAL + FRAME_MS); // done
  TEST_ASSERT_FALSE(lightsBooting());
  assertRange(rearLeds, 0, LED_COUNT, DEF_COLOR_REAR);
}

void test_boot_sparkle_keeps_hue() {
  lightsStartBoot(T0);
  for (uint32_t t = 0; t < BOOT_SPARKLE_MS + BOOT_HOLD_MS; t += 3 * FRAME_MS) {
    lightsRender(T0 + t);
    assertHue(frontLeds, DEF_COLOR_BOOT);
    assertHue(rearLeds, DEF_COLOR_BOOT);
  }
}

// Warm white -> dim red must not pass through orange/pink: each LED is always either a
// dimmed boot colour or a dimmed target colour. The front (same hue) blends directly.
void test_boot_fade_keeps_hue() {
  vehicle.in[IN_DRL] = true;
  lightsStartBoot(T0);
  const uint32_t fadeStart = T0 + BOOT_SPARKLE_MS + BOOT_HOLD_MS;
  for (uint32_t t = 0; t < BOOT_FADE_MS; t += FRAME_MS) {
    hueAt = t;
    lightsRender(fadeStart + t);
    assertHue(frontLeds, DEF_COLOR_FRONT);
    assertHue(rearLeds, t < BOOT_FADE_MS / 2 ? DEF_COLOR_BOOT : DEF_COLOR_REAR);
    // The front never dips below its target on the way (same hue: a direct blend).
    TEST_ASSERT_GREATER_OR_EQUAL_UINT8(CRGB(DEF_COLOR_FRONT).r, frontLeds[0].r);
  }
}

void test_boot_skipped_by_brake_or_indicator() {
  lightsStartBoot(T0);
  lightsRender(T0 + 500);
  TEST_ASSERT_TRUE(lightsBooting());
  vehicle.in[IN_LEFT] = vehicle.in[IN_RIGHT] = true;
  vehicle.brake[SIDE_LEFT] = vehicle.brake[SIDE_RIGHT] = true;
  lightsRender(T0 + 520);
  TEST_ASSERT_FALSE(lightsBooting());
  assertRange(rearLeds, 0, LED_COUNT, DEF_COLOR_BRAKE);
}

// ------------------------------------------------------- maximum brightness ---

// c scaled by level/255, rounded: what each string's maximum brightness should produce.
static uint32_t scaled(uint32_t c, uint8_t level) {
  uint32_t out = 0;
  for (int8_t shift = 16; shift >= 0; shift -= 8) {
    out |= ((((c >> shift) & 0xFF) * level + 127) / 255) << shift;
  }
  return out;
}

// Every colour of a string, including the indicators and the startup animation, scales
// with that string's maximum; the other string is unaffected.
void test_max_brightness_scales_each_string() {
  settings.frontMax = 128;
  settings.rearMax = 64;
  vehicle.in[IN_DRL] = true;
  renderNormal();
  assertRange(frontLeds, 0, LED_COUNT, scaled(DEF_COLOR_FRONT, 128));
  assertRange(rearLeds, 0, LED_COUNT, scaled(DEF_COLOR_REAR, 64));

  vehicle.indicating[SIDE_LEFT] = vehicle.in[IN_LEFT] = true; // left flash on
  renderNormal();
  assertRange(frontLeds, 0, LED_HALF, scaled(DEF_COLOR_FRONT_TURN, 128));
  assertRange(rearLeds, 0, LED_HALF, scaled(DEF_COLOR_REAR_TURN, 64));

  memset(&vehicle, 0, sizeof(vehicle));
  lightsStartBoot(T0);
  lightsRender(T0 + BOOT_SPARKLE_MS + BOOT_HOLD_MS / 2); // fully lit
  assertRange(frontLeds, 0, LED_COUNT, scaled(DEF_COLOR_BOOT, 128));
  assertRange(rearLeds, 0, LED_COUNT, scaled(DEF_COLOR_BOOT, 64));

  settings.frontMax = 0; // off
  lightsRender(T0 + BOOT_SPARKLE_MS + BOOT_HOLD_MS / 2);
  assertRange(frontLeds, 0, LED_COUNT, 0);
}

// -------------------------------------------------------------------- settings ---

void test_settings_defaults_and_names() {
  TEST_ASSERT_EQUAL_HEX32(DEF_COLOR_FRONT_TURN, rgb(settings.color[C_FRONT_TURN]));
  TEST_ASSERT_EQUAL_HEX32(DEF_COLOR_BRAKE, rgb(settings.color[C_BRAKE]));
  TEST_ASSERT_EQUAL(DEF_FRONT_MAX, settings.frontMax);
  TEST_ASSERT_EQUAL(DEF_REAR_MAX, settings.rearMax);
  TEST_ASSERT_EQUAL(C_FRONT, colorFind("front"));
  TEST_ASSERT_EQUAL(C_FRONT_TURN, colorFind("front_turn"));
  TEST_ASSERT_EQUAL(C_BOOT, colorFind("boot"));
  TEST_ASSERT_EQUAL(-1, colorFind("purple"));
  TEST_ASSERT_EQUAL(-1, colorFind(NULL));
}

void setup() {
  delay(2000);
  UNITY_BEGIN();
  RUN_TEST(test_rear_tail_lights_set_minimum);
  RUN_TEST(test_rear_brake_both_sides);
  RUN_TEST(test_rear_indicator_beats_brake);
  RUN_TEST(test_rear_hazards_use_front_indicator_colour);
  RUN_TEST(test_rear_reverse_beats_brake);
  RUN_TEST(test_rear_indicator_flashes_through_reverse);
  RUN_TEST(test_rear_hazards_flash_through_reverse);
  RUN_TEST(test_rear_swap_moves_left_to_second_half);
  RUN_TEST(test_front_base_colours);
  RUN_TEST(test_front_indicator_flashes_its_half_only);
  RUN_TEST(test_front_ignores_brake);
  RUN_TEST(test_front_twinkle_is_faint_and_moves);
  RUN_TEST(test_boot_sparkles_build_up_then_fade_to_normal);
  RUN_TEST(test_boot_sparkle_keeps_hue);
  RUN_TEST(test_boot_fade_keeps_hue);
  RUN_TEST(test_boot_skipped_by_brake_or_indicator);
  RUN_TEST(test_max_brightness_scales_each_string);
  RUN_TEST(test_settings_defaults_and_names);
  UNITY_END();
}

void loop() {}
