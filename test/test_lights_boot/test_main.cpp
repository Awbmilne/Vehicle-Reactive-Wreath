// Startup animation and per-string maximum brightness. Split from test_lights so each
// test program fits the Nano's RAM (Unity keeps its strings there).

#include "../helpers/lights_sim.h"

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

  lightsRender(T0 + BOOT_LIT + BOOT_HOLD_MS / 2); // fully lit
  assertRange(frontLeds, 0, LED_COUNT, DEF_COLOR_BOOT);
  assertRange(rearLeds, 0, LED_COUNT, DEF_COLOR_BOOT);

  lightsRender(T0 + BOOT_LIT + BOOT_HOLD_MS + BOOT_FADE_MS / 2); // fading
  TEST_ASSERT_TRUE(lightsBooting());
  TEST_ASSERT_TRUE(rgb(rearLeds[0]) != DEF_COLOR_BOOT && rgb(rearLeds[0]) != DEF_COLOR_REAR);

  lightsRender(T0 + BOOT_TOTAL + FRAME_MS); // done
  TEST_ASSERT_FALSE(lightsBooting());
  assertRange(rearLeds, 0, LED_COUNT, DEF_COLOR_REAR);
}

void test_boot_sparkle_keeps_hue() {
  lightsStartBoot(T0);
  for (uint32_t t = 0; t < BOOT_LIT + BOOT_HOLD_MS; t += 3 * FRAME_MS) {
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
  const uint32_t fadeStart = T0 + BOOT_LIT + BOOT_HOLD_MS;
  for (uint32_t t = 0; t < BOOT_FADE_MS; t += FRAME_MS) {
    hueAt = t;
    lightsRender(fadeStart + t);
    assertHue(frontLeds, DEF_COLOR_FRONT);
    assertHue(rearLeds, t < BOOT_FADE_MS / 2 ? DEF_COLOR_BOOT : DEF_COLOR_REAR);
    // The front never dips below its target on the way (same hue: a direct blend).
    TEST_ASSERT_GREATER_OR_EQUAL_UINT8(CRGB(DEF_COLOR_FRONT).r, frontLeds[0].r);
  }
}

// After the build-up every LED sits at BOOT_TWINKLE_LEVEL (75%) or above, with some
// twinkling up towards full, for BOOT_TWINKLE_MS; then it grows to fully lit.
void test_boot_twinkles_at_75_percent_then_grows() {
  lightsStartBoot(T0);
  const CRGB floor = scaled(DEF_COLOR_BOOT, BOOT_TWINKLE_LEVEL);
  uint16_t aboveFloor = 0;
  for (uint32_t t = BOOT_SPARKLE_MS; t < BOOT_SPARKLE_MS + BOOT_TWINKLE_MS; t += FRAME_MS) {
    lightsRender(T0 + t);
    TEST_ASSERT_TRUE(lightsBooting());
    for (uint8_t i = 0; i < LED_COUNT; i++) {
      TEST_ASSERT_GREATER_OR_EQUAL_UINT8(floor.r, frontLeds[i].r);
      TEST_ASSERT_GREATER_OR_EQUAL_UINT8(floor.r, rearLeds[i].r);
      aboveFloor += frontLeds[i].r > floor.r + 4;
    }
  }
  TEST_ASSERT_GREATER_THAN_UINT16(100, aboveFloor);    // it twinkles
  lightsRender(T0 + BOOT_SPARKLE_MS + BOOT_TWINKLE_MS - FRAME_MS);
  const uint8_t before = countLit(frontLeds);
  lightsRender(T0 + BOOT_SPARKLE_MS + BOOT_TWINKLE_MS + BOOT_GROW_MS / 2); // growing
  TEST_ASSERT_EQUAL_UINT8(LED_COUNT, before);
  for (uint8_t i = 0; i < LED_COUNT; i++) TEST_ASSERT_GREATER_THAN_UINT8(floor.r + 10, frontLeds[i].r);
  lightsRender(T0 + BOOT_LIT); // fully lit
  assertRange(frontLeds, 0, LED_COUNT, DEF_COLOR_BOOT);
}

// The brake does not skip the animation (it shows once the animation ends)...
void test_boot_not_skipped_by_brake() {
  lightsStartBoot(T0);
  lightsRender(T0 + 500);
  vehicle.in[IN_LEFT] = vehicle.in[IN_RIGHT] = true;
  vehicle.brake[SIDE_LEFT] = vehicle.brake[SIDE_RIGHT] = true;
  lightsRender(T0 + 520);
  TEST_ASSERT_TRUE(lightsBooting());
  lightsRender(T0 + BOOT_TOTAL + FRAME_MS);
  TEST_ASSERT_FALSE(lightsBooting());
  assertRange(rearLeds, 0, LED_COUNT, DEF_COLOR_BRAKE);
}

// ...an indicator (or recognised hazards) does.
void test_boot_skipped_by_indicator() {
  lightsStartBoot(T0);
  lightsRender(T0 + 500);
  TEST_ASSERT_TRUE(lightsBooting());
  vehicle.in[IN_LEFT] = vehicle.indicating[SIDE_LEFT] = vehicle.flashOn[SIDE_LEFT] = true;
  lightsRender(T0 + 520);
  TEST_ASSERT_FALSE(lightsBooting());
  assertRange(rearLeds, 0, LED_HALF, DEF_COLOR_REAR_TURN);
}

// ------------------------------------------------------- maximum brightness ---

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

  vehicle.indicating[SIDE_LEFT] = vehicle.in[IN_LEFT] = false;
  lightsStartBoot(T0);
  lightsRender(T0 + BOOT_LIT + BOOT_HOLD_MS / 2); // fully lit
  assertRange(frontLeds, 0, LED_COUNT, scaled(DEF_COLOR_BOOT, 128));
  assertRange(rearLeds, 0, LED_COUNT, scaled(DEF_COLOR_BOOT, 64));

  settings.frontMax = 0; // off
  lightsRender(T0 + BOOT_LIT + BOOT_HOLD_MS / 2);
  assertRange(frontLeds, 0, LED_COUNT, 0);
}

// At a low maximum the warm white has only a few steps per channel (about 20, 10, 3);
// twinkling LEDs must still keep the steady LEDs' hue, never drifting yellow or red.
void test_twinkle_keeps_hue_at_low_maximum() {
  settings.twinkleDepth = 100;
  settings.frontMax = 50;
  vehicle.in[IN_DRL] = true;
  renderNormal();
  const CRGB ref(scaled(DEF_COLOR_FRONT, 50)); // what the steady LEDs show
  const uint16_t mr = max(ref.r, max(ref.g, ref.b));
  uint16_t dimmed = 0;
  char msg[24];
  for (uint32_t t = 0; t < 20000; t += 100) {
    lightsRender(T0 + t);
    for (uint8_t i = 0; i < LED_COUNT; i++) {
      const CRGB c = frontLeds[i];
      const uint16_t mc = max(c.r, max(c.g, c.b));
      if (rgb(c) == rgb(ref) || !mc) continue;
      dimmed++;
      for (uint8_t ch = 0; ch < 3; ch++) {
        // |c/mc - ref/mr| <= 1/20 of the brightest channel
        const int32_t d = (int32_t)c.raw[ch] * mr - (int32_t)ref.raw[ch] * mc;
        snprintf(msg, sizeof(msg), "%02X%02X%02X t%lu", c.r, c.g, c.b, (unsigned long)t);
        TEST_ASSERT_TRUE_MESSAGE(20 * labs(d) <= (int32_t)mc * mr, msg);
      }
    }
  }
  TEST_ASSERT_GREATER_THAN_UINT16(0, dimmed);
}

void setup() {
  delay(2000);
  UNITY_BEGIN();
  RUN_TEST(test_boot_sparkles_build_up_then_fade_to_normal);
  RUN_TEST(test_boot_sparkle_keeps_hue);
  RUN_TEST(test_boot_fade_keeps_hue);
  RUN_TEST(test_boot_twinkles_at_75_percent_then_grows);
  RUN_TEST(test_boot_not_skipped_by_brake);
  RUN_TEST(test_boot_skipped_by_indicator);
  RUN_TEST(test_max_brightness_scales_each_string);
  RUN_TEST(test_twinkle_keeps_hue_at_low_maximum);
  UNITY_END();
}

void loop() {}
