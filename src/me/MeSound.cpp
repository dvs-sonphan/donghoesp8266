#include "MeSound.h"

const char* const ME_SND_NAMES[SND_COUNT] = {"none", "meow", "mew",      "trill", "purr",
                                             "yawn", "nom",  "sneeze",   "surprise", "aaa",
                                             "tick", "low",  "ting"};

static const MeSeg S_MEOW[] = {{650, 950, 110, 0}, {950, 1050, 140, 0}, {1050, 600, 280, 0}};
static const MeSeg S_MEW[] = {{1300, 1600, 60, 0}, {1600, 1100, 130, 0}};
static const MeSeg S_TRILL[] = {{900, 1400, 50, 0},  {0, 0, 40, 0},       {1000, 1500, 50, 0},
                                {0, 0, 40, 0},       {1100, 1700, 70, 0}, {1700, 1200, 90, 0}};
static const MeSeg S_PURR[] = {{170, 150, 1600, 27}};
static const MeSeg S_YAWN[] = {{1000, 1200, 150, 0}, {1200, 450, 650, 0}};
static const MeSeg S_NOM[] = {{350, 300, 45, 0}, {0, 0, 140, 0}, {350, 300, 45, 0}, {0, 0, 140, 0},
                              {380, 320, 45, 0}};
static const MeSeg S_SNEEZE[] = {{1800, 2400, 90, 0}, {0, 0, 70, 0}, {2500, 4500, 150, 255}};
static const MeSeg S_SURPRISE[] = {{1400, 2300, 90, 0}, {2300, 2100, 60, 0}};
static const MeSeg S_AAA[] = {{700, 720, 1600, 14}};

static const MeSeg S_TICK[] = {{2400, 2200, 15, 0}};
static const MeSeg S_LOW[] = {{360, 300, 70, 0}};
static const MeSeg S_TING[] = {{2100, 2100, 70, 0}, {3150, 3150, 170, 0}};

struct SeqDef {
  const MeSeg* seg;
  uint8_t n;
};
#define SEQ(a) {a, (uint8_t)(sizeof(a) / sizeof(a[0]))}
static const SeqDef SEQS[SND_COUNT] = {
    {nullptr, 0}, SEQ(S_MEOW), SEQ(S_MEW),    SEQ(S_TRILL),    SEQ(S_PURR),
    SEQ(S_YAWN),  SEQ(S_NOM),  SEQ(S_SNEEZE), SEQ(S_SURPRISE), SEQ(S_AAA),
    SEQ(S_TICK),  SEQ(S_LOW),  SEQ(S_TING)};

void MeSoundSeq::start(MeSnd s, uint8_t modHz) {
  snd_ = s < SND_COUNT ? s : SND_NONE;
  mod_ = modHz;
}

uint32_t MeSoundSeq::durationMs(MeSnd s) {
  if (s >= SND_COUNT) return 0;
  uint32_t d = 0;
  for (int i = 0; i < SEQS[s].n; i++) d += SEQS[s].seg[i].ms;
  return d;
}

bool MeSoundSeq::at(uint32_t t, uint16_t& freq) {
  freq = 0;
  if (snd_ == SND_NONE) return false;
  const SeqDef& d = SEQS[snd_];
  for (int i = 0; i < d.n; i++) {
    const MeSeg& g = d.seg[i];
    if (t >= g.ms) {
      t -= g.ms;
      continue;
    }
    if (g.f0 == 0) return true;  // rest
    if (g.mod == 255) {          // noise
      rng_ ^= rng_ << 13;
      rng_ ^= rng_ >> 17;
      rng_ ^= rng_ << 5;
      freq = g.f0 + rng_ % (uint32_t)(g.f1 - g.f0 + 1);
      return true;
    }
    if (g.mod) {
      uint32_t rate = mod_ ? mod_ : g.mod;
      if ((t * rate * 2 / 1000) & 1) return true;  // gated off half
    }
    freq = (uint16_t)((int32_t)g.f0 + ((int32_t)g.f1 - (int32_t)g.f0) * (int32_t)t / (int32_t)g.ms);
    return true;
  }
  snd_ = SND_NONE;
  return false;
}

#ifdef ARDUINO
#include <Arduino.h>
#include <core_esp8266_waveform.h>

void MeSoundOut::play(MeSnd s, uint32_t nowMs, uint8_t modHz) {
  seq_.start(s, modHz);
  t0_ = nowMs;
  lastStep_ = 0xFFFFFFFF;
  tick(nowMs);
}

void MeSoundOut::stop() {
  seq_.stop();
  if (outF_) {
    stopWaveform(pin_);
    digitalWrite(pin_, LOW);
  }
  outF_ = 0;
}

void MeSoundOut::tick(uint32_t nowMs) {
  if (seq_.playing() == SND_NONE) return;
  uint32_t t = nowMs - t0_;
  if (t / 3 == lastStep_) return;  // update the pitch every 3 ms
  lastStep_ = t / 3;
  uint16_t f;
  if (!seq_.at(t, f)) {
    stop();
    return;
  }
  f = (f + 5) / 10 * 10;  // fewer waveform restarts
  if (f == outF_) return;
  outF_ = f;
  if (!f) {
    stopWaveform(pin_);
    digitalWrite(pin_, LOW);
    return;
  }
  static const uint8_t DUTY[4] = {0, 6, 18, 50};
  uint32_t period = 1000000UL / f;
  uint32_t hi = period * DUTY[vol_] / 100;
  if (hi < 2) hi = 2;
  startWaveform(pin_, hi, period - hi, 0);
}
#endif
