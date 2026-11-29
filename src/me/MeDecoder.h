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
};

class MeDecoder {
 public:
  static const int MAX_RECTS = 48;
  static const int MAX_W = 240;
  static const int MAX_H = 320;
  static const uint16_t LOOP = 0xFFFF;

  void begin(MeSource* src);

  // ---- clips (MEC2) ----
  // Open the clip stored at [off, off+len). Returns false on a bad header.
  bool openClip(uint32_t off, uint32_t len);
  // Draw the next frame. Returns its duration in ms (>= 1), 0 at the end of
  // the clip, or a negative error code.
  int nextFrame(MeSink& sink);
  bool clipOpen() const { return clipLen_ != 0; }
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

  MeSource* src_ = nullptr;
  Ctx ctx_;
  uint8_t dict_[1 << 12];  // deflate window (ME_WBITS = 12)
  uint8_t in_[256];
  uint32_t inPos_ = 0, inLeft_ = 0;
  uint8_t row_[MAX_W];
  uint16_t rects_[MAX_RECTS * 4];

  uint32_t clipOff_ = 0, clipLen_ = 0, cur_ = 0;
  int32_t loopLeft_ = -1;  // -1: no loop record active
};
