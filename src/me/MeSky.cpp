#include "MeSky.h"

#include <math.h>

#include "MeTrig.h"

namespace {

struct C {
  float r, g, b;
};

C mix(C a, C b, float t) { return {a.r + (b.r - a.r) * t, a.g + (b.g - a.g) * t, a.b + (b.b - a.b) * t}; }

float clamp01(float v) { return v < 0 ? 0 : (v > 1 ? 1 : v); }

uint16_t to565(C c) {
  auto q = [](float v) { return (int)(v < 0 ? 0 : (v > 255 ? 255 : v + 0.5f)); };
  return (uint16_t)(((q(c.r) >> 3) << 11) | ((q(c.g) >> 2) << 5) | (q(c.b) >> 3));
}

// the room's moonlight (tools/pet/catmodel.py NIGHT_TINT): the frame dims like the fans do
const C NIGHT_TINT = {0.84f, 0.88f, 1.02f};
C lit(C c, float L) { return mix({c.r * NIGHT_TINT.r, c.g * NIGHT_TINT.g, c.b * NIGHT_TINT.b}, c, L); }

const C OUTLINE = {70, 74, 82};   // fans.OUTLINE
const C FRAME = {238, 236, 228};  // painted wooden frame
const C FRAME_IN = {196, 192, 184};
const C SUN_LOW = {255, 150, 64}, SUN_HIGH = {255, 222, 96}, GLOW = {255, 240, 180};
const C MOON = {246, 238, 200}, STAR = {255, 250, 224};
const C CLOUD = {252, 252, 250}, CLOUD_SHADE = {226, 232, 242};

const C DAY_TOP = {92, 168, 232}, DAY_BOT = {178, 222, 246};
const C DUSK_TOP = {84, 86, 156}, DUSK_BOT = {250, 160, 112};
const C NIGHT_TOP = {10, 16, 42}, NIGHT_BOT = {26, 36, 74};

const float PI_F = 3.14159265f;
const int B = 4;  // 1 px outline + 3 px frame

// cloud: four puffs (offset x, y and radius in units of the puff size)
const float PUFF_X[4] = {0, 1.1f, 2.2f, 1.1f}, PUFF_Y[4] = {0, -0.5f, 0, 0.35f}, PUFF_R[4] = {0.9f, 1.15f, 0.85f, 0.9f};
const float PUFF = 1.6f;

const float STAR_FX[MeSkyPrep::NSTARS] = {0.12f, 0.36f, 0.62f, 0.86f, 0.22f, 0.74f, 0.48f, 0.92f, 0.08f};
const float STAR_FY[MeSkyPrep::NSTARS] = {0.18f, 0.10f, 0.24f, 0.12f, 0.52f, 0.56f, 0.80f, 0.86f, 0.88f};
const uint8_t STAR_BIG[MeSkyPrep::NSTARS] = {0, 1, 0, 0, 0, 1, 0, 0, 0};

C sky(float L, float v) {  // v: 0 top .. 1 bottom of the glass
  C day = mix(DAY_TOP, DAY_BOT, v), dusk = mix(DUSK_TOP, DUSK_BOT, v * v), night = mix(NIGHT_TOP, NIGHT_BOT, v);
  return L >= 0.5f ? mix(dusk, day, (L - 0.5f) * 2) : mix(night, dusk, L * 2);
}

// position on an arc across the glass: t 0..1 left -> right, high in the middle
void arc(float t, float iw, float ih, float r, float& x, float& y) {
  float m = r + 2;
  x = m + t * (iw - 2 * m);
  y = m + (1 - meSinf(PI_F * t)) * (ih - 2 * m) * 0.75f;
}

// anti-aliased coverage of a disc edge from the squared distance: sqrt only near the edge
float discCover(float d2, float rad) {
  float lo = rad - 0.5f, hi = rad + 0.5f;
  if (d2 >= hi * hi) return 0;
  if (lo > 0 && d2 <= lo * lo) return 1;
  return clamp01(hi - sqrtf(d2));
}

void box(float cx, float cy, float rad, int16_t& x0, int16_t& x1, int16_t& y0, int16_t& y1) {
  x0 = (int16_t)floorf(cx - rad - 1);
  x1 = (int16_t)ceilf(cx + rad + 1);
  y0 = (int16_t)floorf(cy - rad - 1);
  y1 = (int16_t)ceilf(cy + rad + 1);
}

}  // namespace

uint8_t meDaylight(int m) {
  if (m < 0) return 255;
  const int dawn0 = 5 * 60 + 15, dawn1 = 6 * 60, dusk0 = 17 * 60 + 40, dusk1 = 18 * 60 + 25;
  if (m < dawn0 || m >= dusk1) return 0;
  if (m < dawn1) return (uint8_t)((m - dawn0) * 255 / (dawn1 - dawn0));
  if (m < dusk0) return 255;
  return (uint8_t)((dusk1 - m) * 255 / (dusk1 - dusk0));
}

float meMoonPhase(uint32_t day, int minute) {
  // new moon 2000-01-06 18:14 UTC = local (UTC+7) day 10963.05
  double d = (double)day + minute / 1440.0 - 10963.05;
  double p = fmod(d / 29.530589, 1.0);
  return (float)(p < 0 ? p + 1 : p);
}

void meSkyPrepare(const MeSkyState& s, int w, int h, MeSkyPrep& p) {
  p.w = w;
  p.h = h > MeSkyPrep::MAX_H ? MeSkyPrep::MAX_H : h;
  const int iw = w - 2 * B, ih = p.h - 2 * B;
  p.mx = w / 2;                          // vertical mullion: columns mx-1, mx
  p.my = ih >= 44 ? p.h / 2 : -100;      // horizontal one only on tall windows
  p.L = s.light / 255.0f;
  const float L = p.L;
  p.outline = to565(lit(OUTLINE, L));
  p.frame = to565(lit(FRAME, L));
  C fi = lit(FRAME_IN, L);
  p.frameIn[0] = fi.r, p.frameIn[1] = fi.g, p.frameIn[2] = fi.b;

  float r = (float)(ih < iw ? ih : iw) / 5.0f;
  p.r = r = r < 5 ? 5 : (r > 9 ? 9 : r);
  p.sunA = clamp01((L - 0.3f) / 0.45f);
  p.moonA = clamp01((0.7f - L) / 0.45f);
  p.starA = clamp01((0.55f - L) / 0.35f);
  p.cloudA = 0.92f * clamp01((L - 0.25f) / 0.4f);
  int m = s.minute < 0 ? 720 : s.minute;
  float sunT = clamp01((m - 330) / 780.0f);  // 5:30 .. 18:30
  arc(sunT, (float)iw, (float)ih, r, p.sx, p.sy);
  arc(clamp01(((m - 1080 + 1440) % 1440) / 720.0f), (float)iw, (float)ih, r, p.kx, p.ky);  // 18:00 .. 6:00
  C sc = mix(SUN_LOW, SUN_HIGH, meSinf(PI_F * sunT));
  p.sunCol[0] = sc.r, p.sunCol[1] = sc.g, p.sunCol[2] = sc.b;
  p.cosp = meCosf(2 * PI_F * s.moonPhase);
  p.waxing = s.moonPhase < 0.5f;
  // cloud drifts right, 1 px per 4 minutes, and comes back from the left
  p.cr = r * 0.8f;
  float span = iw + 6 * p.cr;
  p.cx0 = fmodf(m * 0.25f, span) - 3 * p.cr;
  p.cy0 = ih * 0.66f;

  // boxes in glass pixels (empty when invisible)
  p.sbx1 = p.mbx1 = p.cbx1 = -1;
  if (p.sunA > 0) box(p.sx, p.sy, r * 2.2f, p.sbx0, p.sbx1, p.sby0, p.sby1);
  if (p.moonA > 0) box(p.kx, p.ky, r, p.mbx0, p.mbx1, p.mby0, p.mby1);
  if (p.cloudA > 0) {
    float u = p.cr * PUFF;
    box(p.cx0 + 1.1f * u, p.cy0 - 0.05f * u, 2.35f * u, p.cbx0, p.cbx1, p.cby0, p.cby1);
  }
  for (int i = 0; i < MeSkyPrep::NSTARS; i++) {
    p.stx[i] = (int16_t)(STAR_FX[i] * (iw - 4)) + 2;
    p.sty[i] = (int16_t)(STAR_FY[i] * (ih - 4)) + 2;
    float kdx = p.stx[i] + 0.5f - p.kx, kdy = p.sty[i] + 0.5f - p.ky;
    bool hidden = p.starA <= 0 || kdx * kdx + kdy * kdy < (r + 3) * (r + 3);  // behind the moon
    bool dim = ((s.twinkle + i * 3) % 7) == 0;
    p.sta[i] = hidden ? 0 : (dim ? 0.45f : 1.0f) * p.starA;
    p.stHalo[i] = hidden || !STAR_BIG[i] ? 0 : (dim ? 0.1f : 0.45f) * p.starA;
  }
}

void meSkyRow(const MeSkyPrep& p, int y, uint16_t* out) {
  const int w = p.w, h = p.h, ih = h - 2 * B;
  if (y == 0 || y == h - 1) {
    for (int x = 0; x < w; x++) out[x] = p.outline;
    return;
  }
  if (y < B || y >= h - B || y == p.my - 1 || y == p.my) {
    for (int x = 0; x < w; x++) out[x] = (x == 0 || x == w - 1) ? p.outline : p.frame;
    return;
  }
  const int gyi = y - B;
  const float gy = gyi + 0.5f;
  const C skyc = sky(p.L, clamp01(gy / ih));
  const C frameIn = {p.frameIn[0], p.frameIn[1], p.frameIn[2]};
  const uint16_t base = to565(skyc), edgeC = to565(mix(skyc, frameIn, 0.55f));
  const bool edgeRow = (y == B) || (y == p.my + 1);
  const bool sunRow = gyi >= p.sby0 && gyi <= p.sby1, moonRow = gyi >= p.mby0 && gyi <= p.mby1;
  const bool cloudRow = gyi >= p.cby0 && gyi <= p.cby1;
  int rowStars[MeSkyPrep::NSTARS], nrs = 0;
  for (int i = 0; i < MeSkyPrep::NSTARS; i++)
    if (p.sta[i] > 0 && gyi >= p.sty[i] - 1 && gyi <= p.sty[i] + 1) rowStars[nrs++] = i;
  // moon: half chord of the disc at the 3 sub-rows of this pixel row (sample rows of the 3x3 grid)
  float hw[3] = {-1, -1, -1};
  if (moonRow)
    for (int j = 0; j < 3; j++) {
      float oy = gy - 0.5f + (j + 0.5f) / 3 - p.ky, q = p.r * p.r - oy * oy;
      hw[j] = q < 0 ? -1 : sqrtf(q);
    }
  const C sunCol = {p.sunCol[0], p.sunCol[1], p.sunCol[2]};

  for (int x = 0; x < w; x++) {
    if (x == 0 || x == w - 1) {
      out[x] = p.outline;
      continue;
    }
    if (x < B || x >= w - B || x == p.mx - 1 || x == p.mx) {
      out[x] = p.frame;
      continue;
    }
    const int gxi = x - B;
    const bool edge = edgeRow || x == B || x == p.mx + 1;
    const bool inSun = sunRow && gxi >= p.sbx0 && gxi <= p.sbx1;
    const bool inMoon = moonRow && gxi >= p.mbx0 && gxi <= p.mbx1;
    const bool inCloud = cloudRow && gxi >= p.cbx0 && gxi <= p.cbx1;
    int star = -1;
    float starAlpha = 0;
    for (int k = 0; k < nrs; k++) {
      int i = rowStars[k], dx = gxi - p.stx[i], dy = gyi - p.sty[i];
      if (dx == 0 && dy == 0) star = i, starAlpha = p.sta[i];
      else if (dx * dy == 0 && dx * dx + dy * dy == 1 && p.stHalo[i] > 0) star = i, starAlpha = p.stHalo[i];
    }
    if (!inSun && !inMoon && !inCloud && star < 0) {
      out[x] = edge ? edgeC : base;
      continue;
    }
    const float gx = gxi + 0.5f;
    C c = skyc;
    if (star >= 0) c = mix(c, STAR, starAlpha);
    if (inSun) {  // soft glow, then the disc
      float dx = gx - p.sx, dy = gy - p.sy, d2 = dx * dx + dy * dy, gr = p.r * 2.2f;
      if (d2 < gr * gr) {
        float d = sqrtf(d2), g = clamp01(1 - (d - p.r) / (p.r * 1.2f));
        c = mix(c, GLOW, 0.35f * g * g * p.sunA);
        c = mix(c, sunCol, clamp01(p.r + 0.5f - d) * p.sunA);
      }
    }
    if (inMoon) {  // 3x3 samples: lit between the limb and the terminator
      int litN = 0, diskN = 0;
      for (int j = 0; j < 3; j++) {
        if (hw[j] < 0) continue;
        for (int i = 0; i < 3; i++) {
          float ox = gx - 0.5f + (i + 0.5f) / 3 - p.kx;
          if (ox < -hw[j] || ox > hw[j]) continue;
          diskN++;
          if (p.waxing ? (ox >= hw[j] * p.cosp) : (ox <= -hw[j] * p.cosp)) litN++;
        }
      }
      if (diskN > 0) {
        c = mix(c, mix(c, MOON, 0.14f), diskN / 9.0f * p.moonA);  // earthshine: the disc is faintly there
        c = mix(c, MOON, litN / 9.0f * p.moonA);
      }
    }
    if (inCloud) {
      float cov = 0, u = p.cr * PUFF;
      for (int i = 0; i < 4 && cov < 1; i++) {
        float dx = gx - (p.cx0 + PUFF_X[i] * u), dy = gy - (p.cy0 + PUFF_Y[i] * u);
        float k = discCover(dx * dx + dy * dy, PUFF_R[i] * u);
        if (k > cov) cov = k;
      }
      if (cov > 0) c = mix(c, gy > p.cy0 + p.cr * 0.4f ? CLOUD_SHADE : CLOUD, cov * p.cloudA);
    }
    if (edge) c = mix(c, frameIn, 0.55f);
    out[x] = to565(c);
  }
}
