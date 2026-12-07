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
#include "MeSky.h"
#include "MeSound.h"

class MePet {
 public:
  // Open /me.pak and check it matches this firmware. false -> run as a plain clock.
  bool begin(TFT_eSPI& tft, uint32_t seed);
  bool ok() const { return ok_; }

  // Room climate reading (every few seconds, NaN when the sensor failed).
  void climate(float tC, float rh, uint32_t now);
  // Local time for the routine; timeValid=false when NTP never synced. localEpochDay: days since
  // 1970-01-01 in local time (moon phase). Also sets day / dusk / night for the room and window.
  void setTime(bool timeValid, uint16_t minuteOfDay, uint16_t dayOfYear, uint32_t localEpochDay = 0);
  void setBatteryLow(bool low) { world_.batteryLow = low; }

  void show(uint32_t now);    // the Mè screen becomes visible: full redraw
  void hide(uint32_t now);    // another screen takes over: finish the clip logically
  void update(uint32_t now);  // call every loop() while visible
  bool busy() const { return clip_ >= 0; }  // mid-clip (avoid blocking work)
  bool visible() const { return visible_; }

  uint8_t fanSpeed() const { return fanSpeed_; }
  float heatIndex() const { return fanCtl_.valid() ? fanCtl_.heatIndex() : NAN; }

  // Serial debug: "me play <clip>", "me fan <0-3|auto>", "me model <0-3|auto>", "me stat",
  // "me act <name>", "me snd <name>", "me sky <HH:MM|auto>" (show the room at another hour)
  void command(const String& cmd, uint32_t now);

  // ---- owner control (web page /me) ----
  // Walk to the clip's start pose through transition clips, then play it. Interrupts the
  // current clip. holdPose/holdMs: keep that pose afterwards (POSE_COUNT = no hold).
  bool request(int clip, uint32_t now, uint8_t holdPose = POSE_COUNT, uint32_t holdMs = 0);
  // call | pet | feed | play | sleep | wake | free
  bool act(const char* name, uint32_t now);
  // Button tap while she sleeps: an ear twitch, she stays asleep (keeps any hold).
  bool twitch(uint32_t now);
  void setFanMode(int speed, uint32_t now);  // -1 = auto (heat index)
  void setFanModel(int model);               // -1 = auto (one per day)
  bool playSound(const char* name, uint32_t now);
  void soundTick(uint32_t now) { snd_.tick(now); }
  void stopSound() { snd_.stop(); }
  bool soundBusy() const { return snd_.busy(); }
  bool quietNow() const { return quiet(); }
  static int clipIndex(const char* name);

  struct Settings {
    uint8_t blDay = 100, blEvening = 50, blNight = 10;  // % by time of day
    uint8_t blSleep = 20;                               // cap while Mè sleeps (sleepDim)
    bool sleepDim = true;
    bool nightOff = false;  // 22-06 and asleep: backlight off
    bool sound = true;
    uint8_t volume = 2;                           // 1..3
    uint16_t quietFrom = 21 * 60, quietTo = 7 * 60;  // no spontaneous sounds (minutes)
  };
  Settings& settings() { return cfg_; }
  void applySettings() { snd_.setVolume(cfg_.volume); }
  bool loadSettings();
  bool saveSettings();
  // Backlight % for the Mè screen now (time of day, Mè asleep, settings).
  uint8_t backlightPct(bool timeValid, int hour) const;
  bool asleep() const { return brain_.pose() == POSE_CURL || brain_.pose() == POSE_CURL_R; }

  void statusJson(String& out, const char* screen, uint8_t backlight) const;
  static void clipsJson(String& out);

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
    MeSoundOut* snd = nullptr;  // keeps glides smooth while a big frame is drawn
    uint16_t line[MeDecoder::MAX_W];  // scratch row for the sky (not used by the sink itself)
    void beginRect(int x, int y, int w, int h) override;
    void row(const uint8_t* idx, int w) override;
    void endRect() override;
    void pump() override;

   private:
    // Rows are queued as palette indices and streamed to the SPI FIFO 32 pixels (64 bytes) at a
    // time without waiting for the transfer: the decoder inflates the next bytes meanwhile.
    static const int QN = 512;  // power of two, >= 2 rows
    static const int CHUNK = 32;
    uint8_t q_[QN];
    uint16_t qh_ = 0, qt_ = 0;  // head = next pixel to send, tail = next free slot (mod QN)
    uint16_t queued() const { return (uint16_t)(qt_ - qh_); }
    void send(int n);
  };

  bool loadFan(int model);
  void applyLight(uint8_t light);  // pal_ = blend of the day and night palettes (255 = day)
  void updateLight();               // light_ from the (forced) time of day
  int skyMinute() const;
  void drawBand(uint32_t now);      // fan band: frame 0, indicator, head, sky window
  void drawSky(uint32_t now);
  void drawFan(int frame);
  int headFrame() const;
  void fanTick(uint32_t now);
  void setFanSpeed(uint8_t s, uint32_t now);
  void drawRest();
  void startClip(int c, uint32_t now);
  bool loadScene();  // room behind sprite clips (~4 KB, heap only while such a clip plays)
  void freeScene();
  void endClip(uint32_t now, bool drawn);
  uint32_t scaled(int ms) const;
  void clipSound(int c, uint32_t now);
  bool quiet() const;
  uint8_t aaaRate() const { return fanSpeed_ >= 3 ? 22 : (fanSpeed_ == 2 ? 14 : 8); }

  TFT_eSPI* tft_ = nullptr;
  FsSource src_;
  TftSink sink_;
  MeDecoder dec_;
  MeScene scene_;
  uint8_t* sceneBuf_ = nullptr;
  MeBrain brain_;
  MeFanCtl fanCtl_;
  MeWorld world_;
  uint16_t pal_[256];
  // day / night: light_ wanted (255 day .. 0 night, steps of 32), palLight_ shown in pal_
  uint8_t light_ = 255, palLight_ = 0;
  uint32_t epochDay_ = 0, skyNext_ = 0;
  int16_t forcedMinute_ = -1;
  uint8_t twinkle_ = 0;
  uint32_t skyUs_ = 0, skyMaxUs_ = 0;
  bool ok_ = false, visible_ = false;

  // clip playback
  int clip_ = -1;
  uint32_t frameAt_ = 0, idleUntil_ = 0, clipT0_ = 0, maxFrameUs_ = 0, sumFrameUs_ = 0;
  uint16_t frames_ = 0;
  bool redrawRest_ = false;

  // owner requests
  int want_ = -1;
  uint32_t holdUntil_ = 0;

  // sound
  MeSoundOut snd_;
  Settings cfg_;
  MeSnd pendSnd_ = SND_NONE;
  uint32_t pendAt_ = 0, pendEvery_ = 0, lastChatty_ = 0;
  uint8_t pendLeft_ = 0;
  bool chattyEver_ = false;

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
