---
name: esp8266-flash
description: Build, flash and monitor this ESP8266 TFT clock project with the PlatformIO CLI (pio). Use when asked to compile, upload/nạp code, open serial monitor, or draw an image on the TFT.
---

# ESP8266 flash workflow (PlatformIO CLI)

Tooling: `pio` installed via `uv tool install platformio` (~/.local/bin/pio).

## Environments (platformio.ini)
- `nodemcuv2` (default) — clock + Mè firmware, `src/main.cpp` + `src/LunarDate.*` + `src/me/*`.
  Flash layout 4m3m (1 MB sketch, 3 MB LittleFS), CPU 160 MHz. Assets: `data/me.pak` (generated).
- `cat` — standalone demo in `src/cat_demo/`, pushes a 240x320 RGB565 image

## Commands
- Build: `pio run -e <env>`
- Find board: `pio device list` (CH340 = 1a86:7523, CP2102 = 10c4:ea60). Nothing in `lsusb` → cable is charge-only or bad port.
- Flash: `pio run -e <env> -t upload --upload-port /dev/ttyUSB0`
- Filesystem (Mè assets + alarms/location): `pio run -t uploadfs` BEFORE `upload` on a fresh board
  (~4 min at 115200). Rebuild assets: `python3 tools/pet/build_assets.py`; test: `python3 tools/pet/test/run_tests.py`.
  `me.pak` version must equal `ME_ASSET_VERSION` in `src/me/MeAssets.h`, else firmware runs clock-only.
- On this machine serial needs `sg dialout -c "<cmd>"` (group not active in the login session yet).
- Board resets/re-enumerates when run through the USB hub; plug directly into the PC.
- Serial test commands: `me stat`, `me play <clip>`, `me fan 0-3|auto`, `me model 0-3|auto`, `btn`, `sys` (resource stats; also printed every 10 min as `[sys] periodic`, reset reason at boot).
- Serial log (non-interactive): `timeout 10 pio device monitor -b 115200 -p /dev/ttyUSB0 --quiet`
- Permission denied on /dev/ttyUSB0 → user must run `sudo usermod -aG dialout $USER` then re-login (or `sudo chmod a+rw /dev/ttyUSB0` for the session).

## Drawing images on the TFT
`tools/gen_cat.py` is the pattern: render with PIL at 4x supersampling, downscale to 240x320,
convert to RGB565, write a PROGMEM `uint16_t[]` header; firmware calls
`tft.setRotation(2); tft.setSwapBytes(true); tft.pushImage(0,0,W,H,arr);`.
Preview PNG: `python3 tools/gen_cat.py preview.png`.
Display: ST7789 240x320, BGR order, inversion on, CS=GPIO16 — config lives in build_flags; don't edit TFT_eSPI User_Setup.
