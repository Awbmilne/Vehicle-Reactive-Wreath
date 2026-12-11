// Jeep wreath controller
//
// Drives a front and a rear WS2811 wreath from the vehicle's 7-pin trailer plug.
//   front: warm white with a faint twinkle, each half flashes amber with its indicator
//   rear:  dim red with tail lights, bright red with brakes, each half flashes with its indicator
// A sparkle startup animation plays at power-up (skipped by any brake/indicator signal).
// A serial CLI (type `help`, 500000 baud) can simulate inputs and tune colours, and
// `emu on` streams frames to tools/wreath_emulator.py.

#include <Arduino.h>
#include <FastLED.h>
#include "cli.h"
#include "config.h"
#include "emulator.h"
#include "lights.h"
#include "settings.h"
#include "signals.h"

#ifndef PIO_UNIT_TESTING // Unity tests (test/) provide their own setup() and loop()

void setup() {
  Serial.begin(SERIAL_BAUD);
  settingsReset();
  signalsBegin();
  random16_add_entropy(analogRead(A7)); // floating pin: different sparkles each start
  lightsBegin();
  Serial.println(F("Jeep wreath controller ready - type 'help'"));
}

void loop() {
  const uint32_t now = millis();

  if (signalsUpdate(now) && cliLogEnabled()) cliPrintSignals();
  cliPoll(now);

  static uint32_t lastFrame;
  if (now - lastFrame >= FRAME_MS) {
    lastFrame = now;
    lightsRender(now);
    if (!cliHoldLeds(now)) {
      FastLED.setBrightness(settings.brightness);
      FastLED.show();
    }
  }

  emuPoll(now);
}

#endif
