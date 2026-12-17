// Decoding real signals on the real pins, in real time. Same jumpers as test_inputs
// (D6 -> D5, D8 -> D7, D10 -> D9, D12 -> D11); split from it so each test program fits
// the Nano's RAM (Unity keeps its strings there).

#include "../helpers/inputs_sim.h"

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

// The brake does not skip the startup animation; an indicator does.
void test_real_indicator_skips_startup_animation_brake_does_not() {
  energise(IN_DRL); // vehicle on: the DRL edge starts the startup animation
  pump(5);
  lightsRender(millis());
  pump(200);
  lightsRender(millis());
  TEST_ASSERT_TRUE(lightsBooting());
  energise(IN_LEFT); // brake
  energise(IN_RIGHT);
  pump(300);
  lightsRender(millis());
  TEST_ASSERT_TRUE(lightsBooting());
  release(IN_LEFT);
  release(IN_RIGHT);
  pump(INPUT_RELEASE_MS + 100);
  flashFor(1 << IN_LEFT, 1 << IN_DRL, 200); // left indicator, vehicle still on
  lightsRender(millis());
  TEST_ASSERT_FALSE(lightsBooting());
}

void setup() {
  delay(2000);
  releaseAll();
  signalsBegin();
  UNITY_BEGIN();
  RUN_TEST(test_real_left_indicator);
  RUN_TEST(test_real_brake);
  RUN_TEST(test_real_right_indicator_while_braking);
  RUN_TEST(test_real_hazards);
  RUN_TEST(test_real_reverse_and_tail);
  RUN_TEST(test_real_indicator_skips_startup_animation_brake_does_not);
  UNITY_END();
}

void loop() {}
