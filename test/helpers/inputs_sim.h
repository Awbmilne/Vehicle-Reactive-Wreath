// Shared by the real-input test suites (jumpers required, see test_inputs).
#pragma once
#include <Arduino.h>
#include <unity.h>
#include "config.h"
#include "lights.h"
#include "signals.h"

// Each input is jumpered to the pin above it (D5-D6, D7-D8, D9-D10, D11-D12),
// whichever input config.h puts on each pin.
static const uint8_t DRIVER[IN_COUNT] = {LEFT_INPUT_PIN + 1, RIGHT_INPUT_PIN + 1,
                                         REVERSE_INPUT_PIN + 1, DRL_INPUT_PIN + 1};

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
