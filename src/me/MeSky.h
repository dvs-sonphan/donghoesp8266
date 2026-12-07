// The window in Mè's room: sky by day (sun moving with the hour, a drifting cloud), dusk colours,
// night (moon in its real phase, twinkling stars). Pure C++ (host-tested, tools/pet/test/test_sky.cpp):
// renders one row at a time into RGB565, anti-aliased, so the firmware draws it flicker-free.
// ESP8266 has no FPU: meSkyPrepare does the float geometry once per redraw; meSkyRow copies
// precomputed RGB565 for plain sky / frame pixels and does float work only inside the small boxes
// around the sun, moon, cloud and stars.
#pragma once
#include <stdint.h>

struct MeSkyState {
  uint8_t light = 255;     // 255 day .. 0 night (same value that blends the room palette)
  int16_t minute = 720;    // local minute of the day (sun / moon position, cloud drift); -1 unknown
  float moonPhase = 0.5f;  // 0 new moon, 0.25 first quarter, 0.5 full, 0.75 last quarter
  uint8_t twinkle = 0;     // advances a little on every redraw at night
};

struct MeSkyPrep {
  static const int MAX_H = 96, NSTARS = 9;
  int w = 0, h = 0, mx = 0, my = 0;
  float L = 1, r = 5;
  float sunA = 0, moonA = 0, cloudA = 0, starA = 0;
  float sx = 0, sy = 0, kx = 0, ky = 0;  // sun, moon centres (glass coordinates)
  float sunCol[3] = {0, 0, 0};
  float cosp = 1;
  bool waxing = true;
  float cr = 0, cx0 = 0, cy0 = 0;  // cloud puff unit and origin
  int16_t sbx0 = 0, sbx1 = -1, sby0 = 0, sby1 = -1;  // boxes (glass pixels, inclusive)
  int16_t mbx0 = 0, mbx1 = -1, mby0 = 0, mby1 = -1;
  int16_t cbx0 = 0, cbx1 = -1, cby0 = 0, cby1 = -1;
  int16_t stx[NSTARS], sty[NSTARS];
  float sta[NSTARS], stHalo[NSTARS];  // centre and halo alpha (0 = star hidden)
  uint16_t outline = 0, frame = 0;
  float frameIn[3] = {0, 0, 0};
};

// Daylight 255 (day) .. 0 (night) for a local minute of the day; ramps at dawn and dusk
// (Đồng Nai, ~11°N: sunrise 5:35-6:10, sunset 17:30-18:10 through the year).
uint8_t meDaylight(int minuteOfDay);

// Moon phase 0..1 for a local day number (days since 1970-01-01 in local time, UTC+7).
float meMoonPhase(uint32_t localEpochDay, int minuteOfDay);

// Geometry of a w x h window (h <= MeSkyPrep::MAX_H) for this state.
void meSkyPrepare(const MeSkyState& s, int w, int h, MeSkyPrep& p);
// Row y (0..h-1), frame included, as RGB565 (native value).
void meSkyRow(const MeSkyPrep& p, int y, uint16_t* out);
