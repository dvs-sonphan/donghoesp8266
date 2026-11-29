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

REST = {"SIT": SIT, "LOAF": LOAF, "CURL": CURL, "CURL_R": CURL_R}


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

KEY = {k: val for k, val in dict(globals()).items() if k.isupper() and isinstance(val, dict)}
