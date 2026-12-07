#include "VnchCore.h"

#include <string.h>

namespace vnch {

// ---------------------------------------------------------------------------------------- glyphs
VnchGlyph glyphAt(int idx) {
  VnchGlyph g;
  VNCH_MEMCPY(&g, &VNCH_GLYPHS[idx], sizeof g);
  return g;
}

int glyphByCode(uint16_t code) {
  for (int i = 0; i < VNCH_GLYPH_COUNT; i++) {
    const uint16_t* p = reinterpret_cast<const uint16_t*>(&VNCH_GLYPHS[i]);  // code is the first field
    if (VNCH_READ_U16(p) == code) return i;
  }
  return -1;
}

// ---------------------------------------------------------------------------------------- UTF-8
// Next code point; returns bytes used (0 at the end, 1 for a malformed byte which yields 0xFFFD).
static int utf8Next(const char* s, uint32_t& cp) {
  const uint8_t c = (uint8_t)s[0];
  if (c == 0) return 0;
  int n = c < 0x80 ? 1 : (c >> 5) == 6 ? 2 : (c >> 4) == 14 ? 3 : (c >> 3) == 30 ? 4 : 0;
  if (n == 0) { cp = 0xFFFD; return 1; }
  cp = n == 1 ? c : c & (0xFF >> (n + 1));
  for (int i = 1; i < n; i++) {
    const uint8_t d = (uint8_t)s[i];
    if ((d & 0xC0) != 0x80) { cp = 0xFFFD; return i; }
    cp = (cp << 6) | (d & 0x3F);
  }
  return n;
}

// ---------------------------------------------------------------------------------------- letters
struct Letter {
  uint8_t base;  // ASCII a-z / 0-9
  uint8_t mark;
  uint8_t tone;
  bool upper;
};

static bool decompose(uint32_t c, Letter& l) {
  l = {0, M_NONE, T_NONE, false};
  if (c >= 'a' && c <= 'z' && c != 'f' && c != 'j' && c != 'w' && c != 'z') { l.base = (uint8_t)c; return true; }
  if (c >= 'A' && c <= 'Z' && c != 'F' && c != 'J' && c != 'W' && c != 'Z') { l.base = (uint8_t)(c + 32); l.upper = true; return true; }
  if (c >= '0' && c <= '9') { l.base = (uint8_t)c; return true; }
  if (c == 0x111 || c == 0x110) { l.base = 'd'; l.mark = M_BAR; l.upper = c == 0x110; return true; }
  for (int row = 0; row < 24; row++)
    for (int t = 0; t < 6; t++)
      if (VNCH_READ_U16(&VNCH_VOWELS[row][t]) == c) {
        l.base = VNCH_READ8(&VNCH_VROW[row % 12][0]);
        l.mark = VNCH_READ8(&VNCH_VROW[row % 12][1]);
        l.tone = (uint8_t)t;
        l.upper = row >= 12;
        return true;
      }
  return false;
}

static bool isVowel(const Letter& l) {
  return l.base == 'a' || l.base == 'e' || l.base == 'i' || l.base == 'o' || l.base == 'u' || l.base == 'y';
}

// Combining mark: kind 1 = tone, 2 = letter mark; 0 = not a combining mark.
static int combining(uint32_t c, uint8_t& v) {
  switch (c) {
    case 0x300: v = T_HUYEN; return 1;
    case 0x301: v = T_SAC; return 1;
    case 0x309: v = T_HOI; return 1;
    case 0x303: v = T_NGA; return 1;
    case 0x323: v = T_NANG; return 1;
    case 0x302: v = M_HAT; return 2;
    case 0x306: v = M_BREVE; return 2;
    case 0x31B: v = M_HORN; return 2;
    default: return 0;
  }
}

// ---------------------------------------------------------------------------------------- compose
static bool push(Line& line, uint8_t glyph, int x, int y, uint8_t letter) {
  if (line.len == MAX_ITEMS) return false;
  line.items[line.len++] = {glyph, letter, (int16_t)x, (int16_t)y};
  return true;
}

// Stroke names "S01".."S13" and tone names give a single glyph. Returns glyph code or 0.
static uint16_t nameCode(const char* t) {
  if (t[0] == 'S' && t[1] >= '0' && t[1] <= '9' && t[2] >= '0' && t[2] <= '9' && t[3] == 0) {
    int n = (t[1] - '0') * 10 + (t[2] - '0');
    return (n >= 1 && n <= 13) ? 0x100 + n : 0;
  }
  static const char* const T[5] = {"T_HUYEN", "T_SAC", "T_HOI", "T_NGA", "T_NANG"};
  for (int i = 0; i < 5; i++)
    if (strcmp(t, T[i]) == 0) return 0x300 + i + 1;
  return 0;
}

bool isGlyphName(const char* t) { return nameCode(t) != 0; }

struct WordLetter {
  Letter l;
  int16_t x;
};

static Err flush(Line& line, const WordLetter* w, int wn, int first) {
  for (int i = 0; i < wn; i++) {
    int g = glyphByCode(w[i].l.base);
    if (g < 0) return E_UNSUPPORTED;
    if (!push(line, (uint8_t)g, w[i].x, 0, (uint8_t)(first + i))) return E_TOOLONG;
  }
  for (int i = 0; i < wn; i++) {
    const Letter& l = w[i].l;
    VnchGlyph g = glyphAt(glyphByCode(l.base));
    bool has = false;
    int ax = 0, ay = 0;
    uint8_t m = l.mark;
    if (m == M_HAT || m == M_BREVE) { has = true; ax = g.ax; ay = g.ay; }
    else if (m == M_HORN || m == M_BAR) { has = true; ax = g.bx; ay = g.by; }
    else if (m == M_NONE && l.base == 'i' && (l.tone == T_NONE || l.tone == T_NANG)) { has = true; ax = g.bx; ay = g.by; m = M_DOT; }
    if (has) {
      int mg = glyphByCode((uint16_t)(0x200 + m));
      if (mg < 0 || !push(line, (uint8_t)mg, w[i].x + ax, ay, (uint8_t)(first + i))) return E_TOOLONG;
    }
  }
  for (int i = 0; i < wn; i++) {
    const Letter& l = w[i].l;
    if (l.tone == T_NONE) continue;
    VnchGlyph g = glyphAt(glyphByCode(l.base));
    int tx, ty;
    if (l.tone == T_NANG && l.base == 'y') { tx = 14; ty = NANG_Y; }
    else if (l.tone == T_NANG) { tx = g.ax; ty = NANG_Y; }
    else if (l.mark == M_HAT || l.mark == M_BREVE) { tx = g.ax; ty = g.ay + MARK_RISE; }
    else { tx = g.ax; ty = g.ay; }
    int tg = glyphByCode((uint16_t)(0x300 + l.tone));
    if (tg < 0 || !push(line, (uint8_t)tg, w[i].x + tx, ty, (uint8_t)(first + i))) return E_TOOLONG;
  }
  return OK;
}

Err compose(const char* text, Line& line) {
  line = Line();
  if (uint16_t code = nameCode(text)) {
    int gi = glyphByCode(code);
    VnchGlyph g = glyphAt(gi);
    bool tone = g.kind == K_TONE;
    push(line, (uint8_t)gi, tone ? 24 : 0, tone ? 26 : 0, 0);
    line.width = tone ? 48 : g.advance;
    line.letters = 1;
    return OK;
  }
  WordLetter word[MAX_LETTERS];
  int wn = 0, x = 0, first = 0;
  bool pendingSpace = false;
  const char* p = text;
  uint32_t cp;
  int n = utf8Next(p, cp);
  while (n) {
    p += n;
    if (cp == ' ') {
      if (wn > 0) {
        Err e = flush(line, word, wn, first);
        if (e) return e;
        first += wn;
        wn = 0;
        pendingSpace = true;
      }
      n = utf8Next(p, cp);
      continue;
    }
    Letter l;
    uint8_t dummy;
    if (!decompose(cp, l)) return combining(cp, dummy) ? E_BADMARK : E_UNSUPPORTED;
    for (;;) {  // combining marks that follow
      uint32_t mc;
      int mn = utf8Next(p, mc);
      uint8_t v;
      int kind = mn ? combining(mc, v) : 0;
      if (!kind) { cp = mc; n = mn; break; }
      p += mn;
      if (kind == 1 && l.tone == T_NONE && isVowel(l)) l.tone = v;
      else if (kind == 2 && v == M_HAT && l.mark == M_NONE && (l.base == 'a' || l.base == 'e' || l.base == 'o')) l.mark = M_HAT;
      else if (kind == 2 && v == M_BREVE && l.mark == M_NONE && l.base == 'a') l.mark = M_BREVE;
      else if (kind == 2 && v == M_HORN && l.mark == M_NONE && (l.base == 'o' || l.base == 'u')) l.mark = M_HORN;
      else return E_BADMARK;
    }
    if (line.letters >= MAX_LETTERS) return E_TOOLONG;
    if (pendingSpace) { x += SPACE; pendingSpace = false; }
    int gi = glyphByCode(l.base);
    if (gi < 0) return E_UNSUPPORTED;
    word[wn++] = {l, (int16_t)x};
    x += glyphAt(gi).advance;
    line.letters++;
    line.hadUpper |= l.upper;
  }
  if (wn > 0) {
    Err e = flush(line, word, wn, first);
    if (e) return e;
  }
  if (line.letters == 0) return E_EMPTY;
  line.width = (int16_t)x;
  return OK;
}

// ---------------------------------------------------------------------------------------- animator
static int32_t isqrt32(uint32_t v) {
  if (v < 2) return (int32_t)v;
  uint32_t x = v, y = x / 2 + (x & 1);
  while (y < x) {
    x = y;
    y = (x + v / x) / 2;
  }
  return (int32_t)x;
}

static int32_t divRound(int32_t a, int32_t b) {  // b > 0, round half away from zero
  return a >= 0 ? (a + b / 2) / b : -((-a + b / 2) / b);
}

static int slantX(int x, int y, uint8_t deg) { return deg ? x + (y * 27) / 100 : x; }

void Animator::begin(const Line* line, uint8_t slantDeg, int32_t step16) {
  *this = Animator();
  line_ = line;
  slant_ = slantDeg;
  step_ = step16 < 1 ? 1 : step16;
}

Animator::P Animator::placed(int16_t px, int16_t py) const {
  const Item& it = line_->items[curItem_];
  int x = px + it.x, y = py + it.y;
  P r;
  r.x = (int16_t)slantX(x, y, slant_);
  r.y = (int16_t)y;
  return r;
}

bool Animator::openStroke(Pen& out) {
  for (;;) {
    if (item_ >= line_->len) return false;
    VnchGlyph g = glyphAt(line_->items[item_].glyph);
    if (stroke_ < g.strokes) {
      curItem_ = item_;
      int32_t off = VNCH_READ_U16(&VNCH_STROKE_OFF[g.first + stroke_]);
      // first op is always a Move
      P p = placed(VNCH_READ16(&VNCH_SEGS[off + 1]), VNCH_READ16(&VNCH_SEGS[off + 2]));
      pos_ = off + 3;
      cur_ = p;
      src_ = S_NONE;
      ax_ = bx_ = p.x * 16;
      ay_ = by_ = p.y * 16;
      len_ = u_ = 0;
      need_ = step_;
      out = {Pen::DOWN, ax_, ay_, (uint8_t)item_, (uint8_t)stroke_};
      stroke_++;
      return true;
    }
    item_++;
    stroke_ = 0;
  }
}

bool Animator::nextVertex(int32_t& vx, int32_t& vy) {
  for (;;) {
    if (src_ == S_LINE) {
      src_ = S_NONE;
      vx = cur_.x * 16;
      vy = cur_.y * 16;
      return true;
    }
    if (src_ == S_QUAD) {
      const int n = QUAD_CHORDS, k = k_;
      const int32_t a = (n - k) * (n - k), b = 2 * k * (n - k), d = k * k, nn = n * n;
      vx = divRound((a * p0_.x + b * c_.x + d * cur_.x) * 16, nn);
      vy = divRound((a * p0_.y + b * c_.y + d * cur_.y) * 16, nn);
      if (k < n) k_++; else src_ = S_NONE;
      return true;
    }
    int op = VNCH_READ16(&VNCH_SEGS[pos_]);
    if (op == 3) return false;
    if (op == 1) {
      cur_ = placed(VNCH_READ16(&VNCH_SEGS[pos_ + 1]), VNCH_READ16(&VNCH_SEGS[pos_ + 2]));
      pos_ += 3;
      src_ = S_LINE;
    } else {  // 2 = quad
      p0_ = cur_;
      c_ = placed(VNCH_READ16(&VNCH_SEGS[pos_ + 1]), VNCH_READ16(&VNCH_SEGS[pos_ + 2]));
      cur_ = placed(VNCH_READ16(&VNCH_SEGS[pos_ + 3]), VNCH_READ16(&VNCH_SEGS[pos_ + 4]));
      pos_ += 5;
      src_ = S_QUAD;
      k_ = 1;
    }
  }
}

bool Animator::next(Pen& out) {
  for (;;) {
    if (up_) {
      up_ = false;
      pos_ = -1;
      out = {Pen::UP, 0, 0, 0, 0};
      return true;
    }
    if (pos_ < 0) return openStroke(out);
    const int32_t left = len_ - u_;
    if (left >= need_) {
      u_ += need_;
      need_ = step_;
      out = {Pen::TO, ax_ + (bx_ - ax_) * u_ / len_, ay_ + (by_ - ay_) * u_ / len_, 0, 0};
      return true;
    }
    need_ -= left;
    int32_t vx, vy;
    if (nextVertex(vx, vy)) {
      ax_ = bx_;
      ay_ = by_;
      bx_ = vx;
      by_ = vy;
      const int32_t dx = vx - ax_, dy = vy - ay_;
      len_ = (isqrt32((uint32_t)(4 * (dx * dx + dy * dy))) + 1) / 2;
      u_ = 0;
    } else {
      up_ = true;  // end of stroke: finish exactly at the end point
      if (need_ < step_) {
        need_ = step_;
        out = {Pen::TO, bx_, by_, 0, 0};
        return true;
      }
    }
  }
}

// ---------------------------------------------------------------------------------------- layout
Layout layoutOf(const Line& line, uint8_t slant) {
  int32_t lo = INT32_MAX, hi = INT32_MIN;
  Animator a;
  a.begin(&line, slant, 16);
  Pen e;
  while (a.next(e))
    if (e.type != Pen::UP) {
      if (e.x < lo) lo = e.x;
      if (e.x > hi) hi = e.x;
    }
  if (lo > hi) lo = hi = 0;
  const int32_t band = Y_MAX - Y_MIN, areaH = FOOT - HEAD;
  const int32_t sH = (areaH << 16) / (band + 12);
  int32_t ext = hi - lo;
  if (ext < 16) ext = 16;
  const int32_t sW = (SCREEN_W - 20) * 16 * 65536 / ext;
  Layout l;
  l.s = sH < sW ? sH : sW;
  l.base = HEAD * 256 + (areaH * 256 - band * l.s / 256) / 2 + Y_MAX * l.s / 256;
  l.ox = (SCREEN_W * 256 - (hi - lo) * l.s / 4096) / 2 - lo * l.s / 4096;
  int32_t r = (5 * l.s + 65536) / 131072;
  l.penR = r < 1 ? 1 : r > 2 ? 2 : r;
  l.step16 = (64 * 65536 + l.s) / (2 * l.s);
  return l;
}

// ---------------------------------------------------------------------------------------- session
static bool reached(uint32_t now, uint32_t t) { return (uint32_t)(now - t) < 0x80000000u; }
static uint32_t clampU(uint32_t v, uint32_t lo, uint32_t hi) { return v < lo ? lo : v > hi ? hi : v; }

void Config::sanitize() {
  goal = (uint8_t)clampU(goal, 3, 8);
  if (pomoMin > 30) pomoMin = 30;
  breakMin = (uint8_t)clampU(breakMin, 1, 5);
  memoryMs = clampU(memoryMs, 1000, 30000);
  celebrateMs = clampU(celebrateMs, 5000, 30000);
}

void Session::setConfig(const Config& c) {
  cfg = c;
  cfg.sanitize();
  if (fish >= cfg.goal) fish = cfg.goal - 1;
  if (!cfg.memory) {
    hasHide_ = false;
    hidden = false;
  }
}

void Session::start(uint32_t now) {
  phase = PH_WRITING;
  fish = 0;
  workMs_ = 0;
  last_ = now;
  hasHide_ = false;
  hidden = false;
}

void Session::resume(uint32_t now) {
  switch (phase) {
    case PH_IDLE: start(now); break;
    case PH_CELEBRATING: fish = 0; phase = PH_WRITING; break;
    case PH_BREAK: workMs_ = 0; phase = PH_WRITING; break;
    case PH_WRITING: break;
  }
  last_ = now;
}

bool Session::remainingMs(uint32_t& ms) const {
  if (cfg.pomoMin == 0) return false;
  uint32_t total = cfg.pomoMin * 60000u;
  ms = workMs_ >= total ? 0 : total - workMs_;
  return true;
}

void Session::drawn(uint32_t now) {
  hidden = false;
  hasHide_ = cfg.memory;
  hideAt_ = now + cfg.memoryMs;
}

void Session::reveal() {
  hidden = false;
  hasHide_ = false;
}

Event Session::reward(uint32_t now) {
  if (phase != PH_WRITING) return {};
  fish++;
  if (fish >= cfg.goal) return celebrate(now);
  return {EV_FISH, fish};
}

Event Session::celebrate(uint32_t now) {
  phase = PH_CELEBRATING;
  until_ = now + cfg.celebrateMs;
  Event e = {EV_CELEBRATE, (uint8_t)(clipN_ % CELEBRATE_CLIP_COUNT)};
  clipN_++;
  return e;
}

Event Session::takeBreak(uint32_t now) {
  phase = PH_BREAK;
  until_ = now + cfg.breakMin * 60000u;
  return {EV_BREAK_START, 0};
}

Event Session::tick(uint32_t now) {
  const uint32_t dt = now - last_;
  last_ = now;
  switch (phase) {
    case PH_IDLE: return {};
    case PH_WRITING:
      workMs_ = workMs_ > 0xFFFFFFFFu - dt ? 0xFFFFFFFFu : workMs_ + dt;
      if (hasHide_ && reached(now, hideAt_)) {
        hasHide_ = false;
        hidden = true;
        return {EV_HIDE, 0};
      }
      if (cfg.pomoMin > 0 && workMs_ >= cfg.pomoMin * 60000u) return takeBreak(now);
      return {};
    case PH_CELEBRATING:
      if (reached(now, until_)) {
        phase = PH_WRITING;
        fish = 0;
        return {EV_NEXT, 0};
      }
      return {};
    case PH_BREAK:
      if (reached(now, until_)) {
        phase = PH_WRITING;
        workMs_ = 0;
        return {EV_BREAK_END, 0};
      }
      return {};
  }
  return {};
}

// ---------------------------------------------------------------------------------------- scheduler
int Scheduler::next(const uint8_t* prog, int current) {
  if (n == 0) {
    for (int k = 1; k <= VNCH_LESSON_COUNT; k++) {
      int i = (rev + k + VNCH_LESSON_COUNT) % VNCH_LESSON_COUNT;
      if (prog[i] == 2 && i != current) {
        rev = i;
        n = 1;
        return i;
      }
    }
  }
  if (n < 255) n++;
  cursor = (cursor + 1) % VNCH_LESSON_COUNT;
  return cursor;
}

static const char QUIZ_WORDS[] VNCH_PROGMEM =
    "cá\0gà\0nhà\0lá\0nơ\0mẹ\0ba\0bé\0mè\0hoa\0mưa\0nắng\0trăng\0sao\0cây\0cờ";

void quizWord(int i, char* out, size_t cap) {
  const char* p = QUIZ_WORDS;
  for (i = i % QUIZ_WORD_COUNT; i > 0; i--) {
    while (VNCH_READ8((const uint8_t*)p++)) {}
  }
  size_t n = 0;
  for (; n + 1 < cap; n++) {
    char c = (char)VNCH_READ8((const uint8_t*)p + n);
    if (!c) break;
    out[n] = c;
  }
  out[n] = 0;
}

// ---------------------------------------------------------------------------------------- lessons
const char* lessonStr(uint16_t off) { return &VNCH_STR[off]; }

VnchLesson lessonAt(int idx) {
  VnchLesson l;
  VNCH_MEMCPY(&l, &VNCH_LESSONS[idx], sizeof l);
  return l;
}

int lessonById(const char* id) {
  for (int i = 0; i < VNCH_LESSON_COUNT; i++)
    if (VNCH_STRCMP(id, lessonStr(lessonAt(i).id)) == 0) return i;
  return -1;
}

int lessonNext(int idx) { return (idx + 1) % VNCH_LESSON_COUNT; }

}  // namespace vnch
