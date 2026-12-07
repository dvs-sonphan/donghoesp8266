#!/usr/bin/env python3
"""Host test of the C++ writing core against Rust-generated golden vectors.
Usage (repo root): python3 tools/write/run_tests.py"""
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
OUT = Path(__file__).resolve().parent / ".out"
OUT.mkdir(exist_ok=True)
exe = OUT / "test_core"
subprocess.run(["g++", "-std=c++17", "-O1", "-g", "-fsanitize=address,undefined", "-Wall", "-Wextra", "-Werror",
                "-o", str(exe), str(ROOT / "tools/write/test_core.cpp"), str(ROOT / "src/write/VnchCore.cpp")], check=True)
p = subprocess.run([str(exe), str(ROOT / "tools/write/golden.txt")])
sys.exit(p.returncode)
