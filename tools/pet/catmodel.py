"""Parametric renderer for Mè, the grey-black British Shorthair.

A pose is a dict of numbers (see DEFAULT). Every frame of every animation is
rendered from a pose, so poses can be interpolated for smooth transitions.
Coordinates are screen units of the 240x320 portrait display.
"""
import math
import random
from functools import lru_cache

import numpy as np
from PIL import Image, ImageDraw, ImageFilter

W, H = 240, 320
S = 4  # supersampling factor
# Mè is modelled at full size, then scaled about the floor point so the top
# band of the screen is free for the fan (see FAN_BAND_H).
CAT_SCALE = 0.8
CAT_ORIGIN = (120, 314)
FAN_BAND_H = 92

FUR = (62, 66, 74)
FUR_DARK = (36, 38, 44)
FUR_LIGHT = (96, 102, 112)
MUZZLE = (110, 116, 126)
EAR_IN = (120, 98, 104)
NOSE = (84, 78, 88)
EYE = (232, 140, 40)
EYE_IN = (245, 170, 60)
EYE_RIM = (20, 20, 24)
MOUTH_IN = (70, 30, 40)
TONGUE = (214, 120, 132)
BOWL = (196, 74, 64)
BOWL_DARK = (150, 52, 46)
FOOD = (150, 100, 60)
# litter box colours are the bowl's and the kibble's: new colours would cost the whole palette
TRAY, TRAY_DARK, TRAY_LIGHT = BOWL, BOWL_DARK, (226, 120, 104)
SAND, SAND_DARK = FOOD, (120, 76, 44)
HIND = (50, 53, 60)
BF_WING = (250, 196, 64)
BF_SPOT = (226, 110, 40)
BF_BODY = (60, 44, 40)

# --- pose parameters -------------------------------------------------------
DEFAULT = dict(
    # body ellipse
    bx=120, by=232, brx=80, bry=72,
    # shoulders -> paws (capsule legs). L = viewer's left
    slx=94, sly=246, plx=94, ply=298,
    srx=146, sry=246, prx=146, pry=298,
    leg_w=46, paw_rx=22, paw_ry=13,
    paw_l_front=0, paw_r_front=0,   # 1 = draw this paw over the head
    toes=1,
    # tail cubic bezier (behind body unless tail_front)
    t0x=160, t0y=288, t1x=205, t1y=306, t2x=226, t2y=280, t3x=219, t3y=238,
    tail_w=20, tail_front=0,
    # head
    hx=120, hy=128, tilt=0.0, ear_l=0.0, ear_r=0.0,
    # eyes
    lid=0.0, pdx=0.0, pdy=0.0, pw=5.5, happy=0.0,
    # mouth
    mouth=0.0, tongue=0.0,
    # extras
    bowl=0.0, litter=0.0, jump=0.0, flip=0,
    # breeze from a fan: strength 0..1, wdir = x-direction the air travels
    # (+1 from a fan on the left, -1 from the right, 0 from above), flut = flutter phase 0..1
    wind=0.0, wdir=0.0, flut=0.0,
    light=1.0,  # overall brightness (night tint applied to whole frame)
    # hind legs, seen behind the body when standing / walking / jumping (front view)
    hind=0, hplx=86, hply=298, hprx=154, hpry=298, hleg_w=28,
    shadow=1.0,  # ground shadow strength (0 while airborne sprite frames)
    # a butterfly Mè can watch: position, visibility 0..1, wing phase 0..1
    bfx=200.0, bfy=150.0, bf=0.0, bfw=0.0,
    # side view (profile) for walking / running / leaping across the room: 0 = front view,
    # +1 = facing right, -1 = facing left (drawn as the mirror image of +1). In side view the
    # leg keys mean: (sl*, pl*) near front leg, (sr*, pr*) far front leg, hpl* near hind paw,
    # hpr* far hind paw; ear_l = near ear, ear_r = far ear.
    side=0,
)
DISCRETE = {"paw_l_front", "paw_r_front", "tail_front", "flip", "toes", "hind", "side"}


def pose(**kw):
    p = dict(DEFAULT)
    for k, v in kw.items():
        assert k in DEFAULT, f"unknown pose param {k}"
        p[k] = v
    return p


def lerp_pose(a, b, t):
    out = {}
    for k in DEFAULT:
        if k in DISCRETE:
            out[k] = b[k] if t >= 0.5 else a[k]
        else:
            out[k] = a[k] + (b[k] - a[k]) * t
    return out


# --- drawing helpers (S-scaled) ---------------------------------------------
def _s(v):
    return v * S


def ell(d, cx, cy, rx, ry, fill):
    d.ellipse([_s(cx - rx), _s(cy - ry), _s(cx + rx), _s(cy + ry)], fill=fill)


def poly(d, pts, fill):
    d.polygon([(_s(x), _s(y)) for x, y in pts], fill=fill)


def line(d, pts, fill, w):
    d.line([(_s(x), _s(y)) for x, y in pts], fill=fill, width=max(1, int(round(_s(w)))), joint="curve")


def capsule(d, x0, y0, x1, y1, w, fill):
    line(d, [(x0, y0), (x1, y1)], fill, w)
    ell(d, x0, y0, w / 2, w / 2, fill)
    ell(d, x1, y1, w / 2, w / 2, fill)


def bezier(p0, p1, p2, p3, n=40):
    pts = []
    for i in range(n + 1):
        u = i / n
        a, b, c, e = (1 - u) ** 3, 3 * u * (1 - u) ** 2, 3 * u * u * (1 - u), u ** 3
        pts.append((a * p0[0] + b * p1[0] + c * p2[0] + e * p3[0],
                    a * p0[1] + b * p1[1] + c * p2[1] + e * p3[1]))
    return pts


# --- shading / texture --------------------------------------------------------
def shade(img, ox, oy):
    """Light from upper-left, rim darkening. (ox, oy) = world offset of the
    layer's (0,0) in screen units, so lighting is consistent across layers."""
    arr = np.asarray(img).astype(np.float32)
    h, w = arr.shape[:2]
    yy, xx = np.mgrid[0:h, 0:w].astype(np.float32) / S
    xx += ox
    yy += oy
    light = 1.0 + 0.35 * (-(xx - 120) / 120 * 0.5 - (yy - 160) / 160 * 0.8)
    blur = np.asarray(img.split()[3].filter(ImageFilter.GaussianBlur(_s(10)))).astype(np.float32) / 255
    rim = 0.55 + 0.45 * np.clip(blur * 1.6 - 0.3, 0, 1)
    rgb = np.clip(arr[..., :3] * (light * rim)[..., None], 0, 255)
    out = np.concatenate([rgb, arr[..., 3:4]], axis=2).astype(np.uint8)
    return Image.fromarray(out, "RGBA")


def fur_texture(img, seed, n, center, area):
    """Short fur strokes radiating from `center`, clipped to the layer alpha.
    Every random value is drawn before the mask test, so the stroke set is
    identical between poses (strokes only appear/disappear at edges)."""
    rng = random.Random(seed)
    m = np.asarray(img.split()[3])
    tex = Image.new("RGBA", img.size, (0, 0, 0, 0))
    d = ImageDraw.Draw(tex)
    x0, y0, x1, y1 = area
    cx, cy = center
    hh, ww = m.shape
    for _ in range(n):
        x, y = rng.uniform(x0, x1), rng.uniform(y0, y1)
        jitter, L, pick, a = rng.uniform(-0.4, 0.4), rng.uniform(2.5, 5.5), rng.random(), int(rng.uniform(50, 110))
        ix, iy = int(_s(x)), int(_s(y))
        if not (0 <= ix < ww and 0 <= iy < hh) or m[iy, ix] < 200:
            continue
        ang = math.atan2(y - cy, x - cx) + jitter
        col = FUR_LIGHT if pick < 0.55 else FUR_DARK
        d.line([(_s(x), _s(y)), (_s(x + L * math.cos(ang)), _s(y + L * math.sin(ang)))],
               fill=col + (a,), width=S)
    tex.putalpha(Image.fromarray(np.minimum(np.asarray(tex.split()[3]), m)))
    return Image.alpha_composite(img, tex)


# --- background -------------------------------------------------------------
GRASS = [(58, 112, 52), (78, 140, 62), (104, 166, 74), (136, 188, 92)]
BUSH_RECT = (0, 248, 52, 72)  # x, y, w, h on screen (bottom-left corner, clear of the fan band)


@lru_cache(maxsize=1)
def bush_layer():
    """A tuft of grass in the bottom-left corner of Mè's room (screen coordinates, not scaled)."""
    img = Image.new("RGBA", (_s(W), _s(H)), (0, 0, 0, 0))
    d = ImageDraw.Draw(img)
    rnd = random.Random(7)
    x0, y0, w, h = BUSH_RECT
    base = y0 + h - 4
    blades = []
    for i in range(26):
        bx = x0 + 4 + rnd.random() * (w - 14)
        ln = h * (0.45 + 0.5 * rnd.random()) * (1 - 0.35 * abs(bx - (x0 + w * 0.42)) / w)
        lean = (bx - (x0 + w * 0.42)) * 0.55 + rnd.uniform(-8, 8)
        blades.append((ln, bx, lean, rnd.choice(GRASS), rnd.uniform(2.4, 4.2)))
    blades.sort(key=lambda b: -b[0])  # long (back) blades first, short ones in front
    for ln, bx, lean, col, bw in blades:
        tip = (bx + lean, base - ln)
        mid = (bx + lean * 0.35, base - ln * 0.55)
        poly(d, [(bx - bw, base), (mid[0] - bw * 0.6, mid[1]), tip, (mid[0] + bw * 0.6, mid[1]), (bx + bw, base)],
             col + (255,))
    # a dark root mound so the tuft stands on the floor
    ell(d, x0 + w * 0.42, base + 1, w * 0.46, 5, (52, 86, 44, 255))
    return img


# Night: the room with the light off, lit by the moon through the window. The firmware
# shows it by swapping palettes (the builder pairs every day pixel with its night pixel), so
# the night picture must be the day picture with only colours changed: same shapes.
WALL_DAY = ((245, 236, 220), (222, 205, 180))    # top, bottom of the wall gradient
WALL_NIGHT = ((22, 28, 54), (36, 38, 60))
NIGHT_TINT = (0.84, 0.88, 1.02)  # moonlight on Mè, her bowl, the butterfly
GRASS_TINT = (0.42, 0.50, 0.70)  # the grass tuft fades into the dark
SHADOW_DAY = (60, 40, 20)
SHADOW_NIGHT = (4, 6, 18)


def tint(img, k):
    """Multiply the RGB of an RGBA layer by k = (r, g, b), alpha unchanged."""
    a = np.asarray(img).astype(np.float32)
    a[..., :3] *= np.array(k, np.float32)
    return Image.fromarray(np.clip(a + 0.5, 0, 255).astype(np.uint8), "RGBA")


@lru_cache(maxsize=4)
def background(bush=True, night=False):
    y = np.linspace(0, 1, _s(H))[:, None]
    top, bot = (np.array(c) for c in (WALL_NIGHT if night else WALL_DAY))
    img = top + (bot - top) * y[..., None]
    img = np.broadcast_to(img, (_s(H), _s(W), 3)).astype(np.uint8)
    img = Image.fromarray(img, "RGB").convert("RGBA")
    if bush:
        img.alpha_composite(tint(bush_layer(), GRASS_TINT) if night else bush_layer())
    return img


# --- body layer ----------------------------------------------------------------
def body_layer(p):
    img = Image.new("RGBA", (_s(W), _s(H)), (0, 0, 0, 0))
    d = ImageDraw.Draw(img)
    tail = bezier((p["t0x"], p["t0y"]), (p["t1x"], p["t1y"]), (p["t2x"], p["t2y"]), (p["t3x"], p["t3y"]))
    if not p["tail_front"]:
        line(d, tail, FUR, p["tail_w"])
        ell(d, *tail[-1], p["tail_w"] / 2, p["tail_w"] / 2, FUR)
    if p["hind"]:  # behind the chest, a little darker (further away)
        for hx, hy in ((p["hplx"], p["hply"]), (p["hprx"], p["hpry"])):
            capsule(d, hx + (6 if hx < p["bx"] else -6), p["by"] + 10, hx, hy - 3, p["hleg_w"], HIND)
            ell(d, hx, hy, p["paw_rx"] * 0.85, p["paw_ry"] * 0.9, HIND)
    ell(d, p["bx"], p["by"], p["brx"], p["bry"], FUR)
    # chest bib
    bib = Image.new("RGBA", img.size, (0, 0, 0, 0))
    ell(ImageDraw.Draw(bib), p["bx"], p["by"] - p["bry"] * 0.3, p["brx"] * 0.42, p["bry"] * 0.42, FUR_LIGHT + (90,))
    bib = bib.filter(ImageFilter.GaussianBlur(_s(6)))
    # legs/paws not raised in front of the head
    for side in ("l", "r"):
        if not p[f"paw_{side}_front"]:
            _leg(d, p, side)
    if p["tail_front"]:
        line(d, tail, FUR, p["tail_w"])
        ell(d, *tail[-1], p["tail_w"] / 2, p["tail_w"] / 2, FUR)
    m = np.asarray(img.split()[3])
    bib.putalpha(Image.fromarray(np.minimum(np.asarray(bib.split()[3]), m)))
    img = Image.alpha_composite(img, bib)
    img = shade(img, 0, 0)
    img = fur_texture(img, 11, 2400, (p["bx"], p["by"]), (10, 120, 238, 318))
    img = _leg_contours(img, p)
    return img


def _leg(d, p, side):
    sx, sy, px, py = p[f"s{side}x"], p[f"s{side}y"], p[f"p{side}x"], p[f"p{side}y"]
    capsule(d, sx, sy, px, py - 4, p["leg_w"], FUR)
    ell(d, px, py, p["paw_rx"], p["paw_ry"], FUR)


def _leg_contours(img, p):
    """Soft dark separation between the legs, plus toe lines."""
    m = img.split()[3]
    over = Image.new("RGBA", img.size, (0, 0, 0, 0))
    d = ImageDraw.Draw(over)
    if not p["paw_l_front"] and not p["paw_r_front"] and abs(p["plx"] - p["prx"]) < 70:
        mx = (p["slx"] + p["srx"]) / 2
        line(d, [(mx, min(p["sly"], p["sry"]) - 6), ((p["plx"] + p["prx"]) / 2, max(p["ply"], p["pry"]))],
             FUR_DARK + (230,), 3)
    over = over.filter(ImageFilter.GaussianBlur(_s(2.5)))
    over.putalpha(Image.fromarray(np.minimum(np.asarray(over.split()[3]), np.asarray(m))))
    img = Image.alpha_composite(img, over)
    if p["toes"]:
        d = ImageDraw.Draw(img)
        for side in ("l", "r"):
            if p[f"paw_{side}_front"]:
                continue
            px, py = p[f"p{side}x"], p[f"p{side}y"]
            for dx in (-7, 7):
                line(d, [(px + dx, py - 4), (px + dx, py + 5)], FUR_DARK + (255,), 1.4)
    return img


def front_paws_layer(p):
    """Paws raised in front of the face (grooming/playing)."""
    sides = [s for s in ("l", "r") if p[f"paw_{s}_front"]]
    if not sides:
        return None
    img = Image.new("RGBA", (_s(W), _s(H)), (0, 0, 0, 0))
    d = ImageDraw.Draw(img)
    for side in sides:
        sx, sy, px, py = p[f"s{side}x"], p[f"s{side}y"], p[f"p{side}x"], p[f"p{side}y"]
        capsule(d, sx, sy, px, py, p["leg_w"] * 0.78, FUR)
        ell(d, px, py, p["paw_rx"] * 0.95, p["paw_ry"] * 1.25, FUR)
    img = shade(img, 0, 0)
    img = fur_texture(img, 23, 700, (p["bx"], p["by"]), (40, 100, 220, 318))
    d = ImageDraw.Draw(img)
    for side in sides:
        px, py = p[f"p{side}x"], p[f"p{side}y"]
        # paw pad hint
        ell(d, px, py + 3, 7, 5, (150, 120, 128, 255))
    return img


# --- head layer (rendered in local coords, then rotated) --------------------
HL = 200  # head canvas size in units; head centre at (HL/2, HL/2)


def head_layer(p):
    c = HL / 2
    img = Image.new("RGBA", (_s(HL), _s(HL)), (0, 0, 0, 0))
    d = ImageDraw.Draw(img)

    def P(x, y):  # local -> canvas
        return (c + x, c + y)

    ear_l, ear_r = _wind_ears(p)
    # ears, each rotated about its base by ear_l / ear_r degrees
    for side, ang in ((-1, ear_l), (1, ear_r)):
        pts = [(side * 70, -16), (side * 56, -74), (side * 14, -46)]
        bx_, by_ = side * 42, -31
        a = math.radians(ang * side)
        rp = [(bx_ + (x - bx_) * math.cos(a) - (y - by_) * math.sin(a),
               by_ + (x - bx_) * math.sin(a) + (y - by_) * math.cos(a)) for x, y in pts]
        poly(d, [P(*q) for q in rp], FUR)
    ell(d, *P(0, 0), 74, 62, FUR)
    ell(d, *P(-36, 22), 44, 34, FUR)
    ell(d, *P(36, 22), 44, 34, FUR)
    img = shade(img, p["hx"] - c, p["hy"] - c)
    img = fur_texture(img, 7, 1500, P(0, 0), (c - 90, c - 85, c + 90, c + 70))
    d = ImageDraw.Draw(img)

    # inner ears (rotate with ears)
    for side, ang in ((-1, ear_l), (1, ear_r)):
        pts = [(side * 56, -26), (side * 52, -60), (side * 26, -41)]
        bx_, by_ = side * 42, -31
        a = math.radians(ang * side)
        rp = [(bx_ + (x - bx_) * math.cos(a) - (y - by_) * math.sin(a),
               by_ + (x - bx_) * math.sin(a) + (y - by_) * math.cos(a)) for x, y in pts]
        poly(d, [P(*q) for q in rp], EAR_IN)

    for ex in (-32, 32):
        _eye(img, d, P, ex, 0, p)
        d = ImageDraw.Draw(img)

    # muzzle
    ell(d, *P(-11, 34), 14, 11, MUZZLE)
    ell(d, *P(11, 34), 14, 11, MUZZLE)
    mo = p["mouth"]
    if mo > 0.02:
        # open mouth (yawn / meow): dark oval under the nose, tongue at bottom
        mh = 4 + 14 * mo
        ell(d, *P(0, 36 + mh / 2), 7 + 5 * mo, mh / 2 + 2, MUZZLE)
        ell(d, *P(0, 34 + mh / 2), 5 + 4 * mo, mh / 2, MOUTH_IN)
        ell(d, *P(0, 34 + mh * 0.85), 4 + 2.5 * mo, mh * 0.22 + 1, TONGUE)
    else:
        ell(d, *P(0, 44), 9, 6, MUZZLE)
    # nose
    poly(d, [P(-9, 20), P(9, 20), P(0, 30)], NOSE)
    ell(d, *P(0, 21), 9, 3, NOSE)
    if mo <= 0.02:
        line(d, [P(0, 30), P(0, 36)], FUR_DARK + (255,), 1.6)
        line(d, [P(0, 36), P(-7, 41), P(-14, 38)], FUR_DARK + (255,), 1.6)
        line(d, [P(0, 36), P(7, 41), P(14, 38)], FUR_DARK + (255,), 1.6)
    if p["tongue"] > 0.02:
        tl = 3 + 7 * p["tongue"]
        ell(d, *P(0, 38 + tl / 2), 4.5, tl / 2 + 1, TONGUE)
        line(d, [P(0, 39), P(0, 37 + tl)], (180, 90, 104, 255), 0.8)
    for x, y in [(-17, 32), (-20, 37), (-14, 39), (17, 32), (20, 37), (14, 39)]:
        ell(d, *P(x, y), 1, 1, FUR_DARK)
    wc = (235, 235, 238, 210)
    wind, wdir, flut = p["wind"], p["wdir"], p["flut"]
    for side in (-1, 1):
        for i, dy in enumerate((-4, 1, 6)):
            x0, y0 = side * 20, 35 + dy * 0.4
            pts = []
            for k in range(0, 60, 4):
                u = k / 56
                # breeze: whiskers swept downwind, fluttering (alternate whiskers out of phase)
                ox = wdir * wind * 26 * u ** 1.4
                wave = (flut - 0.5) * 2 * (1 if (i + (side > 0)) % 2 else -1)
                oy = wind * (wave * 9 * u + (1 - abs(wdir)) * 12 * u)
                pts.append(P(x0 + side * k + ox, y0 + dy * k / 14 + 0.004 * k * k + oy))
            line(d, pts, wc, 1.1)
    if wind > 0.02:
        # fur tuft on top of the head lifts and flicks downwind
        for j, tx in enumerate((-16, -8, 0, 8, 16)):
            lean = wdir * wind * (12 + 6 * (flut - 0.5) * (1 if j % 2 else -1))
            lift = wind * (9 + 4 * flut * (1 if j % 2 else 0.5))
            y0 = -60 + abs(tx) * 0.08
            col = (FUR if j % 2 else FUR_LIGHT) + (255,)
            poly(d, [P(tx - 3, y0 + 2), P(tx + 3, y0 + 2), P(tx + lean, y0 - lift)], col)
    return img


def _wind_ears(p):
    """Ears fold back in the breeze: the windward ear more, with flutter."""
    wind, wdir, flut = p["wind"], p["wdir"], p["flut"]
    fl = (flut - 0.5) * 2 * 3 * wind
    if wind <= 0.0:
        return p["ear_l"], p["ear_r"]
    if abs(wdir) < 0.5:   # from above: both ears flatten a little
        return p["ear_l"] + 14 * wind + fl, p["ear_r"] + 14 * wind - fl
    if wdir > 0:          # fan on the left: viewer-left ear is windward
        return p["ear_l"] + 26 * wind + fl, p["ear_r"] + 8 * wind
    return p["ear_l"] + 8 * wind, p["ear_r"] + 26 * wind - fl


def _eye(img, d, P, ex, ey, p):
    if p["happy"] > 0.5:
        # content closed eyes: upward arc  ^
        pts = [P(ex + k, ey + 2 - 7 * (1 - (k / 15) ** 2)) for k in range(-15, 16, 3)]
        line(d, pts, EYE_RIM + (255,), 2.4)
        return
    ell(d, *P(ex, ey), 19, 18, EYE_RIM)
    ell(d, *P(ex, ey), 16, 15, EYE)
    ell(d, *P(ex + p["pdx"] * 0.6, ey + 2 + p["pdy"] * 0.6), 11, 10, EYE_IN)
    ell(d, *P(ex + p["pdx"], ey + p["pdy"]), p["pw"], 12 - max(0, p["pw"] - 5.5) * 0.3, (10, 10, 12))
    ell(d, *P(ex - 6, ey - 6), 3.5, 3.5, (255, 255, 255))
    ell(d, *P(ex + 5, ey + 7), 1.6, 1.6, (255, 240, 220))
    lid = p["lid"]
    if lid <= 0.01:
        return
    cx, cy = P(ex, ey)
    col = img.getpixel((int(_s(cx)), int(_s(cy - 24))))[:3]
    if lid >= 0.99:
        edge, half, sag = cy + 1, 17, 6
        cover_to = cy + 20
    else:
        edge = cy - 19 + 38 * lid
        half = math.sqrt(max(0.0, 1 - ((edge - cy) / 19) ** 2)) * 20
        sag = 4 * lid
        cover_to = edge
    layer = Image.new("RGBA", img.size, (0, 0, 0, 0))
    ImageDraw.Draw(layer).rectangle([_s(cx - 21), _s(cy - 21), _s(cx + 21), _s(cover_to)], fill=col + (255,))
    m = Image.new("L", img.size, 0)
    ell(ImageDraw.Draw(m), cx, cy, 20, 19, 255)
    layer.putalpha(Image.fromarray(np.minimum(np.asarray(layer.split()[3]), np.asarray(m))))
    img.alpha_composite(layer)
    pts = [(cx + half * k / 10, edge + sag * (1 - (k / 10) ** 2)) for k in range(-10, 11)]
    line(ImageDraw.Draw(img), pts, EYE_RIM + (255,), 2.2)


def bowl_layer(alpha):
    img = Image.new("RGBA", (_s(W), _s(H)), (0, 0, 0, 0))
    d = ImageDraw.Draw(img)
    ell(d, 120, 290, 44, 12, BOWL_DARK)
    ell(d, 120, 288, 38, 8, FOOD)
    for x, y in [(104, 286), (114, 289), (126, 285), (136, 288), (120, 291)]:
        ell(d, x, y, 3, 2, (120, 76, 44))
    d.polygon([(_s(76), _s(290)), (_s(164), _s(290)), (_s(154), _s(312)), (_s(86), _s(312))], fill=BOWL)
    ell(d, 120, 312, 34, 5, BOWL)
    line(d, [(84, 296), (156, 296)], (226, 120, 104, 255), 1.6)
    if alpha < 1:
        a = np.asarray(img.split()[3]).astype(np.float32) * alpha
        img.putalpha(Image.fromarray(a.astype(np.uint8)))
    return img


def _fade(img, alpha):
    if alpha < 1:
        a = np.asarray(img.split()[3]).astype(np.float32) * alpha
        img.putalpha(Image.fromarray(a.astype(np.uint8)))
    return img


def litter_back_layer(alpha):
    """The litter box seen from the front: sand and the far rim, behind Mè."""
    img = Image.new("RGBA", (_s(W), _s(H)), (0, 0, 0, 0))
    d = ImageDraw.Draw(img)
    ell(d, 120, 286, 70, 16, TRAY_DARK)
    ell(d, 120, 288, 64, 12, SAND)
    for x, y in [(86, 289), (102, 293), (121, 285), (140, 292), (156, 288), (112, 289), (132, 289)]:
        ell(d, x, y, 3, 1.6, SAND_DARK)
    return _fade(img, alpha)


def litter_front_layer(alpha):
    """Front wall of the litter box, in front of Mè's paws, with a little scoop of sand heaped on it."""
    img = Image.new("RGBA", (_s(W), _s(H)), (0, 0, 0, 0))
    d = ImageDraw.Draw(img)
    d.polygon([(_s(50), _s(292)), (_s(190), _s(292)), (_s(182), _s(316)), (_s(58), _s(316))], fill=TRAY)
    d.polygon([(_s(50), _s(292)), (_s(190), _s(292)), (_s(188), _s(299)), (_s(52), _s(299))], fill=TRAY_LIGHT)
    ell(d, 120, 316, 62, 4, TRAY_DARK)
    line(d, [(60, 307), (180, 307)], TRAY_DARK + (255,), 1.6)
    return _fade(img, alpha)


def butterfly_layer(p):
    """Small yellow butterfly at screen position (bfx, bfy) (not scaled with the cat)."""
    img = Image.new("RGBA", (_s(W), _s(H)), (0, 0, 0, 0))
    d = ImageDraw.Draw(img)
    a = int(255 * min(1.0, p["bf"]))
    x, y = p["bfx"], p["bfy"]
    k = 0.25 + 0.75 * abs(math.cos(math.pi * p["bfw"]))  # wing opening
    for sgn in (-1, 1):
        ell(d, x + sgn * 6 * k, y - 3, 6.5 * k, 6, BF_WING + (a,))
        ell(d, x + sgn * 4.5 * k, y + 4, 4.5 * k, 4, BF_WING + (a,))
        ell(d, x + sgn * 6 * k, y - 3, 2.2 * k, 2.2, BF_SPOT + (a,))
    ell(d, x, y, 1.4, 6, BF_BODY + (a,))
    line(d, [(x - 0.5, y - 6), (x - 3, y - 11)], BF_BODY + (a,), 0.8)
    line(d, [(x + 0.5, y - 6), (x + 3, y - 11)], BF_BODY + (a,), 0.8)
    return img


# --- side view (profile, facing right) -------------------------------------------------
def _hind_leg(d, hipx, hipy, px, py, w, col):
    """Cat hind leg in profile: thigh, shin back down to the hock, foot forward to the paw."""
    hockx, hocky = px - 9, py - 26
    ell(d, hipx, hipy, w * 1.05, w * 1.25, col)
    capsule(d, hipx - 2, hipy + w * 0.5, hockx, hocky, w * 0.78, col)
    capsule(d, hockx, hocky, px, py - 3, w * 0.62, col)
    ell(d, px + 3, py, w * 0.62, w * 0.36, col)


def _front_leg(d, sx, sy, px, py, w, col):
    capsule(d, sx, sy, px, py - 4, w, col)
    ell(d, px + 3, py, w * 0.62, w * 0.36, col)


def side_body_layer(p):
    img = Image.new("RGBA", (_s(W), _s(H)), (0, 0, 0, 0))
    d = ImageDraw.Draw(img)
    bx, by, brx, bry = p["bx"], p["by"], p["brx"], p["bry"]
    lw = p["leg_w"]
    hipx, hipy = bx - brx * 0.55, by + bry * 0.05
    # far legs, darker (further away)
    _front_leg(d, p["srx"], p["sry"], p["prx"], p["pry"], lw * 0.9, HIND)
    _hind_leg(d, hipx + 6, hipy, p["hprx"], p["hpry"], lw * 0.9, HIND)
    tail = bezier((p["t0x"], p["t0y"]), (p["t1x"], p["t1y"]), (p["t2x"], p["t2y"]), (p["t3x"], p["t3y"]))
    line(d, tail, FUR, p["tail_w"])
    ell(d, *tail[-1], p["tail_w"] / 2, p["tail_w"] / 2, FUR)
    # torso: long body, rounder chest in front and rump behind, neck up to the head
    ell(d, bx, by, brx, bry, FUR)
    ell(d, bx + brx * 0.55, by - bry * 0.1, bry * 1.0, bry * 1.05, FUR)
    ell(d, hipx, by, bry * 0.95, bry * 1.0, FUR)
    capsule(d, bx + brx * 0.6, by - bry * 0.4, p["hx"] - 10, p["hy"] + 18, bry * 1.2, FUR)
    # near legs
    _hind_leg(d, hipx, hipy, p["hplx"], p["hply"], lw, FUR)
    _front_leg(d, p["slx"], p["sly"], p["plx"], p["ply"], lw, FUR)
    # lighter chest
    bib = Image.new("RGBA", img.size, (0, 0, 0, 0))
    ell(ImageDraw.Draw(bib), bx + brx * 0.78, by - bry * 0.05, bry * 0.5, bry * 0.7, FUR_LIGHT + (90,))
    bib = bib.filter(ImageFilter.GaussianBlur(_s(6)))
    m = np.asarray(img.split()[3])
    bib.putalpha(Image.fromarray(np.minimum(np.asarray(bib.split()[3]), m)))
    img = Image.alpha_composite(img, bib)
    img = shade(img, 0, 0)
    img = fur_texture(img, 13, 2000, (bx, by), (0, 100, 240, 318))
    d = ImageDraw.Draw(img)
    # a soft line where the near thigh meets the belly, and toe lines on the near paws
    for px, py in ((p["plx"], p["ply"]), (p["hplx"], p["hply"])):
        for dx in (0, 7):
            line(d, [(px + dx + 2, py - 3), (px + dx + 3, py + 4)], FUR_DARK + (255,), 1.3)
    return img


def side_head_layer(p):
    """Head in profile, facing right, in local coords (centre of the HL canvas)."""
    c = HL / 2
    img = Image.new("RGBA", (_s(HL), _s(HL)), (0, 0, 0, 0))
    d = ImageDraw.Draw(img)

    def P(x, y):
        return (c + x, c + y)

    def ear(pts, base, ang):
        a = math.radians(ang)
        return [P(base[0] + (x - base[0]) * math.cos(a) - (y - base[1]) * math.sin(a),
                  base[1] + (x - base[0]) * math.sin(a) + (y - base[1]) * math.cos(a)) for x, y in pts]

    # far ear (darker, a little forward), then skull, cheek, muzzle, near ear
    poly(d, ear([(2, -30), (18, -66), (30, -26)], (16, -28), -p["ear_r"]), HIND)
    ell(d, *P(0, 0), 40, 36, FUR)
    ell(d, *P(4, 14), 36, 28, FUR)
    ell(d, *P(34, 12), 17, 14, FUR)
    near = [(-28, -18), (-14, -68), (8, -30)]
    poly(d, ear(near, (-10, -24), -p["ear_l"]), FUR)
    img = shade(img, p["hx"] - c, p["hy"] - c)
    img = fur_texture(img, 9, 900, P(0, 0), (c - 60, c - 80, c + 60, c + 50))
    d = ImageDraw.Draw(img)
    poly(d, ear([(-21, -24), (-14, -56), (0, -31)], (-10, -24), -p["ear_l"]), EAR_IN)
    # muzzle, nose, mouth, chin
    ell(d, *P(38, 17), 12, 8, MUZZLE)
    poly(d, [P(46, 2), P(53, 6), P(50, 11), P(44, 9)], NOSE)
    mo = p["mouth"]
    if mo > 0.02:
        mh = 4 + 10 * mo
        poly(d, [P(46, 19), P(30, 21), P(42, 21 + mh)], MOUTH_IN)
        ell(d, *P(40, 20 + mh * 0.7), 4, 2 + mh * 0.2, TONGUE)
    else:
        line(d, [P(49, 12), P(47, 19), P(40, 23), P(32, 21)], FUR_DARK + (255,), 1.6)
    ell(d, *P(36, 27), 9, 4, FUR)
    for x, y in [(36, 14), (40, 18), (33, 19)]:
        ell(d, *P(x, y), 1, 1, FUR_DARK)
    # eye: almond, pupil looking ahead
    ex, ey = 20, -4
    if p["happy"] > 0.5:
        line(d, [P(ex + k, ey + 2 - 6 * (1 - (k / 11) ** 2)) for k in range(-11, 12, 2)], EYE_RIM + (255,), 2.4)
    else:
        ell(d, *P(ex, ey), 12, 13, EYE_RIM)
        ell(d, *P(ex + 1, ey), 9.5, 10.5, EYE)
        ell(d, *P(ex + 2, ey + 2), 6.5, 7, EYE_IN)
        ell(d, *P(ex + 4 + p["pdx"] * 0.3, ey + p["pdy"] * 0.3), p["pw"] * 0.45, 8.5, (10, 10, 12))
        ell(d, *P(ex - 1, ey - 5), 2.6, 2.6, (255, 255, 255))
        lid = p["lid"]
        if lid > 0.01:
            cx, cy = P(ex, ey)
            col = img.getpixel((int(_s(cx - 2)), int(_s(cy - 18))))[:3]
            edge = cy - 14 + 27 * min(lid, 1.0)
            layer = Image.new("RGBA", img.size, (0, 0, 0, 0))
            ImageDraw.Draw(layer).rectangle([_s(cx - 14), _s(cy - 15), _s(cx + 14), _s(edge)], fill=col + (255,))
            mm = Image.new("L", img.size, 0)
            ell(ImageDraw.Draw(mm), cx, cy, 13, 14, 255)
            layer.putalpha(Image.fromarray(np.minimum(np.asarray(layer.split()[3]), np.asarray(mm))))
            img.alpha_composite(layer)
            d = ImageDraw.Draw(img)
            line(d, [(cx - 12 + k * 2.4, edge + 2 * (1 - ((k - 5) / 5) ** 2)) for k in range(11)], EYE_RIM + (255,), 2)
    d = ImageDraw.Draw(img)
    wc = (235, 235, 238, 210)
    for dy in (-3, 2, 7):
        pts = [P(38 + k, 15 + dy * 0.3 + dy * k / 16 + 0.005 * k * k) for k in range(0, 40, 4)]
        line(d, pts, wc, 1.1)
    return img


SIDE_HEAD = 1.18


def side_cat_layer(p):
    cat = side_body_layer(p)
    head = side_head_layer(p)
    n = int(round(head.size[0] * SIDE_HEAD))  # British Shorthair: big round head
    head = head.resize((n, n), Image.LANCZOS).crop(((n - head.size[0]) // 2,) * 2 + ((n + head.size[0]) // 2,) * 2)
    if abs(p["tilt"]) > 0.01:
        head = head.rotate(p["tilt"], resample=Image.BICUBIC, center=(_s(HL / 2), _s(HL / 2)))
    hl = Image.new("RGBA", cat.size, (0, 0, 0, 0))
    hl.paste(head, (int(round(_s(p["hx"] - HL / 2))), int(round(_s(p["hy"] - HL / 2)))))
    cat.alpha_composite(hl)
    return cat


# --- compose ----------------------------------------------------------------
def _place(layer):
    """Scale a full-size layer by CAT_SCALE about CAT_ORIGIN."""
    if CAT_SCALE == 1.0:
        return layer
    k = 1.0 / CAT_SCALE
    ox, oy = _s(CAT_ORIGIN[0]), _s(CAT_ORIGIN[1])
    return layer.transform(layer.size, Image.AFFINE, (k, 0, ox * (1 - k), 0, k, oy * (1 - k)),
                           resample=Image.BICUBIC)


def render_cat_rgba(p):
    """Mè alone (placed/scaled) on a transparent layer, for compositing tests."""
    cat = body_layer(p)
    return _place(cat)

def render_scene(bush=True, night=False):
    """The empty room (no cat, no shadow), through the same resampling as render()."""
    return background(bush, night).copy().convert("RGB").resize((W, H), Image.LANCZOS)


def render(p, bush=True, night=False):
    """Return a 240x320 RGB PIL image for pose dict p (bush=False: plain wall, for sprites).
    night=True: the same picture at night (same shapes, only colours differ)."""
    if p["side"] < 0:  # facing left = mirror image (the plain wall is the same in every column)
        assert not bush, "left-facing side poses are sprites only"
        return render(dict(p, side=1), bush, night).transpose(Image.FLIP_LEFT_RIGHT)
    bg = background(bush, night).copy()
    lit = (lambda im: tint(im, NIGHT_TINT)) if night else (lambda im: im)
    # ground shadow follows body width, fades when jumping
    sh = Image.new("RGBA", bg.size, (0, 0, 0, 0))
    sw = max(p["brx"] + 28, 100)
    shx = (p["plx"] + p["hplx"]) / 2 if p["side"] else p["bx"] + 8
    ell(ImageDraw.Draw(sh), shx, 306, sw, 12,
        (SHADOW_NIGHT if night else SHADOW_DAY) + (int((90 - min(40, abs(p["jump"]) * 4)) * p["shadow"]),))
    sh = sh.filter(ImageFilter.GaussianBlur(_s(4)))
    bg.alpha_composite(_place(sh))

    if p["litter"] > 0.005:
        bg.alpha_composite(lit(_place(litter_back_layer(p["litter"]))))
    if p["side"]:
        cat = side_cat_layer(p)
    else:
        cat = body_layer(p)
        head = head_layer(p)
        if abs(p["tilt"]) > 0.01:
            head = head.rotate(p["tilt"], resample=Image.BICUBIC, center=(_s(HL / 2), _s(HL / 2)))
        hl = Image.new("RGBA", cat.size, (0, 0, 0, 0))
        hl.paste(head, (int(round(_s(p["hx"] - HL / 2))), int(round(_s(p["hy"] - HL / 2)))))
        cat.alpha_composite(hl)
    paws = None if p["side"] else front_paws_layer(p)
    if paws is not None:
        cat.alpha_composite(paws)
    if p["flip"]:
        cat = cat.transpose(Image.FLIP_LEFT_RIGHT)
    if p["jump"]:
        cat = cat.transform(cat.size, Image.AFFINE, (1, 0, 0, 0, 1, _s(p["jump"])), resample=Image.BICUBIC)
    if p["bowl"] > 0.005:
        cat.alpha_composite(bowl_layer(p["bowl"]))
    if p["litter"] > 0.005:
        cat.alpha_composite(litter_front_layer(p["litter"]))
    bg.alpha_composite(lit(_place(cat)))
    if p["bf"] > 0.01:
        bg.alpha_composite(lit(butterfly_layer(p)))
    out = bg.convert("RGB").resize((W, H), Image.LANCZOS)
    if p["light"] < 0.999:
        arr = np.asarray(out).astype(np.float32) * p["light"]
        out = Image.fromarray(np.clip(arr, 0, 255).astype(np.uint8))
    return out
