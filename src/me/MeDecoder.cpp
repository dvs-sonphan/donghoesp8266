#include "MeDecoder.h"

#include <string.h>

static inline uint16_t rd16(const uint8_t* p) { return (uint16_t)(p[0] | (p[1] << 8)); }
static inline uint32_t rd32(const uint8_t* p) {
  return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

void MeDecoder::begin(MeSource* src) {
  src_ = src;
  uzlib_init();
  clipLen_ = 0;
}

bool MeDecoder::readAt(uint32_t off, void* buf, int n) {
  return src_ && src_->seek(off) && src_->read((uint8_t*)buf, n) == n;
}

bool MeDecoder::openClip(uint32_t off, uint32_t len) {
  uint8_t h[16];
  clipLen_ = 0;
  if (len < 16 || !readAt(off, h, 16) || memcmp(h, "MEC2", 4) != 0) return false;
  clipOff_ = off;
  clipLen_ = len;
  cur_ = 16;
  loopLeft_ = -1;
  return true;
}

int MeDecoder::nextFrame(MeSink& sink) {
  if (!clipLen_) return 0;
  for (int guard = 0; guard < 4; guard++) {  // at most one loop record between two frames
    if (cur_ >= clipLen_) {
      clipLen_ = 0;
      return 0;
    }
    uint8_t h[8];
    if (cur_ + 8 > clipLen_ || !readAt(clipOff_ + cur_, h, 8)) return E_IO;
    uint16_t ms = rd16(h), nr = rd16(h + 2);
    uint32_t z = rd32(h + 4);
    if (nr == LOOP) {
      if (z >= cur_) return E_FORMAT;  // loops only jump backwards
      if (loopLeft_ < 0) loopLeft_ = ms;
      if (loopLeft_ > 0) {
        loopLeft_--;
        cur_ = z;
      } else {
        loopLeft_ = -1;
        cur_ += 8;
      }
      continue;
    }
    uint32_t next = 0;
    int r = drawRecord(clipOff_ + cur_, sink, &next);
    if (r < 0) return r;
    cur_ = next - clipOff_;
    if (cur_ > clipLen_) return E_FORMAT;
    return r;
  }
  return E_FORMAT;
}

int32_t MeDecoder::recordSize(uint32_t off) {
  uint8_t h[8];
  if (!readAt(off, h, 8)) return E_IO;
  uint16_t nr = rd16(h + 2);
  if (nr == LOOP) return 8;
  if (nr > MAX_RECTS) return E_FORMAT;
  return 8 + 8 * (int32_t)nr + (int32_t)rd32(h + 4);
}

int MeDecoder::drawRecord(uint32_t off, MeSink& sink, uint32_t* next) {
  uint8_t h[8];
  if (!readAt(off, h, 8)) return E_IO;
  uint16_t ms = rd16(h), nr = rd16(h + 2);
  uint32_t z = rd32(h + 4);
  if (nr == LOOP || nr > MAX_RECTS) return E_FORMAT;
  if (nr) {
    uint8_t rb[8 * MAX_RECTS];
    if (src_->read(rb, 8 * nr) != 8 * nr) return E_IO;
    for (int i = 0; i < nr * 4; i++) rects_[i] = rd16(rb + 2 * i);
    for (int i = 0; i < nr; i++) {
      const uint16_t* r = rects_ + 4 * i;
      if (r[2] == 0 || r[3] == 0 || r[0] + r[2] > MAX_W || r[1] + r[3] > MAX_H) return E_FORMAT;
    }
    int e = inflateRects(off + 8 + 8 * nr, z, rects_, nr, sink);
    if (e < 0) return e;
  } else if (z != 0) {
    return E_FORMAT;
  }
  if (next) *next = off + 8 + 8 * nr + z;
  return ms ? ms : 1;
}

int MeDecoder::readCb(TINF_DATA* d) {
  MeDecoder* self = ((Ctx*)d)->self;
  if (self->inLeft_ == 0) return -1;
  int n = self->inLeft_ < sizeof(self->in_) ? (int)self->inLeft_ : (int)sizeof(self->in_);
  if (!self->src_->seek(self->inPos_) || self->src_->read(self->in_, n) != n) {
    self->inLeft_ = 0;
    return -1;
  }
  self->inPos_ += n;
  self->inLeft_ -= n;
  d->source = self->in_ + 1;
  d->source_limit = self->in_ + n;
  return self->in_[0];
}

int MeDecoder::inflateRects(uint32_t zoff, uint32_t zbytes, const uint16_t* rects, int nr, MeSink& sink) {
  TINF_DATA* d = &ctx_.d;
  ctx_.self = this;
  inPos_ = zoff;
  inLeft_ = zbytes;
  // clear the window so a corrupt stream cannot surface stale pixels
  memset(dict_, 0, sizeof(dict_));
  uzlib_uncompress_init(d, dict_, sizeof(dict_));
  d->source = nullptr;
  d->source_limit = nullptr;
  d->readSource = readCb;
  for (int i = 0; i < nr; i++) {
    int x = rects[4 * i], y = rects[4 * i + 1], w = rects[4 * i + 2], h = rects[4 * i + 3];
    sink.beginRect(x, y, w, h);
    for (int j = 0; j < h; j++) {
      d->dest_start = d->dest = row_;
      d->dest_limit = row_ + w;
      int res = uzlib_uncompress(d);
      if (res < 0 || d->dest != d->dest_limit) {
        sink.endRect();
        return E_INFLATE;
      }
      sink.row(row_, w);
    }
    sink.endRect();
  }
  return 0;
}
