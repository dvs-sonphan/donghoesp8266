// Small sine / cosine without libm's argument reduction.
//
// newlib's sin/sinf pull __ieee754_rem_pio2(f) and their 2/pi tables (~1.4 KB of .rodata, which
// the ESP8266 keeps in DRAM). These fold the argument into [-pi/2, pi/2] by hand and evaluate a
// Taylor polynomial there; error vs libm < 1e-13. Soft double costs a few us a call: fine for
// the few dozen calls per redraw here, not for per-pixel loops.
// Host-tested against libm in tools/pet/test/test_trig.cpp.
#pragma once
#include <math.h>

// sin(x) for |x| <= pi/2 (Taylor series to x^17; remainder <= (pi/2)^19 / 19! < 5e-14).
inline double meSinCore(double x) {
  const double x2 = x * x;
  return x * (1.0 + x2 * (-1.0 / 6 + x2 * (1.0 / 120 + x2 * (-1.0 / 5040 + x2 * (1.0 / 362880 +
         x2 * (-1.0 / 39916800 + x2 * (1.0 / 6227020800.0 + x2 * (-1.0 / 1307674368000.0 +
         x2 * (1.0 / 355687428096000.0)))))))));
}

// sin of an angle in degrees (any size: the lunar calendar passes ~10^5 degrees).
inline double meSinDeg(double deg) {
  double r = deg - 360.0 * floor(deg / 360.0);  // [0, 360)
  if (r >= 180.0) r -= 360.0;                   // [-180, 180)
  if (r > 90.0)
    r = 180.0 - r;
  else if (r < -90.0)
    r = -180.0 - r;
  return meSinCore(r * (3.14159265358979323846 / 180.0));
}

// Radians, for small arguments (a few turns). Double inside: the float result then matches libm's
// double sin/cos rounded to float, so pixel positions truncated from it do not move.
inline double meSin(double x) {
  const double PI_D = 3.14159265358979323846;
  x -= 2 * PI_D * floor(x / (2 * PI_D) + 0.5);  // [-pi, pi]
  if (x > PI_D / 2)
    x = PI_D - x;
  else if (x < -PI_D / 2)
    x = -PI_D - x;
  return meSinCore(x);
}
inline double meCos(double x) { return meSin(x + 3.14159265358979323846 / 2); }
inline float meSinf(float x) { return (float)meSin(x); }
inline float meCosf(float x) { return (float)meCos(x); }
