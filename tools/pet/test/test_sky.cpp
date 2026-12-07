// MeSky host test: daylight ramp, moon phase, and a contact sheet of windows (PPM on stdout:
// rows = times of day, columns = window sizes / moon phases) for a visual check.
#include <math.h>
#include <stdio.h>
#include <stdlib.h>

#include <vector>

#include "../../../src/me/MeSky.h"

static int fails = 0;
#define CHECK(c, ...)                         \
  do {                                        \
    if (!(c)) {                               \
      fprintf(stderr, "FAIL: " __VA_ARGS__);  \
      fprintf(stderr, "\n");                  \
      fails++;                                \
    }                                         \
  } while (0)

static float lum(uint16_t c) { return ((c >> 11) << 3) * 0.3f + (((c >> 5) & 63) << 2) * 0.59f + ((c & 31) << 3) * 0.11f; }

int main() {
  // daylight: night, ramps, day; monotonic on the ramps
  CHECK(meDaylight(0) == 0 && meDaylight(4 * 60) == 0 && meDaylight(23 * 60) == 0, "night not dark");
  CHECK(meDaylight(12 * 60) == 255 && meDaylight(7 * 60) == 255 && meDaylight(17 * 60) == 255, "day not light");
  CHECK(meDaylight(-1) == 255, "unknown time must be day");
  for (int m = 1; m < 1440; m++) {
    int a = meDaylight(m - 1), b = meDaylight(m);
    CHECK(abs(a - b) <= 8, "daylight jumps at minute %d (%d -> %d)", m, a, b);
  }
  // moon: 2024-04-08 was a new moon (total eclipse, 18:21 UTC), 2024-04-24 full (06:49 local);
  // local epoch days 19821, 19837
  float p0 = meMoonPhase(19822, 1 * 60), p1 = meMoonPhase(19837, 7 * 60);
  CHECK(p0 < 0.03f || p0 > 0.97f, "new moon phase %.3f", p0);
  CHECK(fabsf(p1 - 0.5f) < 0.03f, "full moon phase %.3f", p1);

  // contact sheet
  const int times[] = {6 * 60, 9 * 60, 12 * 60, 16 * 60, 17 * 60 + 55, 18 * 60 + 10, 21 * 60, 2 * 60};
  const float phases[] = {0.5f, 0.12f, 0.25f, 0.38f, 0.62f, 0.88f};
  const int NT = 8, NP = 6;
  const int sizes[2][2] = {{78, 68}, {84, 37}};
  const int CW = 92, CH = 76;
  const int W = CW * (2 + NP - 1), H = CH * NT;
  std::vector<uint16_t> img(W * H, 0x8410);
  std::vector<uint16_t> row(128);
  for (int ti = 0; ti < NT; ti++) {
    for (int ci = 0; ci < 2 + NP - 1; ci++) {
      int w = sizes[ci == 1][0], h = sizes[ci == 1][1];
      MeSkyState s;
      s.minute = times[ti];
      s.light = meDaylight(times[ti]);
      s.moonPhase = ci < 2 ? phases[0] : phases[ci - 1];
      s.twinkle = (uint8_t)ti;
      MeSkyPrep prep;
      meSkyPrepare(s, w, h, prep);
      for (int y = 0; y < h; y++) {
        meSkyRow(prep, y, row.data());
        for (int x = 0; x < w; x++) img[(ti * CH + 4 + y) * W + ci * CW + 6 + x] = row[x];
      }
      if (ci == 0) {  // sky brightness follows daylight
        meSkyRow(prep, 8, row.data());
        float l = lum(row[w / 2 + 8]);
        if (s.light == 255) CHECK(l > 120, "day sky too dark at %d: %.0f", times[ti], l);
        if (s.light == 0) CHECK(l < 60, "night sky too bright at %d: %.0f", times[ti], l);
      }
    }
  }
  printf("P6\n%d %d\n255\n", W, H);
  for (uint16_t c : img) {
    unsigned char px[3] = {(unsigned char)((c >> 11) << 3), (unsigned char)(((c >> 5) & 63) << 2), (unsigned char)((c & 31) << 3)};
    fwrite(px, 1, 3, stdout);
  }
  if (fails) fprintf(stderr, "sky: %d failures\n", fails);
  else fprintf(stderr, "sky OK\n");
  return fails ? 1 : 0;
}
