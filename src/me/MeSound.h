// Mè's voice on the clock's buzzer (GPIO15): short pitch-glide sequences.
// MeSoundSeq is pure C++ (host-tested); MeSoundOut drives the pin on the ESP8266.
#pragma once
#include <stdint.h>

enum MeSnd : uint8_t {
  SND_NONE,
  SND_MEOW,      // "meo~": rise then long fall
  SND_MEW,       // short kitten mew
  SND_TRILL,     // greeting chirrup (when called)
  SND_PURR,      // low gated rumble
  SND_YAWN,      // long falling glide
  SND_NOM,       // eating clicks
  SND_SNEEZE,    // "ít-xì"
  SND_SURPRISE,  // quick rising squeak
  SND_AAA,       // "aaa" into the fan: steady voice chopped by the blades
  SND_TICK,      // Tập viết: pen set down (short click)
  SND_LOW,       // Tập viết: the next stroke of a letter (low blip)
  SND_TING,      // Tập viết: a letter is finished (two-note bell)
  SND_COUNT
};
extern const char* const ME_SND_NAMES[SND_COUNT];

// One glide: f0 -> f1 Hz over ms. f0 = 0: silence. mod: 0 steady, 1..254 = gated at that
// rate (Hz), 255 = noise between f0 and f1.
struct MeSeg {
  uint16_t f0, f1, ms;
  uint8_t mod;
};

class MeSoundSeq {
 public:
  // modHz overrides the gate rate of gated segments (the fan's blade rate for SND_AAA).
  void start(MeSnd s, uint8_t modHz = 0);
  void stop() { snd_ = SND_NONE; }
  MeSnd playing() const { return snd_; }
  // Output frequency at t ms after start (0 = silent). Returns false once finished.
  bool at(uint32_t t, uint16_t& freq);
  static uint32_t durationMs(MeSnd s);

 private:
  MeSnd snd_ = SND_NONE;
  uint8_t mod_ = 0;
  uint32_t rng_ = 0x1234567;
};

#ifdef ARDUINO
class MeSoundOut {
 public:
  void begin(uint8_t pin) { pin_ = pin; }
  // volume 1..3 = duty 6 / 18 / 50 % (quieter on a passive buzzer)
  void setVolume(uint8_t v) { vol_ = v < 1 ? 1 : (v > 3 ? 3 : v); }
  uint8_t volume() const { return vol_; }
  void play(MeSnd s, uint32_t nowMs, uint8_t modHz = 0);
  void stop();
  bool busy() const { return seq_.playing() != SND_NONE; }
  // Call often (loop and while drawing rows); cheap when idle.
  void tick(uint32_t nowMs);

 private:
  MeSoundSeq seq_;
  uint8_t pin_ = 15, vol_ = 2;
  uint32_t t0_ = 0, lastStep_ = 0;
  uint16_t outF_ = 0;
};
#endif
