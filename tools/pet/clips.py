"""Animation clips for Mè.

A clip starts at a rest pose and ends at a rest pose (possibly another one).
Steps:
  ("to", pose, frames, ms)  tween from the current pose to `pose` over `frames`
                            frames, `ms` per frame (ease in-out); the last
                            frame is exactly `pose`
  ("hold", ms)              keep the current frame `ms` longer
  ("loop", [steps], times)  play the steps `times` times; stored once in the file
                            (MEC2 loop record), so they must end where they began
Groups drive the behaviour engine (must match MeGroup in firmware).
"""
import math

from catmodel import lerp_pose
from poses import *  # noqa: F401,F403
from poses import REST, mirror, v

GROUPS = ["IDLE", "OBSERVE", "GROOM", "PLAY", "EAT", "REST", "SLEEPY", "SLEEP", "WAKE", "RARE", "BREEZE", "FAN"]
# fan side a clip is made for: "L" fan on the left (wind blows to the right), "R" fan on the right,
# "D" ceiling fan (wind from above), "C" fan straight up (watching only), "" not fan related
FAN_SIDES = ["", "L", "R", "D", "C"]


def clip(name, start, end, group, steps, fan=""):
    assert len(name) <= 20, name
    assert group in GROUPS, group
    assert fan in FAN_SIDES, fan
    assert (group in ("BREEZE", "FAN")) == (fan != ""), name
    return dict(name=name, start=start, end=end, group=group, steps=steps, fan=fan)


def to(p, frames=1, ms=70):
    return ("to", p, frames, ms)


def hold(ms):
    return ("hold", ms)


def ease(t):
    return 0.5 - 0.5 * math.cos(math.pi * t)


def loop(steps, times):
    return ("loop", steps, times)


def expand(c, unroll=True):
    """Return [(pose, duration_ms), ...] for a clip.
    unroll=False returns (frames, loops) with each loop body once and
    loops = [(first_frame, end_frame, times)]."""
    out, loops = [], []
    cur = REST[c["start"]]
    prev_loop = False

    def run(steps, cur):
        nonlocal prev_loop
        for st in steps:
            if st[0] == "loop":
                assert not loops or loops[-1][1] <= len(out), "nested loop"
                s0, start_pose = len(out), cur
                assert s0 > 0, "loop must not be the first step"
                cur = run(st[1], cur)
                assert cur == start_pose, f"{c['name']}: loop body must end where it began"
                loops.append((s0, len(out), st[2]))
                prev_loop = True
                continue
            if st[0] == "hold":
                assert not prev_loop, f"{c['name']}: hold right after a loop"
                if out:
                    out[-1] = (out[-1][0], out[-1][1] + st[1])
                else:
                    out.append((cur, st[1]))
                continue
            prev_loop = False
            _, target, n, ms = st
            for i in range(1, n + 1):
                out.append((lerp_pose(cur, target, ease(i / n)), ms))
            cur = target
        return cur

    run(c["steps"], cur)
    assert out, c["name"]
    if not unroll:
        return out, loops
    full, pos = [], 0
    for s0, s1, times in loops:
        full += out[pos:s1] + out[s0:s1] * (times - 1)
        pos = s1
    return full + out[pos:]


def blink(base, half, closed):
    return [to(half, 1, 50), to(closed, 1, 110), to(half, 1, 50), to(base, 1, 60)]


def wag(tailfn, base, cycles=2, n=3, ms=70):
    s = []
    for _ in range(cycles):
        s += [to(tailfn(1), n, ms), to(tailfn(-1), 2 * n, ms)]
    s += [to(base, n, ms)]
    return s


WDIR = {"L": 1.0, "R": -1.0, "D": 0.0}


def breeze(base, side, n=6, ms=120, **kw):
    """Wind ramps up, fur/ears/whiskers flutter n times, wind dies down.
    The firmware shortens ms at higher fan speeds (faster flutter)."""
    a = v(base, wind=1.0, wdir=WDIR[side], flut=0.0, **kw)
    b = v(a, flut=1.0)
    return [to(a, 3, 90), loop([to(b, 1, ms), to(a, 1, ms)], n), to(base, 3, 90)]


def fan_watch(side):
    """Look up at the fan that just switched on."""
    dx, tl = {"L": (-5, 7), "C": (0, 0), "R": (5, -7)}[side]
    up = v(SIT_UP, pdx=dx, tilt=tl, pw=7.5)
    half, closed = v(up, lid=0.55), v(up, lid=1.0)
    return [to(up, 4, 80), hold(1500)] + blink(up, half, closed) + [hold(1200), to(SIT_B, 4, 80)]


def fan_aaa(side):
    """Face the fan and go 'aaaa' into it: wobbling open mouth in the wind (silent)."""
    dx, tl = {"L": (-4, 8), "R": (4, -8)}[side]
    face = v(SIT_B, pdx=dx, tilt=tl, pw=7.0)
    a = v(face, wind=1.0, wdir=WDIR[side], flut=0.0, mouth=0.5, happy=1.0)
    b = v(a, flut=1.0, mouth=0.7)
    return [to(face, 3, 80), hold(300), to(a, 2, 80), loop([to(b, 1, 70), to(a, 1, 70)], 8),
            to(face, 2, 80), hold(400), to(SIT_B, 3, 80)]


SIT_B = REST["SIT"]
LOAF_B = REST["LOAF"]

CLIPS = [
    # ---------------- sitting ----------------
    clip("sit_blink", "SIT", "SIT", "IDLE", blink(SIT_B, SIT_HALF, SIT_CLOSED)),
    clip("sit_blink2", "SIT", "SIT", "IDLE",
         blink(SIT_B, SIT_HALF, SIT_CLOSED) + [hold(120)] + blink(SIT_B, SIT_HALF, SIT_CLOSED)),
    clip("sit_look", "SIT", "SIT", "IDLE",
         [to(SIT_LEFT, 2, 60), hold(900), to(SIT_B, 2, 60), hold(250), to(SIT_RIGHT, 2, 60), hold(900),
          to(SIT_B, 2, 60)]),
    clip("sit_wag", "SIT", "SIT", "IDLE", wag(sit_tail, SIT_B)),
    clip("sit_slowblink", "SIT", "SIT", "IDLE",
         [to(SIT_HALF, 2, 90), to(SIT_HAPPY, 1, 90), hold(1400), to(SIT_HALF, 1, 90), to(SIT_B, 2, 90)]),
    clip("sit_tilt_l", "SIT", "SIT", "OBSERVE", [to(SIT_TILT_L, 4, 60), hold(1600), to(SIT_B, 4, 60)]),
    clip("sit_tilt_r", "SIT", "SIT", "OBSERVE", [to(SIT_TILT_R, 4, 60), hold(1600), to(SIT_B, 4, 60)]),
    clip("sit_lookup", "SIT", "SIT", "OBSERVE", [to(SIT_UP, 4, 80), hold(2600), to(SIT_B, 4, 80)]),
    clip("sit_yawn", "SIT", "SIT", "SLEEPY",
         [to(SIT_HALF, 2, 80), to(SIT_YAWN, 4, 90), hold(900), to(SIT_HALF, 4, 90), to(SIT_B, 2, 80)]),
    clip("sit_groom", "SIT", "SIT", "GROOM",
         [to(GROOM_UP, 4, 80)]
         + [loop([to(GROOM_LICK, 2, 90), to(GROOM_UP, 2, 90)], 3)]
         + [to(GROOM_WASH, 4, 80)]
         + [loop([to(v(GROOM_WASH, ply=150, plx=92), 2, 110), to(GROOM_WASH, 2, 110)], 3)]
         + [to(GROOM_UP, 3, 80), to(SIT_B, 4, 80)]),
    clip("sit_licklips", "SIT", "SIT", "GROOM",
         [to(SIT_LICKLIPS, 2, 70), hold(250), to(v(SIT_LICKLIPS, tongue=0.3), 1, 80),
          to(SIT_LICKLIPS, 1, 80), to(SIT_B, 2, 70)]),
    clip("sit_play", "SIT", "SIT", "PLAY",
         [to(PLAY_READY, 2, 70), hold(500)]
         + [to(PLAY_SWIPE, 2, 60), loop([to(PLAY_SWIPE2, 2, 60), to(PLAY_SWIPE, 2, 60)], 2), to(PLAY_SWIPE2, 2, 60)]
         + [to(PLAY_READY, 3, 70), hold(300), to(SIT_B, 3, 70)]),
    clip("sit_eat", "SIT", "SIT", "EAT",
         [to(v(SIT_B, bowl=1.0), 4, 110), hold(500), to(EAT_DOWN, 5, 90)]
         + [loop([to(EAT_CHEW, 1, 160), to(EAT_DOWN, 1, 160)], 10)]
         + [to(v(SIT_B, bowl=1.0), 5, 90), to(v(SIT_LICKLIPS, bowl=1.0), 2, 80), hold(300),
            to(v(SIT_B, bowl=1.0), 2, 80), hold(400), to(SIT_B, 4, 110)]),
    clip("sit_sneeze", "SIT", "SIT", "RARE",
         [to(SIT_SQUINT, 2, 90), hold(500), to(SIT_SNEEZE, 1, 120), hold(150), to(SIT_WIDE, 2, 80), hold(500)]
         + blink(SIT_B, SIT_HALF, SIT_CLOSED)),
    clip("sit_surprise", "SIT", "SIT", "RARE",
         [to(v(SIT_WIDE, jump=-10), 2, 60), to(SIT_WIDE, 2, 70), hold(900), to(SIT_B, 3, 80)]),
    clip("sit_stretch", "SIT", "SIT", "WAKE",
         [to(STRETCH, 6, 90), hold(1300), to(SIT_B, 6, 90)]),
    clip("sit_to_loaf", "SIT", "LOAF", "REST", [to(LOAF_B, 6, 90)]),
    # ---------------- lying (loaf / sphinx) ----------------
    clip("loaf_to_sit", "LOAF", "SIT", "WAKE", [to(SIT_B, 6, 90)]),
    clip("loaf_stretch", "LOAF", "SIT", "WAKE", [to(STRETCH, 6, 90), hold(1300), to(SIT_B, 6, 90)]),
    clip("loaf_blink", "LOAF", "LOAF", "IDLE", blink(LOAF_B, LOAF_HALF, LOAF_CLOSED)),
    clip("loaf_wag", "LOAF", "LOAF", "IDLE", wag(loaf_tail, LOAF_B, cycles=1, n=4, ms=90)),
    clip("loaf_slowblink", "LOAF", "LOAF", "REST",
         [to(LOAF_HALF, 2, 100), to(LOAF_HAPPY, 1, 100), hold(2200), to(LOAF_HALF, 1, 100), to(LOAF_B, 2, 100)]),
    clip("loaf_yawn", "LOAF", "LOAF", "SLEEPY",
         [to(LOAF_HALF, 2, 80), to(LOAF_YAWN, 4, 90), hold(900), to(LOAF_HALF, 4, 90), to(LOAF_B, 2, 80)]),
    clip("loaf_doze", "LOAF", "LOAF", "SLEEPY",
         [to(LOAF_HALF, 3, 150), hold(1500), to(LOAF_CLOSED, 2, 150), hold(1800), to(LOAF_HALF, 2, 120),
          hold(600), to(LOAF_B, 2, 100)]),
    clip("loaf_to_curl", "LOAF", "CURL", "SLEEPY",
         [to(LOAF_HALF, 2, 150), hold(400), to(LOAF_CLOSED, 2, 150), to(REST["CURL"], 7, 110)]),
    # ---------------- curled asleep ----------------
    clip("curl_to_loaf", "CURL", "LOAF", "WAKE",
         [to(LOAF_CLOSED, 7, 110), hold(300), to(LOAF_HALF, 2, 150), hold(400), to(LOAF_B, 2, 100)]),
    clip("curl_breathe", "CURL", "CURL", "SLEEP",
         [to(CURL_BREATH, 4, 250), to(REST["CURL"], 4, 300)]),
    clip("curl_ear", "CURL", "CURL", "SLEEP", [to(CURL_EAR, 1, 80), to(REST["CURL"], 1, 80)] * 2),
    clip("curl_turn", "CURL", "CURL_R", "SLEEP",
         [to(LOAF_CLOSED, 7, 110), hold(250), to(REST["CURL_R"], 7, 110)]),
    clip("curlr_to_loaf", "CURL_R", "LOAF", "WAKE",
         [to(LOAF_CLOSED, 7, 110), hold(300), to(LOAF_HALF, 2, 150), hold(400), to(LOAF_B, 2, 100)]),
    clip("curlr_breathe", "CURL_R", "CURL_R", "SLEEP",
         [to(CURL_R_BREATH, 4, 250), to(REST["CURL_R"], 4, 300)]),
    clip("curlr_ear", "CURL_R", "CURL_R", "SLEEP", [to(CURL_R_EAR, 1, 80), to(REST["CURL_R"], 1, 80)] * 2),
    clip("curlr_turn", "CURL_R", "CURL", "SLEEP",
         [to(LOAF_CLOSED, 7, 110), hold(250), to(REST["CURL"], 7, 110)]),
]

# ---------------- fans: Mè (Đồng Nai, hot & humid) loves sitting in the breeze ----------------
for _side in "LRD":
    CLIPS += [
        clip(f"sit_breeze_{_side}", "SIT", "SIT", "BREEZE", breeze(SIT_B, _side, happy=1.0), fan=_side),
        clip(f"loaf_breeze_{_side}", "LOAF", "LOAF", "BREEZE", breeze(LOAF_B, _side, happy=1.0), fan=_side),
        clip(f"curl_breeze_{_side}", "CURL", "CURL", "BREEZE", breeze(REST["CURL"], _side, n=4, ms=150), fan=_side),
        clip(f"curlr_breeze_{_side}", "CURL_R", "CURL_R", "BREEZE", breeze(REST["CURL_R"], _side, n=4, ms=150),
             fan=_side),
    ]
for _side in "LCR":
    CLIPS.append(clip(f"sit_fan_watch_{_side}", "SIT", "SIT", "FAN", fan_watch(_side), fan=_side))
for _side in "LR":
    CLIPS.append(clip(f"sit_fan_aaa_{_side}", "SIT", "SIT", "FAN", fan_aaa(_side), fan=_side))

assert len({c["name"] for c in CLIPS}) == len(CLIPS), "duplicate clip name"
