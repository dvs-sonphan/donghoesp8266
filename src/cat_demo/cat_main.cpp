// Standalone demo: animated grey-black British Shorthair cat on the TFT.
// Background is pushed once; only the eye and tail rectangles are redrawn.
// Build/flash with: pio run -e cat -t upload
#include <Arduino.h>
#include <TFT_eSPI.h>
#include "cat_image.h"

TFT_eSPI tft = TFT_eSPI();

static void drawEyes(EyePose p) {
  tft.pushImage(EYE_X, EYE_Y, EYE_W, EYE_H, eye_frames[p]);
}

static void drawTail(int f) {
  tft.pushImage(TAIL_X, TAIL_Y, TAIL_W, TAIL_H, tail_frames[f]);
}

// --- tail: smooth ping-pong across the frames ---
static const unsigned long TAIL_STEP_MS = 70;
static unsigned long lastTail = 0;
static int tailFrame = TAIL_FRAMES / 2;
static int tailDir = 1;
static unsigned long tailPauseUntil = 0;

static void updateTail(unsigned long now) {
  if (now < tailPauseUntil || now - lastTail < TAIL_STEP_MS) return;
  lastTail = now;
  tailFrame += tailDir;
  if (tailFrame <= 0 || tailFrame >= TAIL_FRAMES - 1) {
    tailDir = -tailDir;
    if (random(4) == 0) tailPauseUntil = now + random(300, 1200);  // lazy rest at the ends
  }
  drawTail(tailFrame);
}

// --- eyes: scripted sequences (pose, hold ms) ---
struct Step { EyePose pose; uint16_t ms; };
static const Step BLINK[] = {{EYE_HALF, 50}, {EYE_CLOSED, 110}, {EYE_HALF, 50}, {EYE_OPEN, 0}};
static const Step DOUBLE_BLINK[] = {{EYE_HALF, 40}, {EYE_CLOSED, 90}, {EYE_HALF, 40}, {EYE_OPEN, 140},
                                    {EYE_HALF, 40}, {EYE_CLOSED, 90}, {EYE_HALF, 40}, {EYE_OPEN, 0}};
static const Step LOOK[] = {{EYE_LEFT, 900}, {EYE_OPEN, 250}, {EYE_RIGHT, 900}, {EYE_OPEN, 0}};
static const Step SLEEPY[] = {{EYE_HALF, 1500}, {EYE_CLOSED, 900}, {EYE_HALF, 400}, {EYE_OPEN, 0}};

static const Step* seq = nullptr;
static int seqLen = 0, seqIdx = 0;
static unsigned long nextEyeAt = 2000;

template <size_t N> static void play(const Step (&s)[N]) { seq = s; seqLen = N; seqIdx = 0; }

static void updateEyes(unsigned long now) {
  if (now < nextEyeAt) return;
  if (!seq) {
    long r = random(100);
    if (r < 60) play(BLINK);
    else if (r < 75) play(DOUBLE_BLINK);
    else if (r < 92) play(LOOK);
    else play(SLEEPY);
  }
  const Step& s = seq[seqIdx++];
  drawEyes(s.pose);
  if (seqIdx >= seqLen) {
    seq = nullptr;
    nextEyeAt = now + random(2000, 5000);
  } else {
    nextEyeAt = now + s.ms;
  }
}

void setup() {
  Serial.begin(115200);
  randomSeed(ESP.getCycleCount() ^ analogRead(A0));
  tft.init();
  tft.setRotation(2);      // same orientation as the clock firmware
  tft.setSwapBytes(true);  // image arrays are little-endian RGB565
  tft.pushImage(0, 0, CAT_IMG_W, CAT_IMG_H, cat_img);
  Serial.println("cat drawn");
}

void loop() {
  unsigned long now = millis();
  updateTail(now);
  updateEyes(now);
  delay(5);
}
