"""Fans for Mè's room, drawn in the top band of the screen (y < FAN_BAND_H).

Each model renders a full band image for a state:
  speed  0..3   (0 = off; shown by indicator lights / dial / keys)
  angle  index into the model's oscillation yaw list
  phase  blade (or louver) rotation index for that speed
The asset builder diffs these images to find the indicator rect and the head
rect and stores crops, so the firmware can draw any state in any order.
"""
import math

import numpy as np
from PIL import Image, ImageDraw, ImageFilter

import catmodel
from catmodel import FAN_BAND_H, S, W, background

BH = FAN_BAND_H

OUTLINE = (70, 74, 82, 255)
WHITE = (238, 238, 232, 255)
GRILLE = (150, 156, 166, 255)
LED_OFF = (150, 150, 150, 255)
LED_ON = (60, 210, 90, 255)
LED_HI = (255, 120, 40, 255)
WOOD = (176, 126, 80, 255)
WOOD_DARK = (128, 88, 54, 255)


def _s(v):
    return v * S


def _w(v):
    return max(1, int(round(v * S)))


def ell(d, cx, cy, rx, ry, fill, outline=None, width=1.0):
    d.ellipse([_s(cx - rx), _s(cy - ry), _s(cx + rx), _s(cy + ry)], fill=fill, outline=outline,
              width=max(1, int(_s(width))) if outline else 0)


def rect(d, x0, y0, x1, y1, fill, r=0, outline=None, width=1.0):
    d.rounded_rectangle([_s(x0), _s(y0), _s(x1), _s(y1)], radius=_s(r), fill=fill, outline=outline,
                        width=max(1, int(_s(width))) if outline else 0)


def line(d, pts, fill, w):
    d.line([(_s(x), _s(y)) for x, y in pts], fill=fill, width=max(1, int(round(_s(w)))), joint="curve")


def poly(d, pts, fill):
    d.polygon([(_s(x), _s(y)) for x, y in pts], fill=fill)


# speed level -> (number of phase frames, blur degrees, phase step degrees, ms per frame)
# the rotation symmetry period is 360/n_blades; phases cover exactly one period.
def speed_table(period):
    return {
        0: dict(n=1, blur=0, step=0, ms=1000),
        1: dict(n=6, blur=0, step=period / 6, ms=80),
        2: dict(n=3, blur=period * 0.28, step=period / 3, ms=55),
        3: dict(n=2, blur=period * 0.85, step=period / 2, ms=40),
    }


# --- generic frontal fan disc ------------------------------------------------------
def blades_layer(r, angle, blur, color, n=3, shape=0.42):
    """n blades (petal shapes) of radius r centred in a (2r+4)^2 canvas,
    rotated by `angle` degrees, rotationally motion-blurred over `blur` degrees."""
    size = _s(2 * r + 4)
    c = size / 2
    acc = np.zeros((size, size, 4), np.float32)
    k = 1 if blur <= 0 else max(3, int(blur / 6))
    for i in range(k):
        a0 = angle + (blur * (i / (k - 1) - 0.5) if k > 1 else 0)
        img = Image.new("RGBA", (size, size), (0, 0, 0, 0))
        d = ImageDraw.Draw(img)
        for b in range(n):
            a = math.radians(a0 + b * 360 / n)
            pts = []
            for t in range(0, 41):
                u = t / 40  # along the blade outline (0 -> tip -> 0)
                ang = (u - 0.5) * 2 * math.pi * shape / 2  # half-width angle
                rr = _s(r * 0.95) * (math.sin(u * math.pi) ** 0.6) + _s(4)
                pts.append((c + rr * math.cos(a + ang * (1 - 0.3 * u)), c + rr * math.sin(a + ang * (1 - 0.3 * u))))
            d.polygon(pts, fill=color)
        acc += np.asarray(img).astype(np.float32)
    acc /= k
    if blur > 0:  # blurred blades read as a translucent disc
        acc[..., 3] = np.minimum(acc[..., 3] * (1.0 + blur / 120), 255)
    return Image.fromarray(acc.astype(np.uint8), "RGBA")


def fan_disc(r, angle, blur, blade_color, rim_color, hub_color, n_blades=3):
    """Frontal fan head: back grille, blades, hub, front grille."""
    size = _s(2 * r + 4)
    c = size / 2
    img = Image.new("RGBA", (size, size), (0, 0, 0, 0))
    d = ImageDraw.Draw(img)
    d.ellipse([c - _s(r), c - _s(r), c + _s(r), c + _s(r)], fill=(205, 210, 214, 120))
    img.alpha_composite(blades_layer(r - 2, angle, blur, blade_color, n_blades))
    d = ImageDraw.Draw(img)
    d.ellipse([c - _s(r * 0.22), c - _s(r * 0.22), c + _s(r * 0.22), c + _s(r * 0.22)], fill=hub_color,
              outline=OUTLINE, width=_w(0.8))
    # front grille: rings + spokes
    for fr in (0.45, 0.72):
        d.ellipse([c - _s(r * fr), c - _s(r * fr), c + _s(r * fr), c + _s(r * fr)], outline=GRILLE[:3] + (170,),
                  width=_w(0.7))
    for k in range(18):
        a = math.radians(k * 20)
        d.line([(c + _s(r * 0.25) * math.cos(a), c + _s(r * 0.25) * math.sin(a)),
                (c + _s(r) * math.cos(a), c + _s(r) * math.sin(a))], fill=GRILLE[:3] + (150,), width=_w(0.6))
    d.ellipse([c - _s(r), c - _s(r), c + _s(r), c + _s(r)], outline=rim_color, width=_w(2.2))
    d.ellipse([c - _s(r * 0.14), c - _s(r * 0.14), c + _s(r * 0.14), c + _s(r * 0.14)], fill=rim_color)
    return img


def place_disc(band, disc, cx, cy, yaw_deg, pitch=0.92):
    """Paste a frontal disc turned by yaw (horizontal foreshortening)."""
    sx = max(0.3, math.cos(math.radians(yaw_deg)))
    w, h = disc.size
    nd = disc.resize((max(1, int(w * sx)), max(1, int(h * pitch))), Image.LANCZOS)
    band.alpha_composite(nd, (int(_s(cx) - nd.size[0] / 2), int(_s(cy) - nd.size[1] / 2)))


_KEY = False  # True: draw on black, to matte the fan out of its wall (see render_pair)


def new_band():
    if _KEY:
        return Image.new("RGBA", (_s(W), _s(BH)), (0, 0, 0, 255))
    return background().crop((0, 0, _s(W), _s(BH))).copy()


def render_pair(model, speed, ai, phase, blur):
    """(day, night) band images of one fan state. Night: the fan matted out of the day wall
    (rendered again on black: alpha = 1 - (day - black) / wall), moonlit, on the night wall."""
    global _KEY
    day = model.render(speed, ai, phase, blur)
    _KEY = True
    try:
        key = model.render(speed, ai, phase, blur)
    finally:
        _KEY = False
    d, k = day.astype(np.float32), key.astype(np.float32)
    wd = np.asarray(catmodel.render_scene(False))[:BH].astype(np.float32)
    wn = np.asarray(catmodel.render_scene(False, night=True))[:BH].astype(np.float32)
    a = np.clip(1 - ((d - k) / np.maximum(wd, 1)).mean(-1, keepdims=True), 0, 1)
    night = k * np.array(catmodel.NIGHT_TINT, np.float32) + (1 - a) * wn
    return day, np.clip(night + 0.5, 0, 255).astype(np.uint8)


def finish(band):
    return np.asarray(band.convert("RGB").resize((W, BH), Image.LANCZOS))


def leds(d, x, y, speed, vertical=True, gap=9):
    for i in range(3):
        lit = speed == i + 1
        cx, cy = (x, y + i * gap) if vertical else (x + i * gap, y)
        col = (LED_HI if i == 2 else LED_ON) if lit else LED_OFF
        ell(d, cx, cy, 2.6, 2.6, col, outline=OUTLINE, width=0.5)


# --- models -------------------------------------------------------------------
class Wall:
    """Quạt treo tường: top-left, oscillating, pull cord, 3-light control box."""
    name = "wall"
    window = (148, 9, 78, 68)  # x, y, w, h: the sky window (drawn by the firmware, MeSky), clear wall only
    wdir = 1
    yaws = [5, 18, 30, 42, 55]
    aim = [0.0, 0.0, 0.4, 0.8, 1.0]  # breeze strength at Mè per angle index
    period = 120

    def render(self, speed, ai, phase, blur):
        band = new_band()
        d = ImageDraw.Draw(band)
        # control box with 3 lights
        rect(d, 4, 34, 20, 80, WHITE, r=3, outline=OUTLINE, width=0.8)
        leds(d, 12, 46, speed, gap=11)
        # bracket + pull cord
        rect(d, 26, 4, 46, 14, WHITE, r=2, outline=OUTLINE, width=0.8)
        line(d, [(36, 12), (40, 30)], (190, 194, 200, 255), 4)
        line(d, [(29, 14), (27, 76)], (120, 110, 100, 255), 0.8)
        ell(d, 27, 79, 2.2, 3.2, (200, 60, 60, 255), outline=OUTLINE, width=0.4)
        yaw = self.yaws[ai]
        cx, cy, r = 62, 46, 31
        # motor housing behind the disc, opposite the facing direction
        hx = cx - 15 * math.sin(math.radians(yaw))
        ell(d, hx, cy - 2, 13, 15, WHITE, outline=OUTLINE, width=0.8)
        disc = fan_disc(r, phase, blur, (120, 180, 225, 215), (60, 120, 190, 255), WHITE)
        place_disc(band, disc, cx, cy, yaw)
        return finish(band)


class Ceiling:
    """Quạt trần: three wooden blades in perspective, wall dial regulator."""
    name = "ceil"
    window = (144, 52, 84, 37)  # x, y, w, h: the sky window (drawn by the firmware, MeSky), clear wall only
    wdir = 0
    yaws = [0]
    aim = [1.0]
    period = 120

    def render(self, speed, ai, phase, blur):
        band = new_band()
        d = ImageDraw.Draw(band)
        # wall regulator dial (0..3)
        ell(d, 16, 65, 12, 12, WHITE, outline=OUTLINE, width=0.8)
        for i in range(4):
            a = math.radians(-210 + i * 80)
            ell(d, 16 + 9.5 * math.cos(a), 65 + 9.5 * math.sin(a), 1.2, 1.2, (110, 110, 110, 255))
        a = math.radians(-210 + speed * 80)
        ell(d, 16, 65, 6.5, 6.5, (210, 214, 220, 255), outline=OUTLINE, width=0.6)
        line(d, [(16, 65), (16 + 7 * math.cos(a), 65 + 7 * math.sin(a))], (200, 50, 50, 255), 1.6)
        ell(d, 26, 55, 1.8, 1.8, LED_ON if speed else LED_OFF)
        # canopy + rod
        rect(d, 110, 0, 130, 4, WHITE, r=1, outline=OUTLINE, width=0.6)
        line(d, [(120, 3), (120, 16)], (180, 184, 190, 255), 3)
        cx, cy = 120, 24
        acc = np.zeros((_s(BH), _s(W), 4), np.float32)
        k = 1 if blur <= 0 else max(3, int(blur / 5))
        for i in range(k):
            a0 = phase + (blur * (i / (k - 1) - 0.5) if k > 1 else 0)
            lay = Image.new("RGBA", band.size, (0, 0, 0, 0))
            ld = ImageDraw.Draw(lay)
            blades = sorted(range(3), key=lambda b: math.sin(math.radians(a0 + b * 120)))
            for b in blades:  # back blades first
                a = math.radians(a0 + b * 120)
                L = 100
                ca, sa = math.cos(a), math.sin(a)
                # blade in the horizontal plane, projected with y squash 0.2
                outline = [(0.15, -3), (0.4, -7), (1.0, -8), (1.02, 0), (1.0, 8), (0.4, 7), (0.15, 3)]
                p2 = []
                for u, wv in outline:
                    x = u * L * ca - wv * sa
                    y = u * L * sa + wv * ca
                    p2.append((cx + x, cy + 2 + y * 0.2))
                ld.polygon([(_s(x), _s(y)) for x, y in p2], fill=WOOD if sa > -0.2 else WOOD_DARK)
            acc += np.asarray(lay).astype(np.float32)
        acc /= k
        if blur > 0:
            acc[..., 3] = np.minimum(acc[..., 3] * (1.0 + blur / 150), 255)
        lay = Image.fromarray(acc.astype(np.uint8), "RGBA")
        band.alpha_composite(lay)
        d = ImageDraw.Draw(band)
        ell(d, cx, cy, 16, 7, WHITE, outline=OUTLINE, width=0.8)
        ell(d, cx, cy + 5, 7, 3.5, (220, 222, 226, 255), outline=OUTLINE, width=0.6)
        return finish(band)


class Desk:
    """Quạt bàn on a shelf, top-right, oscillating, 4 piano keys (0-3)."""
    name = "desk"
    window = (16, 9, 78, 68)  # x, y, w, h: the sky window (drawn by the firmware, MeSky), clear wall only
    wdir = -1
    yaws = [5, 18, 30, 42, 55]
    aim = [0.0, 0.0, 0.4, 0.8, 1.0]
    period = 120

    def render(self, speed, ai, phase, blur):
        band = new_band()
        d = ImageDraw.Draw(band)
        rect(d, 140, 80, 240, 86, WOOD, outline=WOOD_DARK, width=0.6)
        poly(d, [(222, 86), (236, 86), (236, 91)], WOOD_DARK)
        # base + keys
        rect(d, 176, 70, 216, 80, (170, 220, 200, 255), r=3, outline=OUTLINE, width=0.8)
        for i in range(4):
            down = speed == i
            col = ((240, 90, 70, 255) if i == 0 else (90, 170, 230, 255)) if down else WHITE
            rect(d, 182 + i * 7, 66 + (2 if down else 0), 187 + i * 7, 71, col, r=1, outline=OUTLINE, width=0.5)
        line(d, [(196, 70), (196, 56)], (150, 200, 180, 255), 5)
        yaw = self.yaws[ai]
        cx, cy, r = 192, 33, 27
        hx = cx + 13 * math.sin(math.radians(yaw))
        ell(d, hx, cy, 11, 13, (170, 220, 200, 255), outline=OUTLINE, width=0.8)
        disc = fan_disc(r, -phase, blur, (235, 240, 240, 220), (90, 170, 150, 255), (170, 220, 200, 255))
        place_disc(band, disc, cx, cy, yaw)
        return finish(band)


class Box:
    """Quạt hộp on a shelf, top-left; the round louver rotates, blades blur behind it."""
    name = "box"
    window = (150, 9, 78, 68)  # x, y, w, h: the sky window (drawn by the firmware, MeSky), clear wall only
    wdir = 1
    yaws = [0]
    aim = [0.8]
    period = 60  # louver has 6 vanes

    def table(self):
        # louver: 6 steps of 10 deg = one 60 deg period, constant pace; blades blur more per speed
        t = {0: dict(n=1, blur=0, step=0, ms=1000)}
        for sp, (bl, ms) in {1: (60, 150), 2: (110, 120), 3: (160, 90)}.items():
            t[sp] = dict(n=6, blur=bl, step=10, ms=ms)
        return t

    def render(self, speed, ai, phase, blur):
        band = new_band()
        d = ImageDraw.Draw(band)
        rect(d, 0, 82, 96, 88, WOOD, outline=WOOD_DARK, width=0.6)
        poly(d, [(6, 88), (20, 88), (6, 92)], WOOD_DARK)
        rect(d, 14, 16, 82, 82, (150, 200, 235, 255), r=7, outline=OUTLINE, width=0.9)
        rect(d, 20, 22, 76, 76, (70, 76, 86, 255), r=5)
        # speed knob on the shelf, right of the box
        rect(d, 84, 66, 96, 82, WHITE, r=2, outline=OUTLINE, width=0.6)
        ell(d, 90, 74, 4.5, 4.5, (210, 214, 220, 255), outline=OUTLINE, width=0.6)
        a = math.radians(-210 + speed * 80)
        line(d, [(90, 74), (90 + 4 * math.cos(a), 74 + 4 * math.sin(a))], (200, 50, 50, 255), 1.3)
        cx, cy, r = 48, 49, 25
        # blades behind the louver (blur = blade speed); the louver turns slowly at any speed
        bl = blades_layer(r - 1, 30, blur, (200, 215, 230, 230), n=5, shape=0.32)
        band.alpha_composite(bl, (int(_s(cx) - bl.size[0] / 2), int(_s(cy) - bl.size[1] / 2)))
        # louver: ring + 6 curved vanes, rotated by phase
        lay = Image.new("RGBA", band.size, (0, 0, 0, 0))
        ld = ImageDraw.Draw(lay)
        for k in range(6):
            a0 = math.radians(phase + k * 60)
            pts = [(cx + rr * math.cos(a0 + rr / r * 1.1), cy + rr * math.sin(a0 + rr / r * 1.1))
                   for rr in np.linspace(5, r, 12)]
            ld.line([(_s(x), _s(y)) for x, y in pts], fill=(245, 245, 245, 255), width=_w(2.2), joint="curve")
        ld.ellipse([_s(cx - r), _s(cy - r), _s(cx + r), _s(cy + r)], outline=(245, 245, 245, 255), width=_w(2))
        ld.ellipse([_s(cx - 6), _s(cy - 6), _s(cx + 6), _s(cy + 6)], fill=(245, 245, 245, 255),
                   outline=OUTLINE, width=_w(0.6))
        band.alpha_composite(lay)
        return finish(band)


for _m in (Wall, Ceiling, Desk):
    _m.table = lambda self: speed_table(self.period)

MODELS = [Wall(), Ceiling(), Desk(), Box()]

# small saturated details that must keep their exact colour (palette slots are reserved)
KEY_COLORS = [c[:3] for c in (LED_ON, LED_HI, LED_OFF, WHITE, OUTLINE, WOOD, WOOD_DARK,
                              (200, 50, 50), (200, 60, 60), (170, 220, 200), (150, 200, 180),
                              (240, 90, 70), (90, 170, 230), (150, 200, 235), (60, 120, 190),
                              (110, 110, 110), (210, 214, 220), (90, 170, 150))]


def states(model):
    """Yield (speed, angle_index, phase_index, kwargs) for every head frame.
    Box fan: louver phases are the same for every speed (blades blur instead)."""
    tab = model.table()
    for ai in range(len(model.yaws)):
        for sp in range(4):
            for ph in range(tab[sp]["n"]):
                yield sp, ai, ph, dict(phase=ph * tab[sp]["step"], blur=tab[sp]["blur"])
