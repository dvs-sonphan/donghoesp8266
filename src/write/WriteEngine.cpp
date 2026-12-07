#include "WriteEngine.h"
#include "WriteIcon.h"
#include "WriteIcons.h"
#include "WriteWeb.h"

#include <ArduinoJson.h>
#include <LittleFS.h>

using namespace vnch;

namespace {

constexpr uint16_t C(uint32_t rgb) {
  return (uint16_t)((((rgb >> 16) & 0xF8) << 8) | (((rgb >> 8) & 0xFC) << 3) | ((rgb & 0xFF) >> 3));
}
constexpr uint16_t PAPER = C(0xFDF8EC), LINE_THIN = C(0xC2D4E6), LINE_BASE = C(0x5D7FA0), GHOST = C(0xD6E1EC),
                   PEN_DOT = C(0xE53935), DIACRITIC = C(0xC83232), PURPLE = C(0x4B2A7B), BLUE = C(0x164A8A),
                   BAR = C(0xF6EEDC), BAR_LINE = C(0xE2D6BC), FISH_ON = C(0xF08A24), FISH_OFF = C(0xC9BFA8),
                   TEXT = C(0x4A4036), EYE = C(0x3A2A1A);
constexpr uint16_t MULTI[3] = {C(0x1B5E9E), C(0xD96B27), C(0x2E8B57)};
constexpr uint32_t TICK_MS = 30, TIRED_MS = 15UL * 60000, QUIZ_MS = 120000;
constexpr size_t MAX_BODY = 3072;
const char CLIPS[6][10] PROGMEM = {"feed", "jump", "butterfly", "pounce", "bow", "zoom"};

// Bounded JSON text writer (no heap).
struct W {
  char* b;
  size_t cap, n = 0;
  W(char* buf, size_t c) : b(buf), cap(c) { if (c) b[0] = 0; }
  void c(char ch) { if (n + 1 < cap) { b[n++] = ch; b[n] = 0; } }
  void s(const char* t) { while (*t) c(*t++); }
  void u(uint32_t v) { char t[12]; snprintf(t, sizeof t, "%lu", (unsigned long)v); s(t); }
  void esc(char ch) {
    if (ch == '"' || ch == '\\') c('\\');
    if ((uint8_t)ch >= 0x20) c(ch);
  }
  void q(const char* t) { c('"'); while (*t) esc(*t++); c('"'); }  // RAM string
  void qp(const char* p) {                                         // PROGMEM string
    c('"');
    for (char ch; (ch = (char)pgm_read_byte(p)); p++) esc(ch);
    c('"');
  }
};

void copyP(char* d, const char* p, size_t n) {
  strncpy_P(d, p, n - 1);
  d[n - 1] = 0;
}

const char* inkName(uint8_t i) { return i == 1 ? "purple" : i == 2 ? "blue" : "multi"; }
const char* speedName(uint8_t s) { return s == 1 ? "med" : s == 2 ? "step" : "slow"; }

}  // namespace

// ----------------------------------------------------------------------------------- lifecycle
bool WriteEngine::begin(TFT_eSPI& tft) {
  tft_ = &tft;
  loadProgress();
  loadCfg();
  return load(nullptr, 0, 0) == nullptr;
}

const char* WriteEngine::celebrateClip(uint8_t i) const {
  static char buf[10];
  strcpy_P(buf, CLIPS[i % CELEBRATE_CLIP_COUNT]);
  return buf;
}

WriteEngine::Next WriteEngine::take(uint8_t& arg) {
  Next n = next_;
  arg = arg_;
  next_ = N_NONE;
  return n;
}

// ----------------------------------------------------------------------------------- lessons
// Compose + layout. text == nullptr: course lesson idx. Returns an error text or nullptr; on an
// error the previous lesson stays.
const char* WriteEngine::load(const char* text, int idx, uint32_t now) {
  (void)now;
  char prevText[sizeof text_];
  strlcpy(prevText, text_, sizeof prevText);
  const int prevIdx = lesson_;
  char fresh[sizeof text_];
  if (!text) {
    copyP(fresh, lessonStr(lessonAt(idx).text), sizeof fresh);
    text = fresh;
  }
  Err e = compose(text, line_);
  if (e) {
    if (prevText[0]) compose(prevText, line_);  // always valid
    lesson_ = prevIdx;
    switch (e) {
      case E_UNSUPPORTED: return "có chữ không phải tiếng Việt (f, j, w, z…)";
      case E_BADMARK: return "dấu đặt sai chỗ";
      case E_TOOLONG: return "dài quá";
      default: return "trống";
    }
  }
  strlcpy(text_, text, sizeof text_);
  lesson_ = idx;
  restartAnim();
  return nullptr;
}

const char* WriteEngine::setCourse(int idx, uint32_t now) { return load(nullptr, idx, now); }

const char* WriteEngine::setCustom(const char* raw, uint32_t now) {
  while (*raw == ' ') raw++;
  size_t len = strlen(raw);
  while (len && raw[len - 1] == ' ') len--;
  char t[sizeof text_];
  if (len >= sizeof t) return "dài quá";
  memcpy(t, raw, len);
  t[len] = 0;
  int chars = 0;
  for (size_t i = 0; i < len; i++)
    if (((uint8_t)t[i] & 0xC0) != 0x80) chars++;
  if (chars < 1 || chars > 8) return "1–8 ký tự";
  return load(t, -1, now);
}

void WriteEngine::nextLesson(uint32_t now) {
  if (lesson_ < 0) restartAnim();
  else setCourse(sched_.next(prog_, lesson_), now);
}

void WriteEngine::beginSession(uint32_t now) {
  ses_.start(now);
  sched_.startSession();
  writeMs_ = 0;
  lastUpd_ = now;
  restartAnim();
}

void WriteEngine::restartAnim() {
  quiz_ = quizNext_;
  quizNext_ = false;
  curItem_ = -1;
  lay_ = layoutOf(line_, slant_);
  anim_.begin(&line_, slant_, lay_.step16);
  pts_ = 0;
  steps_ = 1;
  downs_ = 0;
  done_ = held_ = penOn_ = false;
  ses_.reveal();
  if (quiz_) {  // guessing game: blank grid and "?" until the parent reveals the model
    ses_.hidden = true;
    done_ = true;
    quizUntil_ = millis() + QUIZ_MS;
  }
  lastTick_ = millis();
  if (visible_) redraw();
}

// ----------------------------------------------------------------------------------- drawing
void WriteEngine::show(uint32_t now) {
  visible_ = true;
  lastTick_ = now;
  redraw();
}

uint16_t WriteEngine::inkColour(uint8_t item, uint8_t stroke) const {
  if (ink_ == INK_PURPLE) return PURPLE;
  if (ink_ == INK_BLUE) return BLUE;
  Kind k = (Kind)glyphAt(line_.items[item].glyph).kind;
  if (k == K_MARK || k == K_TONE) return DIACRITIC;
  return MULTI[stroke % 3];
}

// Slanted writing is calligraphic: thin on the way up, thick on the way down (screen y grows downward).
int WriteEngine::radiusAt(int y, int prevY) const {
  return slant_ && lay_.penR >= 2 && y <= prevY ? lay_.penR - 1 : lay_.penR;
}

void WriteEngine::dot(int x, int y, uint16_t col, int r) { tft_->fillCircle(x, y, r, col); }

void WriteEngine::drawFish(int cx, int cy, bool on) {
  const uint16_t col = on ? FISH_ON : FISH_OFF;
  if (on) tft_->fillEllipse(cx, cy, 8, 5, col);
  else tft_->drawEllipse(cx, cy, 8, 5, col);
  tft_->fillTriangle(cx - 8, cy, cx - 13, cy - 4, cx - 13, cy + 4, col);
  if (on) tft_->fillRect(cx + 3, cy - 2, 2, 2, EYE);
}

void WriteEngine::drawClock(bool force) {
  uint32_t ms;
  int sec = -1;
  if (ses_.phase == PH_WRITING && ses_.remainingMs(ms)) sec = (int)(ms / 1000);
  if (!force && sec == clockShown_) return;
  clockShown_ = sec;
  tft_->fillRect(172, 0, 68, HEAD - 1, BAR);
  if (sec < 0) return;
  char t[8];
  snprintf(t, sizeof t, "%02d:%02d", sec / 60, sec % 60);
  tft_->setTextColor(TEXT, BAR);
  tft_->setTextDatum(MR_DATUM);
  tft_->drawString(t, SCREEN_W - 4, 18, 4);
}

void WriteEngine::drawHeader() {
  tft_->fillRect(0, 0, SCREEN_W, HEAD, BAR);
  tft_->drawFastHLine(0, HEAD - 1, SCREEN_W, BAR_LINE);
  const int goal = ses_.cfg.goal, gap = goal > 6 ? 20 : 24;
  for (int i = 0; i < goal; i++) drawFish(22 + i * gap, 18, i < ses_.fish);
  fishShown_ = ses_.fish;
  drawClock(true);
}

// A 24x24 picture for the words that have one (cá gà nhà lá nơ Mè), centred in the footer.
void WriteEngine::drawIcon() {
  static const char* const NAMES[WRITE_ICON_COUNT] = {"cá", "gà", "nhà", "lá", "nơ", "mè"};
  if (ses_.hidden) return;
  char w[24];
  size_t n = 0;
  for (; text_[n] && n < sizeof w - 1; n++) w[n] = (text_[n] >= 'A' && text_[n] <= 'Z') ? text_[n] + 32 : text_[n];
  w[n] = 0;
  int k = 0;
  while (k < WRITE_ICON_COUNT && strcmp(w, NAMES[k])) k++;
  if (k == WRITE_ICON_COUNT) return;
  const int x0 = (SCREEN_W - 24) / 2, y0 = FOOT + 4;
  for (int y = 0; y < 24; y++) {
    uint8_t row[3];
    memcpy_P(row, WRITE_ICON_BITS[k] + y * 3, 3);
    const uint32_t v = ((uint32_t)row[0] << 16) | ((uint32_t)row[1] << 8) | row[2];
    for (int x = 0; x < 24;) {
      if (!(v >> (23 - x) & 1)) { x++; continue; }
      int e = x;
      while (e < 24 && (v >> (23 - e) & 1)) e++;
      tft_->drawFastHLine(x0 + x, y0 + y, e - x, TEXT);
      x = e;
    }
  }
}

void WriteEngine::drawFooter() {
  tft_->fillRect(0, FOOT, SCREEN_W, 320 - FOOT, BAR);
  tft_->drawFastHLine(0, FOOT, SCREEN_W, BAR_LINE);
  const int n = ink_ == INK_MULTI ? 3 : 1;
  for (int i = 0; i < n; i++)
    tft_->fillCircle(16 + i * 16, FOOT + 16, 5, ink_ == INK_MULTI ? MULTI[i] : ink_ == INK_PURPLE ? PURPLE : BLUE);
  drawIcon();
  const int x0 = SCREEN_W - 24, y0 = FOOT + 8, y1 = FOOT + 24;
  for (int y = y0; y <= y1; y++) tft_->fillCircle(x0 + (slant_ ? (y1 - y) * 27 / 100 : 0), y, 1, TEXT);
}

void WriteEngine::drawGrid() {
  int px, py;
  for (int y = Y_MIN; y <= Y_MAX; y += UNIT) {
    lay_.px(0, y * 16, px, py);
    if (py < HEAD || py >= FOOT) continue;
    if (y == 0) {
      tft_->drawFastHLine(0, py, SCREEN_W, LINE_BASE);
      tft_->drawFastHLine(0, py + 1, SCREEN_W, LINE_BASE);
    } else {
      tft_->drawFastHLine(0, py, SCREEN_W, LINE_THIN);
    }
  }
  int top, bot;
  lay_.px(0, Y_MAX * 16, px, top);
  lay_.px(0, Y_MIN * 16, px, bot);
  if (top < HEAD) top = HEAD;
  if (bot > FOOT - 1) bot = FOOT - 1;
  for (int k = -8; k <= 8; k++) {
    lay_.px(k * 4 * UNIT * 16, 0, px, py);
    if (px >= 0 && px < SCREEN_W) tft_->drawFastVLine(px, top, bot - top + 1, LINE_THIN);
  }
}

// Light connectors between the letters of a word (stages 3-4): from where one letter ends to where
// the next begins. Only drawn when the gap is small (same word, not across a space).
void WriteEngine::drawLigatures() {
  if (lesson_ < 0 || lessonAt(lesson_).stage < 3 || line_.letters < 2) return;
  Animator a;
  a.begin(&line_, slant_, lay_.step16);
  Pen p;
  int cur = -1, ex = 0, ey = 0, x, y;
  while (a.next(p)) {
    if (p.type == Pen::UP || (Kind)glyphAt(line_.items[p.item].glyph).kind != K_LETTER) continue;
    lay_.px(p.x, p.y, x, y);
    if (p.item != cur) {
      if (cur >= 0) {
        const int gap = line_.items[p.item].x - (line_.items[cur].x + glyphAt(line_.items[cur].glyph).advance);
        if (gap < SPACE / 2 && abs(x - ex) <= 40 && abs(y - ey) <= 40) tft_->drawLine(ex, ey, x, y, GHOST);
      }
      cur = p.item;
    }
    ex = x;
    ey = y;
  }
}

void WriteEngine::drawGhost() {
  drawLigatures();
  Animator a;
  a.begin(&line_, slant_, lay_.step16);
  Pen p;
  int x, y, py = 0;
  while (a.next(p))
    if (p.type != Pen::UP) {
      lay_.px(p.x, p.y, x, y);
      if (p.type == Pen::DOWN) py = y;
      dot(x, y, GHOST, radiusAt(y, py));
      py = y;
    }
}

void WriteEngine::drawHidden() {
  tft_->setTextColor(PEN_DOT, PAPER);
  tft_->setTextDatum(TR_DATUM);
  tft_->drawString("?", SCREEN_W - 8, HEAD + 4, 4);
}

void WriteEngine::redraw() {
  if (!visible_) return;
  const uint32_t t0 = micros();
  tft_->fillRect(0, HEAD, SCREEN_W, FOOT - HEAD, PAPER);
  drawHeader();
  drawGrid();
  if (ses_.hidden) {
    drawHidden();
  } else {
    drawGhost();
    // replay the ink already written
    Animator a;
    a.begin(&line_, slant_, lay_.step16);
    Pen p;
    uint16_t col = 0;
    int x, y, py = 0;
    for (uint32_t n = 0; n < pts_ && a.next(p);) {
      if (p.type == Pen::UP) continue;
      if (p.type == Pen::DOWN) col = inkColour(p.item, p.stroke);
      lay_.px(p.x, p.y, x, y);
      if (p.type == Pen::DOWN) py = y;
      dot(x, y, col, radiusAt(y, py));
      py = y;
      n++;
    }
    penOn_ = false;
  }
  drawFooter();
  redrawUs_ = micros() - t0;
}

void WriteEngine::finishStroke() {
  if (penOn_) dot(lastX_, lastY_, lastCol_, lastR_);
  penOn_ = false;
}

void WriteEngine::pen(const Pen& p, bool) {
  if (p.type == Pen::UP) {
    finishStroke();
    return;
  }
  int x, y;
  lay_.px(p.x, p.y, x, y);
  finishStroke();  // the previous head becomes ink
  if (p.type == Pen::DOWN) {
    lastCol_ = inkColour(p.item, p.stroke);
    downs_++;
    if (curItem_ >= 0 && p.item != curItem_) itemDone();
    curItem_ = p.item;
    cue(p.stroke == 0 ? 0 : 1);
  }
  if (p.type == Pen::DOWN) lastY_ = y;  // a stroke starts: no direction yet
  lastR_ = radiusAt(y, lastY_);
  tft_->fillCircle(x, y, lastR_, PEN_DOT);  // head: same radius as the ink, covered by the next point
  lastX_ = x;
  lastY_ = y;
  penOn_ = true;
  pts_++;
}

// A letter or digit (not a mark or tone) has all its strokes written: a little bell.
void WriteEngine::itemDone() {
  if (curItem_ < 0) return;
  const Kind k = (Kind)glyphAt(line_.items[curItem_].glyph).kind;
  if (k == K_LETTER || k == K_DIGIT) cue(2);
}

void WriteEngine::stepPen(uint32_t now) {
  int budget = speed_ == SP_SLOW ? 1 : speed_ == SP_MED ? 2 : 1 << 20;
  while (budget > 0 && !done_) {
    Pen p;
    if (held_) {
      p = heldPen_;
    } else if (!anim_.next(p)) {
      finishStroke();
      itemDone();
      curItem_ = -1;
      done_ = true;
      ses_.drawn(now);
      return;
    }
    if (p.type == Pen::DOWN && speed_ == SP_STEP && downs_ >= steps_) {
      held_ = true;
      heldPen_ = p;
      return;
    }
    held_ = false;
    pen(p, false);
    if (p.type != Pen::UP) budget--;
  }
}

// ----------------------------------------------------------------------------------- session
void WriteEngine::handle(const Event& e, uint32_t now) {
  switch (e.type) {
    case EV_FISH:
      if (visible_) drawHeader();
      break;
    case EV_CELEBRATE: setNext(N_CELEBRATE, e.arg); break;
    case EV_BREAK_START: setNext(N_BREAK); break;
    case EV_NEXT:
      nextLesson(now);
      if (writeMs_ >= TIRED_MS) {  // 15 minutes of writing: Mè yawns, time to stop
        ses_.stop();
        setNext(N_REST);
      } else {
        setNext(N_WRITE);
      }
      break;
    case EV_BREAK_END:
      restartAnim();
      setNext(N_WRITE);
      break;
    case EV_HIDE:
      if (visible_) redraw();
      break;
    default: break;
  }
}

void WriteEngine::update(uint32_t now) {
  if (ses_.phase == PH_IDLE) return;
  if (ses_.phase == PH_WRITING) writeMs_ += now - lastUpd_;
  lastUpd_ = now;
  handle(ses_.tick(now), now);
  if (quiz_ && (int32_t)(now - quizUntil_) >= 0) endQuiz(now);
  if (!visible_ || ses_.phase != PH_WRITING) return;
  if (ses_.fish != fishShown_) drawHeader();
  drawClock(false);
  if ((uint32_t)(now - lastTick_) < TICK_MS) return;
  lastTick_ = (uint32_t)(now - lastTick_) < 3 * TICK_MS ? lastTick_ + TICK_MS : now;
  const uint32_t t0 = micros();
  stepPen(now);
  const uint32_t dt = micros() - t0;
  tickSumUs_ += dt;
  ticks_++;
  if (dt > tickMaxUs_) tickMaxUs_ = dt;
}

void WriteEngine::printStat() {
  Serial.printf_P(PSTR("[write] lesson %d '%s' pts %lu done %d fish %u/%u redraw %lu us, tick avg %lu max %lu us (n %lu) cues tick %u low %u ting %u quiz %d\n"), lesson_,
                  text_, (unsigned long)pts_, done_, ses_.fish, ses_.cfg.goal, (unsigned long)redrawUs_,
                  (unsigned long)(ticks_ ? tickSumUs_ / ticks_ : 0), (unsigned long)tickMaxUs_, (unsigned long)ticks_, cues_[0], cues_[1],
                  cues_[2], quiz_);
  tickMaxUs_ = tickSumUs_ = ticks_ = 0;
}

void WriteEngine::endQuiz(uint32_t) { restartAnim(); }  // shows the model and writes it

void WriteEngine::quizStart(uint32_t now) {
  char w[24];
  quizWord((int)((now / 13 + ses_.fish * 5 + lesson_ + 16) % QUIZ_WORD_COUNT), w, sizeof w);
  if (!strcmp(w, text_)) quizWord((int)((now / 13 + 1) % QUIZ_WORD_COUNT), w, sizeof w);
  if (ses_.phase == PH_IDLE) beginSession(now);
  quizNext_ = true;
  if (load(w, -1, now)) quizNext_ = false;  // (cannot happen: the words are tested)
  else if (ses_.phase != PH_WRITING) ses_.resume(now);
  setNext(N_WRITE);
}

void WriteEngine::reward(uint32_t now) {
  if (ses_.phase == PH_IDLE) {
    beginSession(now);
    setNext(N_WRITE);
  }
  Event e = ses_.reward(now);
  handle(e, now);
}

void WriteEngine::stop() {
  ses_.stop();
  setNext(N_ME);
}

// ----------------------------------------------------------------------------------- storage
void WriteEngine::loadCfg() {
  File f = LittleFS.open("/write_cfg.json", "r");
  if (!f) return;
  JsonDocument d;
  bool ok = !deserializeJson(d, f);
  f.close();
  if (!ok) return;
  Config c;
  c.goal = d["goal"] | 5;
  c.pomoMin = d["pomoMin"] | 5;
  c.breakMin = d["breakMin"] | 1;
  c.memory = d["memory"] | false;
  ses_.setConfig(c);
  slant_ = (d["slant"] | 0) == 15 ? 15 : 0;
  const char* i = d["ink"] | "multi";
  ink_ = !strcmp(i, "purple") ? INK_PURPLE : !strcmp(i, "blue") ? INK_BLUE : INK_MULTI;
  const char* s = d["speed"] | "slow";
  speed_ = !strcmp(s, "med") ? SP_MED : !strcmp(s, "step") ? SP_STEP : SP_SLOW;
}

bool WriteEngine::saveCfg() {
  File f = LittleFS.open("/write_cfg.tmp", "w");
  if (!f) return false;
  f.printf_P(PSTR("{\"slant\":%u,\"ink\":\"%s\",\"speed\":\"%s\",\"memory\":%s,\"goal\":%u,\"pomoMin\":%u,\"breakMin\":%u}"),
             slant_, inkName(ink_), speedName(speed_), ses_.cfg.memory ? "true" : "false", ses_.cfg.goal,
             ses_.cfg.pomoMin, ses_.cfg.breakMin);
  f.close();
  LittleFS.remove("/write_cfg.json");
  return LittleFS.rename("/write_cfg.tmp", "/write_cfg.json");
}

void WriteEngine::loadProgress() {
  File f = LittleFS.open("/write_prog.json", "r");
  if (!f) return;
  JsonDocument d;
  bool ok = !deserializeJson(d, f);
  f.close();
  if (!ok) return;
  for (JsonPair kv : d.as<JsonObject>()) {
    int i = lessonById(kv.key().c_str());
    int v = kv.value() | 0;
    if (i >= 0 && v >= 0 && v <= 3) prog_[i] = (uint8_t)v;
  }
}

bool WriteEngine::saveProgress() {
  File f = LittleFS.open("/write_prog.tmp", "w");
  if (!f) return false;
  f.print('{');
  bool first = true;
  char id[12];
  for (int i = 0; i < VNCH_LESSON_COUNT; i++) {
    if (!prog_[i]) continue;
    copyP(id, lessonStr(lessonAt(i).id), sizeof id);
    f.printf_P(PSTR("%s\"%s\":%u"), first ? "" : ",", id, prog_[i]);
    first = false;
  }
  f.print('}');
  f.close();
  LittleFS.remove("/write_prog.json");
  return LittleFS.rename("/write_prog.tmp", "/write_prog.json");
}

// ----------------------------------------------------------------------------------- web
int WriteEngine::printState(char* buf, size_t cap) {
  W w(buf, cap);
  const char* ph[] = {"idle", "writing", "celebrating", "break"};
  uint32_t ms;
  w.s("{\"active\":");
  w.s(ses_.phase != PH_IDLE ? "true" : "false");
  w.s(",\"phase\":\"");
  w.s(ph[ses_.phase]);
  w.s("\",\"fish\":");
  w.u(ses_.fish);
  w.s(",\"goal\":");
  w.u(ses_.cfg.goal);
  w.s(",\"remainingMs\":");
  if (ses_.remainingMs(ms)) w.u(ms);
  else w.s("null");
  w.s(",\"hidden\":");
  w.s(ses_.hidden ? "true" : "false");
  w.s(",\"quiz\":");
  w.s(quiz_ ? "true" : "false");
  w.s(",\"lesson\":{\"id\":");
  VnchLesson l = {};
  if (lesson_ >= 0) {
    l = lessonAt(lesson_);
    w.qp(lessonStr(l.id));
  } else {
    w.q("custom");
  }
  w.s(",\"stage\":");
  w.u(lesson_ >= 0 ? l.stage : 5);
  w.s(",\"text\":");
  w.q(text_);
  w.s(",\"title\":");
  if (lesson_ >= 0) w.qp(lessonStr(l.title));
  else w.q(text_);
  w.s(",\"hint\":");
  if (lesson_ >= 0) w.qp(lessonStr(l.hint));
  else w.s("\"\"");
  w.s(",\"isText\":");
  w.s(isGlyphName(text_) ? "false" : "true");
  w.s(",\"isCustom\":");
  w.s(lesson_ < 0 ? "true" : "false");
  w.s("},\"cfg\":{\"slant\":");
  w.u(slant_);
  w.s(",\"ink\":\"");
  w.s(inkName(ink_));
  w.s("\",\"speed\":\"");
  w.s(speedName(speed_));
  w.s("\",\"memory\":");
  w.s(ses_.cfg.memory ? "true" : "false");
  w.s(",\"goal\":");
  w.u(ses_.cfg.goal);
  w.s(",\"pomoMin\":");
  w.u(ses_.cfg.pomoMin);
  w.s(",\"breakMin\":");
  w.u(ses_.cfg.breakMin);
  w.s("}}");
  return (int)w.n;
}

void WriteEngine::sendState(ESP8266WebServer& s, int code) {
  char buf[900];
  printState(buf, sizeof buf);
  s.send(code, "application/json", buf);
}

void WriteEngine::fail(ESP8266WebServer& s, int code, const char* msg) {
  char b[160];
  W w(b, sizeof b);
  w.s("{\"error\":");
  w.q(msg);
  w.c('}');
  s.send(code, "application/json", b);
}

// Reads the JSON body into doc. false = a reply was already sent.
bool WriteEngine::body(ESP8266WebServer& s, void* docp) {
  if (hooks_.alarm && hooks_.alarm()) {
    fail(s, 409, "alarm ringing");
    return false;
  }
  if (!s.hasArg("plain")) {
    fail(s, 400, "bad json");
    return false;
  }
  if (s.arg("plain").length() > MAX_BODY) {
    fail(s, 413, "body > 3072 B");
    return false;
  }
  if (deserializeJson(*static_cast<JsonDocument*>(docp), s.arg("plain"))) {
    fail(s, 400, "bad json");
    return false;
  }
  return true;
}

void WriteEngine::attach(ESP8266WebServer& server, const Hooks& hooks) {
  srv_ = &server;
  hooks_ = hooks;
  route(server);
}

void WriteEngine::route(ESP8266WebServer& s) {
  s.on("/write", HTTP_GET, [this]() {
    srv_->send_P(200, PSTR("text/html; charset=utf-8"), WRITE_HTML);
  });
  s.on("/manifest.json", HTTP_GET, [this]() {
    srv_->send(200, "application/manifest+json",
               "{\"name\":\"Tập viết cùng Mè\",\"short_name\":\"Tập viết\",\"start_url\":\"/write\",\"display\":\"standalone\","
               "\"background_color\":\"#FDF8EC\",\"theme_color\":\"#F6EEDC\",\"lang\":\"vi\","
               "\"icons\":[{\"src\":\"/icon.png\",\"sizes\":\"180x180\",\"type\":\"image/png\"}]}");
  });
  s.on("/icon.png", HTTP_GET, [this]() { srv_->send_P(200, PSTR("image/png"), (PGM_P)WRITE_ICON, sizeof WRITE_ICON); });
  s.on("/api/write", HTTP_GET, [this]() { sendState(*srv_); });
  s.on("/api/write", HTTP_POST, [this]() {
    JsonDocument d;
    if (!body(*srv_, &d)) return;
    const char* a = d["action"] | (const char*)nullptr;
    if (!a) return fail(*srv_, 400, "action?");
    const uint32_t now = millis();
    if (!strcmp(a, "start")) {
      beginSession(now);
      setNext(N_WRITE);
    } else if (!strcmp(a, "stop")) {
      stop();
    } else if (!strcmp(a, "reward")) {
      reward(now);
    } else if (!strcmp(a, "replay")) {
      restartAnim();
    } else if (!strcmp(a, "next")) {
      nextLesson(now);
    } else if (!strcmp(a, "step")) {
      speed_ = SP_STEP;
      steps_++;
    } else if (!strcmp(a, "celebrate")) {
      handle(ses_.celebrate(now), now);
    } else if (!strcmp(a, "break")) {
      handle(ses_.takeBreak(now), now);
    } else if (!strcmp(a, "reveal")) {
      if (quiz_) endQuiz(now);
      else {
        ses_.reveal();
        redraw();
      }
    } else if (!strcmp(a, "quiz")) {
      quizStart(now);
    } else {
      return fail(*srv_, 400, "unknown action");
    }
    sendState(*srv_);
    if (hooks_.sync) hooks_.sync();
  });
  s.on("/api/write/lesson", HTTP_POST, [this]() {
    JsonDocument d;
    if (!body(*srv_, &d)) return;
    const uint32_t now = millis();
    const char* err;
    if (d["id"].is<const char*>()) {
      int i = lessonById(d["id"].as<const char*>());
      if (i < 0) return fail(*srv_, 400, "unknown lesson");
      err = setCourse(i, now);
      if (!err) sched_.chosen(i);
    } else if (d["text"].is<const char*>()) {
      err = setCustom(d["text"].as<const char*>(), now);
    } else {
      return fail(*srv_, 400, "id or text?");
    }
    if (err) return fail(*srv_, 400, err);
    if (ses_.phase == PH_IDLE) {
      sched_.startSession();
      writeMs_ = 0;
      lastUpd_ = now;
    }
    ses_.resume(now);
    setNext(N_WRITE);
    sendState(*srv_);
    if (hooks_.sync) hooks_.sync();
  });
  s.on("/api/write/config", HTTP_POST, [this]() {
    JsonDocument d;
    if (!body(*srv_, &d)) return;
    Config c = ses_.cfg;
    if (d["slant"].is<int>()) {
      int v = d["slant"];
      if (v != 0 && v != 15) return fail(*srv_, 400, "slant 0|15");
      slant_ = (uint8_t)v;
    }
    if (d["ink"].is<const char*>()) {
      const char* v = d["ink"];
      if (!strcmp(v, "multi")) ink_ = INK_MULTI;
      else if (!strcmp(v, "purple")) ink_ = INK_PURPLE;
      else if (!strcmp(v, "blue")) ink_ = INK_BLUE;
      else return fail(*srv_, 400, "ink?");
    }
    if (d["speed"].is<const char*>()) {
      const char* v = d["speed"];
      if (!strcmp(v, "slow")) speed_ = SP_SLOW;
      else if (!strcmp(v, "med")) speed_ = SP_MED;
      else if (!strcmp(v, "step")) speed_ = SP_STEP;
      else return fail(*srv_, 400, "speed?");
    }
    if (d["memory"].is<bool>()) c.memory = d["memory"];
    auto u8 = [&](const char* k, uint8_t& to) {
      if (d[k].is<unsigned>()) to = (uint8_t)min<unsigned>(d[k].as<unsigned>(), 255);
    };
    u8("goal", c.goal);
    u8("pomoMin", c.pomoMin);
    u8("breakMin", c.breakMin);
    ses_.setConfig(c);
    restartAnim();
    saveCfg();
    sendState(*srv_);
  });
  s.on("/api/write/path", HTTP_GET, [this]() { sendPath(*srv_); });
  s.on("/api/write/progress", HTTP_GET, [this]() {
    srv_->setContentLength(CONTENT_LENGTH_UNKNOWN);
    srv_->send(200, "application/json", "");
    char b[24], id[12];
    srv_->sendContent("{");
    bool first = true;
    for (int i = 0; i < VNCH_LESSON_COUNT; i++) {
      if (!prog_[i]) continue;
      copyP(id, lessonStr(lessonAt(i).id), sizeof id);
      snprintf(b, sizeof b, "%s\"%s\":%u", first ? "" : ",", id, prog_[i]);
      srv_->sendContent(b);
      first = false;
    }
    srv_->sendContent("}");
    srv_->sendContent("");
  });
  s.on("/api/write/progress", HTTP_POST, [this]() {
    JsonDocument d;
    if (!body(*srv_, &d)) return;
    if (!d["id"].is<const char*>() || !d["state"].is<int>()) return fail(*srv_, 400, "id, state?");
    int i = lessonById(d["id"].as<const char*>()), v = d["state"];
    if (i < 0 || v < 0 || v > 3) return fail(*srv_, 400, "unknown lesson or state");
    prog_[i] = (uint8_t)v;
    saveProgress();
    srv_->send(200, "application/json", "{\"ok\":true}");
  });
  s.on("/api/write/curriculum", HTTP_GET, [this]() {
    int stage = srv_->hasArg("stage") ? srv_->arg("stage").toInt() : 0;
    if (stage < 0 || stage > 4) return fail(*srv_, 400, "stage 0..4");
    srv_->setContentLength(CONTENT_LENGTH_UNKNOWN);
    srv_->send(200, "application/json", "");
    char b[480];
    bool first = true;
    srv_->sendContent("[");
    for (int i = 0; i < VNCH_LESSON_COUNT; i++) {
      VnchLesson l = lessonAt(i);
      if (l.stage != stage) continue;
      W w(b, sizeof b);
      if (!first) w.c(',');
      first = false;
      w.s("{\"id\":");
      w.qp(lessonStr(l.id));
      w.s(",\"text\":");
      w.qp(lessonStr(l.text));
      w.s(",\"title\":");
      w.qp(lessonStr(l.title));
      w.s(",\"hint\":");
      w.qp(lessonStr(l.hint));
      w.s(",\"group\":\"");
      if (l.group) w.c((char)l.group);
      w.s("\"}");
      srv_->sendContent(b);
    }
    srv_->sendContent("]");
    srv_->sendContent("");
  });
}

// Pen path of a lesson (or any text) for the printable sheets: strokes as x,y pairs in 1/16 glyph
// units (y up, slant applied), one point per glyph unit.
void WriteEngine::sendPath(ESP8266WebServer& s) {
  Line* l = &line_;
  Line* own = nullptr;
  uint8_t slant = slant_;
  if (s.hasArg("slant")) slant = s.arg("slant").toInt() == 15 ? 15 : 0;
  if (s.hasArg("id") || s.hasArg("text")) {
    char t[sizeof text_];
    if (s.hasArg("id")) {
      int i = lessonById(s.arg("id").c_str());
      if (i < 0) return fail(s, 400, "unknown lesson");
      copyP(t, lessonStr(lessonAt(i).text), sizeof t);
    } else {
      strlcpy(t, s.arg("text").c_str(), sizeof t);
    }
    own = new Line;
    if (!own) return fail(s, 503, "no memory");
    Err e = compose(t, *own);
    if (e) {
      delete own;
      return fail(s, 400, e == E_UNSUPPORTED ? "có chữ không phải tiếng Việt (f, j, w, z…)" : e == E_BADMARK ? "dấu đặt sai chỗ" : e == E_TOOLONG ? "dài quá" : "trống");
    }
    l = own;
  }
  s.setContentLength(CONTENT_LENGTH_UNKNOWN);
  s.send(200, "application/json", "");
  char b[260];
  size_t n = 0;
  auto flush = [&]() {
    if (n) {
      b[n] = 0;
      s.sendContent(b);
      n = 0;
    }
  };
  auto put = [&](const char* t) {
    size_t len = strlen(t);
    if (n + len >= sizeof b - 1) flush();
    memcpy(b + n, t, len);
    n += len;
  };
  put("{\"strokes\":[");
  Animator a;
  a.begin(l, slant, 16);
  Pen p;
  bool first = true;
  char t[24];
  while (a.next(p)) {
    if (p.type == Pen::DOWN) {
      const Kind k = (Kind)glyphAt(l->items[p.item].glyph).kind;
      snprintf(t, sizeof t, "%s{\"d\":%d,\"p\":[%ld,%ld", first ? "" : ",", k == K_MARK || k == K_TONE, (long)p.x, (long)p.y);
      put(t);
      first = false;
    } else if (p.type == Pen::TO) {
      snprintf(t, sizeof t, ",%ld,%ld", (long)p.x, (long)p.y);
      put(t);
    } else {
      put("]}");
    }
  }
  put("]}");
  flush();
  s.sendContent("");
  delete own;
}
