#pragma once
// =============================================================================
//  Jeep wreath controller - compile-time configuration
// =============================================================================

// ---------------------------------------------------------------- Hardware ---
#define LED_COUNT         100             // LEDs per wreath
#define LED_HALF          (LED_COUNT / 2) // first half = left side unless swapped
#define FRONT_LED_PIN     11              // Data pin for the front wreath
#define REAR_LED_PIN      12              // Data pin for the rear wreath
#define LED_COLOR_ORDER   RGB             // Try GRB / BRG if colours come out wrong

// Trailer plug inputs (via optocouplers: LOW = circuit energised)
#define LEFT_INPUT_PIN    2  // Left stop/turn (combined brake + indicator)
#define RIGHT_INPUT_PIN   3  // Right stop/turn (combined brake + indicator)
#define REVERSE_INPUT_PIN 4  // Reverse lights
#define DRL_INPUT_PIN     5  // Tail / running lights ("DRL")

#define SERIAL_BAUD       500000 // 16 MHz AVR hits 500k exactly; fast enough for the emulator stream

// ------------------------------------------------------------------ Timing ---
#define FRAME_MS            20   // LED refresh period (50 fps)
#define INPUT_RELEASE_MS    30   // input only reads "off" after this long with no active sample
                                 // (filters contact bounce and PWM-dimmed lamp circuits)
#define EDGE_SYNC_MS        60   // left+right edges this close together count as simultaneous (brake/hazard)
#define INDICATOR_HOLD_MS   1000 // a side stays "indicating" this long after its last flash edgegit 
 
#define FLASH_PHASE_MIN_MS  150  // on/off phase lengths that look like a flasher (hazard detection)
#define FLASH_PHASE_MAX_MS  900
#define FLASH_JITTER_PCT    15   // a steady flasher repeats each on (and off) time within this %...
#define FLASH_JITTER_MIN_MS 40   // ...or within this many ms, whichever is larger
#define FLASH_STEADY_PHASES 2    // consecutive matching phases before flashing locks in (3rd flash)
#define SIM_FLASH_HALF_MS   350  // on/off time of the CLI-simulated flasher

// Startup animation
#define BOOT_SPARKLE_MS     4250 // few sparkles -> many sparkles -> fully lit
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
#define DEF_COLOR_FRONT         0x663F11 // Front base, tail lights on (warm white, dimmed ~40%)
#define DEF_COLOR_FRONT_OFF     0xFF9D2A // Front base, tail lights off
#define DEF_COLOR_FRONT_TURN    0xFF4600 // Front indicator (amber)
#define DEF_COLOR_REAR          0x400000 // Rear base, tail lights on (dim red)
#define DEF_COLOR_REAR_OFF      0x000000 // Rear base, tail lights off
#define DEF_COLOR_BRAKE         0xFF0000 // Rear brake (bright red)
#define DEF_COLOR_REAR_TURN     0xFF0000 // Rear indicator
#define DEF_COLOR_REVERSE       0xFFFFFF // Rear while reversing
#define DEF_COLOR_BOOT          0xFF9D2A // Startup sparkle
#define DEF_FRONT_MAX           50       // Front string maximum brightness 0-255 (scales every front colour)
#define DEF_REAR_MAX            50       // Rear string maximum brightness 0-255 (scales every rear colour)
#define DEF_TWINKLE_DEPTH       100      // Front twinkle strength 0-255 (0 = off)
#define DEF_TWINKLE_SPEED       30       // Front twinkle speed 1-255
#define DEF_FRONT_SWAP          0        // 1 = LEDs 0-49 are the RIGHT side of the front wreath
#define DEF_REAR_SWAP           0        // 1 = LEDs 0-49 are the RIGHT side of the rear wreath
