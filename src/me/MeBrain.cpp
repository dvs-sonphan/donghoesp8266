#include "MeBrain.h"

#include <string.h>

// phase start (minute of day), PH_NIGHT last because it wraps past midnight
static const uint16_t PHASE_START[PH_COUNT] = {
    23 * 60,        // NIGHT
    5 * 60,         // WAKEUP
    7 * 60,         // BREAKFAST
    8 * 60 + 30,    // ACTIVE
    10 * 60 + 30,   // GROOMREST
    12 * 60,        // NAP
    14 * 60,        // EXPLORE
    16 * 60 + 30,   // DINNER
    18 * 60,        // EVENING
    21 * 60,        // WINDDOWN
};

static bool asleepPose(MePose p) { return p == POSE_CURL || p == POSE_CURL_R; }

static bool nameHas(const char* name, const char* s) { return strstr(name, s) != nullptr; }

void MeBrain::begin(uint32_t seed, MePose start) {
  rng_ = seed ? seed : 0x9E3779B9u;
  pose_ = start;
  last_[0] = last_[1] = last_[2] = -1;
  rareEver_ = false;
  ateDay_ = atePhase_ = -1;
  reactedFan_ = false;
  litterEver_ = ateEver_ = false;
  litterDay_ = -1;
  litterCount_ = 0;
}

uint32_t MeBrain::rand32() {  // xorshift32
  uint32_t x = rng_;
  x ^= x << 13;
  x ^= x >> 17;
  x ^= x << 5;
  return rng_ = x;
}

// each boundary moves by a per-day amount in [-15, +15] minutes
int MeBrain::phaseStart(int i, uint16_t day) {
  uint32_t h = (uint32_t)day * 2654435761u ^ (uint32_t)(i + 1) * 40503u;
  h ^= h >> 15;
  h *= 2246822519u;
  h ^= h >> 13;
  return PHASE_START[i] + (int)(h % 31) - 15;
}

MePhase MeBrain::phase(const MeWorld& w) const {
  if (!w.timeValid) return PH_ACTIVE;
  int m = w.minuteOfDay;
  MePhase ph = PH_NIGHT;  // before WAKEUP or after NIGHT start
  for (int i = PH_WAKEUP; i < PH_COUNT; i++)
    if (m >= phaseStart(i, w.dayOfYear)) ph = (MePhase)i;
  if (m >= phaseStart(PH_NIGHT, w.dayOfYear)) ph = PH_NIGHT;
  return ph;
}

MePose MeBrain::desired(const MeWorld& w) const {
  if (w.holdPose < POSE_COUNT) {  // the owner asked: sleep here / stay up
    MePose h = (MePose)w.holdPose;
    return (asleepPose(h) && asleepPose(pose_)) ? pose_ : h;
  }
  if (pose_ == POSE_STAND) return POSE_SIT;  // standing is only for a trick or two
  if (!w.timeValid) return pose_;  // clock unknown: stay put, neutral idling only
  MePhase ph = phase(w);
  switch (ph) {
    case PH_NIGHT:
    case PH_NAP:
      return asleepPose(pose_) ? pose_ : POSE_CURL;
    case PH_GROOMREST:
    case PH_WINDDOWN:
      return POSE_LOAF;
    case PH_BREAKFAST:
    case PH_DINNER:
      // she gets up to eat even when it is hot
      if (!(ateDay_ == w.dayOfYear && atePhase_ == ph)) return POSE_SIT;
      break;
    default:
      break;
  }
  if (w.batteryLow || w.hot) return POSE_LOAF;  // tired / too hot: lie flat in the breeze
  return POSE_SIT;
}

// pose graph: STAND <-> SIT <-> LOAF <-> CURL / CURL_R
static MePose hop(MePose from, MePose to) {
  if (from == to) return from;
  if (asleepPose(from) && asleepPose(to)) return to;  // turn over
  if (from == POSE_STAND) return POSE_SIT;
  if (from == POSE_SIT) return to == POSE_STAND ? POSE_STAND : POSE_LOAF;
  if (from == POSE_LOAF) return (to == POSE_SIT || to == POSE_STAND) ? POSE_SIT : POSE_CURL;
  return POSE_LOAF;  // from a curl
}

int MeBrain::stepToward(MePose target) {
  if (target >= POSE_COUNT || target == pose_) return -1;
  return pickTransition(hop(pose_, target));
}

int MeBrain::pickTransition(MePose to) {
  int cand[8], n = 0;
  for (int c = 0; c < ME_CLIP_COUNT && n < 8; c++)
    if (const MeClipInfo ci = meClip(c); ci.start == pose_ && ci.end == to) cand[n++] = c;
  return n ? cand[rand32() % n] : -1;
}

float MeBrain::weight(int c, const MeWorld& w, MePhase ph, uint32_t nowMs) const {
  const MeClipInfo ci = meClip(c);
  bool asleep = asleepPose(pose_);
  // in-place clips only; exceptions: turning over while asleep (curl <-> curl_r), and getting up
  // on four legs for a trick when nobody asked her to stay put
  bool standUp = ci.end == POSE_STAND && w.holdPose >= POSE_COUNT;
  if (ci.start != pose_ || (ci.end != pose_ && !(asleep && asleepPose(ci.end)) && !standUp)) return 0;
  float wt = 0;
  switch (ci.group) {
    case G_IDLE: wt = 35; break;
    case G_OBSERVE: wt = 10; break;
    case G_GROOM: wt = (ph == PH_GROOMREST || ph == PH_EVENING) ? 35 : 20; break;
    case G_PLAY: wt = (ph == PH_ACTIVE || ph == PH_EXPLORE) ? 25 : (ph == PH_EVENING ? 10 : 4); break;
    case G_REST: wt = 15; break;
    case G_SLEEPY:
      wt = (ph == PH_WINDDOWN || ph == PH_NIGHT || ph == PH_NAP || w.batteryLow) ? 25 : 3;
      break;
    case G_SLEEP: wt = 50; break;
    case G_WAKE: wt = ph == PH_WAKEUP ? 25 : 3; break;  // sit_stretch
    case G_RARE:
      wt = 5;
      if (rareEver_ && nowMs - lastRare_ < RARE_COOLDOWN_MS) wt = 0;
      break;
    case G_EAT: {
      bool meal = ph == PH_BREAKFAST || ph == PH_DINNER;
      bool ate = ateDay_ == w.dayOfYear && atePhase_ == ph;
      wt = (meal && !ate && w.timeValid) ? 80 : 0;
      break;
    }
    case G_LITTER: {
      // needs the clock (a day count), spaced out, never more than a few a day; soon after a meal
      const uint8_t today = litterDay_ == w.dayOfYear ? litterCount_ : 0;
      const bool spaced = !litterEver_ || nowMs - lastLitter_ >= LITTER_GAP_MS;
      const bool afterMeal = ateEver_ && nowMs - ateMs_ < LITTER_AFTER_MEAL_MS;
      wt = (w.timeValid && spaced && today < LITTER_PER_DAY) ? (afterMeal ? 20.0f : 4.0f) : 0;
      break;
    }
    case G_BREEZE:
      // Mè loves the fan: when the breeze reaches her, enjoying it dominates
      wt = (w.fanSpeed && w.fanOnMe && ci.fan == w.fanSide) ? 45.0f + 10.0f * w.fanSpeed : 0;
      break;
    case G_FAN:
      if (asleep || !w.fanSpeed) return 0;
      if (nameHas(ci.name, "watch")) {
        char side = w.fanSide == 'D' ? 'C' : w.fanSide;
        wt = (w.fanJustOn && ci.fan == side) ? 400 : 0;
      } else {  // "aaa" into the fan: only facing a fan at the side that blows at her
        wt = (w.fanOnMe && ci.fan == w.fanSide && ph != PH_WINDDOWN) ? 10 : 0;
      }
      break;
    default: wt = 0;
  }
  // clock unknown: neutral idling, plus the breeze (the fan depends on heat, not on time)
  if (!w.timeValid && !(ci.group == G_IDLE || ci.group == G_OBSERVE || ci.group == G_BREEZE)) return 0;
  if (asleep && !(ci.group == G_SLEEP || ci.group == G_BREEZE)) return 0;
  if (c == last_[0]) wt *= 0.1f;
  else if (c == last_[1] || c == last_[2]) wt *= 0.5f;
  return wt;
}

int MeBrain::next(const MeWorld& w, uint32_t nowMs) {
  MePose want = desired(w);
  if (want != pose_) {
    // drift toward the wanted pose; breeze still wins if the fan is on her
    bool breeze = w.fanSpeed && w.fanOnMe;
    uint32_t pct = breeze ? 25 : 55;
    if (w.timeValid && (phase(w) == PH_NIGHT || phase(w) == PH_NAP)) pct = 70;
    if (rand32() % 100 < pct) {
      int c = pickTransition(hop(pose_, want));
      if (c >= 0) return c;
    }
  }
  MePhase ph = phase(w);
  float ws[ME_CLIP_COUNT];
  float total = 0;
  for (int c = 0; c < ME_CLIP_COUNT; c++) total += ws[c] = weight(c, w, ph, nowMs);
  if (total <= 0) return -1;
  float r = (rand32() >> 8) * (1.0f / 16777216.0f) * total;
  for (int c = 0; c < ME_CLIP_COUNT; c++) {
    if (ws[c] <= 0) continue;
    if (r < ws[c]) return c;
    r -= ws[c];
  }
  for (int c = ME_CLIP_COUNT - 1; c >= 0; c--)
    if (ws[c] > 0) return c;
  return -1;
}

void MeBrain::finished(int c, uint32_t nowMs, const MeWorld& w) {
  if (c < 0 || c >= ME_CLIP_COUNT) return;
  const MeClipInfo ci = meClip(c);
  pose_ = ci.end;
  last_[2] = last_[1];
  last_[1] = last_[0];
  last_[0] = c;
  if (ci.group == G_RARE) {
    lastRare_ = nowMs;
    rareEver_ = true;
  }
  if (ci.group == G_FAN && nameHas(ci.name, "watch")) reactedFan_ = true;
  if (ci.group == G_EAT) {
    ateDay_ = w.dayOfYear;
    atePhase_ = phase(w);
    ateMs_ = nowMs;
    ateEver_ = true;
  }
  if (ci.group == G_LITTER) {
    litterCount_ = (litterDay_ == w.dayOfYear ? litterCount_ : 0) + 1;
    litterDay_ = w.dayOfYear;
    lastLitter_ = nowMs;
    litterEver_ = true;
  }
}

uint32_t MeBrain::gapMs(const MeWorld& w) {
  uint32_t lo, hi;
  if (asleepPose(pose_)) {
    lo = 15000; hi = 60000;
  } else if (w.fanSpeed && w.fanOnMe) {
    lo = 3000; hi = 12000;  // in the breeze: keeps coming back to it
  } else {
    lo = 5000; hi = 25000;
  }
  return lo + rand32() % (hi - lo + 1);
}
