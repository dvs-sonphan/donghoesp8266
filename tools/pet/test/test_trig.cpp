// MeTrig host test: the hand-made sine against libm, and the lunar calendar (LunarDate.cpp, which
// uses meSinDeg) against a fingerprint of every date 1900-2199 taken from the libm version.
#include <math.h>
#include <stdint.h>
#include <stdio.h>

#include "../../../src/LunarDate.h"
#include "../../../src/me/MeTrig.h"

// FNV-1a of all lunar dates 1900-2199 computed with libm's sin (LunarDate.cpp before MeTrig).
// Build with -DLUNAR_FINGERPRINT=0u to print the fingerprint instead of checking it.
#ifndef LUNAR_FINGERPRINT
#define LUNAR_FINGERPRINT 4884468u
#endif

static int fails = 0;
#define CHECK(c, ...)                \
  do {                               \
    if (!(c)) {                      \
      fprintf(stderr, __VA_ARGS__);  \
      fputc('\n', stderr);           \
      fails++;                       \
    }                                \
  } while (0)

static int daysIn(int m, int y) {
  static const int D[] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
  bool leap = (y % 4 == 0 && y % 100 != 0) || y % 400 == 0;
  return m == 2 && leap ? 29 : D[m - 1];
}

int main() {
  double e = 0;
  for (double x = -20; x < 20; x += 1e-4) e = fmax(e, fmax(fabs(meSin(x) - sin(x)), fabs(meCos(x) - cos(x))));
  CHECK(e < 1e-12, "meSin/meCos max error %g", e);
  e = 0;
  for (double d = -2e6; d < 2e6; d += 0.37) e = fmax(e, fabs(meSinDeg(d) - sin(fmod(d, 360.0) * M_PI / 180)));
  CHECK(e < 1e-12, "meSinDeg max error %g", e);
  // the clock's half gauges: same pixels as sinf/cosf (what the firmware used before)
  for (int a = 180; a <= 360; a += 3) {
    float rad = a * 0.017453292519943295769236907684886;
    for (int r = 6; r <= 40; r++) {
      CHECK((int)(120 + meCosf(rad) * r) == (int)(120 + cosf(rad) * r) &&
                (int)(265 + meSinf(rad) * r) == (int)(265 + sinf(rad) * r),
            "gauge point a=%d r=%d moved", a, r);
    }
  }

  vn_lunar l;
  uint32_t h = 2166136261u;  // FNV-1a over (day, month, year) of every solar date
  int n = 0;
  for (int y = 1900; y <= 2199; y++)
    for (int m = 1; m <= 12; m++)
      for (int d = 1; d <= daysIn(m, y); d++, n++) {
        l.convertSolar2Lunar(d, m, y);
        uint32_t v[3] = {l.get_lunar_dd(), l.get_lunar_mm(), l.get_lunar_yy()};
        for (uint32_t w : v)
          for (int b = 0; b < 4; b++) h = (h ^ ((w >> (8 * b)) & 0xFF)) * 16777619u;
      }
  if (LUNAR_FINGERPRINT == 0u) {
    printf("fingerprint %u\n", h);
    return 0;
  }
  CHECK(h == LUNAR_FINGERPRINT, "lunar dates changed: fingerprint %u", h);
  // Tết (1/1) of a few years
  const int TET[][3] = {{2023, 1, 22}, {2024, 2, 10}, {2025, 1, 29}, {2026, 2, 17}, {2000, 2, 5}};
  for (auto& t : TET) {
    l.convertSolar2Lunar(t[2], t[1], t[0]);
    CHECK(l.get_lunar_dd() == 1 && l.get_lunar_mm() == 1 && (int)l.get_lunar_yy() == t[0], "Tet %d wrong: %u/%u/%u",
          t[0], l.get_lunar_dd(), l.get_lunar_mm(), l.get_lunar_yy());
  }
  printf("trig OK: %d lunar dates, sine error %g\n", n, e);
  return fails ? 1 : 0;
}
