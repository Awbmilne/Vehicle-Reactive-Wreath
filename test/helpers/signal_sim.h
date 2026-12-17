// Shared by the decoder test suites: inputs are driven through the CLI overrides and the
// clock is synthetic (signalsUpdate takes `now`), so no wiring is needed.
#pragma once
#include <Arduino.h>
#include <unity.h>
#include "config.h"
#include "signals.h"

static const uint32_t T0 = 100000; // synthetic clock offset (away from 0)
static const int8_t X = -1;        // "don't care" in expectations

typedef void (*Scenario)(uint32_t t, bool &l, bool &r);

static bool flash(uint32_t t, uint32_t start) {
  return t >= start && ((t - start) / 350) % 2 == 0;
}

// Simulate the main loop every 2 ms from t up to `until` (inclusive).
static void runTo(Scenario s, uint32_t &t, uint32_t until) {
  for (; t <= until; t += 2) {
    bool l, r;
    s(t, l, r);
    signalsSetOverride(IN_LEFT, l ? OV_ON : OV_OFF);
    signalsSetOverride(IN_RIGHT, r ? OV_ON : OV_OFF);
    signalsUpdate(T0 + t);
  }
}

static void expectState(uint32_t t, int8_t indL, int8_t indR, int8_t brkL, int8_t brkR) {
  char msg[24];
  snprintf(msg, sizeof(msg), "at t=%lu", (unsigned long)t);
  if (indL != X) TEST_ASSERT_EQUAL_MESSAGE(indL, vehicle.indicating[SIDE_LEFT], msg);
  if (indR != X) TEST_ASSERT_EQUAL_MESSAGE(indR, vehicle.indicating[SIDE_RIGHT], msg);
  if (brkL != X) TEST_ASSERT_EQUAL_MESSAGE(brkL, vehicle.brake[SIDE_LEFT], msg);
  if (brkR != X) TEST_ASSERT_EQUAL_MESSAGE(brkR, vehicle.brake[SIDE_RIGHT], msg);
}

// Run the scenario and check the state at each checkpoint time.
struct Check { uint32_t t; int8_t indL, indR, brkL, brkR; };
static void play(Scenario s, const Check *checks, uint8_t n) {
  uint32_t t = 0;
  for (uint8_t i = 0; i < n; i++) {
    runTo(s, t, checks[i].t);
    expectState(checks[i].t, checks[i].indL, checks[i].indR, checks[i].brkL, checks[i].brkR);
  }
}
