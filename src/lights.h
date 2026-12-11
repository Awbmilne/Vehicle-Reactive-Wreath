#pragma once
#include <FastLED.h>
#include "config.h"

extern CRGB frontLeds[LED_COUNT];
extern CRGB rearLeds[LED_COUNT];

void lightsBegin();                 // set up both strings and start the startup animation
void lightsRender(uint32_t now);    // fill both LED arrays for this frame (does not call show)
void lightsStartBoot(uint32_t now); // (re)play the startup animation
bool lightsBooting();
