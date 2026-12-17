// Jeep wreath controller
//
// Drives a front and a rear WS2811 wreath from the vehicle's 7-pin trailer plug.
//   The controller is always powered; the tail/DRL input means the vehicle is on.
//   front: bright warm white while the vehicle is on, each half flashes amber with its indicator
//   rear:  very dim red while on, bright red with brakes, each half flashes with its indicator
//   Vehicle off: everything dark, whatever the other inputs do.
// A sparkle startup animation plays when the vehicle comes on (skipped by any brake/indicator signal).
// A serial CLI (type `help`, 500000 baud) can simulate inputs and tune colours, and
// `emu on` streams frames to tools/wreath_emulator.py.
// QUIET_BUILD (env nano_quiet) leaves the serial port off entirely: no CLI, logging or
// emulator stream, so nothing but the inputs and the LEDs runs in the loop.

#include <Arduino.h>
#include <FastLED.h>
#include "cli.h"
#include "config.h"
#include "emulator.h"
#include "lights.h"
#include "settings.h"
#include "signals.h"

// Unity tests (test/) and the calibration build (calibrate.cpp) have their own setup() and loop()
#if !defined(PIO_UNIT_TESTING) && !defined(CALIBRATE_BUILD)

void setup() {
#ifndef QUIET_BUILD
  Serial.begin(SERIAL_BAUD);
#endif
  settingsReset();
  signalsBegin();
  random16_add_entropy(analogRead(A7)); // floating pin: different sparkles each start
  lightsBegin();
#ifndef QUIET_BUILD
  Serial.println(F("Jeep wreath controller ready - type 'help'"));
#endif
}

void loop() {
  const uint32_t now = millis();

  const bool changed = signalsUpdate(now);
#ifndef QUIET_BUILD
  if (changed && cliLogEnabled()) cliPrintSignals();
  cliPoll(now);
#endif

  // Redraw as soon as an input changes rather than waiting for the next frame tick.
  static uint32_t lastFrame;
  if (changed || now - lastFrame >= FRAME_MS) {
    lastFrame = now;
    lightsRender(now);
#ifdef QUIET_BUILD
    FastLED.show(); // brightness is already applied per string
#else
    if (!cliHoldLeds(now)) FastLED.show(); // brightness is already applied per string
#endif
  }

#ifndef QUIET_BUILD
  emuPoll(now);
#endif
}

#endif
