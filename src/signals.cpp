#include "signals.h"
#include "config.h"

VehicleState vehicle;

static const uint8_t PINS[IN_COUNT] = {LEFT_INPUT_PIN, RIGHT_INPUT_PIN, REVERSE_INPUT_PIN, DRL_INPUT_PIN};
static uint32_t lastActive[IN_COUNT];
static OverrideMode overrides[IN_COUNT];
static uint32_t hazardStart;  // simulated hazard flasher: time of its first on phase
static bool hazardRestart;    // set the start time at the next update

// Fit of a steady flasher to one side's edges (see signals.h). Times are "rise-equivalent":
// a fall is moved back by the on time (and the input's release delay), so every edge of a
// steady flasher lies on one line t0 + k * period, k = flash number, plus the trailer lag.
struct FlashFit {
  int32_t d8[FLASH_HISTORY];  // recent edges (rise-equivalent), 1/8 ms after the anchor ...
  uint16_t k[FLASH_HISTORY];  // ... and their flash numbers
  uint8_t n;                  // edges kept
  uint32_t anchor;            // the first edge (flash 0): a long baseline for the period
  uint32_t t0;                // fitted start of flash 0, from the earliest (least delayed) edges
  uint32_t deadline;          // the next edge is due by then, or the flashing has stopped
  uint16_t p8, lo8, hi8;      // period estimate and its bounds, in 1/8 ms
  uint16_t flash;             // number of the latest edge's flash
  uint8_t rises, falls;
  bool active, lastRise;
};

struct SideTracker {
  uint32_t pendingAt;     // time of an edge still waiting for a partner on the other side
  uint32_t indicateUntil;
  uint32_t shownAt;       // when the shown flash last changed
  FlashFit fit;
  bool locked;            // indicating because the edges fit the flasher (hazards)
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

// Not (or no longer) a steady flasher: forget the fit, and end flashing known only from it.
static void fitReset(uint8_t s) {
  trk[s].fit.active = false;
  if (trk[s].locked) {
    trk[s].locked = false;
    vehicle.indicating[s] = false;
  }
}

void signalsSetOverride(uint8_t input, OverrideMode mode) {
  if (input <= IN_RIGHT && overrides[input] == OV_FLASH && mode != OV_FLASH) {
    // A simulated indicator was switched off: it is known not to be flashing any more,
    // so do not wait out INDICATOR_HOLD_MS (e.g. hazards off while braking).
    vehicle.indicating[input] = false;
    fitReset(input);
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

static void markIndicating(uint8_t s, uint32_t now) {
  vehicle.indicating[s] = true;
  trk[s].indicateUntil = now + INDICATOR_HOLD_MS;
}

// ------------------------------------------------------------------ flasher fit ---

// Edge time on the fitted line for flash k (p8 in 1/8 ms).
static inline uint32_t onLine(uint32_t t0, uint16_t k, uint16_t p8) {
  return t0 + (uint32_t)(((uint32_t)k * p8 + 4) >> 3);
}

// Distance of kept edge i from a line of period p8 through the anchor, in 1/8 ms.
static inline int32_t residual8(const FlashFit &f, uint8_t i, uint16_t p8) {
  return f.d8[i] - (int32_t)((uint32_t)f.k[i] * p8);
}

// How far apart the kept edges (and the anchor) lie from a line of period p8: the trailer
// lag spread. A steady flasher's true period gives the tightest spread.
static int32_t fitSpread(const FlashFit &f, uint16_t p8) {
  int32_t lo = 0, hi = 0; // the anchor: residual 0
  for (uint8_t i = 0; i < f.n; i++) {
    const int32_t r = residual8(f, i, p8);
    if (r < lo) lo = r;
    if (r > hi) hi = r;
  }
  return hi - lo;
}

// Start a fit at a rising edge (rise-equivalent time x).
static void fitStart(FlashFit &f, uint32_t x, uint32_t release) {
  f.active = true;
  f.lastRise = true;
  f.n = 0;
  f.anchor = f.t0 = x;
  f.flash = 0;
  f.rises = 1;
  f.falls = 0;
  f.lo8 = (FLASH_PERIOD_MS - FLASH_PERIOD_TOL_MS) * 8;
  f.hi8 = (FLASH_PERIOD_MS + FLASH_PERIOD_TOL_MS) * 8;
  f.p8 = FLASH_PERIOD_MS * 8;
  f.deadline = x + FLASH_ON_MS + release + FLASH_LAG_MS + FLASH_SLACK_MS;
}

// Adds one edge of side s; returns false if it does not fit a steady flasher (the fit is
// then reset, and restarted if the edge is a rise).
static bool fitEdge(uint8_t s, bool rise, uint32_t now) {
  FlashFit &f = trk[s].fit;
  // The input reads "off" only INPUT_RELEASE_MS after a real lamp goes out (simulated inputs at once).
  const uint32_t release = overrides[s] == OV_AUTO ? INPUT_RELEASE_MS : 0;
  const uint32_t x = rise ? now : now - FLASH_ON_MS - release;

  if (!f.active) {
    if (rise) fitStart(f, x, release);
    return false;
  }
  const uint16_t k = rise ? f.flash + 1 : f.flash;
  const int32_t d = (int32_t)(x - f.anchor); // ms after the anchor
  bool ok = rise != f.lastRise;
  if (ok) {
    // Roughly where the line says (the period may still be off a little)...
    const int32_t res = (int32_t)(x - onLine(f.t0, k, f.p8));
    ok = res >= -(FLASH_LAG_MS + FLASH_SLACK_MS) && res <= FLASH_LAG_MS + FLASH_SLACK_MS;
  }
  if (ok) {
    // ...and some period within the bounds still fits it and the anchor (the long baseline)
    // and the oldest kept edge, given that each edge may be up to FLASH_LAG_MS late. The
    // bounds only ever narrow, so every edge since the anchor keeps counting.
    uint16_t lo8 = f.lo8, hi8 = f.hi8;
    for (uint8_t i = 0; i < 2; i++) {
      const int32_t di = (i == 0 || f.n == 0) ? 0 : f.d8[0] >> 3;
      const uint16_t ki = (i == 0 || f.n == 0) ? 0 : f.k[0];
      if (ki >= k) continue;
      const int32_t dt = d - di, dk = k - ki;
      const int32_t a = ((dt - FLASH_LAG_MS) * 8 + dk - 1) / dk; // round up
      const int32_t b = ((dt + FLASH_LAG_MS) * 8) / dk;
      if (a > lo8) lo8 = a > 0xFFFF ? 0xFFFF : a;
      if (b < hi8) hi8 = b < 0 ? 0 : b;
    }
    ok = lo8 <= hi8;
    f.lo8 = lo8;
    f.hi8 = hi8;
  }
  if (!ok) {
    fitReset(s);
    if (rise) fitStart(f, x, release);
    return false;
  }

  if (f.n == FLASH_HISTORY) {
    memmove(f.d8, f.d8 + 1, (FLASH_HISTORY - 1) * sizeof(f.d8[0]));
    memmove(f.k, f.k + 1, (FLASH_HISTORY - 1) * sizeof(f.k[0]));
    f.n--;
  }
  f.d8[f.n] = d << 3;
  f.k[f.n] = k;
  f.n++;

  // Period: the tightest fit within the bounds. The spread is convex in the period, so a
  // search outward from the last estimate with shrinking steps finds it in a few tries
  // (the AVR is too slow to try every value).
  uint16_t p = f.p8 < f.lo8 ? f.lo8 : f.p8 > f.hi8 ? f.hi8 : f.p8;
  int32_t best = fitSpread(f, p);
  // Once several flashes are in, the period moves only a little from one edge to the next.
  for (uint8_t step = f.n < 16 ? 32 : 4; step; step >>= 1) {
    for (;;) {
      if (p + step <= f.hi8) {
        const int32_t s2 = fitSpread(f, p + step);
        if (s2 < best) { best = s2; p += step; continue; }
      }
      if (p >= f.lo8 + step) {
        const int32_t s2 = fitSpread(f, p - step);
        if (s2 < best) { best = s2; p -= step; continue; }
      }
      break;
    }
  }
  f.p8 = p;
  // Phase: the earliest recent edge is the least delayed.
  int32_t lowest = 0;
  for (uint8_t i = 0; i < f.n; i++) {
    const int32_t r = residual8(f, i, p);
    if (i == 0 || r < lowest) lowest = r;
  }
  f.t0 = f.anchor + (lowest >> 3); // arithmetic shift: rounds down (earlier)

  f.flash = k;
  f.lastRise = rise;
  if (rise) f.rises++;
  else f.falls++;
  // The next edge: this flash's fall after a rise, the next flash's rise after a fall.
  f.deadline = rise ? onLine(f.t0, k, f.p8) + FLASH_ON_MS + release : onLine(f.t0, k + 1, f.p8);
  f.deadline += FLASH_LAG_MS + FLASH_SLACK_MS;
  return true;
}

// Enough flashes fit the flasher: n flashes = n rises and the n-1 falls between them.
static bool fitHas(const FlashFit &f, uint8_t flashes) {
  return f.active && f.rises >= flashes && f.falls + 1 >= flashes;
}

// The flash as the fitted flasher has it at `now`.
static bool fitLit(const FlashFit &f, uint32_t now) {
  const uint32_t since = now - f.t0;
  // Time into the current flash: since mod period, with the period in 1/8 ms.
  uint32_t k = since / (f.p8 >> 3); // may be one too many
  int32_t into = (int32_t)(since - (uint32_t)((k * f.p8 + 4) >> 3));
  while (into < 0 && k) into = (int32_t)(since - (uint32_t)((--k * f.p8 + 4) >> 3));
  return into >= 0 && into < FLASH_ON_MS;
}

// ------------------------------------------------------------------- decoding ---

static void onEdge(uint8_t s, bool rise, uint32_t now) {
  SideTracker &me = trk[s];
  SideTracker &other = trk[s ^ 1];

  // Done before pairing so locked hazards are never cleared below.
  if (fitEdge(s, rise, now) && !me.locked && fitHas(me.fit, FLASH_HAZARD_LOCK)) me.locked = true;
  if (me.locked) markIndicating(s, now);
  if (vehicle.indicating[s]) markIndicating(s, now); // flashing continues

  if (other.pending && other.pendingRise == rise && now - other.pendingAt <= EDGE_SYNC_MS) {
    // Both sides changed together: brake press/release or hazards.
    other.pending = false;
    // A joint switch-on with exactly one side indicating means the brake was pressed
    // just after that indicator was cancelled: it is a brake, not a flash. (A side whose
    // edges still fit the flasher is flashing on.)
    if (rise && vehicle.indicating[s] != vehicle.indicating[s ^ 1] && !me.locked && !other.locked) {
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
    // The next edge is overdue: flashing stopped or the circuit is now held steady (e.g. the
    // brake held during hazards). Don't wait for an edge.
    if (t.fit.active && (int32_t)(now - t.fit.deadline) > 0) fitReset(s);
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
    SideTracker &t = trk[s];
    vehicle.brake[s] = vehicle.in[s] && !vehicle.indicating[s];
    // The flash as shown: from the fitted flasher once it is known (hazards, or an indicator
    // after FLASH_INDICATOR_LOCK flashes), so it keeps time with the vehicle's own lamps
    // instead of the late trailer output; otherwise the input itself.
    const bool predicted = t.locked || (vehicle.indicating[s] && fitHas(t.fit, FLASH_INDICATOR_LOCK));
    const bool want = predicted ? fitLit(t.fit, now) : vehicle.in[s];
    if (want != vehicle.flashOn[s] && (!predicted || now - t.shownAt >= FLASH_MIN_CHANGE_MS)) {
      vehicle.flashOn[s] = want;
      t.shownAt = now;
    }
  }

  return memcmp(&before, &vehicle, sizeof(vehicle)) != 0;
}
