// Tập viết on the TFT: draws the ô ly paper, the ghost model and the child's pen, runs the
// lesson session and serves /write + /api/write/*. Arduino/ESP8266 glue only; the logic (compose,
// animator, layout, session) is VnchCore, tested on the host against Rust golden vectors.
#pragma once
#include <Arduino.h>
#include <ESP8266WebServer.h>
#include <TFT_eSPI.h>

#include "VnchCore.h"

class WriteEngine {
 public:
  // What the main loop must do after a call (one pending at a time).
  enum Next : uint8_t { N_NONE, N_WRITE, N_ME, N_CELEBRATE, N_BREAK, N_REST };
  struct Hooks {
    void (*sync)();   // called after a web request changed something: main reads take()
    bool (*alarm)();  // an alarm is ringing: actions are refused
    void (*cue)(uint8_t kind);  // pacing sounds: 0 tick (pen down), 1 low (next stroke), 2 ting (letter done)
  };

  bool begin(TFT_eSPI& tft);
  void attach(ESP8266WebServer& server, const Hooks& hooks);

  bool active() const { return ses_.phase != vnch::PH_IDLE; }
  bool writing() const { return ses_.phase == vnch::PH_WRITING; }
  void show(uint32_t now);  // the writing screen becomes visible: full redraw
  void hide() { visible_ = false; }
  void update(uint32_t now);  // every loop(), visible or not (the session clock keeps running)
  Next take(uint8_t& arg);    // pending screen change, N_NONE if nothing
  const char* celebrateClip(uint8_t i) const;

  // Button
  void startNow(uint32_t now) { if (ses_.phase == vnch::PH_IDLE) beginSession(now); setNext(N_WRITE); }
  void reward(uint32_t now);      // +1 fish
  void nextLesson(uint32_t now);  // next lesson (course order)
  void stop();                    // back to Mè

  int printState(char* buf, size_t cap);
  void printStat();  // serial: draw timings
  void debugTired() { writeMs_ = 15UL * 60000; }  // serial test: pretend 15 minutes passed

 private:
  enum Speed : uint8_t { SP_SLOW, SP_MED, SP_STEP };
  enum Ink : uint8_t { INK_MULTI, INK_PURPLE, INK_BLUE };

  // lessons
  const char* setCourse(int idx, uint32_t now);
  const char* setCustom(const char* text, uint32_t now);
  const char* load(const char* text, int idx, uint32_t now);  // compose + layout; error text or nullptr
  void restartAnim();
  void beginSession(uint32_t now);
  void quizStart(uint32_t now);
  void endQuiz(uint32_t now);
  void itemDone();
  void sendPath(ESP8266WebServer& s);
  // drawing
  void redraw();  // whole screen; the pen is replayed up to pts_ points
  void drawHeader();
  void drawClock(bool force);
  void drawFooter();
  void drawGrid();
  void drawFish(int cx, int cy, bool on);
  void drawGhost();
  void drawHidden();
  uint16_t inkColour(uint8_t item, uint8_t stroke) const;
  void dot(int x, int y, uint16_t col, int r);
  int radiusAt(int y, int prevY) const;
  void drawIcon();
  void drawLigatures();
  void pen(const vnch::Pen& p, bool replay);
  void finishStroke();
  void stepPen(uint32_t now);
  void handle(const vnch::Event& e, uint32_t now);
  void setNext(Next n, uint8_t arg = 0) { next_ = n; arg_ = arg; }
  // storage / api
  void loadCfg();
  bool saveCfg();
  void loadProgress();
  bool saveProgress();
  void route(ESP8266WebServer& s);
  void sendState(ESP8266WebServer& s, int code = 200);
  bool body(ESP8266WebServer& s, void* doc);
  void fail(ESP8266WebServer& s, int code, const char* msg);

  TFT_eSPI* tft_ = nullptr;
  ESP8266WebServer* srv_ = nullptr;
  Hooks hooks_ = {nullptr, nullptr, nullptr};
  vnch::Session ses_;
  vnch::Line line_;
  vnch::Layout lay_ = {};
  vnch::Animator anim_;
  int lesson_ = 0;        // index in VNCH_LESSONS, -1 = custom
  char text_[40] = {0};   // text being written (RAM copy)
  uint8_t slant_ = 0;
  Ink ink_ = INK_MULTI;
  Speed speed_ = SP_SLOW;
  uint8_t prog_[VNCH_LESSON_COUNT] = {0};

  // pen state
  uint32_t lastTick_ = 0, pts_ = 0;
  uint16_t steps_ = 1, downs_ = 0;
  bool done_ = false, visible_ = false, held_ = false, penOn_ = false;
  vnch::Pen heldPen_ = {};
  int lastX_ = 0, lastY_ = 0, lastR_ = 1;
  uint16_t lastCol_ = 0;
  int clockShown_ = -2;
  uint8_t fishShown_ = 255;

  uint32_t redrawUs_ = 0, tickMaxUs_ = 0, tickSumUs_ = 0, ticks_ = 0;

  vnch::Scheduler sched_;
  bool quiz_ = false, quizNext_ = false;
  uint32_t quizUntil_ = 0, writeMs_ = 0, lastUpd_ = 0;
  int curItem_ = -1;
  uint16_t cues_[3] = {0, 0, 0};
  void cue(uint8_t k) { cues_[k]++; if (hooks_.cue) hooks_.cue(k); }

  Next next_ = N_NONE;
  uint8_t arg_ = 0;
};
