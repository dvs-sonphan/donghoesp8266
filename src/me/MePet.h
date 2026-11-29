// Mè on the TFT: plays clips chosen by MeBrain in the cat area (y >= ME_FAN_BAND_H)
// and animates the room fan in the top band. Arduino/ESP8266 glue only; the
// logic lives in MeBrain / MeEnv / MeDecoder (host-tested).
#pragma once
#include <Arduino.h>
#include <LittleFS.h>
#include <TFT_eSPI.h>

#include "MeAssets.h"
#include "MeBrain.h"
#include "MeDecoder.h"
#include "MeEnv.h"

class MePet {
 public:
  // Open /me.pak and check it matches this firmware. false -> run as a plain clock.
  bool begin(TFT_eSPI& tft, uint32_t seed);
  bool ok() const { return ok_; }

  // Room climate reading (every few seconds, NaN when the sensor failed).
  void climate(float tC, float rh, uint32_t now);
  // Local time for the routine; timeValid=false when NTP never synced.
  void setTime(bool timeValid, uint16_t minuteOfDay, uint16_t dayOfYear);
  void setBatteryLow(bool low) { world_.batteryLow = low; }

  void show(uint32_t now);    // the Mè screen becomes visible: full redraw
  void hide(uint32_t now);    // another screen takes over: finish the clip logically
  void update(uint32_t now);  // call every loop() while visible
  bool busy() const { return clip_ >= 0; }  // mid-clip (avoid blocking work)
  bool visible() const { return visible_; }

  uint8_t fanSpeed() const { return fanSpeed_; }
  float heatIndex() const { return fanCtl_.valid() ? fanCtl_.heatIndex() : NAN; }

  // Serial debug: "me play <clip>", "me fan <0-3|auto>", "me model <0-3|auto>", "me stat"
  void command(const String& cmd, uint32_t now);

 private:
  class FsSource : public MeSource {
   public:
    File f;
    uint32_t pos = 0xFFFFFFFF;
    bool seek(uint32_t p) override;
    int read(uint8_t* buf, int n) override;
  };
  class TftSink : public MeSink {
   public:
    TFT_eSPI* tft = nullptr;
    const uint16_t* pal = nullptr;
    uint16_t line[MeDecoder::MAX_W];
    bool swap = false;
    void beginRect(int x, int y, int w, int h) override;
    void row(const uint8_t* idx, int w) override;
    void endRect() override;
  };

  bool loadFan(int model);
  void drawFan(int frame);
  int headFrame() const;
  void fanTick(uint32_t now);
  void setFanSpeed(uint8_t s, uint32_t now);
  void drawRest();
  void startClip(int c, uint32_t now);
  void endClip(uint32_t now, bool drawn);
  uint32_t scaled(int ms) const;

  TFT_eSPI* tft_ = nullptr;
  FsSource src_;
  TftSink sink_;
  MeDecoder dec_;
  MeBrain brain_;
  MeFanCtl fanCtl_;
  MeWorld world_;
  uint16_t pal_[256];
  bool ok_ = false, visible_ = false;

  // clip playback
  int clip_ = -1;
  uint32_t frameAt_ = 0, idleUntil_ = 0, clipT0_ = 0, maxFrameUs_ = 0, sumFrameUs_ = 0;
  uint16_t frames_ = 0;

  // fan
  struct FanHdr {
    uint16_t nframes, nangles, nph[4], ms[4], ind[4], head[4];
    int8_t wdir;
    uint8_t aim[7];
  } fh_;
  static const int MAX_FAN_FRAMES = 96;
  uint32_t fanOff_[MAX_FAN_FRAMES];
  bool fanOk_ = false;
  int fanModel_ = -1, forcedModel_ = -1, forcedSpeed_ = -1;
  uint8_t fanSpeed_ = 0, phase_ = 0, angle_ = 0;
  int8_t angleDir_ = 1;
  uint32_t fanNext_ = 0, oscNext_ = 0, fanOnAt_ = 0;
  bool fanJustOnPending_ = false;
  uint32_t fanDraws_ = 0, fanSumUs_ = 0, fanMaxUs_ = 0;
  static const uint32_t OSC_STEP_MS = 1500;  // 5 angles ping-pong: ~12 s per sweep
};
