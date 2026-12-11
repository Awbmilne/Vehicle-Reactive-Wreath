#include "emulator.h"
#include "cli.h"
#include "lights.h"
#include "settings.h"
#include "signals.h"

static bool enabled = false;
static int8_t line = -1; // -1 idle, 1 front, 2 rear
static int16_t pos = -1; // -1 = line header not yet sent, else byte index into the LED array
static uint32_t lastFrame;

static const char HEX_DIGITS[] PROGMEM = "0123456789ABCDEF";

void emuSetEnabled(bool on) {
  if (!on) emuFinishLine();
  enabled = on;
  line = -1;
  pos = -1;
}

bool emuEnabled() { return enabled; }

// Sends one small piece of the current line. Returns true when the line was completed.
static bool step() {
  const CRGB *leds = (line == 1) ? frontLeds : rearLeds;
  if (pos < 0) {
    Serial.write('#');
    Serial.write(line == 1 ? 'F' : 'R');
    Serial.write(' ');
    pos = 0;
    return false;
  }
  if (pos < LED_COUNT * 3) {
    const uint8_t b = leds[pos / 3].raw[pos % 3];
    Serial.write(pgm_read_byte(&HEX_DIGITS[b >> 4]));
    Serial.write(pgm_read_byte(&HEX_DIGITS[b & 0x0F]));
    pos++;
    return false;
  }
  Serial.write('\n');
  pos = -1;
  line = (line == 1) ? 2 : -1;
  return true;
}

static void pump(bool untilLineEnd) {
  while (line > 0) {
    if (Serial.availableForWrite() < 3) {
      if (untilLineEnd) continue; // TX interrupt keeps draining
      return;
    }
    if (step() && untilLineEnd) return;
  }
}

void emuFinishLine() {
  if (line > 0 && pos >= 0) pump(true);
}

static void printFlag(bool b) {
  Serial.write(' ');
  Serial.write(b ? '1' : '0');
}

void emuPoll(uint32_t now) {
  if (!enabled) return;
  if (line < 0 && now - lastFrame >= EMU_FRAME_MS && Serial.availableForWrite() >= 40) {
    lastFrame = now;
    Serial.print(F("#S"));
    for (uint8_t i = 0; i < IN_COUNT; i++) printFlag(vehicle.in[i]);
    printFlag(vehicle.indicating[SIDE_LEFT]);
    printFlag(vehicle.indicating[SIDE_RIGHT]);
    printFlag(vehicle.brake[SIDE_LEFT]);
    printFlag(vehicle.brake[SIDE_RIGHT]);
    Serial.write(' ');
    Serial.print(settings.frontMax);
    Serial.write(' ');
    Serial.print(settings.rearMax);
    printFlag(lightsBooting());
    printFlag(settings.frontSwap);
    printFlag(settings.rearSwap);
    printFlag(cliHoldLeds(now));
    Serial.write('\n');
    line = 1;
    pos = -1;
  }
  pump(false);
}
