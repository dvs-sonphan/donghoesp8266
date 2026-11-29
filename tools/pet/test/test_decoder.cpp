// Host test: decode every asset in data/me.pak with the firmware decoder and write
// the RGB565-LE screens to stdout; run_tests.py hashes them against expected.json.
// Order: rest screens (POSE order), then each clip's frames, then each fan's frames.
#include <stdio.h>
#include <string.h>
#include <vector>

#include "../../../src/me/MeAssets.h"
#include "../../../src/me/MeDecoder.h"

class FileSource : public MeSource {
 public:
  FILE* f;
  explicit FileSource(FILE* f) : f(f) {}
  bool seek(uint32_t pos) override { return fseek(f, pos, SEEK_SET) == 0; }
  int read(uint8_t* buf, int n) override { return (int)fread(buf, 1, n, f); }
};

struct Screen : public MeSink {
  uint8_t px[320][240];
  int x, y, w, h, r;
  void clear() { memset(px, 0, sizeof(px)); }
  void beginRect(int x_, int y_, int w_, int h_) override { x = x_; y = y_; w = w_; h = h_; r = 0; }
  void row(const uint8_t* idx, int n) override {
    if (n != w || r >= h) { fprintf(stderr, "bad row\n"); exit(2); }
    memcpy(&px[y + r][x], idx, n);
    r++;
  }
  void endRect() override {}
};

static uint16_t pal[256];
static void emit(const Screen& s) {
  static uint8_t out[320 * 240 * 2];
  for (int i = 0; i < 320 * 240; i++) {
    uint16_t c = pal[((const uint8_t*)s.px)[i]];
    out[2 * i] = c & 0xFF;
    out[2 * i + 1] = c >> 8;
  }
  fwrite(out, 1, sizeof(out), stdout);
}

int main(int argc, char** argv) {
  FILE* f = fopen(argc > 1 ? argv[1] : "data/me.pak", "rb");
  if (!f) { perror("pak"); return 1; }
  FileSource src(f);
  static MeDecoder dec;
  dec.begin(&src);
  char hdr[ME_PAK_HEADER];
  if (!dec.readAt(0, hdr, ME_PAK_HEADER) || memcmp(hdr, "MEPK", 4) || memcmp(hdr + 4, ME_ASSET_VERSION, 16)) {
    fprintf(stderr, "pak header/version mismatch\n");
    return 1;
  }
  fseek(f, 0, SEEK_END);
  if (ftell(f) != ME_PAK_SIZE) { fprintf(stderr, "pak size mismatch\n"); return 1; }
  uint8_t pb[512];
  if (ME_PAL_BLOB.len != 512 || !dec.readAt(ME_PAL_BLOB.off, pb, 512)) return 1;
  for (int i = 0; i < 256; i++) pal[i] = pb[2 * i] | (pb[2 * i + 1] << 8);

  static uint8_t sceneBuf[320 + ME_BUSH_W * ME_BUSH_H];
  if (ME_SCENE_BLOB.len != 320 + ME_BUSH_W * ME_BUSH_H || !dec.readAt(ME_SCENE_BLOB.off, sceneBuf, ME_SCENE_BLOB.len)) {
    fprintf(stderr, "scene blob\n");
    return 1;
  }
  static MeScene scene;
  scene.bgRow = sceneBuf;
  scene.bush = sceneBuf + 320;
  scene.bx = ME_BUSH_X, scene.by = ME_BUSH_Y, scene.bw = ME_BUSH_W, scene.bh = ME_BUSH_H;
  scene.minY = ME_FAN_BAND_H;
  dec.setScene(&scene);
  dec.setSpriteBank(ME_SPRITES_BLOB.off, ME_SPRITES_BLOB.len);

  static Screen rest[POSE_COUNT], s;
  long frames = 0;
  for (int p = 0; p < POSE_COUNT; p++) {
    rest[p].clear();
    if (!dec.openClip(ME_REST_BLOB[p].off, ME_REST_BLOB[p].len) || dec.nextFrame(rest[p]) <= 0 ||
        dec.nextFrame(rest[p]) != 0) {
      fprintf(stderr, "rest %d failed\n", p);
      return 1;
    }
    emit(rest[p]);
    frames++;
  }
  for (int c = 0; c < ME_CLIP_COUNT; c++) {
    const MeClipInfo& ci = ME_CLIPS[c];
    s = rest[ci.start];
    if (!dec.openClip(ci.blob.off, ci.blob.len)) { fprintf(stderr, "open %s\n", ci.name); return 1; }
    uint32_t total = 0;
    int ms;
    while ((ms = dec.nextFrame(s)) > 0) {
      total += ms;
      emit(s);
      frames++;
    }
    if (ms < 0) { fprintf(stderr, "%s: error %d\n", ci.name, ms); return 1; }
    if (total != ci.durationMs) { fprintf(stderr, "%s: duration %u != %u\n", ci.name, total, ci.durationMs); return 1; }
    if (memcmp(s.px, rest[ci.end].px, sizeof(s.px))) { fprintf(stderr, "%s: end != rest\n", ci.name); return 1; }
  }
  for (int m = 0; m < ME_FAN_COUNT; m++) {
    uint8_t h[48];
    if (!dec.readAt(ME_FAN_BLOB[m].off, h, 48) || memcmp(h, "MEF1", 4)) { fprintf(stderr, "fan hdr\n"); return 1; }
    int n = h[4] | (h[5] << 8);
    uint32_t off = ME_FAN_BLOB[m].off + 48;
    s.clear();
    for (int i = 0; i < n; i++) {
      int32_t sz = dec.recordSize(off);
      uint32_t next;
      if (sz <= 0 || dec.drawRecord(off, s, &next) <= 0 || next != off + (uint32_t)sz) {
        fprintf(stderr, "fan %d frame %d failed\n", m, i);
        return 1;
      }
      off = next;
      emit(s);
      frames++;
    }
    if (off != ME_FAN_BLOB[m].off + ME_FAN_BLOB[m].len) { fprintf(stderr, "fan %d trailing\n", m); return 1; }
  }
  fprintf(stderr, "decoded %ld screens\n", frames);
  return 0;
}
