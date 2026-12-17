#pragma once
// =============================================================================
//  Jeep wreath controller - compile-time configuration
// =============================================================================

// ---------------------------------------------------------------- Hardware ---
#define LED_COUNT         100             // LEDs per wreath
#define LED_HALF          (LED_COUNT / 2) // first half = left side unless swapped
#define FRONT_LED_PIN      3              // Data pin for the front wreath
#define REAR_LED_PIN       4              // Data pin for the rear wreath
#define LED_COLOR_ORDER   RGB             // Try GRB / BRG if colours come out wrong

// Trailer plug inputs (via optocouplers: LOW = circuit energised)
#define LEFT_INPUT_PIN        5  // Left stop/turn (combined brake + indicator)
#define RIGHT_INPUT_PIN       7  // Right stop/turn (combined brake + indicator)
#define DRL_INPUT_PIN         9  // Tail / running lights ("DRL"): on = vehicle running
#define REVERSE_INPUT_PIN    11  // Reverse lights

#define SERIAL_BAUD       500000 // 16 MHz AVR hits 500k exactly; fast enough for the emulator stream

// ------------------------------------------------------------------ Timing ---
#define FRAME_MS              20 // LED refresh period (50 fps)
#define INPUT_RELEASE_MS      20 // input only reads "off" after this long with no active sample
                                 // (filters contact bounce and PWM-dimmed lamp circuits)
#define EDGE_SYNC_MS          60 // left+right edges this close together count as simultaneous (brake/hazard)
#define INDICATOR_HOLD_MS   1000 // a side stays "indicating" this long after its last flash edgegit 
 
// Flasher fit (hazard detection and flash timing, see signals.h). The Jeep's trailer outputs
// copy its flasher only about every 100 ms, so each edge reaches the plug 0-125 ms late, a
// different amount each flash (measured 2026-12-12: period 691 ms, on 331 ms).
#define FLASH_PERIOD_MS      691 // the vehicle's flasher period (on + off)
#define FLASH_PERIOD_TOL_MS  30  // flashing this far from FLASH_PERIOD_MS is not the flasher
#define FLASH_ON_MS          331 // the flasher's on time
#define FLASH_LAG_MS         130 // the most an edge reaches the plug late (the lag's spread)
#define FLASH_SLACK_MS       40  // extra tolerance on top of the lag
#define FLASH_INDICATOR_LOCK 2   // flash of a single indicator from which it is shown on time
#define FLASH_HAZARD_LOCK    3   // flash from which both sides flashing together are hazards. Rhythmic
                                 // braking near the flasher's tempo can pass: in simulation 2 let
                                 // ~40% of random brake pumping through, 3 ~12%, 4 ~4%.
#define FLASH_HISTORY        32  // edges kept for the fit, 16 flashes (RAM: 6 bytes each per side)
#define FLASH_MIN_CHANGE_MS  100 // the shown (fitted) flash holds each state at least this long
#define SIM_FLASH_HALF_MS    350  // on/off time of the CLI-simulated flasher

// Reverse: the outer 30% of the rear string (REVERSE_END_LEDS at each end; the two ends meet
// at the bottom of the wreath, in view of the backup camera) shows the reverse colour at
// REVERSE_END_LEVEL (0-255, 0 = off) to cut glare in the camera. Indicator flashes there
// stay at full brightness.
#define REVERSE_END_LEDS     (LED_COUNT * 15 / 100) // 15 at each end, 30% in all
#define REVERSE_END_LEVEL    26   // ~10%


// Startup animation
#define BOOT_SPARKLE_MS     6375 // few sparkles -> many sparkles -> filled in to BOOT_TWINKLE_LEVEL
#define BOOT_TWINKLE_MS     1000 // twinkle on top of BOOT_TWINKLE_LEVEL
#define BOOT_GROW_MS         500 // grow from BOOT_TWINKLE_LEVEL to fully lit
#define BOOT_TWINKLE_LEVEL   191 // 75% of the startup colour (0-255)
#define BOOT_HOLD_MS        1500 // hold fully lit
#define BOOT_FADE_MS        1000 // fade into the normal front/rear look

// Serial
#define CLI_BUF_LEN         48
#define CLI_TYPING_HOLD_MS  1000 // LED refresh pauses while a command is being typed (see cli.cpp)
#define EMU_FRAME_MS        50   // emulator frame period (20 fps)

#ifdef DEBUG_BUILD
  #define LOG_DEFAULT true  // print signal changes on boot
#else
  #define LOG_DEFAULT false
#endif

// ----------------------------------------------------------- Default look ---
// Run `dump` in the serial CLI to print this block with your tweaked values.
// Everything is dark while the vehicle is off (tail/DRL input off).
#define DEF_COLOR_FRONT         0xFF6D15 // Front base (bright orange warm white)
#define DEF_COLOR_FRONT_TURN    0xFF3800 // Front indicator and all hazards (saturated orange: little green, no blue, so it reads clearly apart from the warm white)
#define DEF_COLOR_REAR          0x100000 // Rear base (very dim red)
#define DEF_COLOR_BRAKE         0xBF0000 // Rear brake (red at 75%)
#define DEF_COLOR_REAR_TURN     0xFF0000 // Rear indicator
#define DEF_COLOR_REVERSE       0xFF6D15 // Rear while reversing
#define DEF_COLOR_BOOT          0xFF6D15 // Startup sparkle (same warm white, so it fades straight in)
#define DEF_FRONT_MAX           50       // Front string maximum brightness 0-255 (scales every front colour)
#define DEF_REAR_MAX            50      // Rear string maximum brightness 0-255 (scales every rear colour)
#define DEF_TWINKLE_DEPTH       0      // Front twinkle strength 0-255 (0 = off)
#define DEF_TWINKLE_SPEED       30       // Front twinkle speed 1-255
#define DEF_FRONT_SWAP          0        // 1 = LEDs 0-49 are the RIGHT side of the front wreath
#define DEF_REAR_SWAP           0        // 1 = LEDs 0-49 are the RIGHT side of the rear wreath
