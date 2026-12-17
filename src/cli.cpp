// Serial command line.
//
// Why LED refresh pauses while typing: FastLED must disable interrupts for ~3 ms
// per 100-LED string, and the AVR UART only buffers ~2 bytes in hardware, so
// characters arriving during FastLED.show() are lost. A single keystroke always
// survives, so from the first received byte until the line is finished (or
// CLI_TYPING_HOLD_MS passes) the LEDs are not refreshed. Tools that send whole
// lines at once should send a lone "\n" first, wait ~30 ms, then send the line
// (tools/wreath_emulator.py does this).

#include "cli.h"
#include "config.h"
#include "emulator.h"
#include "lights.h"
#include "settings.h"
#include "signals.h"

static char buf[CLI_BUF_LEN];
static uint8_t len;
static bool overflow;
static bool holding;
static uint32_t lastRx;
static bool logEnabled = LOG_DEFAULT;
static bool brakeHeld; // `brake on` is active

// What a stop/turn side returns to when its simulated indicator stops.
static OverrideMode restingMode() { return brakeHeld ? OV_ON : OV_AUTO; }

bool cliLogEnabled() { return logEnabled; }

bool cliHoldLeds(uint32_t now) { return holding && now - lastRx < CLI_TYPING_HOLD_MS; }

// ------------------------------------------------------------------ helpers ---

static bool is(const char *s, PGM_P word) { return s && strcmp_P(s, word) == 0; }

static void printHexColor(const CRGB &c) {
  Serial.print(F("0x"));
  const uint8_t v[3] = {c.r, c.g, c.b};
  for (uint8_t i = 0; i < 3; i++) {
    if (v[i] < 0x10) Serial.write('0');
    Serial.print(v[i], HEX);
  }
}

static void printPadded(uint8_t printedLen, uint8_t width) {
  while (printedLen++ < width) Serial.write(' ');
}

static void ok() { Serial.println(F("ok")); }
static void err(const __FlashStringHelper *msg) {
  Serial.print(F("error: "));
  Serial.println(msg);
}

static bool parseByte(const char *s, uint8_t &out) {
  if (!s) return false;
  char *end;
  long v = strtol(s, &end, 0);
  if (*end || v < 0 || v > 255) return false;
  out = (uint8_t)v;
  return true;
}

// Accepts "#RRGGBB", "0xRRGGBB", "RRGGBB" or three values "r g b".
static bool parseColor(char *a, char *g, char *b, CRGB &out) {
  if (!a) return false;
  if (g) {
    return b && parseByte(a, out.r) && parseByte(g, out.g) && parseByte(b, out.b);
  }
  if (*a == '#') a++;
  else if (a[0] == '0' && a[1] == 'x') a += 2;
  if (strlen(a) != 6) return false;
  char *end;
  uint32_t v = strtoul(a, &end, 16);
  if (*end) return false;
  out = CRGB(v);
  return true;
}

static int8_t parseInput(const char *s) {
  if (is(s, PSTR("left"))) return IN_LEFT;
  if (is(s, PSTR("right"))) return IN_RIGHT;
  if (is(s, PSTR("rev")) || is(s, PSTR("reverse"))) return IN_REVERSE;
  if (is(s, PSTR("drl")) || is(s, PSTR("tail"))) return IN_DRL;
  return -1;
}

static int8_t parseMode(const char *s) {
  if (is(s, PSTR("auto"))) return OV_AUTO;
  if (is(s, PSTR("on"))) return OV_ON;
  if (is(s, PSTR("off"))) return OV_OFF;
  if (is(s, PSTR("flash"))) return OV_FLASH;
  return -1;
}

static int8_t parseOnOff(const char *s) {
  if (is(s, PSTR("on")) || is(s, PSTR("1"))) return 1;
  if (is(s, PSTR("off")) || is(s, PSTR("0"))) return 0;
  return -1;
}

static void printInputName(uint8_t i) {
  switch (i) {
    case IN_LEFT:    Serial.print(F("left")); break;
    case IN_RIGHT:   Serial.print(F("right")); break;
    case IN_REVERSE: Serial.print(F("rev")); break;
    default:         Serial.print(F("drl")); break;
  }
}

static void printMode(OverrideMode m) {
  switch (m) {
    case OV_ON:    Serial.print(F("on")); break;
    case OV_OFF:   Serial.print(F("off")); break;
    case OV_FLASH: Serial.print(F("flash")); break;
    case OV_HAZARD: Serial.print(F("hazard")); break;
    default:       Serial.print(F("auto")); break;
  }
}

static void printSideState(uint8_t s) {
  if (vehicle.indicating[s]) Serial.print(vehicle.in[s] ? F("TURN*") : F("turn "));
  else if (vehicle.brake[s]) Serial.print(F("BRAKE"));
  else Serial.print(F("-    "));
}

void cliPrintSignals() {
  emuFinishLine();
  Serial.print(F("[sig] "));
  Serial.print(millis()); // ms timestamp: lets flasher timings be measured from the log
  Serial.print(F(" L="));
  Serial.print(vehicle.in[IN_LEFT]);
  Serial.print(F(" R="));
  Serial.print(vehicle.in[IN_RIGHT]);
  Serial.print(F(" rev="));
  Serial.print(vehicle.in[IN_REVERSE]);
  Serial.print(F(" drl="));
  Serial.print(vehicle.in[IN_DRL]);
  Serial.print(F(" | left "));
  printSideState(SIDE_LEFT);
  Serial.print(F(" right "));
  printSideState(SIDE_RIGHT);
  Serial.println();
}

// ----------------------------------------------------------------- commands ---

static void cmdHelp() {
  Serial.println(F(
    "Signals (simulate trailer inputs):\n"
    "  left|right|rev|drl <on|off|flash|auto>   force an input (auto = real input)\n"
    "                       (left/right flash cancels the other side's flash)\n"
    "  brake <on|off>       hold both stop/turn circuits on\n"
    "  hazard <on|off>      flash both sides like the hazard switch (detected on the 3rd flash)\n"
    "  auto                 release all forced inputs\n"
    "  status               inputs, decoded state and settings\n"
    "  log <on|off>         print every signal change\n"
    "Look:\n"
    "  colors               list colours\n"
    "  set <color> <#RRGGBB | r g b>\n"
    "  bright [front|rear] <0-255>  maximum brightness of one or both strings\n"
    "                       (every colour of that string scales with it)\n"
    "  twinkle <depth 0-255> [speed 1-255]\n"
    "  swap <front|rear>    swap which half is left/right\n"
    "  dump                 print settings as config.h defines\n"
    "  defaults             restore compiled-in settings\n"
    "Other:\n"
    "  boot                 replay startup animation\n"
    "  halves <on|off>      assembly aid: left half red, right half green (both strings,\n"
    "                       after swap), even with the vehicle off\n"
    "  emu <on|off>         stream LED frames for wreath_emulator.py"));
}

static void cmdColors() {
  for (uint8_t i = 0; i < C_COUNT; i++) {
    Serial.print(F("  "));
    printPadded(colorPrintName(i, false), 12);
    printHexColor(settings.color[i]);
    Serial.print(F("  "));
    Serial.println(colorDescription(i));
  }
}

static void cmdStatus() {
  Serial.println(F("input   hw  eff  override"));
  for (uint8_t i = 0; i < IN_COUNT; i++) {
    Serial.print(F("  "));
    printInputName(i);
    Serial.write('\t');
    Serial.print(vehicle.hw[i]);
    Serial.print(F("   "));
    Serial.print(vehicle.in[i]);
    Serial.print(F("    "));
    printMode(signalsGetOverride(i));
    Serial.println();
  }
  Serial.print(F("decoded: left "));
  printSideState(SIDE_LEFT);
  Serial.print(F("  right "));
  printSideState(SIDE_RIGHT);
  Serial.println();
  Serial.print(F("bright front="));
  Serial.print(settings.frontMax);
  Serial.print(F(" rear="));
  Serial.print(settings.rearMax);
  Serial.print(F("  twinkle "));
  Serial.print(settings.twinkleDepth);
  Serial.write(' ');
  Serial.print(settings.twinkleSpeed);
  Serial.print(F("  swap front="));
  Serial.print(settings.frontSwap);
  Serial.print(F(" rear="));
  Serial.print(settings.rearSwap);
  Serial.print(F("  booting="));
  Serial.print(lightsBooting());
  Serial.print(F("  halves="));
  Serial.print(lightsHalves());
  Serial.print(F("  emu="));
  Serial.print(emuEnabled());
  Serial.print(F("  log="));
  Serial.println(logEnabled);
  cmdColors();
}

static void printDefine(const __FlashStringHelper *name, uint8_t nameLen) {
  Serial.print(F("#define "));
  Serial.print(name);
  printPadded(nameLen, 24);
}

static void cmdDump() {
  Serial.println(F("// ---- paste into src/config.h, replacing the DEF_ block ----"));
  for (uint8_t i = 0; i < C_COUNT; i++) {
    Serial.print(F("#define "));
    printPadded(colorPrintName(i, true), 24);
    printHexColor(settings.color[i]);
    Serial.print(F(" // "));
    Serial.println(colorDescription(i));
  }
  printDefine(F("DEF_FRONT_MAX"), 13);
  Serial.println(settings.frontMax);
  printDefine(F("DEF_REAR_MAX"), 12);
  Serial.println(settings.rearMax);
  printDefine(F("DEF_TWINKLE_DEPTH"), 17);
  Serial.println(settings.twinkleDepth);
  printDefine(F("DEF_TWINKLE_SPEED"), 17);
  Serial.println(settings.twinkleSpeed);
  printDefine(F("DEF_FRONT_SWAP"), 14);
  Serial.println(settings.frontSwap);
  printDefine(F("DEF_REAR_SWAP"), 13);
  Serial.println(settings.rearSwap);
}

static void execute(char *line) {
  char *cmd = strtok(line, " \t");
  if (!cmd) return;
  char *a1 = strtok(NULL, " \t");
  char *a2 = strtok(NULL, " \t");
  char *a3 = strtok(NULL, " \t");
  char *a4 = strtok(NULL, " \t");

  int8_t input = parseInput(cmd);
  if (input >= 0) {
    int8_t mode = parseMode(a1);
    if (mode < 0) return err(F("expected on|off|flash|auto"));
    if (mode == OV_FLASH && input <= IN_RIGHT) {
      // One indicator at a time, like the stalk: starting one cancels the other
      // (and ends simulated hazards). Use `hazard on` to flash both.
      const uint8_t other = input ^ 1;
      const OverrideMode om = signalsGetOverride(other);
      if (om == OV_FLASH || om == OV_HAZARD) signalsSetOverride(other, restingMode());
    }
    signalsSetOverride(input, (OverrideMode)mode);
    return ok();
  }

  if (is(cmd, PSTR("help")) || is(cmd, PSTR("?"))) return cmdHelp();
  if (is(cmd, PSTR("status"))) return cmdStatus();
  if (is(cmd, PSTR("colors")) || is(cmd, PSTR("colours"))) return cmdColors();
  if (is(cmd, PSTR("dump"))) return cmdDump();

  if (is(cmd, PSTR("auto"))) {
    signalsClearOverrides();
    brakeHeld = false;
    return ok();
  }

  if (is(cmd, PSTR("brake"))) {
    int8_t on = parseOnOff(a1);
    if (on < 0) return err(F("expected on|off"));
    brakeHeld = on;
    // A flashing side keeps flashing: on a combined stop/turn circuit the indicator wins.
    for (uint8_t s = IN_LEFT; s <= IN_RIGHT; s++) {
      OverrideMode m = signalsGetOverride(s);
      if (on && m != OV_FLASH && m != OV_HAZARD) signalsSetOverride(s, OV_ON);
      if (!on && m == OV_ON) signalsSetOverride(s, OV_AUTO);
    }
    return ok();
  }

  if (is(cmd, PSTR("hazard"))) {
    int8_t on = parseOnOff(a1);
    if (on < 0) return err(F("expected on|off"));
    // Like the real hazard switch: drives both stop/turn inputs from a flasher and leaves
    // the hazard detection to the decoder (no shortcut, unlike `left/right flash`).
    signalsSetOverride(IN_LEFT, on ? OV_HAZARD : restingMode());
    signalsSetOverride(IN_RIGHT, on ? OV_HAZARD : restingMode());
    return ok();
  }

  if (is(cmd, PSTR("set"))) {
    int8_t id = colorFind(a1);
    if (id < 0) return err(F("unknown colour, see 'colors'"));
    CRGB c;
    if (!parseColor(a2, a3, a4, c)) return err(F("expected #RRGGBB or r g b"));
    settings.color[id] = c;
    colorPrintName(id, false);
    Serial.print(F(" = "));
    printHexColor(c);
    Serial.println();
    return;
  }

  if (is(cmd, PSTR("bright"))) {
    // bright <n> sets both strings; bright front|rear <n> sets one.
    const bool front = is(a1, PSTR("front")), rear = is(a1, PSTR("rear"));
    uint8_t level;
    if (!parseByte((front || rear) ? a2 : a1, level)) return err(F("expected [front|rear] 0-255"));
    if (!rear) settings.frontMax = level;
    if (!front) settings.rearMax = level;
    return ok();
  }

  if (is(cmd, PSTR("twinkle"))) {
    uint8_t depth, speed = settings.twinkleSpeed;
    if (!parseByte(a1, depth) || (a2 && (!parseByte(a2, speed) || speed == 0))) {
      return err(F("expected depth 0-255 [speed 1-255]"));
    }
    settings.twinkleDepth = depth;
    settings.twinkleSpeed = speed;
    return ok();
  }

  if (is(cmd, PSTR("swap"))) {
    if (is(a1, PSTR("front"))) settings.frontSwap = !settings.frontSwap;
    else if (is(a1, PSTR("rear"))) settings.rearSwap = !settings.rearSwap;
    else return err(F("expected front|rear"));
    return ok();
  }

  if (is(cmd, PSTR("defaults"))) {
    settingsReset();
    return ok();
  }

  if (is(cmd, PSTR("boot"))) {
    lightsStartBoot(millis());
    return ok();
  }

  if (is(cmd, PSTR("halves"))) {
    int8_t on = parseOnOff(a1);
    if (on < 0) return err(F("expected on|off"));
    lightsSetHalves(on);
    return ok();
  }

  if (is(cmd, PSTR("emu")) || is(cmd, PSTR("log"))) {
    int8_t on = parseOnOff(a1);
    if (on < 0) return err(F("expected on|off"));
    if (*cmd == 'e') emuSetEnabled(on);
    else logEnabled = on;
    return ok();
  }

  err(F("unknown command, type 'help'"));
}

void cliHandleChar(char c, uint32_t now) {
  static char prev;
  const bool crlf = (c == '\n' && prev == '\r');
  prev = c;
  if (crlf) return; // second half of a CRLF line ending
  lastRx = now;
  holding = true;   // a lone newline (a "wake" byte) also pauses the LEDs until the line arrives
  if (c == '\r' || c == '\n') {
    if (overflow) {
      emuFinishLine();
      err(F("line too long"));
    } else if (len) {
      buf[len] = '\0';
      emuFinishLine();
      execute(buf);
      holding = false;
    }
    len = 0;
    overflow = false;
  } else if (c == '\b' || c == 0x7F) {
    if (len) len--;
  } else if (len < CLI_BUF_LEN - 1) {
    buf[len++] = tolower(c);
  } else {
    overflow = true;
  }
}

void cliPoll(uint32_t now) {
  while (Serial.available()) cliHandleChar(Serial.read(), now);
}
