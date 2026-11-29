// Room climate -> fan speed for Mè (Đồng Nai: hot and humid all year).
// Pure C++ (host-testable).
#pragma once
#include <stdint.h>

// Heat index ("feels like") in °C from air temperature °C and relative humidity %,
// NOAA / Rothfusz regression with the standard low-humidity and high-humidity
// adjustments; below ~26.7 °C it is the simple Steadman formula.
float meHeatIndexC(float tC, float rh);

// Fan speed 0..3 from the heat index, with smoothing, hysteresis and a minimum
// time between speed changes, so the fan does not flap when it hovers at a threshold.
//   HI < 29 off | 29..33 speed 1 | 33..38 speed 2 | >= 38 speed 3   (°C, rising)
//   a speed drops only when HI falls HYST below its threshold
class MeFanCtl {
 public:
  static constexpr float UP[3] = {29.0f, 33.0f, 38.0f};
  static constexpr float HYST = 1.0f;
  static constexpr float ALPHA = 0.2f;              // EMA weight per reading (~3 s period)
  static constexpr uint32_t MIN_DWELL_MS = 60000;   // at most one speed change per minute
  static constexpr uint32_t STALE_MS = 10UL * 60000;  // no valid reading for this long -> fan off

  // Feed one reading (NaN when the sensor failed). Returns the current speed.
  uint8_t update(float tC, float rh, uint32_t nowMs);
  uint8_t speed() const { return speed_; }
  bool valid() const { return have_; }
  float heatIndex() const { return hi_; }  // smoothed; meaningless when !valid()

 private:
  uint8_t target(float hi) const;
  bool have_ = false;
  float hi_ = 0;
  uint8_t speed_ = 0;
  uint32_t lastChange_ = 0, lastValid_ = 0;
  bool changed_ = false;
};
