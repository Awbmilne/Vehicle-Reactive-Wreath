#include "lights.h"
#include "settings.h"
#include "signals.h"

CRGB frontLeds[LED_COUNT];
CRGB rearLeds[LED_COUNT];

enum BootPhase : uint8_t { BOOT_SPARKLE, BOOT_TWINKLE, BOOT_GROW, BOOT_HOLD, BOOT_FADE, BOOT_DONE };
static BootPhase bootPhase = BOOT_DONE;
static uint32_t bootStart;
static uint16_t bootSeed; // different sparkle pattern each start

// Twinkle: smooth per-LED noise; LEDs whose noise rises above the threshold dip briefly,
// reaching the full twinkle depth TWINKLE_RAMP noise steps above it. The threshold sets
// how many LEDs twinkle at once (150 had a quarter of the wreath dimmed at any moment).
#define TWINKLE_THRESHOLD 175
#define TWINKLE_RAMP      40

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
  // The controller is powered all the time; the startup animation plays when the
  // vehicle comes on (tail/DRL input), see lightsRender().
}

void lightsStartBoot(uint32_t now) {
  bootPhase = BOOT_SPARKLE;
  bootStart = now;
  bootSeed = random16();
}

bool lightsBooting() { return bootPhase != BOOT_DONE; }

static bool halves;
void lightsSetHalves(bool on) { halves = on; }
bool lightsHalves() { return halves; }

static inline uint8_t sideOf(uint8_t i, bool swap) {
  uint8_t s = i < LED_HALF ? SIDE_LEFT : SIDE_RIGHT;
  return swap ? s ^ 1 : s;
}

// Dim `ref` (the colour the steady LEDs are showing) to level/255 without its hue
// wandering. At low brightness the small channels only have a few steps (warm white at
// a low maximum is about (20, 12, 3)), so plain rounding drifts towards yellow or red
// as an LED dims. Instead, pick the brightest-channel value next to the exact one
// (+-1 step) whose rounded channels best keep ref's proportions.
static CRGB dimLocked(const CRGB &ref, uint8_t level) {
  const uint8_t m = maxChannel(ref);
  const uint8_t target = div255((uint16_t)m * level + 127);
  if (!target || target >= m) return target ? ref : CRGB::Black;
  CRGB best;
  uint16_t bestErr = 0xFFFF;
  uint8_t bestV = 1;
  const uint8_t candidates[3] = {target, (uint8_t)(target - 1), (uint8_t)(target + 1)};
  for (uint8_t k = 0; k < 3; k++) {
    const uint8_t v = candidates[k];
    if (!v || v > m) continue;
    CRGB c;
    uint16_t err = 0; // largest channel deviation, in units of 1/(m*v) of the brightest channel
    for (uint8_t ch = 0; ch < 3; ch++) {
      c.raw[ch] = ((uint16_t)ref.raw[ch] * v + m / 2) / m;
      const int32_t d = (int32_t)c.raw[ch] * m - (int32_t)ref.raw[ch] * v;
      const uint16_t ad = d < 0 ? -d : d;
      if (ad > err) err = ad;
    }
    // Compare relative errors err/v without dividing; on a tie keep the earlier (nearer) one.
    if ((uint32_t)err * bestV < (uint32_t)bestErr * v) {
      best = c;
      bestErr = err;
      bestV = v;
    }
  }
  return best;
}

// Front (vehicle on): warm white with an optional faint twinkle; each half flashes amber
// with its indicator.
static void renderFront(uint32_t now) {
  const CRGB base = scaleColor(settings.color[C_FRONT], settings.frontMax);
  const CRGB turn = scaleColor(settings.color[C_FRONT_TURN], settings.frontMax);
  const uint16_t t = (uint16_t)((now * settings.twinkleSpeed) >> 4);

  for (uint8_t i = 0; i < LED_COUNT; i++) {
    const uint8_t s = sideOf(i, settings.frontSwap);
    if (vehicle.indicating[s] && vehicle.flashOn[s]) {
      frontLeds[i] = turn;
      continue;
    }
    CRGB c = base;
    if (settings.twinkleDepth) {
      const uint8_t n = inoise8((uint16_t)(i * 499u), t);
      if (n > TWINKLE_THRESHOLD) {
        const uint8_t over = n - TWINKLE_THRESHOLD;
        const uint8_t dip = over >= TWINKLE_RAMP ? 255 : over * (255 / TWINKLE_RAMP);
        c = dimLocked(base, 255 - scale8(dip, settings.twinkleDepth));
      }
    }
    frontLeds[i] = c;
  }
}

// Rear (vehicle on), per half, highest priority first:
//   indicating -> rear_turn when lit (front_turn during hazards); between flashes it shows
//                 reverse when reversing, otherwise the base level
//   reversing  -> reverse, the outer 30% of the string (the bottom) at ~10% (backup camera glare)
//   brake      -> brake
//   otherwise  -> rear (very dim red)
static void renderRear() {
  const CRGB minLevel = settings.color[C_REAR];
  const bool reversing = vehicle.in[IN_REVERSE];
  // What a half shows when no flash is lit: reverse lights stay on through hazards.
  const CRGB rest = reversing ? settings.color[C_REVERSE] : minLevel;
  // Hazards (both sides flashing) use the front indicator colour, so both wreaths match.
  const bool hazards = vehicle.indicating[SIDE_LEFT] && vehicle.indicating[SIDE_RIGHT];
  const CRGB turn = settings.color[hazards ? C_FRONT_TURN : C_REAR_TURN];
  CRGB half[2], ends[2]; // ends: both ends of the string, at the bottom (dimmed while reversing)
  for (uint8_t s = 0; s < 2; s++) {
    const bool flashLit = vehicle.indicating[s] && vehicle.flashOn[s];
    if (flashLit) half[s] = turn;
    else if (vehicle.indicating[s] || reversing) half[s] = rest;
    else if (vehicle.brake[s]) half[s] = settings.color[C_BRAKE];
    else half[s] = minLevel;
    half[s] = scaleColor(half[s], settings.rearMax);
    ends[s] = reversing && !flashLit ? dimLocked(half[s], REVERSE_END_LEVEL) : half[s];
  }
  for (uint8_t i = 0; i < LED_COUNT; i++) {
    const uint8_t s = sideOf(i, settings.rearSwap);
    const bool atEnd = i < REVERSE_END_LEDS || i >= LED_COUNT - REVERSE_END_LEDS;
    rearLeds[i] = atEnd ? ends[s] : half[s];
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
// (few -> many sparkles), and a rising floor fills the wreath in towards the end, up to
// BOOT_TWINKLE_LEVEL. It then keeps sparkling on that floor (twinkle) before the floor
// grows to full.
#define SPARKLE_SLOT_SHIFT 8 // 256 ms
static uint8_t sparkleLevel(uint8_t led, uint16_t t, uint8_t chance, uint8_t fill) {
  const uint16_t tt = t + hash8(led, bootSeed);  // per-LED slot offset
  const uint8_t slot = tt >> SPARKLE_SLOT_SHIFT;
  const uint8_t remaining = 255 - (uint8_t)tt;    // 255 at slot start -> 0 at its end
  const uint8_t level = hash8(led ^ bootSeed, slot) < chance ? scale8(remaining, remaining) : 0;
  return max(level, fill);
}

static void renderSparkle(uint16_t t, uint8_t chance, uint8_t fill, const CRGB &front, const CRGB &rear) {
  for (uint8_t i = 0; i < LED_COUNT; i++) {
    frontLeds[i] = scaleColor(front, sparkleLevel(i, t, chance, fill));
    rearLeds[i] = scaleColor(rear, sparkleLevel(LED_COUNT + i, t, chance, fill));
  }
}

#define BOOT_TWINKLE_END (BOOT_SPARKLE_MS + BOOT_TWINKLE_MS)
#define BOOT_LIT_AT      (BOOT_TWINKLE_END + BOOT_GROW_MS) // fully lit from here
#define BOOT_FADE_AT     (BOOT_LIT_AT + BOOT_HOLD_MS)

// Returns false once the animation is finished (or skipped).
static bool renderBoot(uint32_t now) {
  // An indicator (or hazards, once recognised) skips straight to normal operation; the
  // brake does not, so the animation plays through a foot on the brake at start-up.
  if (vehicle.indicating[SIDE_LEFT] || vehicle.indicating[SIDE_RIGHT]) bootPhase = BOOT_DONE;
  if (bootPhase == BOOT_DONE) return false;

  const uint32_t t = now - bootStart;
  // The startup colour at each string's maximum brightness.
  const CRGB bootF = scaleColor(settings.color[C_BOOT], settings.frontMax);
  const CRGB bootR = scaleColor(settings.color[C_BOOT], settings.rearMax);

  if (t < BOOT_SPARKLE_MS) {
    bootPhase = BOOT_SPARKLE;
    const uint8_t p = t * 255UL / BOOT_SPARKLE_MS;                   // progress 0-255
    const uint8_t chance = qadd8(4, scale8(p, p));                   // per slot, out of 256
    const uint8_t fill = p > 170 ? (uint16_t)(p - 170) * BOOT_TWINKLE_LEVEL / 85 : 0; // last third
    renderSparkle((uint16_t)t, chance, fill, bootF, bootR);
  } else if (t < BOOT_TWINKLE_END) {
    bootPhase = BOOT_TWINKLE; // carries on exactly where the sparkle ended
    renderSparkle((uint16_t)t, 255, BOOT_TWINKLE_LEVEL, bootF, bootR);
  } else if (t < BOOT_LIT_AT) {
    bootPhase = BOOT_GROW;
    const uint8_t fill = BOOT_TWINKLE_LEVEL + (t - BOOT_TWINKLE_END) * (255UL - BOOT_TWINKLE_LEVEL) / BOOT_GROW_MS;
    renderSparkle((uint16_t)t, 255, fill, bootF, bootR);
  } else if (t < BOOT_FADE_AT) {
    bootPhase = BOOT_HOLD;
    fill_solid(frontLeds, LED_COUNT, bootF);
    fill_solid(rearLeds, LED_COUNT, bootR);
  } else if (t < BOOT_FADE_AT + BOOT_FADE_MS) {
    bootPhase = BOOT_FADE;
    const uint8_t a = (t - BOOT_FADE_AT) * 255UL / BOOT_FADE_MS;
    renderNormal(now);
    for (uint8_t i = 0; i < LED_COUNT; i++) {
      frontLeds[i] = hueFade(bootF, frontLeds[i], a);
      rearLeds[i] = hueFade(bootR, rearLeds[i], a);
    }
  } else {
    bootPhase = BOOT_DONE;
    return false;
  }
  return true;
}

// Assembly aid: left half red, right half green on both strings (port and starboard), so
// each string can be fitted the right way round. Follows `swap`, so it also checks that.
static void renderHalves() {
  const CRGB red(255, 0, 0), green(0, 255, 0); // not CRGB::Green: that is HTML green, 0x008000
  for (uint8_t i = 0; i < LED_COUNT; i++) {
    frontLeds[i] = scaleColor(sideOf(i, settings.frontSwap) == SIDE_LEFT ? red : green, settings.frontMax);
    rearLeds[i] = scaleColor(sideOf(i, settings.rearSwap) == SIDE_LEFT ? red : green, settings.rearMax);
  }
}

// Each string's maximum brightness is applied to its colours before anything else
// (twinkle, sparkle, fades) works on them, so every effect dims relative to what that
// string actually shows, and the arrays (and the emulator stream) hold the LED output.
void lightsRender(uint32_t now) {
  if (halves) {
    // Bench/assembly mode, asked for explicitly over the serial port: shown even with the
    // vehicle off, unlike everything below.
    renderHalves();
    return;
  }
  // The tail/DRL input means "vehicle on". It gates everything: with the vehicle off no
  // light comes on at all - not brake, indicators, hazards (e.g. the lock flash),
  // reverse or a replayed startup animation. Switching on plays the startup animation.
  static bool vehicleOn = false;
  if (vehicle.in[IN_DRL] != vehicleOn) {
    vehicleOn = vehicle.in[IN_DRL];
    if (vehicleOn) lightsStartBoot(now);
  }
  if (!vehicleOn) {
    bootPhase = BOOT_DONE;
    fill_solid(frontLeds, LED_COUNT, CRGB::Black);
    fill_solid(rearLeds, LED_COUNT, CRGB::Black);
    return;
  }
  if (!renderBoot(now)) renderNormal(now);
}
