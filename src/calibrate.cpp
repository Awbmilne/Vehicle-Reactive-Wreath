// LED colour-order calibration (build with: pio run -e nano_calibrate -t upload).
// Based on FastLED's RGBCalibrate example.
//
// Both strings are driven as plain RGB and show 1 red, 2 green, 3 blue on their first
// six LEDs. If the order is RGB, that is what you see. Otherwise the number of LEDs of
// each colour gives its position: e.g. 1 blue, 2 red, 3 green means BRG. Put the result
// in LED_COLOR_ORDER in config.h and flash the normal firmware again.

#ifdef CALIBRATE_BUILD

#include <Arduino.h>
#include <FastLED.h>
#include "config.h"

static CRGB leds[LED_COUNT];

void setup() {
  delay(2000); // time to reflash if something is badly wired
  Serial.begin(SERIAL_BAUD);
  // Both strings share one buffer: they show the same pattern.
  FastLED.addLeds<WS2811, FRONT_LED_PIN, RGB>(leds, LED_COUNT);
  FastLED.addLeds<WS2811, REAR_LED_PIN, RGB>(leds, LED_COUNT);
  Serial.println(F("Calibration: the first 6 LEDs should be 1 red, 2 green, 3 blue."));
  Serial.println(F("Count each colour: 1 = first letter, 2 = second, 3 = third of LED_COLOR_ORDER."));
}

void loop() {
  leds[0] = CRGB(255, 0, 0);
  leds[1] = CRGB(0, 255, 0);
  leds[2] = CRGB(0, 255, 0);
  leds[3] = CRGB(0, 0, 255);
  leds[4] = CRGB(0, 0, 255);
  leds[5] = CRGB(0, 0, 255);
  FastLED.show(); // the rest of each string stays off
  delay(1000);
}

#endif
