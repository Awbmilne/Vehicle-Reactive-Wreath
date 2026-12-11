#pragma once
#include <Arduino.h>

// Streams the LED frames over serial for tools/wreath_emulator.py.
// Text lines, so CLI output can share the port:
//   #S <l> <r> <rev> <drl> <ind_l> <ind_r> <brk_l> <brk_r> <front_max> <rear_max> <booting> <front_swap> <rear_swap> <leds_paused>
//   #F <RRGGBB x LED_COUNT>   front wreath, LED 0 first, as sent to the LEDs (maximum brightness applied)
//   #R <RRGGBB x LED_COUNT>   rear wreath
// Writing is non-blocking: each loop sends only what fits in the TX buffer.

void emuSetEnabled(bool on);
bool emuEnabled();
void emuPoll(uint32_t now);
void emuFinishLine(); // complete a part-sent frame line; call before printing anything else
