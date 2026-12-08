"""Key poses for Mè. Rest poses (SIT, LOAF, CURL, CURL_R) are the only states
clips may start and end in; every clip must end pixel-identical to one."""
from catmodel import pose

# --- rest poses -----------------------------------------------------------------
SIT = pose()

# sphinx / "nằm duỗi": wide low body, front paws stretched forward
LOAF = pose(
    bx=120, by=262, brx=94, bry=48,
    slx=94, sly=272, plx=88, ply=302,
    srx=146, sry=272, prx=152, pry=302,
    leg_w=36, paw_rx=22, paw_ry=11,
    t0x=180, t0y=286, t1x=222, t1y=300, t2x=236, t2y=284, t3x=226, t3y=268, tail_w=18,
    hx=120, hy=200,
)

# curled up asleep, head resting low on the left, tail wrapped in front
CURL = pose(
    bx=124, by=262, brx=100, bry=50,
    slx=100, sly=286, plx=96, ply=300,
    srx=128, sry=286, prx=128, pry=300,
    leg_w=30, paw_rx=18, paw_ry=9, toes=0,
    t0x=214, t0y=262, t1x=214, t1y=314, t2x=120, t2y=318, t3x=60, t3y=300, tail_w=18, tail_front=1,
    hx=106, hy=240, tilt=-14, lid=1.0, ear_l=6, ear_r=-4,
)


def mirror(p):
    """Mirror a pose geometrically (x -> 240 - x, swap left/right parts) so it
    interpolates smoothly with unmirrored poses, unlike an image flip."""
    m = dict(p)
    for k in ("bx", "hx", "t0x", "t1x", "t2x", "t3x"):
        m[k] = 240 - p[k]
    for a_, b_ in (("slx", "srx"), ("plx", "prx")):
        m[a_], m[b_] = 240 - p[b_], 240 - p[a_]
    for a_, b_ in (("sly", "sry"), ("ply", "pry"), ("paw_l_front", "paw_r_front"), ("ear_l", "ear_r")):
        m[a_], m[b_] = p[b_], p[a_]
    m["tilt"] = -p["tilt"]
    m["pdx"] = -p["pdx"]
    return m


CURL_R = mirror(CURL)

REST = {"SIT": SIT, "LOAF": LOAF, "CURL": CURL, "CURL_R": CURL_R}  # STAND is added below


# --- helper: derive a pose from another --------------------------------------------
def v(base, **kw):
    p = dict(base)
    for k, val in kw.items():
        assert k in p, k
        p[k] = val
    return p


# --- sitting expressions ---------------------------------------------------------
SIT_HALF = v(SIT, lid=0.55)
SIT_CLOSED = v(SIT, lid=1.0)
SIT_LEFT = v(SIT, pdx=-5)
SIT_RIGHT = v(SIT, pdx=5)
SIT_UP = v(SIT, pdy=-6, hy=124, lid=0.0)
SIT_HAPPY = v(SIT, happy=1)
SIT_TILT_L = v(SIT, tilt=12, pw=7.5, ear_l=-6)
SIT_TILT_R = v(SIT, tilt=-12, pw=7.5, ear_r=-6)
SIT_WIDE = v(SIT, pw=9.5, ear_l=-8, ear_r=-8)
SIT_YAWN = v(SIT, mouth=1.0, lid=1.0, hy=122, tilt=0)
SIT_LICKLIPS = v(SIT, tongue=1.0, lid=0.3)
SIT_SQUINT = v(SIT, lid=0.85, hy=131)
SIT_SNEEZE = v(SIT, lid=1.0, hy=138, tilt=4, mouth=0.25)

# tail positions for swishing (phase -1..1)
def sit_tail(phase, base=SIT):
    return v(base, t2x=226 + 6 * phase, t3x=219 + 13 * phase, t3y=238 + 6 * abs(phase))


# grooming: cat's right paw (viewer left) raised to the mouth, then over the face
GROOM_UP = v(SIT, paw_l_front=1, slx=100, sly=222, plx=94, ply=184, tilt=-8, lid=1.0)
GROOM_LICK = v(GROOM_UP, tongue=1.0, plx=96, ply=180)
GROOM_WASH = v(GROOM_UP, plx=88, ply=140, slx=96, sly=226, tilt=-12, lid=1.0)

# eating: crouch, head down into the bowl
EAT_DOWN = v(SIT, by=246, bry=64, hy=206, lid=1.0, bowl=1.0,
             sly=258, sry=258, ear_l=4, ear_r=4)
EAT_CHEW = v(EAT_DOWN, mouth=0.3)

# litter box: she steps in, scratches the sand, squats, covers it up
# Only small parts change between frames (paws, eyes, ears): a whole-cat frame costs ~10 KB of flash.
LITTER_SIT = v(SIT, litter=1.0)
LITTER_DIG_L = v(LITTER_SIT, plx=86, ply=282, sly=242)
LITTER_DIG_R = v(LITTER_SIT, prx=154, pry=282, sry=242)
LITTER_SQUAT = v(LITTER_SIT, lid=0.7, ear_l=5, ear_r=5, pw=7.0)

# playing: viewer-right paw batting at the tail tip
PLAY_READY = v(SIT, pdx=5, pdy=4, pw=9.0, ear_l=-6, ear_r=-6, tilt=-6)
PLAY_SWIPE = v(PLAY_READY, paw_r_front=1, srx=148, sry=226, prx=184, pry=210, t3x=232, t3y=236, t2x=232)
PLAY_SWIPE2 = v(PLAY_SWIPE, prx=198, pry=236, t3x=226, t3y=252)

# stretch: front legs reach forward, head low, rump up behind; yawn on top
STRETCH = v(SIT, bx=120, by=196, brx=78, bry=56,
            slx=96, sly=262, plx=70, ply=304, srx=144, sry=262, prx=170, pry=304,
            leg_w=34, paw_rx=22, paw_ry=11,
            hx=120, hy=226, lid=1.0, mouth=1.0,
            t0x=180, t0y=170, t1x=210, t1y=150, t2x=226, t2y=130, t3x=214, t3y=112, tail_w=18)

# loaf expressions
LOAF_OPEN = v(LOAF, lid=0.0)
LOAF_HALF = v(LOAF, lid=0.6)
LOAF_CLOSED = v(LOAF, lid=1.0)
LOAF_HAPPY = v(LOAF, happy=1)
LOAF_YAWN = v(LOAF, mouth=1.0, lid=1.0, hy=196)


def loaf_tail(phase):
    return v(LOAF, t2x=236 + 2 * phase, t3x=226 + 10 * phase, t3y=268 - 8 * abs(phase))


# curl variations
CURL_BREATH = v(CURL, bry=52, by=261)
CURL_EAR = v(CURL, ear_l=-6)
CURL_R_BREATH = mirror(CURL_BREATH)
CURL_R_EAR = mirror(CURL_EAR)

# --- standing / walking (front view: Mè paces left-right facing you, all four legs) -------
STAND = v(SIT, bx=120, by=214, brx=64, bry=60,
          slx=100, sly=244, plx=100, ply=304, srx=140, sry=244, prx=140, pry=304,
          leg_w=35, paw_rx=19, paw_ry=10,
          t0x=150, t0y=214, t1x=204, t1y=212, t2x=226, t2y=168, t3x=212, t3y=132, tail_w=17,
          hx=120, hy=152, hind=1, hplx=78, hply=296, hprx=162, hpry=296)


def stand_look(d, base=None):
    """d = -1 looking/heading left, +1 right, 0 straight."""
    return v(base or STAND, pdx=4.5 * d, tilt=-4 * d)


def step(d, foot):
    """Walking step heading d, diagonal gait: front paw `foot` ('l'/'r', viewer side) and the
    opposite hind paw lifted, body sways over the planted pair."""
    b = stand_look(d)
    if foot == "l":
        return v(b, plx=103, ply=292, sly=242, hpry=288, bx=118, hx=118, hy=151, t3x=206, t2x=220)
    return v(b, prx=137, pry=292, sry=242, hply=288, bx=122, hx=122, hy=151, t3x=218, t2x=230)


REST["STAND"] = STAND  # on four legs, between moving clips (walk, hop, jump...)

# --- jumping: crouch, spring up, land ---------------------------------------------------
CROUCH = v(SIT, by=246, bry=62, brx=86, hy=150, sly=262, sry=262, ear_l=4, ear_r=4, pw=8.5)
HOP_LOW = v(STAND, by=226, bry=56, sly=256, sry=256, hy=166, ear_l=3, ear_r=3, pw=8.5,
            hply=300, hpry=300)  # crouched on four legs, ready to spring


def air(d=0):
    """In the air, legs tucked (no ground shadow: drawn as a sprite lifted off the floor)."""
    return v(stand_look(d), by=214, bry=60, ply=290, pry=290, plx=104, prx=136, sly=244, sry=244,
             hply=284, hpry=284, hplx=84, hprx=156, hy=154, pw=9, ear_l=-6, ear_r=-6, shadow=0.0,
             t0x=146, t0y=210, t1x=190, t1y=200, t2x=212, t2y=170, t3x=210, t3y=140)


AIR = air(0)

# --- purring "gừ gừ": happy eyes, kneading paws ("nhồi bột") -------------------------------
PURR = v(SIT, happy=1, lid=1.0)
KNEAD_L = v(PURR, ply=290, plx=96)
KNEAD_R = v(PURR, pry=290, prx=144)

# head shake (after a sneeze / water drop feeling)
SHAKE_L = v(SIT, tilt=14, lid=0.8, ear_l=-5, ear_r=5)
SHAKE_R = v(SIT, tilt=-14, lid=0.8, ear_l=5, ear_r=-5)

# play bow: chest down, rump up behind, tail high
BOW = v(STAND, by=226, bry=56, sly=270, sry=270, plx=88, prx=152, ply=304, pry=304, hy=196, pw=9.5,
        ear_l=-6, ear_r=-6, t0x=150, t0y=196, t1x=196, t1y=170, t2x=214, t2y=120, t3x=198, t3y=100,
        hply=290, hpry=290)

def shift_x(p, dx):
    return v(p, **{k: p[k] + dx for k in ("bx", "hx", "slx", "plx", "srx", "prx", "hplx", "hprx",
                                         "t0x", "t1x", "t2x", "t3x")})


# --- side view (profile, facing right; side=-1 faces left) -----------------------------------
# She turns side-on to walk, trot, hop and leap across the room, all four legs visible.
SIDE = v(STAND, side=1, hind=0, bx=110, by=230, brx=64, bry=40,
         slx=150, sly=238, plx=152, ply=304, srx=160, sry=236, prx=166, pry=302,
         hplx=68, hply=304, hprx=56, hpry=302, leg_w=25,
         t0x=52, t0y=222, t1x=26, t1y=214, t2x=22, t2y=172, t3x=36, t3y=146, tail_w=15,
         hx=184, hy=178, tilt=0, pdx=0, pdy=0, ear_l=0, ear_r=0, pw=5.5, lid=0.0)


def side_gait(n, d=1, stride=1.0):
    """Walking frame n (0..3) of the diagonal gait, facing d. stride > 1 for trotting."""
    k = stride
    W = [  # (near front, far front, near hind, far hind) paw x offsets, lifted paws
        ((16, 0), (-12, 0), (-16, 0), (12, 0), 2),
        ((0, -10), (4, 0), (0, -8), (-4, 0), 0),
        ((-12, 0), (16, 0), (12, 0), (-16, 0), 2),
        ((4, 0), (0, -10), (-4, 0), (0, -8), 0),
    ][n % 4]
    (nf, nfu), (ff, ffu), (nh, nhu), (fh, fhu), bob = W
    p = v(SIDE, plx=152 + nf * k, ply=304 + nfu, slx=150 + nf * k * 0.3,
          prx=166 + ff * k, pry=302 + ffu, srx=160 + ff * k * 0.3,
          hplx=68 + nh * k, hply=304 + nhu, hprx=56 + fh * k, hpry=302 + fhu,
          by=230 + bob, hy=178 + bob, t3x=36 + (4 if n % 2 else -4), t2x=22 + (2 if n % 2 else -2))
    return v(shift_x(p, -12), side=d)


SIDE_CROUCH = v(SIDE, by=244, bry=34, brx=60, hy=196, hx=180, sly=250, sry=248, plx=160, prx=172,
                hplx=78, hprx=66, pw=8.5, ear_l=6, ear_r=6, t1y=230, t2x=16, t2y=210, t3x=24, t3y=186)
SIDE_LEAP = v(SIDE, brx=70, bry=32, by=226, hx=188, hy=184, pw=8.5, ear_l=10, ear_r=10, shadow=0.0,
              slx=164, sly=230, plx=204, ply=268, srx=170, sry=228, prx=212, pry=276,
              hplx=40, hply=282, hprx=50, hpry=286,
              t0x=50, t0y=220, t1x=34, t1y=206, t2x=26, t2y=188, t3x=32, t3y=172)



SIDE_TUCK = v(SIDE_LEAP, brx=62, bry=36, plx=176, ply=274, prx=184, pry=270, hplx=70, hply=276, hprx=80,
              hpry=272, slx=158, srx=164)  # paws gathered at the top of the arc
SIDE_CROUCH, SIDE_LEAP, SIDE_TUCK = shift_x(SIDE_CROUCH, -12), shift_x(SIDE_LEAP, -18), shift_x(SIDE_TUCK, -16)


SIDE = shift_x(SIDE, -12)  # after the poses above were derived from it


def side(p, d):
    return v(p, side=d)


KEY = {k: val for k, val in dict(globals()).items() if k.isupper() and isinstance(val, dict)}
