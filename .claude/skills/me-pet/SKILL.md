---
name: me-pet
description: Work on Mè, the autonomous virtual cat (and her room fan) on this ESP8266 TFT clock — add/edit clips, poses, fan models or behaviours, rebuild the asset pack, test, flash and verify on the device. Use for anything about Mè / con mèo / quạt của Mè / me.pak / tools/pet / src/me.
---

# Mè — virtual cat on the ESP8266 clock

Mè is a dark-grey British Shorthair who lives in Đồng Nai (hot, humid). She runs her own daily
routine and loves fans: a fan in the top band switches on by heat index and blows on her.
She is made for a 5-year-old — charm and reliability matter more than features.
Spec: `docs/me_autonomous_cat_spec.md`. Resource audit + measured numbers:
`docs/me_esp8266_resource_audit_checklist.md`. Flashing basics: skill `esp8266-flash`.

## Owner decisions (do not change without asking)
- Mè is the default screen. Button (`onTap`/`onSleepHold` in `main.cpp`): 3 taps = litter box (`act litter`, serial `btn3`); 1 tap = Mè reacts
  (rotates through `ROT[]`: call, walk, pet, leap, jump, play, cross, hop, butterfly, pounce, peek, bow, zoom; asleep → ear twitch via `MePet::twitch`, stays asleep); 2 taps = clock 20 s;
  hold 2 s (mew cue) then release = sleep ⇄ wake; hold 10 s = Wi-Fi reset; alarm ringing → press stops
  it; screen dark → press only lights it 30 s. Serial: `btn`, `btn2`, `btnhold`. Alarms use the old screen.
- Backlight on D6/GPIO12 PWM: 06–18h 100 %, 18–22h 50 %, 22–06h 10 %; clock/alarm always 100 %.
- SPI 20 MHz (owner approved 2026-12-08, was 10 MHz; soaked 10 min, no errors). CPU 160 MHz (measured need: big frames 138→93 ms).
- Weather over plain HTTP (BearSSL needs ~25 KB heap → crashed the Wi-Fi SDK).

## Owner control (web) and voice
- `/me` page (`src/me/MeWeb.h`, PROGMEM) → `/api/me` routes in `main.cpp` → `MePet::act/request/
  setFanMode/setFanModel/playSound/settings()`. `request()` interrupts the current clip, walks via
  `MeBrain::stepToward()` (transition clips), then plays; `MeWorld.holdPose` keeps the pose for a while.
- Settings `/me.json` (atomic tmp+rename): backlight day/evening/night/sleep, sleepDim, nightOff, sound,
  volume, quiet hours. Backlight policy is `MePet::backlightPct()`; main applies it on the Mè screen.
- Voice: `MeSound` (pure sequencer, host-tested) → `MeSoundOut` uses `startWaveform` on GPIO15 with duty
  as volume. `digitalWrite(15, …)` kills the waveform, so main only drives the buzzer LOW when
  `!me.soundBusy()`; alarms call `me.hide()` which stops the voice. Ticked from loop and from every
  decoded TFT row so glides stay smooth during 90 ms frames. Clip → sound cues: `MePet::clipSound()`.
- Heap (2026-12-08): ~32.9 KB free idle. Keep string literals and tables out of DRAM: `F()`/`PSTR`/`printf_P`,
  `PROGMEM` + `memcpy_P` (clip table: `meClip(c)`), no libm sin/cos (use `MeTrig.h`). Check with a
  linker map (`PLATFORMIO_BUILD_FLAGS="-Wl,-Map,..."`).

## Where things are
| Part | Files |
|---|---|
| Parametric cat renderer (PIL, 4× supersample) | `tools/pet/catmodel.py` |
| Poses (`REST` = SIT, LOAF, CURL, CURL_R, STAND; `v(base, **kw)` variants; side view `SIDE*`, `side_gait`) | `tools/pet/poses.py` |
| Clips: `clip(name, start, end, group, steps, fan="")`, steps `to()`, `hold()`, `loop(steps, n)` | `tools/pet/clips.py` |
| Fan models Wall / Ceiling / Desk / Box, speed table, key colours | `tools/pet/fans.py` |
| Builder → `data/me.pak` + `src/me/MeAssets.h` | `tools/pet/build_assets.py` |
| Decoder (pure C++, host-tested) | `src/me/MeDecoder.*` (uzlib in `lib/uzlib`) |
| Heat index + fan speed controller | `src/me/MeEnv.*` |
| Behaviour (phases, weights, meals, cooldowns) | `src/me/MeBrain.*` |
| Arduino glue: TFT, LittleFS, fan animation, serial cmds, owner control, settings | `src/me/MePet.*` |
| Voice (buzzer sequences) | `src/me/MeSound.*` |
| Web page | `src/me/MeWeb.h` |
| Integration (screens, button, NTP, sensors, backlight) | `src/main.cpp` |
| Host tests | `tools/pet/test/` (`run_tests.py`, `test_decoder.cpp`, `test_brain.cpp`) |

Screen: 240×320. Fan band = rows `0..ME_FAN_BAND_H-1` (92); cat area below it. Cat clips must never
touch the band (builder asserts it).

## Formats (invariants the builder asserts)
- `me.pak`: `"MEPK"` + 16-char version + u32 payload length (24 B header), then blobs at offsets
  listed in `MeAssets.h`. Firmware refuses a pak whose version ≠ `ME_ASSET_VERSION` → clock-only.
- Palette: every picture is rendered by day AND by night (`catmodel.render(night=True)`, fans matted
  out of the wall by `fans.render_pair`); the palette is a joint (day, night) 6-D median cut + Lloyd:
  128 cat + 38 fan + 21 frozen wall-gradient steps + 18 exact `fans.KEY_COLORS` (rest unused). Blobs
  `pal` (day) and `paln` (night): the firmware blends them (`MePet::applyLight`, 8 steps at dawn/dusk,
  full redraw between clips). Night look = `WALL_NIGHT`, `NIGHT_TINT`, `GRASS_TINT` in catmodel.py.
  Shapes must be identical by day and night, or the palette pairing breaks. More cat colours = bigger
  files (index noise in the fur): 128 measured best (2026-12-07).
- Sky window: `fans.<Model>.window` rect (builder asserts plain wall in every fan state) →
  `ME_FAN_WINDOW`; drawn by the firmware with `MeSky` (pure C++, host-tested, contact sheet
  `tools/pet/.out/sky.png`): sun on an arc by the hour, drifting cloud, dusk colours, real moon phase,
  twinkling stars. ESP8266 has no FPU: float work only inside feature boxes (night 34 ms / 2 s,
  day 89 ms / 30 s). Serial `me sky HH:MM|auto` previews any hour.
- MEC2 clip: 16 B header; frame = `u16 ms | u16 nrects | u32 zbytes` + rects + raw deflate (wbits 12).
  Loop record: `nrects=0xFFFF`, `ms`=repeat count, u32 = offset of an earlier frame. A loop body must
  end at its start pose; no nesting; no `hold` right after a loop.
- MEF1 fan: 48 B header; frame 0 = full band, 1–4 = speed indicator 0–3, then head frames
  `5 + a*sum(nph) + sum(nph[:s]) + p`. Indicator and head rects must be disjoint.
- Sprite frames (moving clips): `u16 ms | 0xFFFD | u32 bank offset (bit 31 = mirror) | i16 dx | i16 dy`.
  The `sprites` blob stores each whole-cat pose once in its own tight rect (`u16 0 | 0xFFFE | u32 z |
  i16 0 | i16 0 | u16 x,y,w,h | z`). Wall-key pixels (`== wall[src y]`) become the room (blob `scene`:
  320 wall indices + grass tuft rect). The decoder paints bbox(this sprite, box the previous sprite
  frame drew), room outside the sprite; after any non-sprite frame the previous box = whole cat area.
  Builder asserts: after a sprite frame, screen == room outside the sprite's box.
- Side view: pose key `side` (+1 facing right, -1 left). Left-facing sprites are stored as the
  right-facing pose and drawn mirrored (no extra flash). Side poses must fit inside the 240-wide
  model canvas at dx 0 (the builder renders the source at dx 0; anything past x 240 is lost).
- Clips in `clips.py`: `sprite_run([(pose, dx, dy, ms), ...])` (must end at dx, dy = 0); helpers
  `walk()`, `pace()`, `hops()` (off-screen waypoints |dx| >= 240 = leave and re-enter). No sprites in loops.
- Groups: `IDLE OBSERVE GROOM PLAY EAT REST SLEEPY SLEEP WAKE RARE BREEZE FAN`; `fan` side
  (`L R D C`) is required exactly for BREEZE/FAN clips.

## Budgets (measured 2026-11-29 — re-measure after changes)
- LittleFS 3048 KB; builder limit `FS_BUDGET = FS - 96 KB` = 2952 KB; estimate now 2864 KB → **88 KB
  headroom** (2026-12-07, joint palette). New poses cost ~10 KB each in the sprite bank; sprite clip frames only 12 B. Prefer reusing
  poses (mirror, dx/dy) and `loop()`; drop something before adding art.
- Free heap while running ~32.9 KB (min 28.9 KB with a sprite clip's scene loaded). Never add TLS or big buffers
  without `sys` measurements. Cont stack: 1.4 KB free at worst.
- Frame cost (2026-12-08, `TftSink` streams the SPI FIFO while the decoder inflates, ~15 % above the
  10 MHz SPI minimum): small dirty-rect 5–7 ms; whole-cat pose change ~66 ms; full Mè redraw ~207 ms;
  fan frame ~19 ms; side walk ~75 ms/frame (stand_walk 5644 ms vs plan 5640). Anything drawn through
  the decoder must keep calling `sink.pump()` (see `MeDecoder::inflateRow`) or the overlap is lost.
- No blocking calls mid-clip: NTP / weather already wait for `!me.busy()`. Any new network or
  filesystem work must do the same.

## Workflow for a change
1. Edit `tools/pet/*.py` (looks) or `src/me/*` (behaviour).
2. `python3 tools/pet/build_assets.py --preview <scratch dir>` — look at the GIFs/PNGs (Read them);
   the builder asserts formats/budget and regenerates `MeAssets.h` + `tools/pet/.out/expected.json`.
3. `python3 tools/pet/test/run_tests.py` — decoder bit-exact vs Python, ASan build, 7-day brain
   simulation (every clip reachable, meals once/day, asleep at night, no fan flapping). Must pass.
4. `pio run -e nodemcuv2`; if assets changed: `sg dialout -c "pio run -e nodemcuv2 -t uploadfs"`
   (~4 min) **before** `-t upload`.
5. Verify on the device over serial (`mon.py`-style script or `pio device monitor`):
   `[me] <clip> N fr X ms (plan Y)` ≈ plan, `heap` steady, no `Exception`/unexpected `[sys] boot`.
   Use `me play <clip>`, `me fan 0-3|auto`, `me model 0-3|auto`, `me stat`, `btn`, `sys`.
6. Report measured numbers. I cannot see the TFT — ask the owner to eyeball new art/animation.

## Adding things
- **New clip**: add to `CLIPS` in `clips.py` (start/end must be REST poses connected in the pose
  graph STAND↔SIT↔LOAF↔CURL/CURL_R); give it a group; brain weights per group/phase live in
  `MeBrain::weight()` — add a rule only if the group logic doesn't cover it. Rebuild + tests.
- **New fan model**: class in `fans.py` with `side`, `period`/`table`, `states()`; add to `MODELS`.
  Model of the day = `dayOfYear % ME_FAN_COUNT`. Key colours go in `KEY_COLORS` so they stay exact.
- **Fan thresholds**: `MeEnv` (heat-index 29/33/38 °C, 1 °C hysteresis, EMA α 0.2 tuned for the 3 s
  DHT read cadence, 60 s minimum dwell, stale > 10 min → off). Changing read cadence → retune α.

## Gotchas
- Serial needs `sg dialout -c "..."`; plug the board straight into the PC (hub drops it).
- Power-on boot loop `boot mode:(2,7)` = D4/DHT low at boot → needs 10 kΩ pull-up D4→3V3.
- `NTPClient::update()` blocks 1 s per lost packet; use `ntpTry()`/`maintainNtp()` in `main.cpp`.
- `data/location.json` / `data/alarms.json` are personal and gitignored; `uploadfs` writes whatever
  is in `data/`, so keep local copies or the device falls back to the default city / no alarms.
- The repo is public: never commit personal data.

## Tập viết (writing mode, SCREEN_WRITE)
Rust workspace `crates/vnch-writing` (no_std core) + `tools/desktop-sim` (web/PNG simulator) + `tools/asset-builder`
(`emit-vnch` / `emit-web` / `emit-golden` / `check`). Rust cannot run on the ESP8266, so `src/write/VnchCore.*` is a
C++ port (compose, animator, layout, session, scheduler) checked bit-for-bit against `tools/write/golden.txt`
(`python3 tools/write/run_tests.py`; regenerate with `cargo run -p asset-builder -- emit-golden`; `cargo test` fails if
VnchData.h / WriteWeb.h / golden.txt are stale). `src/write/WriteEngine.*` = TFT drawing + session + `/write`,
`/api/write/*` (identical to the sim; compare with a request-by-request diff), persistence `/write_cfg.json`,
`/write_prog.json`. Page: `web/write.html` → `WriteWeb.h`. Icon: `tools/write/make_icon.py`.
- Button in SCREEN_WRITE: 1 tap +1 fish, 2 taps next lesson, hold 2 s back to Mè. Celebrate/break switch to Mè (`me.act`);
  Mè "wake" (stretch) on breaks; after 15 min of writing Mè yawns and the session stops. Backlight ≥ 80 %, 70 % at 18–21h.
- Alarm option "Học cùng Mè" (`study` in alarms.json): Mè trill + bow, Tập viết starts 9 s later, no buzzer.
- Serial: `wr` (draw timings, cue counts), `wr tired` (pretend 15 min). mDNS `http://me.local/write`.
- Measured: full redraw 75–110 ms, pen tick 0.25 ms avg (30 ms cadence), idle heap ~29 KB, writing heap min ~28 KB,
  flash 617.6 KB (mDNS alone is +23 KB), static RAM 45.4 KB.
- Gotcha: a POST body > ~3 KB makes ESP8266WebServer hold ~7 KB of heap until the next request (all routes, pre-existing).
- Gotcha: `pkill -f <name>` in a Bash command kills the calling shell if the command line contains the name.
- Tập viết look (device + sim, keep in step): slanted ink is thin (r-1) going up and thick (r) going down when `penR` = 2;
  stage 3-4 lessons draw light ghost connectors between letters of a word (`drawLigatures`); words cá gà nhà lá nơ mè show a
  24×24 icon in the footer (`tools/write/make_icons.py` → `src/write/WriteIcons.h`, 432 B).
- Litter box (group LITTER, clip `sit_litter`, owner act `litter`, web button, 3 taps): the box is a `litter` pose param drawn
  in the bowl's and kibble's colours on purpose (a new colour shifted the palette and grew every other clip by ~190 KB).
  Between frames only paws/eyes/ears change: a whole-cat frame costs ~10 KB, this clip 16 KB. Brain: ≤4 visits/day,
  ≥150 min apart, likelier within 40 min after a meal (MeBrain::LITTER_*); host-tested.
