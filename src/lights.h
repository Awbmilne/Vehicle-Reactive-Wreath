#pragma once
#include <FastLED.h>
#include "config.h"

extern CRGB frontLeds[LED_COUNT];
extern CRGB rearLeds[LED_COUNT];

void lightsBegin();                 // set up both strings and start the startup animation
void lightsRender(uint32_t now);    // fill both LED arrays for this frame, each scaled by its
                                    // string's maximum brightness (does not call show)
void lightsStartBoot(uint32_t now); // (re)play the startup animation
bool lightsBooting();
// Assembly aid: each string's left half red, right half green (after `swap`), whatever the
// inputs, even with the vehicle off. Off at power-up.
void lightsSetHalves(bool on);
bool lightsHalves();
