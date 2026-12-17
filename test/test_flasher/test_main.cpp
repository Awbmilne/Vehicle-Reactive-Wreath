// Hazard detection and flash timing: the flasher fit (see signals.h). Split from
// test_signals so each test program fits the Nano's RAM (Unity keeps its strings there).

#include "../helpers/signal_sim.h"

void setUp() { signalsReset(); }
void tearDown() {}

static void hazards(uint32_t t, bool &l, bool &r) { l = r = flash(t, 100); }
void test_hazards_detected_by_third_flash() {
  const Check c[] = {{1500, 1, 1, 0, 0}, {1600, 1, 1, 0, 0}, {3000, 1, 1, 0, 0}};
  play(hazards, c, 3);
}

// --------------------------------------------------- hazard rhythm consistency ---

// Both sides follow a table of phase lengths (on, off, on, off, ...) from t = 100.
static const uint16_t *sched;
static uint8_t schedLen;
static void scheduled(uint32_t t, bool &l, bool &r) {
  bool on = false;
  if (t >= 100) {
    on = true;
    uint32_t edge = 100;
    for (uint8_t i = 0;; i = (i + 1) % schedLen) {
      if (t < edge + sched[i]) break;
      edge += sched[i];
      on = !on;
    }
  }
  l = r = on;
}

// Every phase is flasher-length, but no on (or off) time is close to the previous one.
static const uint16_t IRREGULAR[] = {200, 700, 600, 200, 250, 650, 800, 250, 200, 800, 700, 300};
void test_irregular_flashing_is_not_hazards() {
  sched = IRREGULAR;
  schedLen = sizeof(IRREGULAR) / sizeof(IRREGULAR[0]);
  for (uint32_t t = 0; t <= 8000; t += 100) {
    uint32_t from = t;
    runTo(scheduled, from, t + 98);
    expectState(t, 0, 0, X, X);
  }
}

// The Jeep's own flasher (measured): it cycles through uneven on and off times, so
// consecutive phases differ by up to ~120 ms. Hazards must lock and stay locked.
static const uint16_t JEEP[] = {310, 300, 410, 290, 420, 300, 310, 410, 310, 400};
void test_jeep_hazard_pattern_locks_and_holds() {
  sched = JEEP;
  schedLen = sizeof(JEEP) / sizeof(JEEP[0]);
  uint32_t t = 0;
  runTo(scheduled, t, 1500); // locked by the 3rd flash
  for (; t <= 12000;) {
    const uint32_t check = t;
    runTo(scheduled, t, check + 98);
    expectState(check, 1, 1, 0, 0);
  }
}

// A real flasher wobbles a little: +-20 ms is still steady.
static const uint16_t JITTERY[] = {340, 330, 360, 370, 350, 345, 365, 335};
void test_hazards_with_small_jitter() {
  sched = JITTERY;
  schedLen = sizeof(JITTERY) / sizeof(JITTERY[0]);
  const Check c[] = {{1600, 1, 1, 0, 0}, {4000, 1, 1, 0, 0}, {6000, 1, 1, X, X}};
  play(scheduled, c, 3);
}

static void hazardsThenOff(uint32_t t, bool &l, bool &r) { l = r = t < 2900 && flash(t, 100); }
void test_hazards_off_clears_without_hold() {
  // The last flash ends at 2550. Once the next flash is overdue (due ~2900, + lag allowance
  // ~3070) hazards are over, instead of waiting INDICATOR_HOLD_MS (1 s) to 3550.
  const Check c[] = {{3000, 1, 1, 0, 0}, {3100, 0, 0, 0, 0}};
  play(hazardsThenOff, c, 2);
}

static void rateChange(uint32_t t, bool &l, bool &r) {
  if (t < 2200) l = flash(t, 100);                        // 350 ms on/off
  else l = ((t - 2200) / 170) % 2 == 0;                   // then 170 ms on/off (bulb-out fast flash)
  r = l;
}
// Flashing far from the vehicle's flasher rate is not its flasher: hazards end at the first
// edge that is off the fit (the 2nd fast flash, 2540) and never lock again.
void test_hazard_rate_change_ends_hazards() {
  const Check c[] = {{2100, 1, 1, 0, 0}, {2600, 0, 0, X, X}, {5000, 0, 0, X, X}};
  play(rateChange, c, 3);
}

static void brakeDuringHazards(uint32_t t, bool &l, bool &r) { l = r = t < 2200 ? flash(t, 100) : true; }
void test_brake_held_during_hazards() {
  // From 2200 both circuits stay lit: the fall is overdue (~2700) -> brake.
  const Check c[] = {{2400, 1, 1, 0, 0}, {2750, 0, 0, 1, 1}, {4000, 0, 0, 1, 1}};
  play(brakeDuringHazards, c, 3);
}

// ---------------------------------------------------------------- flasher fit ---
// The Jeep's trailer outputs copy its flasher only every ~100 ms, so each edge reaches the
// plug 0-100 ms late, a different amount each flash. Model: a steady flasher, sampled.
static const uint32_t TRUE_PERIOD = 691, TRUE_ON = 331, FL_START = 100;
static uint32_t flEnd;
static bool sampledFlasher(uint32_t t) {
  const uint32_t s = t < 37 ? 0 : (t - 37) / 100 * 100 + 37; // last trailer update
  return s >= FL_START && s < flEnd && (s - FL_START) % TRUE_PERIOD < TRUE_ON;
}
static void laggedHazards(uint32_t t, bool &l, bool &r) { l = r = sampledFlasher(t); }
static void laggedLeft(uint32_t t, bool &l, bool &r) { l = sampledFlasher(t); r = false; }

// Signed ms from the nearest true flasher edge of that kind to t.
static int16_t offFlasher(uint32_t t, bool rise) {
  const uint32_t d = (t - FL_START + TRUE_PERIOD - (rise ? 0 : TRUE_ON)) % TRUE_PERIOD;
  return d < TRUE_PERIOD / 2 ? (int16_t)d : (int16_t)d - (int16_t)TRUE_PERIOD;
}

// Runs a scenario and returns the worst shown-flash edge error after `from` (left side);
// `mean` gets the average size of the error.
static int16_t worstShownError(Scenario sc, uint32_t from, uint32_t until, uint8_t &edges, uint16_t &mean) {
  bool was = false;
  int16_t worst = 0;
  uint32_t sum = 0;
  edges = 0;
  for (uint32_t t = 0; t < until; t += 2) {
    uint32_t at = t;
    runTo(sc, at, t);
    const bool on = vehicle.flashOn[SIDE_LEFT];
    if (t > from && on != was) {
      const int16_t e = offFlasher(t, on);
      if (abs(e) > abs(worst)) worst = e;
      sum += abs(e);
      edges++;
    }
    was = on;
  }
  mean = edges ? sum / edges : 0;
  return worst;
}

// Hazards from the lagging plug: locked by the 3rd flash and shown on time with the flasher.
// The input itself is 0-100 ms late here (about 50 on average).
void test_fit_keeps_hazards_on_time() {
  flEnd = 0xFFFFFFFF;
  uint32_t t = 0;
  runTo(laggedHazards, t, 1600); // the 3rd flash reaches the plug at 1537
  expectState(1600, 1, 1, 0, 0);
  signalsReset();
  uint8_t edges;
  uint16_t mean;
  const int16_t worst = worstShownError(laggedHazards, 4000, 15000, edges, mean);
  char msg[20];
  snprintf(msg, sizeof(msg), "worst %d mean %u", worst, mean);
  TEST_ASSERT_GREATER_THAN_UINT8_MESSAGE(25, edges, msg);
  TEST_ASSERT_TRUE_MESSAGE(abs(worst) <= 75 && mean <= 30, msg);
  TEST_ASSERT_EQUAL(vehicle.flashOn[SIDE_LEFT], vehicle.flashOn[SIDE_RIGHT]);
}

// A single indicator is shown from the fit from its 2nd flash.
void test_fit_indicator_from_second_flash() {
  flEnd = 0xFFFFFFFF;
  uint8_t edges;
  uint16_t mean;
  const int16_t worst = worstShownError(laggedLeft, 2500, 12000, edges, mean);
  char msg[20];
  snprintf(msg, sizeof(msg), "worst %d mean %u", worst, mean);
  TEST_ASSERT_TRUE_MESSAGE(abs(worst) <= 75 && mean <= 30, msg);
  expectState(12000, 1, 0, 0, 0);
}

// When the flasher stops, at most one short fitted flash is shown before it gives up.
void test_fit_stops_with_the_flasher() {
  flEnd = 6000; // the last flash reaches the plug ~5637-6037
  uint32_t shownAfter = 0;
  for (uint32_t t = 0; t < 9000; t += 2) {
    uint32_t at = t;
    runTo(laggedHazards, at, t);
    if (t > 6100 && vehicle.flashOn[SIDE_LEFT]) shownAfter += 2;
    if (t > 6800) TEST_ASSERT_FALSE(vehicle.flashOn[SIDE_LEFT] || vehicle.indicating[SIDE_LEFT]);
  }
  TEST_ASSERT_LESS_OR_EQUAL_UINT32(FLASH_LAG_MS + FLASH_SLACK_MS + 4, shownAfter);
}

// Two brake taps at exactly the flasher's tempo are still brake: hazards need a 3rd flash.
static void tapsAtFlasherTempo(uint32_t t, bool &l, bool &r) { l = r = t >= 100 && t < 1482 && (t - 100) % 691 < 331; }
void test_two_taps_at_flasher_tempo_are_brake() {
  for (uint32_t t = 0; t <= 2500; t += 50) {
    uint32_t at = t;
    runTo(tapsAtFlasherTempo, at, t + 48);
    expectState(t, 0, 0, X, X);
  }
}

// Steady brake pumping at a tempo far from the flasher's never counts as hazards.
static void slowPumping(uint32_t t, bool &l, bool &r) { l = r = t >= 100 && (t - 100) % 1000 < 450; }
static void fastPumping(uint32_t t, bool &l, bool &r) { l = r = t >= 100 && (t - 100) % 450 < 220; }
void test_rhythmic_braking_off_tempo_is_brake() {
  for (uint32_t t = 0; t <= 8000; t += 50) {
    uint32_t at = t;
    runTo(slowPumping, at, t + 48);
    expectState(t, 0, 0, X, X);
  }
  signalsReset();
  for (uint32_t t = 0; t <= 8000; t += 50) {
    uint32_t at = t;
    runTo(fastPumping, at, t + 48);
    expectState(t, 0, 0, X, X);
  }
}

// Fitting a full history at each edge must not hold up the LEDs noticeably. Here both sides
// change in the same update (two fits); measured ~4.8 ms with FLASH_HISTORY 32.
void test_fit_is_quick() {
  flEnd = 0xFFFFFFFF;
  uint32_t slowest = 0, slowAt = 0, over1ms = 0, slowLate = 0;
  for (uint32_t t = 0; t < 20000; t += 2) {
    bool l, r;
    laggedHazards(t, l, r);
    signalsSetOverride(IN_LEFT, l ? OV_ON : OV_OFF);
    signalsSetOverride(IN_RIGHT, r ? OV_ON : OV_OFF);
    const uint32_t start = micros();
    signalsUpdate(T0 + t);
    const uint32_t took = micros() - start;
    if (took > slowest) { slowest = took; slowAt = t; }
    if (took > 1000) over1ms++;
    if (t > 12000 && took > slowLate) slowLate = took;
  }
  char msg[48];
  snprintf(msg, sizeof(msg), "slowest %lu us at %lu, %lu >1ms, late %lu", (unsigned long)slowest,
           (unsigned long)slowAt, (unsigned long)over1ms, (unsigned long)slowLate);
  TEST_MESSAGE(msg);
  TEST_ASSERT_TRUE_MESSAGE(slowest < 6000, msg);
}
void setup() {
  delay(2000); // let the test runner open the port after reset
  signalsBegin();
  UNITY_BEGIN();
  RUN_TEST(test_hazards_detected_by_third_flash);
  RUN_TEST(test_irregular_flashing_is_not_hazards);
  RUN_TEST(test_jeep_hazard_pattern_locks_and_holds);
  RUN_TEST(test_hazards_with_small_jitter);
  RUN_TEST(test_hazards_off_clears_without_hold);
  RUN_TEST(test_hazard_rate_change_ends_hazards);
  RUN_TEST(test_brake_held_during_hazards);
  RUN_TEST(test_fit_keeps_hazards_on_time);
  RUN_TEST(test_fit_indicator_from_second_flash);
  RUN_TEST(test_fit_stops_with_the_flasher);
  RUN_TEST(test_two_taps_at_flasher_tempo_are_brake);
  RUN_TEST(test_rhythmic_braking_off_tempo_is_brake);
  RUN_TEST(test_fit_is_quick);
  UNITY_END();
}

void loop() {}
