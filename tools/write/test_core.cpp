// Host test: the C++ port (src/write/VnchCore.cpp) must reproduce tools/write/golden.txt (made by Rust).
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <string>
#include "../../src/write/VnchCore.h"
using namespace vnch;

static const char* errName(Err e) {
  return e == E_UNSUPPORTED ? "unsupported" : e == E_BADMARK ? "badmark" : e == E_TOOLONG ? "toolong" : "empty";
}

static void sessionScenario(uint32_t seed, unsigned& evs, unsigned& hash) {
  uint32_t r = seed * 2654435761u + 12345u;
  auto rnd = [&](uint32_t m) { r = r * 1664525u + 1013904223u; return (r >> 8) % m; };
  uint32_t now = seed % 2 == 1 ? 0xFFFFF000u : 1000u;
  Session s;
  uint32_t h = 2166136261u;
  evs = 0;
  auto mix = [&](uint32_t v) { for (int b = 0; b < 4; b++) h = (h ^ ((v >> (8 * b)) & 0xFF)) * 16777619u; };
  for (int i = 0; i < 3000; i++) {
    uint32_t a1 = rnd(10) == 0 ? rnd(400000) : rnd(2500);
    now += a1;
    Event ev;
    switch (rnd(24)) {
      case 0: ev = s.reward(now); break;
      case 1: s.start(now); break;
      case 2: s.resume(now); break;
      case 3: s.drawn(now); break;
      case 4: s.reveal(); break;
      case 5: ev = s.celebrate(now); break;
      case 6: ev = s.takeBreak(now); break;
      case 7: s.stop(); break;
      case 8: {
        Config c;
        c.goal = (uint8_t)rnd(12);
        c.pomoMin = (uint8_t)rnd(40);
        c.breakMin = (uint8_t)rnd(8);
        c.memory = rnd(2) == 1;
        c.memoryMs = rnd(40000);
        c.celebrateMs = rnd(40000);
        s.setConfig(c);
        break;
      }
      default: ev = s.tick(now); break;
    }
    if (ev.type != EV_NONE) evs++;
    uint32_t rem;
    mix(ev.type);
    mix(ev.arg);
    mix(s.phase);
    mix(s.fish);
    mix(s.hidden);
    mix(s.remainingMs(rem) ? rem : 0xFFFFFFFFu);
  }
  hash = h;
}

int main(int argc, char** argv) {
  FILE* f = fopen(argc > 1 ? argv[1] : "tools/write/golden.txt", "r");
  if (!f) { puts("cannot open golden"); return 2; }
  char buf[8192];
  int lines = 0, bad = 0;
  while (fgets(buf, sizeof buf, f)) {
    if (buf[0] == '#') continue;
    if (!strncmp(buf, "SESSION", 7)) {
      unsigned seed, wantEv, wantHash;
      if (sscanf(buf, "SESSION %u events %u hash %u", &seed, &wantEv, &wantHash) != 3) return 2;
      unsigned gotEv, gotHash;
      sessionScenario(seed, gotEv, gotHash);
      lines++;
      if (gotEv != wantEv || gotHash != wantHash) {
        bad++;
        printf("MISMATCH session %u: want %u/%u got %u/%u\n", seed, wantEv, wantHash, gotEv, gotHash);
      }
      continue;
    }
    size_t n = strlen(buf);
    while (n && (buf[n - 1] == '\n' || buf[n - 1] == '\r')) buf[--n] = 0;
    char hexs[512];
    int slant;
    int off = 0;
    if (sscanf(buf, "%511s %d %n", hexs, &slant, &off) != 2) { printf("bad line %s\n", buf); return 2; }
    std::string text;
    if (strcmp(hexs, "-") != 0)
      for (size_t i = 0; hexs[i] && hexs[i + 1]; i += 2) text += (char)strtol(std::string(hexs + i, 2).c_str(), nullptr, 16);
    Line line;
    Err e = compose(text.c_str(), line);
    std::string got;
    char t[128];
    if (e) {
      got = std::string("ERR ") + errName(e);
    } else {
      snprintf(t, sizeof t, "W %d L %d U %d N %d |", line.width, line.letters, line.hadUpper, line.len);
      got = t;
      for (int i = 0; i < line.len; i++) {
        snprintf(t, sizeof t, " %u,%d,%d,%d", glyphAt(line.items[i].glyph).code, line.items[i].x, line.items[i].y, line.items[i].letter);
        got += t;
      }
      Layout l = layoutOf(line, (uint8_t)slant);
      snprintf(t, sizeof t, " | %d %d %d %d %d |", l.ox, l.base, l.s, l.step16, l.penR);
      got += t;
      uint32_t h = 2166136261u, cnt = 0;
      auto mix = [&](int32_t v) { for (int b = 0; b < 4; b++) h = (h ^ ((uint32_t)(v >> (8 * b)) & 0xFF)) * 16777619u; };
      Animator a;
      a.begin(&line, (uint8_t)slant, l.step16);
      Pen p;
      while (a.next(p)) {
        cnt++;
        int x, y;
        if (p.type == Pen::DOWN) { l.px(p.x, p.y, x, y); mix(1); mix(x); mix(y); mix(p.item); mix(p.stroke); }
        else if (p.type == Pen::TO) { l.px(p.x, p.y, x, y); mix(2); mix(x); mix(y); }
        else mix(3);
      }
      snprintf(t, sizeof t, " %u %u", cnt, h);
      got += t;
    }
    lines++;
    if (got != buf + off) {
      if (++bad <= 5) printf("MISMATCH %s slant %d\n want: %s\n got : %s\n", hexs, slant, buf + off, got.c_str());
    }
  }
  printf("%d cases, %d mismatches\n", lines, bad);
  return bad ? 1 : 0;
}
