#include "settings.h"
#include "config.h"

Settings settings;

static const uint32_t DEFAULT_COLORS[C_COUNT] PROGMEM = {
  DEF_COLOR_FRONT, DEF_COLOR_FRONT_OFF, DEF_COLOR_FRONT_TURN,
  DEF_COLOR_REAR,  DEF_COLOR_REAR_OFF,  DEF_COLOR_BRAKE,
  DEF_COLOR_REAR_TURN, DEF_COLOR_REVERSE, DEF_COLOR_BOOT,
};

static const char N0[] PROGMEM = "front";
static const char N1[] PROGMEM = "front_off";
static const char N2[] PROGMEM = "front_turn";
static const char N3[] PROGMEM = "rear";
static const char N4[] PROGMEM = "rear_off";
static const char N5[] PROGMEM = "brake";
static const char N6[] PROGMEM = "rear_turn";
static const char N7[] PROGMEM = "reverse";
static const char N8[] PROGMEM = "boot";
static const char *const NAMES[C_COUNT] PROGMEM = {N0, N1, N2, N3, N4, N5, N6, N7, N8};

static const char D0[] PROGMEM = "Front base, tail lights on";
static const char D1[] PROGMEM = "Front base, tail lights off";
static const char D2[] PROGMEM = "Front indicator";
static const char D3[] PROGMEM = "Rear base, tail lights on";
static const char D4[] PROGMEM = "Rear base, tail lights off";
static const char D5[] PROGMEM = "Rear brake";
static const char D6[] PROGMEM = "Rear indicator";
static const char D7[] PROGMEM = "Rear while reversing";
static const char D8[] PROGMEM = "Startup sparkle";
static const char *const DESCRIPTIONS[C_COUNT] PROGMEM = {D0, D1, D2, D3, D4, D5, D6, D7, D8};

void settingsReset() {
  for (uint8_t i = 0; i < C_COUNT; i++) {
    settings.color[i] = CRGB(pgm_read_dword(&DEFAULT_COLORS[i]));
  }
  settings.frontMax = DEF_FRONT_MAX;
  settings.rearMax = DEF_REAR_MAX;
  settings.twinkleDepth = DEF_TWINKLE_DEPTH;
  settings.twinkleSpeed = DEF_TWINKLE_SPEED;
  settings.frontSwap = DEF_FRONT_SWAP;
  settings.rearSwap = DEF_REAR_SWAP;
}

int8_t colorFind(const char *name) {
  if (!name) return -1;
  for (uint8_t i = 0; i < C_COUNT; i++) {
    if (strcmp_P(name, (PGM_P)pgm_read_ptr(&NAMES[i])) == 0) return i;
  }
  return -1;
}

uint8_t colorPrintName(uint8_t id, bool asDefine) {
  PGM_P p = (PGM_P)pgm_read_ptr(&NAMES[id]);
  uint8_t n = asDefine ? Serial.print(F("DEF_COLOR_")) : 0;
  for (char c; (c = pgm_read_byte(p)); p++, n++) {
    Serial.write(asDefine ? toupper(c) : c);
  }
  return n;
}

const __FlashStringHelper *colorDescription(uint8_t id) {
  return (const __FlashStringHelper *)pgm_read_ptr(&DESCRIPTIONS[id]);
}
