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
  lastReset_ = true;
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
    if (nr == SPRITE_REF) {
      uint8_t e[4];
      if (cur_ + 12 > clipLen_ || !readAt(clipOff_ + cur_ + 8, e, 4)) return E_IO;
      bool mirror = z & 0x80000000UL;  // drawn flipped left-right within its rect
      z &= 0x7FFFFFFFUL;
      if (z + 20 > bankLen_) return E_FORMAT;
      cur_ += 12;
      return drawSprite(bankOff_ + z, ms, (int16_t)rd16(e), (int16_t)rd16(e + 2), mirror, sink);
    }
    uint32_t next = 0;
    lastReset_ = true;  // a plain frame: the next sprite frame erases the whole cat area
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
  if (nr == SPRITE_REF) return 12;
  if (nr > MAX_RECTS) return E_FORMAT;
  return 8 + 8 * (int32_t)nr + (int32_t)rd32(h + 4);
}

int MeDecoder::drawRecord(uint32_t off, MeSink& sink, uint32_t* next) {
  uint8_t h[8];
  if (!readAt(off, h, 8)) return E_IO;
  uint16_t ms = rd16(h), nr = rd16(h + 2);
  uint32_t z = rd32(h + 4);
  if (nr > MAX_RECTS) return E_FORMAT;  // loop / sprite records only inside clips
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

void MeDecoder::inflateInit(uint32_t zoff, uint32_t zbytes) {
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
}

int MeDecoder::drawSprite(uint32_t off, int ms, int dx, int dy, bool mirror, MeSink& sink) {
  uint8_t h[20];
  if (!scene_ || !scene_->bgRow) return E_FORMAT;
  if (!readAt(off, h, 20) || rd16(h + 2) != SPRITE) return E_FORMAT;
  uint32_t z = rd32(h + 4);
  int x = rd16(h + 12), y = rd16(h + 14), w = rd16(h + 16), hh = rd16(h + 18);
  if (w == 0 || hh == 0 || x + w > MAX_W || y + hh > MAX_H) return E_FORMAT;
  const int minY = scene_->minY;
  // this sprite's box on screen, clipped to the screen columns and to rows [minY, MAX_H)
  int sx = x + dx, sy = y + dy;
  int cx0 = sx < 0 ? 0 : sx, cy0 = sy < minY ? minY : sy;
  int cx1 = sx + w > MAX_W ? MAX_W : sx + w, cy1 = sy + hh > MAX_H ? MAX_H : sy + hh;
  bool cur = cx1 > cx0 && cy1 > cy0;
  // the box the previous sprite frame drew (after any other frame: the whole cat area)
  if (lastReset_) lx0_ = 0, ly0_ = minY, lx1_ = MAX_W, ly1_ = MAX_H;
  bool prev = lx1_ > lx0_ && ly1_ > ly0_;
  int dx0 = MAX_W, dy0 = MAX_H, dx1 = 0, dy1 = 0;  // paint the union of both
  if (cur) dx0 = cx0, dy0 = cy0, dx1 = cx1, dy1 = cy1;
  if (prev) {
    if (lx0_ < dx0) dx0 = lx0_;
    if (ly0_ < dy0) dy0 = ly0_;
    if (lx1_ > dx1) dx1 = lx1_;
    if (ly1_ > dy1) dy1 = ly1_;
  }
  lastReset_ = false;
  lx0_ = cx0, ly0_ = cy0, lx1_ = cur ? cx1 : cx0, ly1_ = cur ? cy1 : cy0;
  if (!cur && !prev) return ms ? ms : 1;
  if (cur) inflateInit(off + 20, z);
  int next = 0;  // next source row to inflate
  const uint8_t* bush = scene_->bush;
  int bx = scene_->bx, by = scene_->by, bw = scene_->bw, bh = scene_->bh;
  sink.beginRect(dx0, dy0, dx1 - dx0, dy1 - dy0);
  for (int ty = dy0; ty < dy1; ty++) {
    // the room on this row: wall colour, or the grass tuft inside its rect
    uint8_t bg = scene_->bgRow[ty];
    const uint8_t* br = (bush && ty >= by && ty < by + bh) ? bush + (ty - by) * bw : nullptr;
    for (int tx = dx0; tx < dx1; tx++) out_[tx - dx0] = (br && tx >= bx && tx < bx + bw) ? br[tx - bx] : bg;
    if (cur && ty >= cy0 && ty < cy1) {
      int sj = ty - sy;
      while (next <= sj) {  // rows above the clip are inflated and dropped
        if (!inflateRow(row_, w, sink)) {
          sink.endRect();
          lastReset_ = true;
          return E_INFLATE;
        }
        next++;
      }
      uint8_t wall = scene_->bgRow[sj + y];  // key colour of this source row
      uint8_t* o = out_ + (cx0 - dx0);
      for (int tx = cx0; tx < cx1; tx++, o++) {
        int i = tx - sx;
        uint8_t px = row_[mirror ? w - 1 - i : i];
        if (px != wall) *o = px;
      }
    }
    sink.row(out_, dx1 - dx0);
  }
  sink.endRect();
  return ms ? ms : 1;
}

bool MeDecoder::inflateRow(uint8_t* dst, int n, MeSink& sink) {
  TINF_DATA* d = &ctx_.d;
  d->dest_start = d->dest = dst;
  for (int done = 0; done < n;) {
    int k = n - done < PUMP_BYTES ? n - done : PUMP_BYTES;
    d->dest_limit = dst + done + k;
    int res = uzlib_uncompress(d);
    if (res < 0 || d->dest != d->dest_limit) return false;
    done += k;
    sink.pump();
  }
  return true;
}

int MeDecoder::inflateRects(uint32_t zoff, uint32_t zbytes, const uint16_t* rects, int nr, MeSink& sink) {
  inflateInit(zoff, zbytes);
  for (int i = 0; i < nr; i++) {
    int x = rects[4 * i], y = rects[4 * i + 1], w = rects[4 * i + 2], h = rects[4 * i + 3];
    sink.beginRect(x, y, w, h);
    for (int j = 0; j < h; j++) {
      if (!inflateRow(row_, w, sink)) {
        sink.endRect();
        return E_INFLATE;
      }
      sink.row(row_, w);
    }
    sink.endRect();
  }
  return 0;
}
