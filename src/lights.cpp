#include "lights.h"
#include "settings.h"
#include "signals.h"

CRGB frontLeds[LED_COUNT];
CRGB rearLeds[LED_COUNT];

enum BootPhase : uint8_t { BOOT_SPARKLE, BOOT_HOLD, BOOT_FADE, BOOT_DONE };
static BootPhase bootPhase = BOOT_DONE;
static uint32_t bootStart;
static uint16_t bootSeed; // different sparkle pattern each start

// Twinkle: smooth per-LED noise; LEDs whose noise rises above the threshold dip briefly.
#define TWINKLE_THRESHOLD 150

// ---------------------------------------------------------- hue-safe colour ---
// Every brightness change scales all three channels by the same factor, with rounding,
// from the full colour - never repeatedly from an already-dimmed value - so dimming
// never shifts the hue (FastLED's per-channel truncation drops small channels first).

// x / 255 for x < 65535, without a division (AVR has no divide instruction).
static inline uint8_t div255(uint16_t x) { return (x + 1 + (x >> 8)) >> 8; }

static CRGB scaleColor(const CRGB &c, uint8_t level) {
  return CRGB(div255((uint16_t)c.r * level + 127),
              div255((uint16_t)c.g * level + 127),
              div255((uint16_t)c.b * level + 127));
}

// a/255 of the way from x to y, rounded. Not FastLED's blend8: in FastLED 3.10.10 its
// AVR assembly starts from (a << 8) + b and overflows for bright values (blending
// warm white with itself gave red = 2).
static uint8_t lerp8(uint8_t x, uint8_t y, uint8_t a) {
  return y >= x ? x + div255((uint16_t)(y - x) * a + 127) : x - div255((uint16_t)(x - y) * a + 127);
}

static CRGB lerpColor(const CRGB &from, const CRGB &to, uint8_t a) {
  return CRGB(lerp8(from.r, to.r, a), lerp8(from.g, to.g, a), lerp8(from.b, to.b, a));
}

static uint8_t maxChannel(const CRGB &c) { return max(c.r, max(c.g, c.b)); }

// True if one colour is (nearly) a brighter/dimmer copy of the other.
static bool sameHue(const CRGB &a, const CRGB &b) {
  const int32_t ma = maxChannel(a), mb = maxChannel(b);
  const int32_t tolerance = ma * mb / 32 + ma + mb; // ~3% plus rounding
  for (uint8_t ch = 0; ch < 3; ch++) {
    const int32_t d = (int32_t)a.raw[ch] * mb - (int32_t)b.raw[ch] * ma;
    if (d > tolerance || d < -tolerance) return false;
  }
  return true;
}

// Fade from one colour to another (a = 0..255) without passing through other hues:
// colours of the same hue blend directly; otherwise dim out, then dim in.
static CRGB hueFade(const CRGB &from, const CRGB &to, uint8_t a) {
  if (!to) return scaleColor(from, 255 - a);
  if (!from) return scaleColor(to, a);
  if (sameHue(from, to)) return lerpColor(from, to, a);
  return a < 128 ? scaleColor(from, 255 - 2 * a) : scaleColor(to, 2 * (a - 128) + 1);
}

void lightsBegin() {
  FastLED.addLeds<WS2811, FRONT_LED_PIN, LED_COLOR_ORDER>(frontLeds, LED_COUNT);
  FastLED.addLeds<WS2811, REAR_LED_PIN, LED_COLOR_ORDER>(rearLeds, LED_COUNT);
  FastLED.setDither(DISABLE_DITHER); // dithering flickers at low levels (dim red)
  lightsStartBoot(millis());
}

void lightsStartBoot(uint32_t now) {
  bootPhase = BOOT_SPARKLE;
  bootStart = now;
  bootSeed = random16();
}

bool lightsBooting() { return bootPhase != BOOT_DONE; }

static inline uint8_t sideOf(uint8_t i, bool swap) {
  uint8_t s = i < LED_HALF ? SIDE_LEFT : SIDE_RIGHT;
  return swap ? s ^ 1 : s;
}

// Front: warm white with a faint twinkle; each half flashes amber with its indicator.
static void renderFront(uint32_t now) {
  const CRGB base = settings.color[vehicle.in[IN_DRL] ? C_FRONT : C_FRONT_OFF];
  const CRGB turn = settings.color[C_FRONT_TURN];
  const uint16_t t = (uint16_t)((now * settings.twinkleSpeed) >> 4);

  for (uint8_t i = 0; i < LED_COUNT; i++) {
    const uint8_t s = sideOf(i, settings.frontSwap);
    if (vehicle.indicating[s] && vehicle.in[s]) {
      frontLeds[i] = turn;
      continue;
    }
    CRGB c = base;
    if (settings.twinkleDepth) {
      const uint8_t n = inoise8((uint16_t)(i * 499u), t);
      if (n > TWINKLE_THRESHOLD) {
        const uint8_t dip = (n - TWINKLE_THRESHOLD) >= 64 ? 255 : (n - TWINKLE_THRESHOLD) * 4;
        c = scaleColor(base, 255 - scale8(dip, settings.twinkleDepth));
      }
    }
    frontLeds[i] = c;
  }
}

// Rear, per half, highest priority first:
//   indicating -> rear_turn when lit (front_turn during hazards); between flashes it shows
//                 reverse when reversing, otherwise the tail-light minimum level
//   reversing  -> reverse
//   brake      -> brake
//   otherwise  -> rear (tail lights on) / rear_off
static void renderRear() {
  const CRGB minLevel = settings.color[vehicle.in[IN_DRL] ? C_REAR : C_REAR_OFF];
  const bool reversing = vehicle.in[IN_REVERSE];
  // What a half shows when no flash is lit: reverse lights stay on through hazards.
  const CRGB rest = reversing ? settings.color[C_REVERSE] : minLevel;
  // Hazards (both sides flashing) use the front indicator colour, so both wreaths match.
  const bool hazards = vehicle.indicating[SIDE_LEFT] && vehicle.indicating[SIDE_RIGHT];
  const CRGB turn = settings.color[hazards ? C_FRONT_TURN : C_REAR_TURN];
  CRGB half[2];
  for (uint8_t s = 0; s < 2; s++) {
    if (vehicle.indicating[s]) half[s] = vehicle.in[s] ? turn : rest;
    else if (reversing) half[s] = rest;
    else if (vehicle.brake[s]) half[s] = settings.color[C_BRAKE];
    else half[s] = minLevel;
  }
  for (uint8_t i = 0; i < LED_COUNT; i++) {
    rearLeds[i] = half[sideOf(i, settings.rearSwap)];
  }
}

static void renderNormal(uint32_t now) {
  renderFront(now);
  renderRear();
}

static uint8_t hash8(uint16_t a, uint16_t b) {
  uint16_t h = a * 0x9E37u + b * 0x6F4Bu + 0x3C6Eu;
  h ^= h >> 8;
  h *= 0x5BD1u;
  h ^= h >> 7;
  return (uint8_t)(h ^ (h >> 8));
}

// Startup sparkle, computed fresh each frame (no stored state, so no cumulative fading).
// Each LED gets a chance to flash once per 256 ms slot (slots staggered per LED); a
// flash starts bright and decays over the slot. The chance grows with progress p
// (few -> many sparkles), and a rising floor fills the wreath in towards the end.
#define SPARKLE_SLOT_SHIFT 8 // 256 ms
static uint8_t sparkleLevel(uint8_t led, uint16_t t, uint8_t chance, uint8_t fill) {
  const uint16_t tt = t + hash8(led, bootSeed);  // per-LED slot offset
  const uint8_t slot = tt >> SPARKLE_SLOT_SHIFT;
  const uint8_t remaining = 255 - (uint8_t)tt;    // 255 at slot start -> 0 at its end
  const uint8_t level = hash8(led ^ bootSeed, slot) < chance ? scale8(remaining, remaining) : 0;
  return max(level, fill);
}

static void renderSparkle(uint16_t t, const CRGB &color) {
  const uint8_t p = (uint32_t)t * 255 / BOOT_SPARKLE_MS;  // progress 0-255
  const uint8_t chance = qadd8(4, scale8(p, p));          // per slot, out of 256
  const uint8_t fill = p > 170 ? (p - 170) * 3 : 0;      // fill in over the last third
  for (uint8_t i = 0; i < LED_COUNT; i++) {
    frontLeds[i] = scaleColor(color, sparkleLevel(i, t, chance, fill));
    rearLeds[i] = scaleColor(color, sparkleLevel(LED_COUNT + i, t, chance, fill));
  }
}

// Returns false once the animation is finished (or skipped).
static bool renderBoot(uint32_t now) {
  // Any brake or indicator activity skips straight to normal operation.
  if (vehicle.in[IN_LEFT] || vehicle.in[IN_RIGHT]) bootPhase = BOOT_DONE;
  if (bootPhase == BOOT_DONE) return false;

  const uint32_t t = now - bootStart;
  const CRGB boot = settings.color[C_BOOT];

  if (t < BOOT_SPARKLE_MS) {
    bootPhase = BOOT_SPARKLE;
    renderSparkle((uint16_t)t, boot);
  } else if (t < BOOT_SPARKLE_MS + BOOT_HOLD_MS) {
    bootPhase = BOOT_HOLD;
    fill_solid(frontLeds, LED_COUNT, boot);
    fill_solid(rearLeds, LED_COUNT, boot);
  } else if (t < BOOT_SPARKLE_MS + BOOT_HOLD_MS + BOOT_FADE_MS) {
    bootPhase = BOOT_FADE;
    const uint8_t a = (t - BOOT_SPARKLE_MS - BOOT_HOLD_MS) * 255UL / BOOT_FADE_MS;
    renderNormal(now);
    for (uint8_t i = 0; i < LED_COUNT; i++) {
      frontLeds[i] = hueFade(boot, frontLeds[i], a);
      rearLeds[i] = hueFade(boot, rearLeds[i], a);
    }
  } else {
    bootPhase = BOOT_DONE;
    return false;
  }
  return true;
}

// Each string's maximum brightness scales its whole frame, the same hue-safe way as
// every other dimming. The arrays are rendered from scratch every frame, so this is
// done in place, and they (and the emulator stream) hold exactly what the LEDs show.
static void applyMax(CRGB *leds, uint8_t level) {
  if (level == 255) return;
  for (uint8_t i = 0; i < LED_COUNT; i++) leds[i] = scaleColor(leds[i], level);
}

void lightsRender(uint32_t now) {
  if (!renderBoot(now)) renderNormal(now);
  applyMax(frontLeds, settings.frontMax);
  applyMax(rearLeds, settings.rearMax);
}
