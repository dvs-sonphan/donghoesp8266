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

GROUPS = ["IDLE", "OBSERVE", "GROOM", "PLAY", "EAT", "REST", "SLEEPY", "SLEEP", "WAKE", "RARE", "BREEZE", "FAN", "LITTER"]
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


def sprite(frames):
    """[(pose, dx, dy, ms), ...]: whole-cat frames drawn shifted (dx, dy) on screen (walking,
    hopping, leaving the screen). Each distinct pose is stored once (sprite bank); the firmware
    composites the room back behind it. Must end at (0, 0); use sprite_run() in clips."""
    return ("sprite", frames)


def sprite_run(frames):
    """A sprite run plus one plain frame of its last pose: fixes the few pixels where the cat's
    shadow lies over the grass (sprites carry a shadow on the plain wall)."""
    return [sprite(frames), to(frames[-1][0], 1, 40)]


def walk(x, tgt, n=0, speed=5, ms=100, stride=1.0):
    """Side-view walking frames from dx x to tgt (facing the way she goes) -> (frames, n)."""
    d = 1 if tgt > x else -1
    fr = []
    while x != tgt:
        x = x + d * min(speed, abs(tgt - x))
        fr.append((side_gait(n, d), x, 0, ms))
        n += 1
    return fr, n


def pace(stops, speed=5, ms=100, wait=None):
    """Walk side-on from dx 0 through each stop dx and back to 0, turning to face you when she
    stops (wait: {stop index: ms}) and at the end."""
    wait = wait or {}
    fr, x, n = [], 0, 0
    for i, tgt in enumerate(stops):
        f, n = walk(x, tgt, n, speed, ms)
        if fr and f and fr[-1][0]["side"] and fr[-1][0]["side"] != f[0][0]["side"]:
            fr.append((STAND_B, x, 0, 90))  # turning round passes through facing you
        fr += f
        x = tgt
        if i in wait:
            fr.append((STAND_B, x, 0, wait[i]))
    fr.append((STAND_B, 0, 0, ms))
    return fr


def hops(path, height=18, per=6, ms=70, land_ms=110):
    """Side-on hops along dx waypoints: crouch, leap (tucked at the top of the arc), land.
    Waypoints may lie off-screen (|dx| >= 240): she leaves and comes back from that side."""
    fr, x = [], path[0]
    for tgt in path[1:]:
        if abs(tgt) >= 240 and abs(x) >= 240:  # off-screen to the other side: just move
            x = tgt
            continue
        d = 1 if tgt > x else -1
        fr.append((side(SIDE_CROUCH, d), x, 0, land_ms))
        for i in range(1, per + 1):
            t = i / (per + 1)
            pz = SIDE_TUCK if 0.3 < t < 0.7 else SIDE_LEAP
            fr.append((side(pz, d), round(x + (tgt - x) * t), -round(4 * height * t * (1 - t)), ms))
        x = tgt
        fr.append((side(SIDE_CROUCH, d), x, 0, land_ms))
    return fr


def expand(c, unroll=True):
    """Return [(pose, duration_ms), ...] for a clip.
    unroll=False returns (frames, loops) with each loop body once and
    loops = [(first_frame, end_frame, times)]."""
    out, loops = [], []
    cur = REST[c["start"]]
    prev_loop = False

    in_loop = False

    def run(steps, cur):
        nonlocal prev_loop, in_loop
        for st in steps:
            if st[0] == "loop":
                assert not loops or loops[-1][1] <= len(out), "nested loop"
                s0, start_pose = len(out), cur
                assert s0 > 0, "loop must not be the first step"
                in_loop = True
                cur = run(st[1], cur)
                in_loop = False
                assert cur == start_pose, f"{c['name']}: loop body must end where it began"
                loops.append((s0, len(out), st[2]))
                prev_loop = True
                continue
            if st[0] == "sprite":
                assert not in_loop, f"{c['name']}: sprite frames inside a loop"
                prev_loop = False
                for p, dx, dy, ms in st[1]:
                    out.append((p, ms, dx, dy))
                assert st[1][-1][1:3] == (0, 0), f"{c['name']}: sprite run must end back at (0, 0)"
                cur = st[1][-1][0]
                continue
            if st[0] == "hold":
                assert not prev_loop, f"{c['name']}: hold right after a loop"
                if out:
                    out[-1] = (out[-1][0], out[-1][1] + st[1]) + tuple(out[-1][2:])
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
STAND_B = REST["STAND"]
PEEK = v(stand_look(-1), tilt=10, ear_r=-6)
BOW_MID = lerp_pose(STAND_B, BOW, 0.5)
RISE_1 = lerp_pose(SIT_B, STAND_B, 0.33)
RISE_2 = lerp_pose(SIT_B, STAND_B, 0.67)
BOW_WAG = v(BOW, t3x=214, t2x=226)


def butterfly():
    """Butterfly path across the room; Mè's eyes/head track it; she swipes when it comes close."""
    # keep y >= 112: wings + antennae reach 14 px above the body, the fan band ends at 92
    pts = [(236, 128), (196, 122), (160, 132), (150, 156), (166, 176), (196, 150), (160, 116), (110, 114),
           (64, 120), (20, 112), (-12, 112)]
    st, n = [], 0
    for i, (x, y) in enumerate(pts):
        # eyes only (turning the head would redraw it every frame: too big for the flash)
        dx = round(max(-5.5, min(5.5, (x - 120) / 18)) * 2) / 2
        dy = round(max(-6, min(4, (y - 150) / 10)) * 2) / 2
        p = v(SIT_B, bfx=float(x), bfy=float(y), bf=1.0 if 0 < x < 240 else 0.0, bfw=float(i % 2),
              pdx=dx, pdy=dy, pw=7.5)
        st.append(to(p, 2, 80))
        if (x, y) == (166, 176):  # close to her face: a quick swipe
            sw = v(p, paw_r_front=1, srx=148, sry=226, prx=178, pry=196, bfw=0.5)
            st += [to(sw, 2, 60), to(v(p, bfy=168.0, bfx=172.0), 2, 70)]
    return st + [to(v(SIT_B, bfx=-12.0, bfy=112.0), 1, 80), to(SIT_B, 1, 60)]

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
    # every distinct frame is ~8 KB of flash: keep the unique poses few (loops and repeats are free)
    clip("sit_litter", "SIT", "SIT", "LITTER",
         [to(LITTER_SIT, 1, 140), hold(600), to(LITTER_DIG_L, 1, 130), to(LITTER_DIG_R, 1, 130),
          loop([to(LITTER_DIG_L, 1, 130), to(LITTER_DIG_R, 1, 130)], 3),
          to(LITTER_SQUAT, 1, 150), hold(3600),
          to(LITTER_DIG_L, 1, 130), to(LITTER_DIG_R, 1, 130),
          loop([to(LITTER_DIG_L, 1, 130), to(LITTER_DIG_R, 1, 130)], 4),
          to(LITTER_SIT, 1, 130), hold(600), to(SIT_B, 1, 140)]),
    clip("sit_sneeze", "SIT", "SIT", "RARE",
         [to(SIT_SQUINT, 2, 90), hold(500), to(SIT_SNEEZE, 1, 120), hold(150), to(SIT_WIDE, 2, 80), hold(500)]
         + blink(SIT_B, SIT_HALF, SIT_CLOSED)),
    clip("sit_surprise", "SIT", "SIT", "RARE",
         [to(v(SIT_WIDE, jump=-10), 2, 60), to(SIT_WIDE, 2, 70), hold(900), to(SIT_B, 3, 80)]),
    clip("sit_stretch", "SIT", "SIT", "WAKE",
         [to(STRETCH, 6, 90), hold(1300), to(SIT_B, 6, 90)]),
    clip("sit_to_loaf", "SIT", "LOAF", "REST", [to(LOAF_B, 6, 90)]),
    # ---- standing up and moving about (STAND clips use sprite frames, see sprite()) ----
    # getting up / sitting down share two in-between sprite poses
    clip("sit_to_stand", "SIT", "STAND", "PLAY",
         sprite_run([(RISE_1, 0, 0, 90), (RISE_2, 0, 0, 90), (STAND_B, 0, 0, 90)])),
    clip("stand_to_sit", "STAND", "SIT", "IDLE",
         [sprite([(RISE_2, 0, 0, 90), (RISE_1, 0, 0, 90)]), to(SIT_B, 1, 90)]),
    clip("stand_blink", "STAND", "STAND", "IDLE", blink(STAND_B, v(STAND_B, lid=0.55), v(STAND_B, lid=1.0))),
    # walks side-on to the grass tuft (left), stops to look at it, back, a little way right, home
    clip("stand_walk", "STAND", "STAND", "PLAY", sprite_run(pace([-60, 0, 36, 0], wait={0: 900, 2: 600}))),
    # jump straight up (facing you)
    clip("stand_jump", "STAND", "STAND", "PLAY",
         sprite_run([(HOP_LOW, 0, 0, 350), (AIR, 0, -6, 60), (AIR, 0, -14, 60), (AIR, 0, -20, 70), (AIR, 0, -22, 90),
                  (AIR, 0, -20, 70), (AIR, 0, -14, 60), (AIR, 0, -6, 60), (HOP_LOW, 0, 0, 200), (STAND_B, 0, 0, 120)])),
    # hop back and forth side-on ("nhảy tới nhảy lui")
    clip("stand_hop", "STAND", "STAND", "PLAY",
         sprite_run(hops([0, -40, -70, -40, 0, 40, 70, 40, 0]) + [(STAND_B, 0, 0, 120)])),
    # leaps out of the screen to the left and comes leaping back in from the right ("nhảy ra, nhảy vào")
    clip("stand_leap", "STAND", "STAND", "PLAY",
         sprite_run(hops([0, -80, -170, -260, 260, 170, 80, 0], height=22) + [(STAND_B, 0, 0, 120)])),
    # zoomies: trots round and round, out one side and in the other, twice
    clip("stand_zoom", "STAND", "STAND", "RARE",
         sprite_run(walk(0, -250, 0, 14, 60)[0] + walk(250, -250, 0, 14, 60)[0] + walk(250, 0, 0, 14, 60)[0]
                    + [(STAND_B, 0, 0, 120)])),
    # strolls off to the right, then wanders back in from the left ("đi ngang qua màn hình")
    clip("stand_cross", "STAND", "STAND", "PLAY",
         sprite_run(walk(0, 245, 0, 6, 90)[0] + [(side_gait(1, 1), -245, 0, 1800)] + walk(-245, 0, 1, 6, 90)[0]
                    + [(STAND_B, 0, 0, 120)])),
    # pounce: crouches, waits, springs forward onto something, trots back
    clip("stand_pounce", "STAND", "STAND", "PLAY",
         sprite_run([(side(SIDE_CROUCH, 1), 0, 0, 1200)] + hops([0, 60], height=14)[1:]
                    + [(side(SIDE_CROUCH, 1), 60, 0, 700)] + walk(60, 0, 0, 6, 90)[0] + [(STAND_B, 0, 0, 120)])),
    # leaves to the right, peeks back in from the edge, then walks back in
    clip("stand_peek", "STAND", "STAND", "PLAY",
         sprite_run(hops([0, 70, 160, 260], height=14)
                 + [(STAND_B, 250, 0, 900)]
                 + [(STAND_B, x, 0, 60) for x in range(242, 178, -8)]  # slides in from the edge
                 + [(PEEK, 178, 0, 1400)]
                 + [(STAND_B, x, 0, 60) for x in range(186, 251, 8)] + [(STAND_B, 250, 0, 700)]
                 + walk(250, 0, 0, 5, 90)[0] + [(STAND_B, 0, 0, 120)])),
    # play bow with a wagging tail ("let's play!")
    clip("stand_bow", "STAND", "STAND", "PLAY",
         sprite_run([(BOW_MID, 0, 0, 90), (BOW, 0, 0, 500), (BOW_WAG, 0, 0, 160), (BOW, 0, 0, 160), (BOW_WAG, 0, 0, 160),
                  (BOW, 0, 0, 400), (BOW_MID, 0, 0, 90), (STAND_B, 0, 0, 120)])),
    clip("sit_purr", "SIT", "SIT", "REST",
         [to(PURR, 3, 90), loop([to(KNEAD_L, 2, 110), to(PURR, 1, 90), to(KNEAD_R, 2, 110), to(PURR, 1, 90)], 4),
          to(PURR, 1, 800), to(SIT_HALF, 2, 90), to(SIT_B, 2, 90)]),
    # a butterfly drifts by, Mè follows it with her eyes and swipes at it
    clip("sit_butterfly", "SIT", "SIT", "OBSERVE", butterfly()),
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
