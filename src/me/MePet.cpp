#include "MePet.h"

#include <ArduinoJson.h>

static const char* const PHASE_NAMES[PH_COUNT] = {"NIGHT",    "WAKEUP", "BREAKFAST", "ACTIVE",  "GROOMREST",
                                                  "NAP",      "EXPLORE", "DINNER",   "EVENING", "WINDDOWN"};

// ---------------------------------------------------------------- I/O glue
bool MePet::FsSource::seek(uint32_t p) {
  if (p == pos) return true;
  if (!f.seek(p, SeekSet)) return false;
  pos = p;
  return true;
}

int MePet::FsSource::read(uint8_t* buf, int n) {
  int r = f.read(buf, n);
  pos = r > 0 ? pos + r : 0xFFFFFFFF;
  return r;
}

void MePet::TftSink::beginRect(int x, int y, int w, int h) {
  tft->startWrite();
  tft->setAddrWindow(x, y, w, h);
  qh_ = qt_ = 0;
}

// Send n (<= CHUNK) queued pixels as one SPI transfer; returns as soon as it has started.
void MePet::TftSink::send(int n) {
  uint32_t wd[CHUNK / 2];
  for (int i = 0; i < n; i += 2) {
    uint16_t a = pal[q_[(qh_ + i) & (QN - 1)]];
    uint16_t b = i + 1 < n ? pal[q_[(qh_ + i + 1) & (QN - 1)]] : 0;
    // RGB565 goes out high byte first; W0's low byte is sent first
    wd[i >> 1] = (uint32_t)(uint16_t)((a >> 8) | (a << 8)) | (uint32_t)(uint16_t)((b >> 8) | (b << 8)) << 16;
  }
  qh_ += n;
  const uint32_t bits = n * 16 - 1;
  volatile uint32_t* fifo = &SPI1W0;
  while (SPI1CMD & SPIBUSY) {
  }
  SPI1U1 = (bits << SPILMOSI) | (bits << SPILMISO);
  for (int i = 0; i < (n + 1) >> 1; i++) fifo[i] = wd[i];
  SPI1CMD |= SPIBUSY;
}

void MePet::TftSink::pump() {
  if (queued() >= CHUNK && !(SPI1CMD & SPIBUSY)) send(CHUNK);
}

void MePet::TftSink::row(const uint8_t* idx, int w) {
  while (w > 0) {
    int space = QN - queued();
    if (space < CHUNK) {  // full: push a chunk out (waits for the one in flight)
      send(CHUNK);
      continue;
    }
    int at = qt_ & (QN - 1);
    int n = w < space ? w : space;
    if (n > QN - at) n = QN - at;
    memcpy(q_ + at, idx, n);
    qt_ += n;
    idx += n;
    w -= n;
  }
  pump();
  if (snd) snd->tick(millis());
}

void MePet::TftSink::endRect() {
  while (queued() > 0) send(queued() < CHUNK ? queued() : CHUNK);
  while (SPI1CMD & SPIBUSY) {
  }
  tft->endWrite();
}

// ---------------------------------------------------------------- setup
bool MePet::begin(TFT_eSPI& tft, uint32_t seed) {
  tft_ = &tft;
  ok_ = false;
  src_.f = LittleFS.open(ME_PAK_PATH, "r");
  if (!src_.f) {
    Serial.println(F("[me] " ME_PAK_PATH " missing -> clock only (run: pio run -t uploadfs)"));
    return false;
  }
  dec_.begin(&src_);
  char hdr[ME_PAK_HEADER];
  if (src_.f.size() != ME_PAK_SIZE || !dec_.readAt(0, hdr, ME_PAK_HEADER) || memcmp(hdr, "MEPK", 4) != 0 ||
      memcmp(hdr + 4, ME_ASSET_VERSION, 16) != 0) {
    Serial.printf_P(PSTR("[me] me.pak does not match firmware (want %s, size %u) -> clock only\n"), ME_ASSET_VERSION,
                  (unsigned)ME_PAK_SIZE);
    src_.f.close();
    return false;
  }
  if (ME_PAL_BLOB.len != 512 || ME_PALN_BLOB.len != 512) return false;
  applyLight(255);
  if (palLight_ != 255) return false;
  dec_.setSpriteBank(ME_SPRITES_BLOB.off, ME_SPRITES_BLOB.len);
  dec_.setScene(&scene_);
  sink_.tft = tft_;
  sink_.pal = pal_;
  sink_.snd = &snd_;
  snd_.begin(15);  // D8 buzzer
  loadSettings();
  applySettings();
  brain_.begin(seed, POSE_SIT);
  fanOk_ = loadFan(0);
  ok_ = true;
  Serial.printf_P(PSTR("[me] assets %s OK, %d clips, fan '%s' %s, heap %u\n"), ME_ASSET_VERSION, ME_CLIP_COUNT,
                ME_FAN_NAMES[fanModel_ < 0 ? 0 : fanModel_], fanOk_ ? "OK" : "FAILED", ESP.getFreeHeap());
  return true;
}

// ---------------------------------------------------------------- inputs
void MePet::climate(float tC, float rh, uint32_t now) {
  uint8_t s = fanCtl_.update(tC, rh, now);
  world_.hot = fanCtl_.valid() && fanCtl_.heatIndex() >= 35.0f;
  if (forcedSpeed_ < 0) setFanSpeed(s, now);
}

void MePet::setTime(bool valid, uint16_t minuteOfDay, uint16_t dayOfYear, uint32_t localEpochDay) {
  world_.timeValid = valid;
  world_.minuteOfDay = minuteOfDay;
  world_.dayOfYear = dayOfYear;
  epochDay_ = localEpochDay;
  updateLight();
  int model = forcedModel_ >= 0 ? forcedModel_ : (valid ? dayOfYear % ME_FAN_COUNT : 0);
  if (ok_ && model != fanModel_) {  // a new day, a new fan
    fanOk_ = loadFan(model);
    if (visible_ && fanOk_) drawBand(millis());
  }
}

// ---------------------------------------------------------------- day / night
int MePet::skyMinute() const {
  if (forcedMinute_ >= 0) return forcedMinute_;
  return world_.timeValid ? world_.minuteOfDay : -1;
}

void MePet::updateLight() {
  int v = (meDaylight(skyMinute()) + 16) / 32 * 32;  // 8 steps: a full redraw every ~6 min at dusk
  light_ = v > 255 ? 255 : (uint8_t)v;
}

void MePet::applyLight(uint8_t L) {
  // only between clips: reads the pak (the decoder's file position is re-seeked anyway)
  uint8_t d[64], n[64];
  for (int i0 = 0; i0 < 256; i0 += 32) {
    if (!dec_.readAt(ME_PAL_BLOB.off + 2 * i0, d, 64) || !dec_.readAt(ME_PALN_BLOB.off + 2 * i0, n, 64)) return;
    for (int i = 0; i < 32; i++) {
      uint16_t a = d[2 * i] | (d[2 * i + 1] << 8), b = n[2 * i] | (n[2 * i + 1] << 8);
      auto mixc = [&](int sh, int mask) {
        int x = (a >> sh) & mask, y = (b >> sh) & mask;
        return (uint16_t)(((x * L + y * (255 - L) + 127) / 255) << sh);
      };
      pal_[i0 + i] = mixc(11, 31) | mixc(5, 63) | mixc(0, 31);
    }
  }
  palLight_ = L;
}

void MePet::drawSky(uint32_t now) {
  skyNext_ = now + (palLight_ < 128 ? 2000 : 30000);  // night: twinkle; day: the cloud drifts
  if (!visible_ || !fanOk_ || fanModel_ < 0) return;
  const uint16_t* r = ME_FAN_WINDOW[fanModel_];
  MeSkyState s;
  s.light = palLight_;
  s.minute = (int16_t)skyMinute();
  s.moonPhase = meMoonPhase(epochDay_, s.minute < 0 ? 0 : s.minute);
  s.twinkle = twinkle_++;
  uint32_t t0 = micros();
  MeSkyPrep prep;
  meSkyPrepare(s, r[2], r[3], prep);
  bool swap = tft_->getSwapBytes();
  tft_->setSwapBytes(true);  // native RGB565, like the decoder's rows
  tft_->startWrite();
  tft_->setAddrWindow(r[0], r[1], r[2], r[3]);
  for (int y = 0; y < r[3]; y++) {
    meSkyRow(prep, y, sink_.line);
    tft_->pushPixels(sink_.line, r[2]);
  }
  tft_->endWrite();
  tft_->setSwapBytes(swap);
  skyUs_ = micros() - t0;
  if (skyUs_ > skyMaxUs_) skyMaxUs_ = skyUs_;
}

void MePet::drawBand(uint32_t now) {
  if (fanOk_) {
    drawFan(0);
    drawFan(1 + fanSpeed_);
    drawFan(headFrame());
  } else {
    tft_->fillRect(0, 0, 240, ME_FAN_BAND_H, palLight_ >= 128 ? 0xEF5B : 0x18C8);
  }
  drawSky(now);
}

// ---------------------------------------------------------------- fan
bool MePet::loadFan(int model) {
  fanModel_ = model;
  const MeBlob& b = ME_FAN_BLOB[model];
  uint8_t h[48];
  if (!dec_.readAt(b.off, h, 48) || memcmp(h, "MEF1", 4) != 0) return false;
  const uint8_t* p = h + 4;
  auto u16 = [&](int i) { return (uint16_t)(p[2 * i] | (p[2 * i + 1] << 8)); };
  fh_.nframes = u16(0);
  fh_.nangles = u16(1);
  for (int i = 0; i < 4; i++) {
    fh_.nph[i] = u16(2 + i);
    fh_.ms[i] = u16(6 + i);
    fh_.ind[i] = u16(10 + i);
    fh_.head[i] = u16(14 + i);
  }
  fh_.wdir = (int8_t)h[40];
  memcpy(fh_.aim, h + 41, 7);
  uint32_t per = fh_.nph[0] + fh_.nph[1] + fh_.nph[2] + fh_.nph[3];
  if (fh_.nframes > MAX_FAN_FRAMES || fh_.nangles == 0 || fh_.nangles > 7 || fh_.nframes != 5 + fh_.nangles * per)
    return false;
  for (int i = 0; i < 4; i++)
    if (fh_.nph[i] == 0) return false;
  uint32_t off = b.off + 48;
  for (int i = 0; i < fh_.nframes; i++) {
    int32_t sz = dec_.recordSize(off);
    if (sz <= 0) return false;
    fanOff_[i] = off;
    off += sz;
  }
  if (off != b.off + b.len) return false;
  angle_ = fh_.nangles / 2;
  angleDir_ = 1;
  phase_ = 0;
  world_.fanSide = fh_.wdir > 0 ? 'L' : (fh_.wdir < 0 ? 'R' : 'D');
  return true;
}

int MePet::headFrame() const {
  int per = fh_.nph[0] + fh_.nph[1] + fh_.nph[2] + fh_.nph[3];
  int base = 5 + angle_ * per;
  for (int s = 0; s < fanSpeed_; s++) base += fh_.nph[s];
  return base + (phase_ % fh_.nph[fanSpeed_]);
}

void MePet::drawFan(int frame) {
  if (!fanOk_ || frame < 0 || frame >= fh_.nframes) return;
  uint32_t t0 = micros();
  int r = dec_.drawRecord(fanOff_[frame], sink_);
  uint32_t us = micros() - t0;
  fanDraws_++;
  fanSumUs_ += us;
  if (us > fanMaxUs_) fanMaxUs_ = us;
  if (r < 0) {
    Serial.printf_P(PSTR("[me] fan frame %d decode error\n"), frame);
    fanOk_ = false;
  }
}

void MePet::setFanSpeed(uint8_t s, uint32_t now) {
  if (s > 3) s = 3;
  if (s == fanSpeed_) return;
  uint8_t was = fanSpeed_;
  fanSpeed_ = s;
  phase_ = 0;
  fanNext_ = now;
  if (was == 0 && s > 0) {  // switched on: Mè notices
    fanOnAt_ = now;
    fanJustOnPending_ = true;
    brain_.clearFanReaction();
  }
  if (s == 0) fanJustOnPending_ = false;
  Serial.printf_P(PSTR("[me] fan speed %u -> %u (HI %.1f)\n"), was, s, fanCtl_.valid() ? fanCtl_.heatIndex() : -1.0f);
  if (visible_ && fanOk_) {
    drawFan(1 + s);
    drawFan(headFrame());
  }
}

void MePet::fanTick(uint32_t now) {
  if (!fanOk_ || fanSpeed_ == 0) return;
  bool redraw = false;
  if (fh_.nangles > 1 && (int32_t)(now - oscNext_) >= 0) {
    if (angle_ + angleDir_ < 0 || angle_ + angleDir_ >= fh_.nangles) angleDir_ = -angleDir_;
    angle_ += angleDir_;
    oscNext_ = now + OSC_STEP_MS;
    redraw = true;
  }
  if ((int32_t)(now - fanNext_) >= 0) {
    phase_ = (phase_ + 1) % fh_.nph[fanSpeed_];
    uint32_t ms = fh_.ms[fanSpeed_];
    fanNext_ = (now - fanNext_ > 4 * ms) ? now + ms : fanNext_ + ms;
    redraw = true;
  }
  if (redraw) drawFan(headFrame());
}

// ---------------------------------------------------------------- screen
void MePet::drawRest() {
  if (!dec_.openClip(ME_REST_BLOB[brain_.pose()].off, ME_REST_BLOB[brain_.pose()].len) || dec_.nextFrame(sink_) <= 0)
    Serial.println(F("[me] rest image decode error"));
  dec_.closeClip();
}

void MePet::show(uint32_t now) {
  if (!ok_) return;
  visible_ = true;
  uint32_t t0 = micros();
  if (clip_ < 0 && light_ != palLight_) applyLight(light_);
  drawBand(now);
  drawRest();
  Serial.printf_P(PSTR("[me] show: pose %s, fan %s speed %u, light %u, full redraw %lu us\n"),
                ME_POSE_NAMES[brain_.pose()], ME_FAN_NAMES[fanModel_ < 0 ? 0 : fanModel_],
                fanSpeed_, palLight_, (unsigned long)(micros() - t0));
  idleUntil_ = now + 1500;
  fanNext_ = now;
  oscNext_ = now + OSC_STEP_MS;
}

void MePet::hide(uint32_t now) {
  if (clip_ >= 0) endClip(now, false);
  visible_ = false;
  pendSnd_ = SND_NONE;
  snd_.stop();
}

uint32_t MePet::scaled(int ms) const {
  // the breeze flutters faster when the fan runs faster
  if (clip_ >= 0 && fanSpeed_ >= 2 &&
      (meClip(clip_).group == G_BREEZE || strstr(meClip(clip_).name, "_aaa_") != nullptr)) {
    uint32_t s = (uint32_t)ms * (fanSpeed_ == 2 ? 80 : 62) / 100;
    return s < 30 ? 30 : s;
  }
  return ms;
}

bool MePet::loadScene() {
  if (sceneBuf_) return true;
  if (ME_SCENE_BLOB.len != 320u + ME_BUSH_W * ME_BUSH_H) return false;
  sceneBuf_ = (uint8_t*)malloc(ME_SCENE_BLOB.len);
  if (!sceneBuf_) return false;
  if (!dec_.readAt(ME_SCENE_BLOB.off, sceneBuf_, ME_SCENE_BLOB.len)) {
    freeScene();
    return false;
  }
  scene_.bgRow = sceneBuf_;
  scene_.bush = sceneBuf_ + 320;
  scene_.bx = ME_BUSH_X;
  scene_.by = ME_BUSH_Y;
  scene_.bw = ME_BUSH_W;
  scene_.bh = ME_BUSH_H;
  scene_.minY = ME_FAN_BAND_H;
  return true;
}

void MePet::freeScene() {
  free(sceneBuf_);
  sceneBuf_ = nullptr;
  scene_.bgRow = scene_.bush = nullptr;  // sprite frames now fail cleanly (E_FORMAT)
}

void MePet::startClip(int c, uint32_t now) {
  const MeClipInfo ci = meClip(c);
  if (ci.sprite && !loadScene()) {
    Serial.printf_P(PSTR("[me] no heap for %s (free %u)\n"), ci.name, ESP.getFreeHeap());
    idleUntil_ = now + 5000;
    return;
  }
  if (!dec_.openClip(ci.blob.off, ci.blob.len)) {
    Serial.printf_P(PSTR("[me] cannot open %s\n"), ci.name);
    idleUntil_ = now + 5000;
    return;
  }
  clip_ = c;
  frameAt_ = now;
  clipT0_ = now;
  clipSound(c, now);
  frames_ = 0;
  maxFrameUs_ = sumFrameUs_ = 0;
}

void MePet::endClip(uint32_t now, bool drawn) {
  int c = clip_;
  clip_ = -1;
  dec_.closeClip();
  freeScene();
  brain_.finished(c, now, world_);
  if (brain_.reactedToFan()) fanJustOnPending_ = false;
  idleUntil_ = now + brain_.gapMs(world_);
  if (drawn) {
    const MeClipInfo ci = meClip(c);
    Serial.printf_P(PSTR("[me] %-16s %3u fr %5lu ms (plan %lu) frame avg %lu max %lu us, heap %u\n"), ci.name, frames_,
                  (unsigned long)(now - clipT0_), (unsigned long)ci.durationMs,
                  (unsigned long)(frames_ ? sumFrameUs_ / frames_ : 0), (unsigned long)maxFrameUs_, ESP.getFreeHeap());
  }
}

void MePet::update(uint32_t now) {
  if (!ok_ || !visible_) return;
  // world: fan facts for the brain
  world_.fanSpeed = fanSpeed_;
  world_.fanOnMe = fanOk_ && fanSpeed_ > 0 && fh_.aim[angle_] >= 102;  // >= 0.4
  if (fanJustOnPending_ && now - fanOnAt_ > 120000) fanJustOnPending_ = false;
  world_.fanJustOn = fanJustOnPending_;
  if (world_.holdPose < POSE_COUNT && (int32_t)(now - holdUntil_) >= 0) world_.holdPose = POSE_COUNT;

  snd_.tick(now);
  if (pendSnd_ != SND_NONE && (int32_t)(now - pendAt_) >= 0) {
    if (!snd_.busy()) snd_.play(pendSnd_, now, pendSnd_ == SND_AAA ? aaaRate() : 0);
    if (pendLeft_ > 1) {
      pendLeft_--;
      pendAt_ = now + pendEvery_;
    } else {
      pendSnd_ = SND_NONE;
    }
  }

  fanTick(now);
  if (clip_ < 0 && !redrawRest_ && light_ != palLight_) {  // dusk / dawn step: repaint in the new light
    uint32_t t0 = micros();
    applyLight(light_);
    drawBand(now);
    drawRest();
    Serial.printf_P(PSTR("[me] light %u, redraw %lu us\n"), palLight_, (unsigned long)(micros() - t0));
  } else if ((int32_t)(now - skyNext_) >= 0) {
    drawSky(now);
  }
  if (redrawRest_) {  // a clip was interrupted: clean picture of the pose it ended in
    redrawRest_ = false;
    drawRest();
  }

  if (clip_ >= 0) {
    if ((int32_t)(now - frameAt_) < 0) return;
    uint32_t t0 = micros();
    int ms = dec_.nextFrame(sink_);
    uint32_t us = micros() - t0;
    if (ms > 0) {
      frames_++;
      sumFrameUs_ += us;
      if (us > maxFrameUs_) maxFrameUs_ = us;
      uint32_t d = scaled(ms);
      frameAt_ = (now - frameAt_ > 250) ? now + d : frameAt_ + d;  // keep cadence unless far behind
    } else if (ms == 0) {
      endClip(now, true);
    } else {
      Serial.printf_P(PSTR("[me] %s decode error %d\n"), meClip(clip_).name, ms);
      int c = clip_;
      clip_ = -1;
      dec_.closeClip();
      freeScene();
      brain_.finished(c, now, world_);  // take the end pose and redraw it cleanly
      drawRest();
      idleUntil_ = now + 3000;
    }
    return;
  }
  if (want_ >= 0) {  // owner request: walk to its start pose, then play it
    const MePose wantStart = meClip(want_).start;
    int step = brain_.stepToward(wantStart);
    if (step >= 0) {
      startClip(step, now);
    } else {
      if (wantStart != brain_.pose()) {  // no path (should not happen): jump
        brain_.begin(brain_.rand32(), wantStart);
        drawRest();
      }
      startClip(want_, now);
      want_ = -1;
    }
    return;
  }
  if ((int32_t)(now - idleUntil_) < 0) return;
  int c = brain_.next(world_, now);
  if (c >= 0)
    startClip(c, now);
  else
    idleUntil_ = now + brain_.gapMs(world_);
}

// ---------------------------------------------------------------- debug
void MePet::command(const String& cmd, uint32_t now) {
  if (!ok_) {
    Serial.println(F("[me] not running"));
    return;
  }
  if (cmd.startsWith("me play ")) {
    String n = cmd.substring(8);
    n.trim();
    for (int c = 0; c < ME_CLIP_COUNT; c++) {
      if (n == meClip(c).name) {
        request(c, now);
        return;
      }
    }
    Serial.println(F("[me] unknown clip"));
  } else if (cmd.startsWith("me fan ")) {
    String a = cmd.substring(7);
    a.trim();
    setFanMode(a == "auto" ? -1 : a.toInt(), now);
  } else if (cmd.startsWith("me model ")) {
    String a = cmd.substring(9);
    a.trim();
    setFanModel(a == "auto" ? -1 : a.toInt());
  } else if (cmd == "me stat") {
    Serial.printf_P(PSTR("[me] pose %s phase %d time %s %02u:%02u day %u | fan %s speed %u angle %u onMe %d side %c | "
                  "HI %.1f | heap %u | fan draws %lu avg %lu max %lu us | light %u sky %lu max %lu us\n"),
                  ME_POSE_NAMES[brain_.pose()], (int)brain_.phase(world_), world_.timeValid ? "ok" : "unknown",
                  world_.minuteOfDay / 60, world_.minuteOfDay % 60, world_.dayOfYear, ME_FAN_NAMES[fanModel_],
                  fanSpeed_, angle_, world_.fanOnMe, world_.fanSide ? world_.fanSide : '-',
                  fanCtl_.valid() ? fanCtl_.heatIndex() : -1.0f, ESP.getFreeHeap(), (unsigned long)fanDraws_,
                  (unsigned long)(fanDraws_ ? fanSumUs_ / fanDraws_ : 0), (unsigned long)fanMaxUs_, palLight_,
                  (unsigned long)skyUs_, (unsigned long)skyMaxUs_);
    fanDraws_ = fanSumUs_ = fanMaxUs_ = 0;
    skyMaxUs_ = 0;
  } else if (cmd.startsWith("me sky ")) {
    String a = cmd.substring(7);
    a.trim();
    int c = a.indexOf(':');
    forcedMinute_ = (a == "auto" || c < 0) ? -1 : (int16_t)((a.substring(0, c).toInt() % 24) * 60 + a.substring(c + 1).toInt() % 60);
    updateLight();
    skyNext_ = now;
    Serial.printf_P(PSTR("[me] sky %s, light %u\n"), forcedMinute_ < 0 ? "auto" : a.c_str(), light_);
  } else if (cmd.startsWith("me act ")) {
    String a = cmd.substring(7);
    a.trim();
    if (!act(a.c_str(), now)) Serial.println(F("[me] acts: call pet feed play sleep wake litter free"));
  } else if (cmd.startsWith("me snd ")) {
    String a = cmd.substring(7);
    a.trim();
    if (!playSound(a.c_str(), now)) Serial.println(F("[me] sounds: meow mew trill purr yawn nom sneeze surprise aaa tick low ting"));
  } else {
    Serial.println(F("[me] commands: me play <clip> | me act <a> | me snd <s> | me fan <0-3|auto> | "
                     "me model <0-3|auto> | me sky <HH:MM|auto> | me stat"));
  }
}

// ---------------------------------------------------------------- owner control
int MePet::clipIndex(const char* name) {
  for (int c = 0; c < ME_CLIP_COUNT; c++)
    if (strcmp(name, meClip(c).name) == 0) return c;
  return -1;
}

bool MePet::request(int clip, uint32_t now, uint8_t holdPose, uint32_t holdMs) {
  if (!ok_ || clip < 0 || clip >= ME_CLIP_COUNT) return false;
  if (clip_ >= 0) {  // interrupt: the clip's end pose is drawn cleanly on the next update
    endClip(now, false);
    redrawRest_ = true;
  }
  pendSnd_ = SND_NONE;
  want_ = clip;
  idleUntil_ = now;
  world_.holdPose = holdPose;
  holdUntil_ = now + holdMs;
  return true;
}

bool MePet::act(const char* a, uint32_t now) {
  struct Act {  // in flash: copy a row out with memcpy_P
    char name[10];
    char clip[14];
    uint8_t hold;
    uint32_t holdMs;
    MeSnd snd;
  };
  static const Act ACTS[] PROGMEM = {
      {"call", "sit_lookup", POSE_SIT, 120000, SND_TRILL},  {"pet", "sit_purr", POSE_SIT, 120000, SND_NONE},
      {"feed", "sit_eat", POSE_SIT, 120000, SND_MEOW},      {"play", "sit_play", POSE_SIT, 120000, SND_MEW},
      {"sleep", "curl_breathe", POSE_CURL, 1200000, SND_YAWN}, {"wake", "sit_stretch", POSE_SIT, 120000, SND_MEW},
      // standing tricks: she gets up, does it, then sits back down (hold SIT)
      {"walk", "stand_walk", POSE_SIT, 60000, SND_MEW},     {"jump", "stand_jump", POSE_SIT, 60000, SND_NONE},
      {"hop", "stand_hop", POSE_SIT, 60000, SND_MEW},       {"zoom", "stand_zoom", POSE_SIT, 60000, SND_NONE},
      {"peek", "stand_peek", POSE_SIT, 60000, SND_NONE},    {"bow", "stand_bow", POSE_SIT, 60000, SND_NONE},
      {"purr", "sit_purr", POSE_SIT, 120000, SND_NONE},     {"butterfly", "sit_butterfly", POSE_SIT, 60000, SND_NONE},
      {"leap", "stand_leap", POSE_SIT, 60000, SND_NONE},    {"cross", "stand_cross", POSE_SIT, 60000, SND_NONE},
      {"pounce", "stand_pounce", POSE_SIT, 60000, SND_NONE},
      {"litter", "sit_litter", POSE_SIT, 60000, SND_NONE},
  };
  if (strcmp(a, "free") == 0) {  // back to her own routine
    world_.holdPose = POSE_COUNT;
    return true;
  }
  for (const Act& row : ACTS) {
    Act x;
    memcpy_P(&x, &row, sizeof x);
    if (strcmp(a, x.name) != 0) continue;
    if (!request(clipIndex(x.clip), now, x.hold, x.holdMs)) return false;
    if (cfg_.sound && x.snd != SND_NONE) snd_.play(x.snd, now);  // she answers right away
    Serial.printf_P(PSTR("[me] act %s\n"), a);
    return true;
  }
  return false;
}

bool MePet::twitch(uint32_t now) {
  if (!ok_ || !asleep()) return false;
  uint8_t h = world_.holdPose;
  uint32_t left = (h != POSE_COUNT && (int32_t)(holdUntil_ - now) > 0) ? holdUntil_ - now : 0;
  return request(clipIndex(brain_.pose() == POSE_CURL_R ? "curlr_ear" : "curl_ear"), now,
                 left ? h : POSE_COUNT, left);
}

void MePet::setFanMode(int speed, uint32_t now) {
  forcedSpeed_ = speed < 0 ? -1 : constrain(speed, 0, 3);
  setFanSpeed(forcedSpeed_ >= 0 ? forcedSpeed_ : fanCtl_.speed(), now);
}

void MePet::setFanModel(int model) {
  forcedModel_ = model < 0 ? -1 : constrain(model, 0, ME_FAN_COUNT - 1);
  setTime(world_.timeValid, world_.minuteOfDay, world_.dayOfYear);
}

bool MePet::playSound(const char* name, uint32_t now) {
  for (int i = 1; i < SND_COUNT; i++) {
    if (strcmp(name, ME_SND_NAMES[i]) == 0) {
      snd_.play((MeSnd)i, now, i == SND_AAA ? aaaRate() : 0);
      return true;
    }
  }
  return false;
}

bool MePet::quiet() const {
  if (!world_.timeValid) return false;
  uint16_t m = world_.minuteOfDay, a = cfg_.quietFrom, b = cfg_.quietTo;
  return a <= b ? (m >= a && m < b) : (m >= a || m < b);
}

// Sounds that belong to clips: natural ones (yawn, eating, sneeze, "aaa") always; chatty
// mews/meows by chance and at most once every 3 minutes. Never in quiet hours or with sound off.
void MePet::clipSound(int c, uint32_t now) {
  struct Cue {  // in flash: copy a row out with memcpy_P
    char prefix[15];
    MeSnd snd;
    uint16_t delayMs, everyMs;
    uint8_t count, chance;  // chance in %, 0 = always
  };
  static const Cue CUES[] PROGMEM = {
      {"sit_yawn", SND_YAWN, 400, 0, 1, 0},          {"loaf_yawn", SND_YAWN, 400, 0, 1, 0},
      {"sit_eat", SND_NOM, 700, 1800, 3, 0},         {"sit_sneeze", SND_SNEEZE, 900, 0, 1, 0},
      {"sit_surprise", SND_SURPRISE, 50, 0, 1, 0},   {"sit_fan_aaa", SND_AAA, 700, 0, 1, 0},
      {"sit_fan_watch", SND_MEW, 400, 0, 1, 60},     {"sit_lookup", SND_MEOW, 1200, 0, 1, 35},
      {"sit_tilt", SND_MEW, 600, 0, 1, 25},          {"sit_slowblink", SND_PURR, 200, 0, 1, 50},
      {"loaf_slowblink", SND_PURR, 200, 0, 1, 50},   {"curl_breathe", SND_PURR, 300, 0, 1, 30},
      {"sit_purr", SND_PURR, 300, 1800, 2, 0},       {"stand_jump", SND_SURPRISE, 380, 0, 1, 0},
      {"stand_zoom", SND_TRILL, 100, 0, 1, 0},       {"stand_hop", SND_MEW, 150, 0, 1, 50},
      {"stand_peek", SND_MEW, 3400, 0, 1, 0},        {"stand_bow", SND_MEW, 500, 0, 1, 0},
      {"sit_butterfly", SND_MEW, 1300, 0, 1, 40},    {"stand_leap", SND_TRILL, 100, 0, 1, 0},
      {"stand_cross", SND_MEW, 5600, 0, 1, 50},      {"stand_pounce", SND_SURPRISE, 1250, 0, 1, 0},
  };
  if (!cfg_.sound || quiet()) return;
  const MeClipInfo ci = meClip(c);
  const char* n = ci.name;
  for (const Cue& row : CUES) {
    Cue q;
    memcpy_P(&q, &row, sizeof q);
    if (strncmp(n, q.prefix, strlen(q.prefix)) != 0) continue;
    if (q.chance) {
      if (chattyEver_ && now - lastChatty_ < 180000) return;
      if (brain_.rand32() % 100 >= q.chance) return;
      lastChatty_ = now;
      chattyEver_ = true;
    }
    pendSnd_ = q.snd;
    pendAt_ = now + q.delayMs;
    pendEvery_ = q.everyMs;
    pendLeft_ = q.count;
    return;
  }
}

uint8_t MePet::backlightPct(bool timeValid, int hour) const {
  if (!timeValid) return cfg_.blDay;
  bool night = hour >= 22 || hour < 6;
  uint8_t pct = night ? cfg_.blNight : (hour >= 18 ? cfg_.blEvening : cfg_.blDay);
  if (asleep() && want_ < 0) {  // also during sleep clips: no brightness jumps
    if (night && cfg_.nightOff) return 0;
    if (cfg_.sleepDim && pct > cfg_.blSleep) pct = cfg_.blSleep;
  }
  return pct;
}

// ---------------------------------------------------------------- settings (/me.json)
bool MePet::loadSettings() {
  File f = LittleFS.open("/me.json", "r");
  if (!f) return false;
  JsonDocument d;
  bool ok = !deserializeJson(d, f);
  f.close();
  if (!ok) return false;
  auto pct = [](int v, int def) { return (uint8_t)(v < 0 || v > 100 ? def : v); };
  cfg_.blDay = pct(d["blDay"] | 100, 100);
  cfg_.blEvening = pct(d["blEvening"] | 50, 50);
  cfg_.blNight = pct(d["blNight"] | 10, 10);
  cfg_.blSleep = pct(d["blSleep"] | 20, 20);
  cfg_.sleepDim = d["sleepDim"] | true;
  cfg_.nightOff = d["nightOff"] | false;
  cfg_.sound = d["sound"] | true;
  cfg_.volume = constrain((int)(d["volume"] | 2), 1, 3);
  cfg_.quietFrom = constrain((int)(d["quietFrom"] | 21 * 60), 0, 1439);
  cfg_.quietTo = constrain((int)(d["quietTo"] | 7 * 60), 0, 1439);
  return true;
}

bool MePet::saveSettings() {
  JsonDocument d;
  d["blDay"] = cfg_.blDay;
  d["blEvening"] = cfg_.blEvening;
  d["blNight"] = cfg_.blNight;
  d["blSleep"] = cfg_.blSleep;
  d["sleepDim"] = cfg_.sleepDim;
  d["nightOff"] = cfg_.nightOff;
  d["sound"] = cfg_.sound;
  d["volume"] = cfg_.volume;
  d["quietFrom"] = cfg_.quietFrom;
  d["quietTo"] = cfg_.quietTo;
  File f = LittleFS.open("/me.tmp", "w");
  if (!f) return false;
  size_t n = serializeJson(d, f);
  f.close();
  return n > 0 && LittleFS.rename("/me.tmp", "/me.json");
}

// ---------------------------------------------------------------- status for the web page
void MePet::statusJson(String& out, const char* screen, uint8_t backlight) const {
  JsonDocument d;
  d["ok"] = ok_;
  d["screen"] = screen;
  d["bl"] = backlight;
  d["heap"] = ESP.getFreeHeap();
  d["up"] = millis() / 1000;
  if (ok_) {
    d["pose"] = ME_POSE_NAMES[brain_.pose()];
    d["asleep"] = asleep();
    d["phase"] = world_.timeValid ? PHASE_NAMES[brain_.phase(world_)] : "?";
    if (clip_ >= 0) {
      MeClipInfo ci = meClip(clip_);
      d["clip"] = (char*)ci.name;  // char* is copied into the document
    } else {
      d["clip"] = "";
    }
    d["busy"] = clip_ >= 0 || want_ >= 0;
    d["hold"] = world_.holdPose < POSE_COUNT ? ME_POSE_NAMES[world_.holdPose] : "";
    d["holdS"] = world_.holdPose < POSE_COUNT ? (int32_t)(holdUntil_ - millis()) / 1000 : 0;
    JsonObject fan = d["fan"].to<JsonObject>();
    fan["speed"] = fanSpeed_;
    fan["auto"] = forcedSpeed_ < 0;
    fan["model"] = fanModel_;
    fan["modelName"] = ME_FAN_NAMES[fanModel_ < 0 ? 0 : fanModel_];
    fan["modelAuto"] = forcedModel_ < 0;
    fan["onMe"] = world_.fanOnMe;
    if (fanCtl_.valid()) fan["hi"] = serialized(String(fanCtl_.heatIndex(), 1));
    d["hot"] = world_.hot;
    d["quiet"] = quiet();
    JsonObject c = d["cfg"].to<JsonObject>();
    c["blDay"] = cfg_.blDay;
    c["blEvening"] = cfg_.blEvening;
    c["blNight"] = cfg_.blNight;
    c["blSleep"] = cfg_.blSleep;
    c["sleepDim"] = cfg_.sleepDim;
    c["nightOff"] = cfg_.nightOff;
    c["sound"] = cfg_.sound;
    c["volume"] = cfg_.volume;
    c["quietFrom"] = cfg_.quietFrom;
    c["quietTo"] = cfg_.quietTo;
  }
  serializeJson(d, out);
}

void MePet::clipsJson(String& out) {
  JsonDocument d;
  for (int c = 0; c < ME_CLIP_COUNT; c++) {
    JsonArray a = d.add<JsonArray>();
    MeClipInfo ci = meClip(c);
    a.add((char*)ci.name);  // char* is copied into the document
    a.add(ME_GROUP_NAMES[ci.group]);
  }
  JsonArray fans = d.add<JsonArray>();  // last row: fan model names
  for (int i = 0; i < ME_FAN_COUNT; i++) fans.add(ME_FAN_NAMES[i]);
  serializeJson(d, out);
}
