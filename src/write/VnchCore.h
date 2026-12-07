// Tập viết VNCH, firmware port of crates/vnch-writing: text layout, 15° slant, pen animation,
// screen layout and the lesson session. Pure C++ (no Arduino calls), integer only, data in PROGMEM
// (VnchData.h, generated). tools/write/run_tests.py checks it against Rust reference output.
#pragma once
#include <stdint.h>

#include "VnchData.h"

#ifdef ARDUINO
#define VNCH_READ16(p) ((int16_t)pgm_read_word(p))
#define VNCH_READ_U16(p) ((uint16_t)pgm_read_word(p))
#define VNCH_READ8(p) pgm_read_byte(p)
#define VNCH_MEMCPY memcpy_P
#define VNCH_STRCMP strcmp_P
#else
#include <string.h>
#define VNCH_READ16(p) (*(p))
#define VNCH_READ_U16(p) (*(p))
#define VNCH_READ8(p) (*(p))
#define VNCH_MEMCPY memcpy
#define VNCH_STRCMP strcmp
#endif

namespace vnch {

enum Kind : uint8_t { K_STROKE, K_LETTER, K_DIGIT, K_MARK, K_TONE };
enum Mark : uint8_t { M_NONE, M_HAT, M_BREVE, M_HORN, M_BAR, M_DOT };
enum Tone : uint8_t { T_NONE, T_HUYEN, T_SAC, T_HOI, T_NGA, T_NANG };
enum Err : uint8_t { OK, E_UNSUPPORTED, E_BADMARK, E_TOOLONG, E_EMPTY };

constexpr int UNIT = 32, Y_MIN = -96, Y_MAX = 160;
constexpr int MAX_ITEMS = 48, MAX_LETTERS = 16, SPACE = 40, MARK_RISE = 17, NANG_Y = -16;
constexpr int QUAD_CHORDS = 16;

// ---- glyph data -------------------------------------------------------------------------------
VnchGlyph glyphAt(int idx);
int glyphByCode(uint16_t code);  // index in VNCH_GLYPHS or -1

// ---- layout of a line ---------------------------------------------------------------------------
struct Item {
  uint8_t glyph;  // index in VNCH_GLYPHS
  uint8_t letter;
  int16_t x, y;
};

struct Line {
  Item items[MAX_ITEMS];
  uint8_t len = 0;
  uint8_t letters = 0;
  bool hadUpper = false;
  int16_t width = 0;
};

// Lay out a word / phrase / single glyph name ("S07", "T_HUYEN") on one line. UTF-8 input.
Err compose(const char* utf8, Line& out);
// True for a stroke / tone name ("S07", "T_NANG"): drawn as one glyph, not spelled aloud.
bool isGlyphName(const char* utf8);

// ---- screen layout (same integers as vnch_writing::layout) --------------------------------------
constexpr int SCREEN_W = 240, HEAD = 36, FOOT = 288;
struct Layout {
  int32_t ox, base, s;  // 1/256 px, 1/256 px, Q16 px per unit
  int32_t step16, penR;
  void px(int32_t x16, int32_t y16, int& x, int& y) const {
    int32_t X = ox + x16 * s / 4096, Y = base - y16 * s / 4096;
    x = (X + 128) >> 8;
    y = (Y + 128) >> 8;
  }
};

// ---- pen animation ------------------------------------------------------------------------------
struct Pen {
  enum Type : uint8_t { DOWN, TO, UP } type;
  int32_t x, y;  // 1/16 glyph units
  uint8_t item, stroke;
};

class Animator {
 public:
  Animator() {}
  void begin(const Line* line, uint8_t slantDeg, int32_t step16);
  bool next(Pen& out);  // false when the line is finished

 private:
  struct P {
    int16_t x = 0, y = 0;
  };
  bool openStroke(Pen& out);
  bool nextVertex(int32_t& vx, int32_t& vy);
  P placed(int16_t x, int16_t y) const;

  const Line* line_ = nullptr;
  uint8_t slant_ = 0;
  int32_t step_ = 1;
  int item_ = 0, stroke_ = 0;
  int curItem_ = -1;
  int32_t pos_ = -1;  // index in VNCH_SEGS of the next op, -1 = no stroke open
  P cur_, p0_, c_;
  enum Src : uint8_t { S_NONE, S_LINE, S_QUAD } src_ = S_NONE;
  int k_ = 0;
  int32_t ax_ = 0, ay_ = 0, bx_ = 0, by_ = 0, len_ = 0, u_ = 0, need_ = 0;
  bool up_ = false;
};

Layout layoutOf(const Line& line, uint8_t slantDeg);

// ---- what to write next ---------------------------------------------------------------------------
// Mini spaced repetition: lessons marked "hay viết ngược" (progress 2) come back at the start of a
// session, one old lesson then two new ones, then only new ones in course order.
struct Scheduler {
  int cursor = 0;  // last course lesson that was new (the course continues after it)
  int rev = -1;    // last lesson that was shown as a review
  uint8_t n = 0;   // picks since the session started
  void startSession() { n = 0; }
  void chosen(int idx) { cursor = idx; }  // the parent picked a lesson
  int next(const uint8_t* prog, int current);
};

// Words for the end-of-session guessing game (1-8 letters, all compose).
constexpr int QUIZ_WORD_COUNT = 16;
void quizWord(int i, char* out, size_t cap);

// ---- lesson session -----------------------------------------------------------------------------
struct Config {
  uint8_t goal = 5, pomoMin = 5, breakMin = 1;
  bool memory = false;
  uint32_t memoryMs = 5000, celebrateMs = 18000;
  void sanitize();
};

enum Phase : uint8_t { PH_IDLE, PH_WRITING, PH_CELEBRATING, PH_BREAK };
enum EventType : uint8_t { EV_NONE, EV_FISH, EV_CELEBRATE, EV_NEXT, EV_BREAK_START, EV_BREAK_END, EV_HIDE };
struct Event {
  EventType type = EV_NONE;
  uint8_t arg = 0;  // fish count, or celebrate clip index
};
constexpr int CELEBRATE_CLIP_COUNT = 6;  // feed jump butterfly pounce bow zoom

class Session {
 public:
  Config cfg;
  Phase phase = PH_IDLE;
  uint8_t fish = 0;
  bool hidden = false;

  void setConfig(const Config& c);
  void start(uint32_t now);
  void resume(uint32_t now);
  void stop() { phase = PH_IDLE; }
  bool remainingMs(uint32_t& ms) const;  // false when no pomodoro
  void drawn(uint32_t now);
  void reveal();
  Event reward(uint32_t now);
  Event celebrate(uint32_t now);
  Event takeBreak(uint32_t now);
  Event tick(uint32_t now);

 private:
  uint32_t until_ = 0, workMs_ = 0, last_ = 0, hideAt_ = 0;
  bool hasHide_ = false;
  uint8_t clipN_ = 0;
};

// ---- lessons ------------------------------------------------------------------------------------
const char* lessonStr(uint16_t off);  // pointer into PROGMEM string blob (use strcpy_P / pgm_read_byte)
VnchLesson lessonAt(int idx);
int lessonById(const char* id);       // index or -1
int lessonNext(int idx);              // wraps

}  // namespace vnch
