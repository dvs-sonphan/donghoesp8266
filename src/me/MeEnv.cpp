#include "MeEnv.h"

#include <math.h>

constexpr float MeFanCtl::UP[3];

float meHeatIndexC(float tC, float rh) {
  float t = tC * 1.8f + 32.0f;  // °F
  float hi = 0.5f * (t + 61.0f + (t - 68.0f) * 1.2f + rh * 0.094f);
  if ((hi + t) / 2.0f >= 80.0f) {
    hi = -42.379f + 2.04901523f * t + 10.14333127f * rh - 0.22475541f * t * rh - 0.00683783f * t * t -
         0.05481717f * rh * rh + 0.00122874f * t * t * rh + 0.00085282f * t * rh * rh -
         0.00000199f * t * t * rh * rh;
    if (rh < 13.0f && t >= 80.0f && t <= 112.0f)
      hi -= ((13.0f - rh) / 4.0f) * sqrtf((17.0f - fabsf(t - 95.0f)) / 17.0f);
    else if (rh > 85.0f && t >= 80.0f && t <= 87.0f)
      hi += ((rh - 85.0f) / 10.0f) * ((87.0f - t) / 5.0f);
  }
  return (hi - 32.0f) / 1.8f;
}

uint8_t MeFanCtl::target(float hi) const {
  // rising thresholds for speeds above the current one, falling (with HYST) for those at/below
  uint8_t s = 0;
  for (int i = 0; i < 3; i++) {
    float th = (i < speed_) ? UP[i] - HYST : UP[i];
    if (hi >= th) s = i + 1;
  }
  return s;
}

uint8_t MeFanCtl::update(float tC, float rh, uint32_t nowMs) {
  bool ok = !isnan(tC) && !isnan(rh) && tC > -20 && tC < 70 && rh >= 0 && rh <= 100;
  if (ok) {
    float hi = meHeatIndexC(tC, rh);
    hi_ = have_ ? hi_ + ALPHA * (hi - hi_) : hi;
    have_ = true;
    lastValid_ = nowMs;
  } else if (have_ && nowMs - lastValid_ > STALE_MS) {
    have_ = false;  // sensor gone: do not keep a fan running on stale data
  }
  uint8_t want = have_ ? target(hi_) : 0;
  if (want != speed_ && (!changed_ || nowMs - lastChange_ >= MIN_DWELL_MS || !have_)) {
    speed_ = want;
    lastChange_ = nowMs;
    changed_ = true;
  }
  return speed_;
}
