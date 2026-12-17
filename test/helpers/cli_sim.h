// Shared by the CLI test suites: commands are fed one character at a time, as received.
#pragma once
#include <Arduino.h>
#include <unity.h>
#include "cli.h"
#include "config.h"
#include "settings.h"
#include "signals.h"

static uint32_t clock_ = 100000;

// Command strings live in flash (PSTR): as plain literals they would be copied to RAM,
// and this suite links the whole firmware plus Unity into 2 KB.
static void typeP(PGM_P s) {
  for (char c; (c = pgm_read_byte(s)); s++) cliHandleChar(c, clock_);
}
static void runP(PGM_P line) {
  typeP(line);
  cliHandleChar('\n', clock_);
}
#define type(s) typeP(PSTR(s))
#define run(s) runP(PSTR(s))

static uint32_t rgb(const CRGB &c) { return ((uint32_t)c.r << 16) | ((uint32_t)c.g << 8) | c.b; }

void setUp() {
  settingsReset();
  signalsReset();
  clock_ += 5000; // let any typing pause from the previous test expire
  run("auto");    // also forgets a held brake
}
void tearDown() { Serial.flush(); }
