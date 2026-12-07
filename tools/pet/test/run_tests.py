#!/usr/bin/env python3
"""Host tests for Mè's firmware code: build with g++ and compare against the asset builder.
Usage: python3 tools/pet/test/run_tests.py  (from the repo root, after build_assets.py)"""
import hashlib
import json
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[3]
T = Path(__file__).resolve().parent
OUT = T.parent / ".out"
OUT.mkdir(exist_ok=True)
CXX = ["g++", "-std=c++17", "-O2", "-Wall", "-Wextra", "-Werror", "-I", str(ROOT / "lib/uzlib/src")]
UZ = []
for c in ("tinflate", "adler32", "crc32"):
    o = OUT / f"{c}.o"
    subprocess.run(["gcc", "-O2", "-c", "-I", str(ROOT / "lib/uzlib/src"), "-o", str(o),
                    str(ROOT / f"lib/uzlib/src/{c}.c")], check=True)
    UZ.append(str(o))
ok = True


def build(name, srcs):
    exe = OUT / name
    cmd = CXX + ["-o", str(exe)] + [str(s) for s in srcs] + UZ
    subprocess.run(cmd, check=True)
    return exe


# ---- decoder ----
exe = build("test_decoder", [T / "test_decoder.cpp", ROOT / "src/me/MeDecoder.cpp"])
exp = json.load(open(OUT / "expected.json"))
want = list(exp["rest"].values())
for c in exp["clips"].values():
    want += c["frames"]
for f in exp["fans"].values():
    want += f
p = subprocess.run([str(exe), str(ROOT / "data/me.pak")], capture_output=True, cwd=ROOT)
sys.stderr.write(p.stderr.decode())
SZ = 240 * 320 * 2
got = [hashlib.sha1(p.stdout[i:i + SZ]).hexdigest() for i in range(0, len(p.stdout), SZ)]
if p.returncode != 0 or got != want:
    bad = next((i for i, (a, b) in enumerate(zip(got, want)) if a != b), min(len(got), len(want)))
    print(f"DECODER FAIL rc={p.returncode} screens {len(got)}/{len(want)}, first mismatch at {bad}")
    ok = False
else:
    print(f"decoder OK: {len(got)} screens bit-exact")

# ---- sky window (MeSky): checks + contact sheet .out/sky.png for a visual check ----
exe = build("test_sky", [T / "test_sky.cpp", ROOT / "src/me/MeSky.cpp"])
p = subprocess.run([str(exe)], capture_output=True)
sys.stderr.write(p.stderr.decode())
if p.returncode != 0:
    print("sky FAIL")
    ok = False
else:
    (OUT / "sky.ppm").write_bytes(p.stdout)
    try:
        from PIL import Image
        Image.open(OUT / "sky.ppm").save(OUT / "sky.png")
    except ImportError:
        pass
    print(f"sky OK (contact sheet {OUT / 'sky.png'})")

# ---- sine without libm tables (MeTrig) and the lunar calendar that uses it ----
exe = build("test_trig", [T / "test_trig.cpp", ROOT / "src/LunarDate.cpp"])
p = subprocess.run([str(exe)], capture_output=True)
sys.stderr.write(p.stderr.decode())
if p.returncode != 0:
    print("trig FAIL")
    ok = False
else:
    print(p.stdout.decode().strip())

# ---- brain / env (if present) ----
for name, srcs in (("test_brain", ["test_brain.cpp", "../../../src/me/MeBrain.cpp", "../../../src/me/MeEnv.cpp",
                                  "../../../src/me/MeSound.cpp"]),):
    if not (T / srcs[0]).exists():
        continue
    exe = build(name, [T / s for s in srcs])
    p = subprocess.run([str(exe)], capture_output=True, text=True)
    print(p.stdout, end="")
    sys.stderr.write(p.stderr)
    if p.returncode != 0:
        print(f"{name} FAIL rc={p.returncode}")
        ok = False

sys.exit(0 if ok else 1)
