// Rendering, startup animation and settings tests. The decoded vehicle state is
// set directly and the LED arrays are checked; nothing is sent to the strings
// (see test_led_output for that).

#include "../helpers/lights_sim.h"

// ----------------------------------------------------------------------- rear ---

void test_rear_tail_lights_set_minimum() {
  vehicle.in[IN_DRL] = true;
  renderNormal();
  assertRange(rearLeds, 0, LED_COUNT, DEF_COLOR_REAR);
  vehicle.in[IN_DRL] = false;
  renderNormal();
  assertRange(rearLeds, 0, LED_COUNT, 0);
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
  assertReverse(0, LED_COUNT);

  vehicle.in[IN_LEFT] = vehicle.in[IN_RIGHT] = true;
  vehicle.brake[SIDE_LEFT] = vehicle.brake[SIDE_RIGHT] = true;
  renderNormal();
  assertReverse(0, LED_COUNT);
}

// Reversing with an indicator: the flash still shows, and between flashes it drops to reverse.
void test_rear_indicator_flashes_through_reverse() {
  vehicle.in[IN_DRL] = true;
  vehicle.in[IN_REVERSE] = true;
  vehicle.indicating[SIDE_LEFT] = true;
  vehicle.in[IN_LEFT] = true; // flash on
  renderNormal();
  assertRange(rearLeds, 0, LED_HALF, DEF_COLOR_REAR_TURN); // the flash is not dimmed
  assertReverse(LED_HALF, LED_COUNT);
  vehicle.in[IN_LEFT] = false; // flash off
  renderNormal();
  assertReverse(0, LED_COUNT);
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
  assertReverse(0, LED_COUNT);
}

void test_rear_swap_moves_left_to_second_half() {
  settings.rearSwap = true;
  vehicle.in[IN_LEFT] = true;
  vehicle.indicating[SIDE_LEFT] = true;
  renderNormal();
  assertRange(rearLeds, 0, LED_HALF, DEF_COLOR_REAR);
  assertRange(rearLeds, LED_HALF, LED_COUNT, DEF_COLOR_REAR_TURN);
}

// ---------------------------------------------------------------------- front ---

void test_front_base_colours() {
  vehicle.in[IN_DRL] = true;
  renderNormal();
  assertRange(frontLeds, 0, LED_COUNT, DEF_COLOR_FRONT);
  vehicle.in[IN_DRL] = false;
  renderNormal();
  assertRange(frontLeds, 0, LED_COUNT, 0);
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
  assertRange(frontLeds, 0, LED_COUNT, DEF_COLOR_FRONT);
}

void test_front_twinkle_is_faint_and_moves() {
  const uint8_t depth = 60; // fixed: the configured default may be 0 (twinkle off)
  settings.twinkleDepth = depth;
  vehicle.in[IN_DRL] = true;
  renderNormal();
  const CRGB base = CRGB(DEF_COLOR_FRONT);
  // Faintest allowed: base scaled by (255 - depth)/255, with a little rounding slack.
  const uint8_t minRed = ((uint16_t)base.r * (255 - depth)) / 255 - 2;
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

// ------------------------------------------------------------ vehicle on/off ---

// The tail/DRL input means "vehicle on" (the 12 V feed is permanent): switching on plays
// the startup animation, then front bright warm white and rear very dim red; switching
// off makes both dark at once.
void test_vehicle_on_off() {
  vehicle.in[IN_DRL] = false;
  renderNormal(); // vehicle off
  assertAllDark();
  TEST_ASSERT_FALSE(lightsBooting());

  vehicle.in[IN_DRL] = true; // vehicle on
  lightsRender(T0);
  TEST_ASSERT_TRUE(lightsBooting());
  lightsRender(T0 + BOOT_TOTAL + FRAME_MS);
  TEST_ASSERT_FALSE(lightsBooting());
  assertRange(frontLeds, 0, LED_COUNT, DEF_COLOR_FRONT);
  assertRange(rearLeds, 0, LED_COUNT, DEF_COLOR_REAR);

  vehicle.in[IN_DRL] = false; // off again, even mid-animation
  lightsStartBoot(T0 + 20000);
  lightsRender(T0 + 20500);
  TEST_ASSERT_FALSE(lightsBooting());
  assertAllDark();
}

// With the vehicle off nothing lights: not hazards (e.g. the lock flash), brakes, an
// indicator, reverse or a requested startup animation, alone or together.
void test_nothing_lights_with_vehicle_off() {
  vehicle.in[IN_DRL] = false;
  lightsRender(T0);
  vehicle.indicating[SIDE_LEFT] = vehicle.indicating[SIDE_RIGHT] = true; // hazards
  vehicle.in[IN_LEFT] = vehicle.in[IN_RIGHT] = true;
  lightsRender(T0 + 10);
  assertAllDark();
  vehicle.indicating[SIDE_RIGHT] = false; // left indicator + brake
  vehicle.brake[SIDE_RIGHT] = true;
  lightsRender(T0 + 20);
  assertAllDark();
  vehicle.indicating[SIDE_LEFT] = false; // brake only
  vehicle.brake[SIDE_LEFT] = true;
  lightsRender(T0 + 30);
  assertAllDark();
  vehicle.in[IN_REVERSE] = true; // reverse
  lightsRender(T0 + 40);
  assertAllDark();
  lightsStartBoot(T0 + 50); // `boot` command
  for (uint32_t t = 50; t < BOOT_TOTAL; t += 250) {
    lightsRender(T0 + t);
    TEST_ASSERT_FALSE(lightsBooting());
    assertAllDark();
  }
}

// Switching the vehicle off mid-signal goes dark on the very next frame.
void test_vehicle_off_goes_dark_immediately() {
  vehicle.in[IN_LEFT] = vehicle.in[IN_RIGHT] = true;
  vehicle.brake[SIDE_LEFT] = vehicle.brake[SIDE_RIGHT] = true;
  renderNormal();
  assertRange(rearLeds, 0, LED_COUNT, DEF_COLOR_BRAKE);
  vehicle.in[IN_DRL] = false;
  lightsRender(T0 + 1);
  assertAllDark();
}

// ------------------------------------------------------------- assembly aid ---

// Left half red, right half green on both strings, after swap, at each string's maximum,
// even with the vehicle off; switching it off goes back to normal.
void test_halves_assembly_aid() {
  vehicle.in[IN_DRL] = false; // vehicle off
  vehicle.in[IN_LEFT] = vehicle.in[IN_RIGHT] = true;
  settings.rearSwap = true;
  settings.frontMax = 128;
  lightsSetHalves(true);
  lightsRender(T0);
  assertRange(frontLeds, 0, LED_HALF, scaled(0xFF0000, 128));
  assertRange(frontLeds, LED_HALF, LED_COUNT, scaled(0x00FF00, 128));
  assertRange(rearLeds, 0, LED_HALF, 0x00FF00);       // swapped: LEDs 0-49 are the right side
  assertRange(rearLeds, LED_HALF, LED_COUNT, 0xFF0000);
  lightsSetHalves(false);
  lightsRender(T0 + 20);
  assertAllDark();
}

// -------------------------------------------------------------------- settings ---

void test_settings_defaults_and_names() {
  settingsReset(); // setUp() overrides some defaults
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
  RUN_TEST(test_vehicle_on_off);
  RUN_TEST(test_nothing_lights_with_vehicle_off);
  RUN_TEST(test_vehicle_off_goes_dark_immediately);
  RUN_TEST(test_halves_assembly_aid);
  RUN_TEST(test_settings_defaults_and_names);
  UNITY_END();
}

void loop() {}
