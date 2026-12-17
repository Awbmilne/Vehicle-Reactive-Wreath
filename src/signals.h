#pragma once
#include <Arduino.h>

// Reads the trailer plug inputs and decodes the combined stop/turn circuits
// into separate indicator and brake states.
//
// A 7-pin plug has no dedicated brake wire: each side's stop/turn circuit is lit
// steadily for brake and flashes for the indicator. Decoding rules:
//  - A side that changes on its own (the other side does not change with it)
//    is indicating, unless the other side is already indicating, in which case
//    the change is a brake press/release.
//  - A side whose edges fit the vehicle's flasher is indicating, even if the other side
//    flashes with it (hazards), from flash FLASH_HAZARD_LOCK. The trailer outputs copy the
//    flasher only every ~100 ms, so each edge arrives 0-FLASH_LAG_MS late: the fit is a line
//    (period near FLASH_PERIOD_MS, on time FLASH_ON_MS) that every edge must lie on or up to
//    the lag after. Rising and falling edges both count. An edge off the line, or one that
//    is overdue, ends it at once.
//  - The flash is shown from the fit, on time with the vehicle's own lamps, once it is
//    known (hazards, or an indicator from flash FLASH_INDICATOR_LOCK); before that it
//    follows the input.
//  - A side that is lit and not indicating is braking.
//  - A side stops indicating INDICATOR_HOLD_MS after its last edge.
//  - Simulated indicator flashing (CLI override OV_FLASH) is indicating at once, with no decoding.
//  - Simulated hazards (OV_HAZARD) only drive the inputs like a real hazard flasher (in sync,
//    starting with a full on phase) and go through the decoding above, like the real thing.

enum InputId : uint8_t { IN_LEFT, IN_RIGHT, IN_REVERSE, IN_DRL, IN_COUNT };
enum SideId : uint8_t { SIDE_LEFT = 0, SIDE_RIGHT = 1 }; // same index as IN_LEFT / IN_RIGHT
enum OverrideMode : uint8_t { OV_AUTO, OV_ON, OV_OFF, OV_FLASH, OV_HAZARD };

struct VehicleState {
  bool hw[IN_COUNT];    // filtered hardware inputs (true = circuit energised)
  bool in[IN_COUNT];    // effective inputs after CLI overrides
  bool indicating[2];   // per side: flashing as a turn signal
  bool brake[2];        // per side: lit steadily (brake)
  bool flashOn[2];      // per side: indicator flash as shown (fitted to the flasher once known)
};

extern VehicleState vehicle;

void signalsBegin();
void signalsReset(); // forget all state and overrides (used by tests)
bool signalsUpdate(uint32_t now); // true if anything in `vehicle` changed
void signalsSetOverride(uint8_t input, OverrideMode mode);
OverrideMode signalsGetOverride(uint8_t input);
void signalsClearOverrides();
