#include "signals.h"
#include "config.h"

VehicleState vehicle;

static const uint8_t PINS[IN_COUNT] = {LEFT_INPUT_PIN, RIGHT_INPUT_PIN, REVERSE_INPUT_PIN, DRL_INPUT_PIN};
static uint32_t lastActive[IN_COUNT];
static OverrideMode overrides[IN_COUNT];
static uint32_t hazardStart;  // simulated hazard flasher: time of its first on phase
static bool hazardRestart;    // set the start time at the next update

struct SideTracker {
  uint32_t lastEdge;
  uint32_t pendingAt;     // time of an edge still waiting for a partner on the other side
  uint32_t indicateUntil;
  uint16_t lastOn, lastOff; // last completed on / off phase lengths (0 = none usable)
  uint8_t steady;         // consecutive phases matching the previous phase of the same kind
  bool locked;            // indicating because of a steady rhythm (hazards)
  bool pending, pendingRise;
};
static SideTracker trk[2];

void signalsBegin() {
  for (uint8_t i = 0; i < IN_COUNT; i++) pinMode(PINS[i], INPUT_PULLUP);
}

void signalsReset() {
  memset(&vehicle, 0, sizeof(vehicle));
  memset(trk, 0, sizeof(trk));
  memset(lastActive, 0, sizeof(lastActive));
  memset(overrides, OV_AUTO, sizeof(overrides));
  hazardRestart = false;
}

void signalsSetOverride(uint8_t input, OverrideMode mode) {
  if (input <= IN_RIGHT && overrides[input] == OV_FLASH && mode != OV_FLASH) {
    // A simulated indicator was switched off: it is known not to be flashing any more,
    // so do not wait out INDICATOR_HOLD_MS (e.g. hazards off while braking).
    vehicle.indicating[input] = false;
    trk[input].steady = 0;
    trk[input].locked = false;
    trk[input].pending = false;
  }
  if (mode == OV_HAZARD && overrides[input] != OV_HAZARD && overrides[input ^ 1] != OV_HAZARD) {
    // Switching the hazards on starts the flasher afresh, with a full on phase.
    hazardRestart = true;
  }
  overrides[input] = mode;
}
OverrideMode signalsGetOverride(uint8_t input) { return overrides[input]; }
void signalsClearOverrides() {
  for (uint8_t i = 0; i < IN_COUNT; i++) signalsSetOverride(i, OV_AUTO);
}

// Active immediately on a LOW sample; released only after INPUT_RELEASE_MS without one.
static bool readFiltered(uint8_t i, uint32_t now) {
  if (digitalRead(PINS[i]) == LOW) {
    lastActive[i] = now;
    return true;
  }
  return vehicle.hw[i] && (now - lastActive[i] < INPUT_RELEASE_MS);
}

static bool effective(uint8_t i, uint32_t now) {
  switch (overrides[i]) {
    case OV_ON:    return true;
    case OV_OFF:   return false;
    case OV_FLASH: return ((now / SIM_FLASH_HALF_MS) & 1) == 0; // shared clock: both sides flash in sync
    case OV_HAZARD: return (((now - hazardStart) / SIM_FLASH_HALF_MS) & 1) == 0;
    default:       return vehicle.hw[i];
  }
}

static inline bool flasherPhase(uint32_t ms) {
  return ms >= FLASH_PHASE_MIN_MS && ms <= FLASH_PHASE_MAX_MS;
}

static void markIndicating(uint8_t s, uint32_t now) {
  vehicle.indicating[s] = true;
  trk[s].indicateUntil = now + INDICATOR_HOLD_MS;
}

// Allowed difference between one on (or off) time and the next for a steady flasher.
static uint16_t jitterAllowance(uint16_t phase) {
  const uint16_t pct = (uint32_t)phase * FLASH_JITTER_PCT / 100;
  return pct > FLASH_JITTER_MIN_MS ? pct : FLASH_JITTER_MIN_MS;
}

// The rhythm broke: forget it, and end flashing that was only known from the rhythm.
static void rhythmBroken(uint8_t s) {
  SideTracker &t = trk[s];
  t.steady = 0;
  if (t.locked) {
    t.locked = false;
    vehicle.indicating[s] = false;
  }
}

// Hazard detection: a flasher repeats the same on time and the same off time. Each
// completed phase is compared with the previous phase of the same kind; enough
// consecutive matches lock the side in as flashing, any mismatch resets it.
static void trackRhythm(uint8_t s, bool rise, uint32_t now) {
  SideTracker &t = trk[s];
  const uint32_t ended = now - t.lastEdge; // the phase that just ended: off if rising, on if falling
  uint16_t &previous = rise ? t.lastOff : t.lastOn;
  t.lastEdge = now;

  if (!flasherPhase(ended)) {
    previous = 0;
    rhythmBroken(s);
    return;
  }
  const uint16_t phase = ended;
  const bool matches = previous && (phase > previous ? phase - previous : previous - phase) <= jitterAllowance(previous);
  previous = phase;
  if (!matches) {
    rhythmBroken(s);
    return;
  }
  if (t.steady < 255) t.steady++;
  if (t.steady >= FLASH_STEADY_PHASES) {
    t.locked = true;
    markIndicating(s, now);
  }
}

static void onEdge(uint8_t s, bool rise, uint32_t now) {
  SideTracker &me = trk[s];
  SideTracker &other = trk[s ^ 1];

  // Done before pairing so locked hazards are never cleared below.
  trackRhythm(s, rise, now);
  if (vehicle.indicating[s]) markIndicating(s, now); // flashing continues

  if (other.pending && other.pendingRise == rise && now - other.pendingAt <= EDGE_SYNC_MS) {
    // Both sides changed together: brake press/release or hazards.
    other.pending = false;
    // A joint switch-on with exactly one side indicating means the brake was pressed
    // just after that indicator was cancelled: it is a brake, not a flash.
    if (rise && vehicle.indicating[s] != vehicle.indicating[s ^ 1]) {
      vehicle.indicating[s] = vehicle.indicating[s ^ 1] = false;
    }
  } else {
    me.pending = true;
    me.pendingRise = rise;
    me.pendingAt = now;
  }
}

bool signalsUpdate(uint32_t now) {
  VehicleState before = vehicle;
  if (hazardRestart) {
    hazardRestart = false;
    hazardStart = now;
  }

  for (uint8_t i = 0; i < IN_COUNT; i++) {
    vehicle.hw[i] = readFiltered(i, now);
  }
  for (uint8_t i = 0; i < IN_COUNT; i++) {
    bool e = effective(i, now);
    if (e != vehicle.in[i]) {
      vehicle.in[i] = e;
      if (i <= IN_RIGHT) onEdge(i, e, now);
    }
  }

  for (uint8_t s = 0; s < 2; s++) {
    SideTracker &t = trk[s];
    if (overrides[s] == OV_FLASH) {
      // Simulated indicator/hazards (CLI): the intent is known, so no decoding delay.
      t.pending = false;
      markIndicating(s, now);
    }
    if (t.steady) {
      // The current phase has run past the rhythm's on/off time: flashing stopped or the
      // circuit is now held steady (e.g. brake during hazards). Don't wait for an edge.
      const uint16_t expected = vehicle.in[s] ? t.lastOn : t.lastOff;
      if (expected && now - t.lastEdge > (uint32_t)expected + jitterAllowance(expected)) rhythmBroken(s);
    }
    if (t.pending && now - t.pendingAt > EDGE_SYNC_MS) {
      // This side changed on its own. If the other side is flashing, this is the brake.
      t.pending = false;
      if (!vehicle.indicating[s ^ 1]) markIndicating(s, t.pendingAt);
    }
    if (vehicle.indicating[s] && (int32_t)(now - t.indicateUntil) > 0) {
      vehicle.indicating[s] = false;
    }
  }
  for (uint8_t s = 0; s < 2; s++) {
    vehicle.brake[s] = vehicle.in[s] && !vehicle.indicating[s];
  }

  return memcmp(&before, &vehicle, sizeof(vehicle)) != 0;
}
