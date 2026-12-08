// Host test for MeBrain + MeEnv: simulate days of Mè's life in Đồng Nai and check invariants.
#include <math.h>
#include <stdio.h>
#include <string.h>

#include "../../../src/me/MeBrain.h"
#include "../../../src/me/MeEnv.h"
#include "../../../src/me/MeSound.h"

static int fails = 0;
#define CHECK(c, ...)                                   \
  do {                                                  \
    if (!(c)) {                                         \
      if (fails < 15) {                                 \
        printf("  FAIL %s:%d: ", __FILE__, __LINE__);   \
        printf(__VA_ARGS__);                            \
        printf("\n");                                   \
      }                                                 \
      fails++;                                          \
    }                                                   \
  } while (0)

static bool asleep(MePose p) { return p == POSE_CURL || p == POSE_CURL_R; }

// typical Đồng Nai dry-season day: 25 °C / 85 % at dawn, 34 °C / 55 % mid-afternoon
static void climate(double minute, float* t, float* rh) {
  double x = cos((minute - 14.5 * 60) / 1440.0 * 2 * M_PI);  // 1 at 14:30, -1 at 02:30
  *t = (float)(29.5 + 4.5 * x);
  *rh = (float)(70 - 15 * x);
}

static void testEnv() {
  // NOAA reference values: 90 °F / 70 % -> 106 °F ; 80 °F / 40 % -> 80 °F ; 96 °F / 65 % -> 121 °F
  struct { float tf, rh, hif; } ref[] = {{90, 70, 106}, {80, 40, 80}, {96, 65, 121}, {86, 85, 102}};
  for (auto& r : ref) {
    float hi = meHeatIndexC((r.tf - 32) / 1.8f, r.rh) * 1.8f + 32;
    CHECK(fabsf(hi - r.hif) <= 1.5f, "HI(%.0fF,%.0f%%)=%.1fF want %.0fF", r.tf, r.rh, hi, r.hif);
  }
  MeFanCtl f;
  uint32_t t = 0;
  CHECK(f.update(25, 60, t) == 0, "cool -> off");
  // hot jump: 33 °C / 70 % (HI ~ 41) -> speed 3 immediately on the first change
  for (int i = 0; i < 40; i++) f.update(33, 70, t += 3000);
  CHECK(f.speed() == 3, "hot -> 3 (got %d, HI %.1f)", f.speed(), f.heatIndex());
  // hover just under the rising threshold of 3 but above the falling one: stays 3
  MeFanCtl g;
  t = 0;
  int changes = 0, last = -1;
  for (int i = 0; i < 2000; i++) {  // HI oscillating 37.4..38.6 around the 38 threshold
    float hi_target_t = 31.3f + 0.25f * sinf(i * 0.7f);
    g.update(hi_target_t, 65, t += 3000);
    if (g.speed() != last) { changes++; last = g.speed(); }
  }
  CHECK(changes <= 3, "fan flaps at a threshold: %d changes", changes);
  // sensor failure: keeps speed, then turns off after STALE_MS
  uint8_t s0 = g.speed();
  g.update(NAN, NAN, t += 3000);
  CHECK(g.speed() == s0, "brief sensor failure changes speed");
  for (int i = 0; i < 250; i++) g.update(NAN, NAN, t += 3000);
  CHECK(g.speed() == 0, "stale sensor keeps fan on");
  printf("env: HI and fan controller checks done\n");
}

static void testBrain(int days, bool timeValid, uint32_t seed) {
  MeBrain b;
  b.begin(seed);
  MeFanCtl fan;
  MeWorld w;
  double ms = 0;  // simulated time
  double phaseTime[PH_COUNT] = {0}, asleepTime[PH_COUNT] = {0};
  int groupCount[G_COUNT] = {0}, clipCount[ME_CLIP_COUNT] = {0};
  int eatsPerMeal[8][PH_COUNT] = {{0}};
  double lastRare = -1e18, lastLitter = -1e18;
  int littersPerDay[8] = {0};
  int breezePlays = 0, breezeOpportunities = 0, watchPending = 0, watchLatencyMax = 0;
  uint8_t prevSpeed = 0;
  double justOnAt = -1;
  int angle = 0, dirn = 1;
  double nextAngle = 0;
  const double END = days * 86400000.0;
  int decisions = 0;
  while (ms < END) {
    double minute = fmod(ms / 60000.0, 1440.0);
    w.timeValid = timeValid;
    w.minuteOfDay = (uint16_t)minute;
    w.dayOfYear = (uint16_t)(100 + ms / 86400000.0);
    float t, rh;
    climate(minute, &t, &rh);
    w.fanSpeed = fan.update(t, rh, (uint32_t)ms);
    w.hot = fan.valid() && fan.heatIndex() >= 35;
    // fan model of the day, as the firmware: wall (osc, L), ceiling (D), desk (osc, R), box (L)
    int model = w.dayOfYear % 4;
    bool osc = model == 0 || model == 2;
    w.fanSide = "LDRL"[model];
    while (ms >= nextAngle) {  // oscillation: 5 angles ping-pong, 1.5 s per step
      if (w.fanSpeed) {
        angle += dirn;
        if (angle == 4 || angle == 0) dirn = -dirn;
      }
      nextAngle += 1500;
    }
    w.fanOnMe = w.fanSpeed && (!osc || angle >= 2);  // aim >= 0.4 at angles 2..4
    if (w.fanSpeed && !prevSpeed) justOnAt = ms;
    prevSpeed = w.fanSpeed;
    w.fanJustOn = justOnAt >= 0 && ms - justOnAt < 120000 && !b.reactedToFan();
    if (!w.fanSpeed) b.clearFanReaction();
    MePose before = b.pose();
    MePhase ph = b.phase(w);
    int c = b.next(w, (uint32_t)ms);
    decisions++;
    if (w.fanOnMe && w.fanSpeed && !asleep(before) == !asleep(before)) breezeOpportunities++;
    double dur;
    if (c >= 0) {
      const MeClipInfo ci = meClip(c);
      CHECK(ci.start == before, "clip %s starts at %d but pose is %d", ci.name, ci.start, before);
      if (ci.group == G_RARE) {
        CHECK(ms - lastRare >= MeBrain::RARE_COOLDOWN_MS, "rare clip %s too soon", ci.name);
        lastRare = ms;
      }
      if (ci.group == G_LITTER) {
        CHECK(timeValid && !asleep(before), "%s without clock / while asleep", ci.name);
        CHECK(ms - lastLitter >= MeBrain::LITTER_GAP_MS, "litter visit %s too soon", ci.name);
        lastLitter = ms;
        littersPerDay[(w.dayOfYear - 100) % 8]++;
      }
      if (ci.group == G_EAT) {
        CHECK(timeValid && (ph == PH_BREAKFAST || ph == PH_DINNER), "%s outside a meal", ci.name);
        eatsPerMeal[(w.dayOfYear - 100) % 8][ph]++;
      }
      if (ci.group == G_BREEZE) {
        CHECK(w.fanSpeed && w.fanOnMe && ci.fan == w.fanSide, "%s without breeze (speed %d side %c on %d)", ci.name,
              w.fanSpeed, w.fanSide, w.fanOnMe);
        breezePlays++;
      }
      if (ci.group == G_FAN) CHECK(w.fanSpeed > 0 && !asleep(before), "%s with fan off / asleep", ci.name);
      if (ci.group == G_FAN && strstr(ci.name, "watch")) {
        int lat = (int)((ms - justOnAt) / 1000);
        if (lat > watchLatencyMax) watchLatencyMax = lat;
        watchPending = 0;
      }
      if (!timeValid)
        CHECK(ci.group == G_IDLE || ci.group == G_OBSERVE || ci.group == G_BREEZE, "clock unknown but played %s",
              ci.name);
      groupCount[ci.group]++;
      clipCount[c]++;
      dur = ci.durationMs;
      b.finished(c, (uint32_t)ms, w);
    } else {
      dur = 0;
    }
    double gap = b.gapMs(w);
    double span = dur + gap;
    phaseTime[ph] += span;
    if (asleep(b.pose())) asleepTime[ph] += span;
    ms += span;
  }
  printf("brain %s, %d days, %d decisions, seed %u\n", timeValid ? "clock OK" : "clock UNKNOWN", days, decisions,
         seed);
  if (timeValid) {
    static const char* PN[PH_COUNT] = {"NIGHT", "WAKEUP", "BREAKFAST", "ACTIVE", "GROOMREST",
                                       "NAP", "EXPLORE", "DINNER", "EVENING", "WINDDOWN"};
    for (int p = 0; p < PH_COUNT; p++)
      printf("  %-10s asleep %5.1f%%\n", PN[p], 100 * asleepTime[p] / (phaseTime[p] + 1e-9));
    CHECK(asleepTime[PH_NIGHT] / phaseTime[PH_NIGHT] > 0.85, "Mè not asleep at night");
    CHECK(asleepTime[PH_NAP] / phaseTime[PH_NAP] > 0.5, "no midday nap");
    CHECK(asleepTime[PH_ACTIVE] / phaseTime[PH_ACTIVE] < 0.1, "asleep while active");
    for (int d = 0; d < days && d < 8; d++) {
      CHECK(eatsPerMeal[d][PH_BREAKFAST] == 1, "day %d breakfast eaten %d times", d, eatsPerMeal[d][PH_BREAKFAST]);
      CHECK(eatsPerMeal[d][PH_DINNER] == 1, "day %d dinner eaten %d times", d, eatsPerMeal[d][PH_DINNER]);
    }
    for (int d = 0; d < days && d < 8; d++)
      CHECK(littersPerDay[d] >= 1 && littersPerDay[d] <= MeBrain::LITTER_PER_DAY, "day %d: %d litter visits", d,
            littersPerDay[d]);
    CHECK(breezePlays > 0, "never enjoyed the fan");
    CHECK(groupCount[G_FAN] > 0, "never reacted to the fan");
    CHECK(watchLatencyMax <= 120, "fan watch latency %d s", watchLatencyMax);
  }
  printf("  groups:");
  for (int g = 0; g < G_COUNT; g++) printf(" %s=%d", ME_GROUP_NAMES[g], groupCount[g]);
  printf("\n  never played:");
  int never = 0;
  for (int c = 0; c < ME_CLIP_COUNT; c++)
    if (!clipCount[c]) { printf(" %s", meClip(c).name); never++; }
  printf(never ? "\n" : " (none)\n");
  if (timeValid) CHECK(never == 0, "%d clips never played in %d days", never, days);
  (void)watchPending;
  (void)breezeOpportunities;
}

// Owner control: from every pose, stepToward() reaches every target pose through real
// transition clips, and a pose hold overrides the daily routine.
static void testControl() {
  for (int from = 0; from < POSE_COUNT; from++) {
    for (int to = 0; to < POSE_COUNT; to++) {
      MeBrain b;
      b.begin(99 + from * 7 + to, (MePose)from);
      MeWorld w;
      int steps = 0;
      while (b.pose() != to && steps < 6) {
        int c = b.stepToward((MePose)to);
        CHECK(c >= 0, "no transition from %s toward %s", ME_POSE_NAMES[b.pose()], ME_POSE_NAMES[to]);
        if (c < 0) break;
        CHECK(meClip(c).start == b.pose() && meClip(c).end != meClip(c).start, "bad step %s", meClip(c).name);
        b.finished(c, 0, w);
        steps++;
      }
      CHECK(b.pose() == to && steps <= ((from == POSE_STAND || to == POSE_STAND) ? 4 : 3),  // STAND hangs off SIT
            "%s -> %s took %d steps", ME_POSE_NAMES[from], ME_POSE_NAMES[to], steps);
      CHECK(b.stepToward((MePose)to) == -1, "step when already there");
    }
  }
  // hold SIT at night: the routine must not pull her back to sleep while held
  MeBrain b;
  b.begin(5, POSE_SIT);
  MeWorld w;
  w.timeValid = true;
  w.minuteOfDay = 23 * 60 + 30;
  w.holdPose = POSE_SIT;
  CHECK(b.desired(w) == POSE_SIT, "hold SIT ignored at night");
  for (int i = 0; i < 500; i++) {
    int c = b.next(w, i * 10000u);
    if (c >= 0) {
      CHECK(meClip(c).end == POSE_SIT, "held SIT but played %s", meClip(c).name);
      b.finished(c, i * 10000u, w);
    }
  }
  w.holdPose = POSE_CURL;  // "ru ngủ" at noon: she lies down and stays curled (either side)
  w.minuteOfDay = 9 * 60;
  CHECK(b.desired(w) == POSE_CURL, "hold CURL ignored");
  b.begin(6, POSE_CURL_R);
  CHECK(b.desired(w) == POSE_CURL_R, "hold CURL should accept CURL_R");
}

// Sound sequencer: every sound has sane pitches, ends at its duration, gating works.
static void testSound() {
  for (int s = 1; s < SND_COUNT; s++) {
    MeSoundSeq q;
    q.start((MeSnd)s);
    uint32_t dur = MeSoundSeq::durationMs((MeSnd)s);
    const bool cue = s >= SND_TICK;  // Tập viết pacing cues are short on purpose
    CHECK(dur >= (cue ? 10u : 100u) && dur <= 2000, "%s duration %u", ME_SND_NAMES[s], (unsigned)dur);
    int audible = 0;
    for (uint32_t t = 0; t < dur; t += 3) {
      uint16_t f;
      CHECK(q.at(t, f), "%s ended early at %u", ME_SND_NAMES[s], (unsigned)t);
      if (f) {
        audible++;
        CHECK(f >= 100 && f <= 5000, "%s freq %u at %u", ME_SND_NAMES[s], f, (unsigned)t);
      }
    }
    CHECK(audible > (cue ? 3 : 10), "%s nearly silent", ME_SND_NAMES[s]);
    uint16_t f;
    CHECK(!q.at(dur, f) && f == 0 && q.playing() == SND_NONE, "%s does not end", ME_SND_NAMES[s]);
  }
  MeSoundSeq a;  // "aaa" gated at 10 Hz: on 0-49 ms, off 50-99 ms
  a.start(SND_AAA, 10);
  uint16_t f1, f2;
  a.at(20, f1);
  a.at(70, f2);
  CHECK(f1 > 0 && f2 == 0, "aaa gating %u %u", f1, f2);
}

int main() {
  testControl();
  testSound();
  testEnv();
  testBrain(7, true, 12345);
  testBrain(7, true, 777);
  testBrain(1, false, 42);
  if (fails) {
    printf("brain/env: %d FAILURES\n", fails);
    return 1;
  }
  printf("brain/env OK\n");
  return 0;
}
