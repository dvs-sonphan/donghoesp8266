// Streaming decoder for Mè's assets (MEC2 clips, MEF1 fan frames) packed in /me.pak.
// Pure C++ (no Arduino): the host test in tools/pet/test_decoder.cpp runs the same code.
#pragma once
#include <stddef.h>
#include <stdint.h>

#include "uzlib.h"

// Byte source (LittleFS file on the device, a FILE* on the host).
class MeSource {
 public:
  virtual ~MeSource() {}
  virtual bool seek(uint32_t pos) = 0;
  virtual int read(uint8_t* buf, int n) = 0;  // bytes read, < n on EOF/error
};

// Pixel sink: receives palette indices one rect row at a time.
class MeSink {
 public:
  virtual ~MeSink() {}
  virtual void beginRect(int x, int y, int w, int h) = 0;
  virtual void row(const uint8_t* idx, int w) = 0;
  virtual void endRect() = 0;
  // Called often while a row is being inflated (every PUMP_BYTES output bytes): a sink that
  // streams to hardware feeds its FIFO here, so transfer and decoding overlap.
  virtual void pump() {}
};

// What lies behind Mè (for sprite frames): plain wall colour per screen row, plus the grass tuft.
struct MeScene {
  const uint8_t* bgRow = nullptr;  // 320 palette indices, the wall at row y
  const uint8_t* bush = nullptr;   // bw*bh indices of the scene inside the tuft rect
  uint16_t bx = 0, by = 0, bw = 0, bh = 0;
  uint16_t minY = 0;  // sprites never draw above this row (the fan band)
  uint8_t at(int x, int y) const {
    if (bush && x >= bx && x < bx + bw && y >= by && y < by + bh) return bush[(y - by) * bw + (x - bx)];
    return bgRow[y];
  }
};

class MeDecoder {
 public:
  static const int MAX_RECTS = 48;
  static const int MAX_W = 240;
  static const int MAX_H = 320;
  static const uint16_t LOOP = 0xFFFF;
  // Sprite record (in the sprite bank blob): one tight rect; drawn shifted by (dx, dy), its wall
  // pixels (== bgRow[source y]) replaced by the scene at the destination. The decoder paints the
  // bounding box of this sprite and of the box the previous sprite frame drew (the whole cat area
  // after any other frame), room outside the sprite, so the previous pose is erased.
  //   u16 0 | 0xFFFE | u32 zbytes | i16 0 | i16 0 | u16 x,y,w,h | zbytes
  static const uint16_t SPRITE = 0xFFFE;
  // Sprite frame in a clip: u16 ms | 0xFFFD | u32 offset in the sprite bank | i16 dx | i16 dy
  static const uint16_t SPRITE_REF = 0xFFFD;

  void begin(MeSource* src);

  // ---- clips (MEC2) ----
  // Open the clip stored at [off, off+len). Returns false on a bad header.
  bool openClip(uint32_t off, uint32_t len);
  // Draw the next frame. Returns its duration in ms (>= 1), 0 at the end of
  // the clip, or a negative error code.
  int nextFrame(MeSink& sink);
  bool clipOpen() const { return clipLen_ != 0; }
  // Needed by clips with sprite frames (else they fail with E_FORMAT). Pointer is kept.
  void setScene(const MeScene* sc) { scene_ = sc; }
  void setSpriteBank(uint32_t off, uint32_t len) { bankOff_ = off, bankLen_ = len; }
  void closeClip() { clipLen_ = 0; }

  // ---- single self-contained record (fan frames, rest images) ----
  // Draw the frame record at absolute offset `off`. Returns duration ms or < 0.
  // *next receives the offset of the following record.
  int drawRecord(uint32_t off, MeSink& sink, uint32_t* next = nullptr);
  // Size of the record at `off` without decoding it (for building offset tables). < 0 on error.
  int32_t recordSize(uint32_t off);

  bool readAt(uint32_t off, void* buf, int n);

  enum {
    E_IO = -1,
    E_FORMAT = -2,
    E_INFLATE = -3,
  };

 private:
  struct Ctx {
    TINF_DATA d;  // must be first: the read callback casts back to Ctx
    MeDecoder* self;
  };
  static int readCb(TINF_DATA* d);
  int inflateRects(uint32_t zoff, uint32_t zbytes, const uint16_t* rects, int nr, MeSink& sink);
  int drawSprite(uint32_t off, int ms, int dx, int dy, bool mirror, MeSink& sink);
  void inflateInit(uint32_t zoff, uint32_t zbytes);
  // Inflate exactly n bytes into dst, pumping the sink in between. false on a deflate error.
  bool inflateRow(uint8_t* dst, int n, MeSink& sink);
  static const int PUMP_BYTES = 32;

  MeSource* src_ = nullptr;
  Ctx ctx_;
  uint8_t dict_[1 << 12];  // deflate window (ME_WBITS = 12)
  uint8_t in_[256];
  uint32_t inPos_ = 0, inLeft_ = 0;
  uint8_t row_[MAX_W];
  uint8_t out_[MAX_W];
  const MeScene* scene_ = nullptr;
  uint32_t bankOff_ = 0, bankLen_ = 0;
  uint16_t rects_[MAX_RECTS * 4];

  uint32_t clipOff_ = 0, clipLen_ = 0, cur_ = 0;
  bool lastReset_ = true;            // previous frame was not a sprite frame
  int16_t lx0_ = 0, ly0_ = 0, lx1_ = 0, ly1_ = 0;  // screen box the last sprite frame drew
  int32_t loopLeft_ = -1;  // -1: no loop record active
};
