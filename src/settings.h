#pragma once
#include <FastLED.h>

// Runtime-tweakable look. Defaults come from config.h; the CLI edits these live.
enum ColorId : uint8_t {
  C_FRONT,      // front base, tail lights on
  C_FRONT_OFF,  // front base, tail lights off
  C_FRONT_TURN, // front indicator
  C_REAR,       // rear base, tail lights on
  C_REAR_OFF,   // rear base, tail lights off
  C_BRAKE,      // rear brake
  C_REAR_TURN,  // rear indicator
  C_REVERSE,    // rear while reversing
  C_BOOT,       // startup sparkle
  C_COUNT
};

struct Settings {
  CRGB color[C_COUNT];
  uint8_t frontMax;  // front string maximum brightness: every front colour is scaled by frontMax/255
  uint8_t rearMax;   // rear string maximum brightness
  uint8_t twinkleDepth;
  uint8_t twinkleSpeed;
  bool frontSwap;
  bool rearSwap;
};

extern Settings settings;

void settingsReset();
int8_t colorFind(const char *name);                   // -1 if unknown
uint8_t colorPrintName(uint8_t id, bool asDefine);    // prints "front_turn" or "DEF_COLOR_FRONT_TURN"; returns length
const __FlashStringHelper *colorDescription(uint8_t id);
