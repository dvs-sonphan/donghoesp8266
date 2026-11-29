#!/usr/bin/env python3
"""Render a grey-black British Shorthair cat (240x320) and export it as an
RGB565 PROGMEM array for TFT_eSPI pushImage().

Usage: python3 tools/gen_cat.py [preview.png]
Writes src/cat_demo/cat_image.h
"""
import math
import random
import sys
from pathlib import Path

import numpy as np
from PIL import Image, ImageDraw, ImageFilter

W, H = 240, 320
S = 4  # supersampling factor
OUT_H = Path(__file__).resolve().parent.parent / "src" / "cat_demo" / "cat_image.h"


def s(v):
    return v * S


def ell(d, cx, cy, rx, ry, fill):
    d.ellipse([s(cx - rx), s(cy - ry), s(cx + rx), s(cy + ry)], fill=fill)


def poly(d, pts, fill):
    d.polygon([(s(x), s(y)) for x, y in pts], fill=fill)


def line(d, pts, fill, w):
    d.line([(s(x), s(y)) for x, y in pts], fill=fill, width=int(s(w)), joint="curve")


# --- palette: charcoal / blue-grey British Shorthair ---
FUR = (62, 66, 74)
FUR_DARK = (36, 38, 44)
FUR_LIGHT = (96, 102, 112)
MUZZLE = (110, 116, 126)
EAR_IN = (120, 98, 104)
NOSE = (84, 78, 88)
EYE = (232, 140, 40)
EYE_RIM = (20, 20, 24)


def background():
    y = np.linspace(0, 1, s(H))[:, None]
    top = np.array([245, 236, 220])
    bot = np.array([222, 205, 180])
    img = top + (bot - top) * y[..., None]
    img = np.broadcast_to(img, (s(H), s(W), 3)).astype(np.uint8)
    return Image.fromarray(img, "RGB")


def bezier(p0, p1, p2, p3, n=40):
    pts = []
    for i in range(n + 1):
        u = i / n
        a, b, c, e = (1 - u) ** 3, 3 * u * (1 - u) ** 2, 3 * u * u * (1 - u), u ** 3
        pts.append((a * p0[0] + b * p1[0] + c * p2[0] + e * p3[0],
                    a * p0[1] + b * p1[1] + c * p2[1] + e * p3[1]))
    return pts


def cat_layer(tail_phase=0.0):
    """Fur silhouette (RGBA). tail_phase in [-1, 1] swings the tail tip."""
    img = Image.new("RGBA", (s(W), s(H)), (0, 0, 0, 0))
    d = ImageDraw.Draw(img)

    # tail: out to the right along the floor, tip curling up and swishing
    tip = (219 + 13 * tail_phase, 238 + 6 * abs(tail_phase))
    mid = (226 + 6 * tail_phase, 280)
    tail = bezier((160, 288), (205, 306), mid, tip)
    line(d, tail, FUR, 20)
    ell(d, *tail[-1], 10, 10, FUR)

    # body
    ell(d, 120, 232, 80, 72, FUR)
    # front legs + paws
    ell(d, 94, 268, 24, 36, FUR)
    ell(d, 146, 268, 24, 36, FUR)
    ell(d, 94, 298, 22, 13, FUR)
    ell(d, 146, 298, 22, 13, FUR)

    # ears (small, rounded, set wide)
    poly(d, [(50, 112), (64, 54), (106, 82)], FUR)
    poly(d, [(190, 112), (176, 54), (134, 82)], FUR)

    # head: wide round face with chubby cheeks
    ell(d, 120, 128, 74, 62, FUR)
    ell(d, 84, 150, 44, 34, FUR)
    ell(d, 156, 150, 44, 34, FUR)
    return img


def shade(img):
    """Light from upper-left; darken edges and lower body for volume."""
    arr = np.asarray(img).astype(np.float32)
    alpha = arr[..., 3:4] / 255.0
    yy, xx = np.mgrid[0:s(H), 0:s(W)].astype(np.float32) / S
    # directional light
    light = 1.0 + 0.35 * (-(xx - 120) / 120 * 0.5 - (yy - 160) / 160 * 0.8)
    # rim darkening via blurred alpha
    blur = np.asarray(img.split()[3].filter(ImageFilter.GaussianBlur(s(10)))).astype(np.float32) / 255
    rim = 0.55 + 0.45 * np.clip(blur * 1.6 - 0.3, 0, 1)
    rgb = arr[..., :3] * (light * rim)[..., None]
    rgb = np.clip(rgb, 0, 255)
    out = np.concatenate([rgb, alpha * 255], axis=2).astype(np.uint8)
    return Image.fromarray(out, "RGBA")


def fur_texture(img, rng):
    """Short strokes of lighter/darker fur, clipped to silhouette."""
    mask = img.split()[3]
    tex = Image.new("RGBA", img.size, (0, 0, 0, 0))
    d = ImageDraw.Draw(tex)
    m = np.asarray(mask)
    for _ in range(3000):
        # draw every random value up front so the stroke set is identical
        # across poses (only the mask test differs)
        x, y = rng.uniform(30, 238), rng.uniform(45, 312)
        jitter, L, pick, a = rng.uniform(-0.4, 0.4), rng.uniform(2.5, 5.5), rng.random(), int(rng.uniform(50, 110))
        if m[int(s(y)), int(s(x))] < 200:
            continue
        # strokes radiate outward from the head/body centres
        cx, cy = (120, 130) if y < 175 else (120, 240)
        ang = math.atan2(y - cy, x - cx) + jitter
        col = FUR_LIGHT if pick < 0.55 else FUR_DARK
        d.line([(s(x), s(y)), (s(x + L * math.cos(ang)), s(y + L * math.sin(ang)))],
               fill=col + (a,), width=S)
    tex.putalpha(Image.fromarray(np.minimum(np.asarray(tex.split()[3]), m)))
    return Image.alpha_composite(img, tex)


def eyelid(img, ex, ey, lid):
    """Cover the top `lid` fraction (0..1) of the eye with fur."""
    if lid <= 0:
        return img
    col = img.getpixel((s(ex), s(ey - 24)))[:3]
    edge = ey - 19 + 38 * lid
    layer = Image.new("RGBA", img.size, (0, 0, 0, 0))
    ld = ImageDraw.Draw(layer)
    ld.rectangle([s(ex - 21), s(ey - 21), s(ex + 21), s(edge)], fill=col + (255,))
    m = Image.new("L", img.size, 0)
    ell(ImageDraw.Draw(m), ex, ey, 20, 19, 255)
    layer.putalpha(Image.fromarray(np.minimum(np.asarray(layer.split()[3]), np.asarray(m))))
    img = Image.alpha_composite(img, layer)
    # lash line: straight-ish when half closed, downward curve when shut
    if lid >= 1:
        edge, half, sag = ey + 1, 17, 6
    else:
        half = math.sqrt(max(0.0, 1 - ((edge - ey) / 19) ** 2)) * 20
        sag = 4 * lid
    pts = [(ex + half * k / 10, edge + sag * (1 - (k / 10) ** 2)) for k in range(-10, 11)]
    line(ImageDraw.Draw(img), pts, EYE_RIM + (255,), 2.2)
    return img


def face(img, pupil_dx=0.0, lid=0.0):
    d = ImageDraw.Draw(img)
    # inner ears
    poly(d, [(64, 102), (68, 68), (94, 87)], EAR_IN)
    poly(d, [(176, 102), (172, 68), (146, 87)], EAR_IN)

    for ex in (88, 152):
        ey = 128
        ell(d, ex, ey, 19, 18, EYE_RIM)
        ell(d, ex, ey, 16, 15, EYE)
        # inner gradient ring for depth
        ell(d, ex + pupil_dx * 0.6, ey + 2, 11, 10, (245, 170, 60))
        ell(d, ex + pupil_dx, ey, 5.5, 12, (10, 10, 12))
        ell(d, ex - 6, ey - 6, 3.5, 3.5, (255, 255, 255))
        ell(d, ex + 5, ey + 7, 1.6, 1.6, (255, 240, 220))

    # muzzle puffs
    ell(d, 109, 162, 14, 11, MUZZLE)
    ell(d, 131, 162, 14, 11, MUZZLE)
    ell(d, 120, 172, 9, 6, MUZZLE)
    # nose
    poly(d, [(111, 148), (129, 148), (120, 158)], NOSE)
    ell(d, 120, 149, 9, 3, NOSE)
    # mouth
    line(d, [(120, 158), (120, 164)], FUR_DARK + (255,), 1.6)
    line(d, [(120, 164), (113, 169), (106, 166)], FUR_DARK + (255,), 1.6)
    line(d, [(120, 164), (127, 169), (134, 166)], FUR_DARK + (255,), 1.6)
    # whisker dots
    for x, y in [(103, 160), (100, 165), (106, 167), (137, 160), (140, 165), (134, 167)]:
        ell(d, x, y, 1, 1, FUR_DARK)
    # whiskers
    wc = (235, 235, 238, 210)
    for side in (-1, 1):
        for i, dy in enumerate((-4, 1, 6)):
            x0 = 120 + side * 20
            y0 = 163 + dy * 0.4
            pts = [(x0 + side * k, y0 + dy * k / 14 + 0.004 * k * k) for k in range(0, 60, 4)]
            line(d, pts, wc, 1.1)
    return img


def contours(img):
    """Soft dark shadows separating head/body and the front legs."""
    m = img.split()[3]
    over = Image.new("RGBA", img.size, (0, 0, 0, 0))
    d = ImageDraw.Draw(over)
    ell(d, 120, 186, 70, 14, FUR_DARK + (200,))          # under-chin shadow
    line(d, [(120, 236), (120, 300)], FUR_DARK + (230,), 3)  # between legs
    line(d, [(70, 250), (72, 290)], FUR_DARK + (170,), 3)   # outer leg edges
    line(d, [(170, 250), (168, 290)], FUR_DARK + (170,), 3)
    over = over.filter(ImageFilter.GaussianBlur(s(2.5)))
    over.putalpha(Image.fromarray(np.minimum(np.asarray(over.split()[3]), np.asarray(m))))
    img = Image.alpha_composite(img, over)
    d = ImageDraw.Draw(img)
    # toes
    for px in (94, 146):
        for dx in (-7, 7):
            line(d, [(px + dx, 294), (px + dx, 303)], FUR_DARK + (255,), 1.4)
    return img


def chest(img):
    """Slightly lighter bib on chest."""
    over = Image.new("RGBA", img.size, (0, 0, 0, 0))
    d = ImageDraw.Draw(over)
    ell(d, 120, 210, 34, 30, FUR_LIGHT + (90,))
    over = over.filter(ImageFilter.GaussianBlur(s(6)))
    return Image.alpha_composite(img, over)


def render(tail_phase=0.0, pupil_dx=0.0, lid=0.0):
    rng = random.Random(7)
    bg = background()
    # ground shadow
    sh = Image.new("RGBA", bg.size, (0, 0, 0, 0))
    ell(ImageDraw.Draw(sh), 128, 306, 108, 12, (60, 40, 20, 90))
    sh = sh.filter(ImageFilter.GaussianBlur(s(4)))
    bg = Image.alpha_composite(bg.convert("RGBA"), sh)

    cat = cat_layer(tail_phase)
    cat = chest(cat)
    cat = shade(cat)
    cat = fur_texture(cat, rng)
    cat = contours(cat)
    cat = face(cat, pupil_dx)
    for ex in (88, 152):
        cat = eyelid(cat, ex, 128, lid)
    out = Image.alpha_composite(bg, cat)
    return out.convert("RGB").resize((W, H), Image.LANCZOS)


def to_rgb565(img):
    a = np.asarray(img).astype(np.uint16)
    return ((a[..., 0] >> 3) << 11) | ((a[..., 1] >> 2) << 5) | (a[..., 2] >> 3)


# Animation poses. Each group only changes pixels inside its own rectangle.
EYE_POSES = [  # name, kwargs
    ("OPEN", {}), ("HALF", {"lid": 0.55}), ("CLOSED", {"lid": 1.0}),
    ("LEFT", {"pupil_dx": -5}), ("RIGHT", {"pupil_dx": 5}),
]
TAIL_STEPS = 10  # frames from phase -1 to +1


def write_array(f, name, px):
    f.write(f"const uint16_t {name}[] PROGMEM = {{\n")
    for i in range(0, len(px), 16):
        f.write("  " + ",".join(f"0x{v:04X}" for v in px[i:i + 16]) + ",\n")
    f.write("};\n\n")


def group_frames(base565, poses):
    frames = [to_rgb565(render(**kw)) for _, kw in poses]
    diff = np.zeros(base565.shape, bool)
    for fr in frames:
        diff |= fr != base565
    ys, xs = np.nonzero(diff)
    x0, x1, y0, y1 = xs.min(), xs.max() + 1, ys.min(), ys.max() + 1
    return (int(x0), int(y0), int(x1 - x0), int(y1 - y0)), [fr[y0:y1, x0:x1] for fr in frames]


def overlaps(a, b):
    return not (a[0] + a[2] <= b[0] or b[0] + b[2] <= a[0] or a[1] + a[3] <= b[1] or b[1] + b[3] <= a[1])


def main():
    base = render()
    if len(sys.argv) > 1:
        base.resize((W * 2, H * 2), Image.NEAREST).save(sys.argv[1])
    base565 = to_rgb565(base)

    eye_rect, eye_frames = group_frames(base565, EYE_POSES)
    tail_poses = [(f"T{i}", {"tail_phase": -1 + 2 * i / (TAIL_STEPS - 1)}) for i in range(TAIL_STEPS)]
    tail_rect, tail_frames = group_frames(base565, tail_poses)
    assert not overlaps(eye_rect, tail_rect), (eye_rect, tail_rect)

    if len(sys.argv) > 2:  # contact sheet of animation frames
        sheet = Image.new("RGB", (W * 5, H * 3))
        for i, (_, kw) in enumerate(EYE_POSES + tail_poses[::2]):
            sheet.paste(render(**kw), ((i % 5) * W, (i // 5) * H))
        sheet.save(sys.argv[2])

    OUT_H.parent.mkdir(parents=True, exist_ok=True)
    with open(OUT_H, "w") as f:
        f.write("// Generated by tools/gen_cat.py - do not edit\n#pragma once\n#include <pgmspace.h>\n\n")
        f.write(f"#define CAT_IMG_W {W}\n#define CAT_IMG_H {H}\n")
        f.write("#define EYE_X {}\n#define EYE_Y {}\n#define EYE_W {}\n#define EYE_H {}\n".format(*eye_rect))
        f.write("#define TAIL_X {}\n#define TAIL_Y {}\n#define TAIL_W {}\n#define TAIL_H {}\n".format(*tail_rect))
        f.write(f"#define TAIL_FRAMES {TAIL_STEPS}\n")
        f.write("enum EyePose { " + ", ".join(f"EYE_{n}" for n, _ in EYE_POSES) + ", EYE_POSES };\n\n")
        write_array(f, "cat_img", base565.flatten())
        for (n, _), fr in zip(EYE_POSES, eye_frames):
            write_array(f, f"eye_{n.lower()}", fr.flatten())
        for i, fr in enumerate(tail_frames):
            write_array(f, f"tail_{i}", fr.flatten())
        f.write("const uint16_t* const eye_frames[] = { " + ", ".join(f"eye_{n.lower()}" for n, _ in EYE_POSES) + " };\n")
        f.write("const uint16_t* const tail_frames[] = { " + ", ".join(f"tail_{i}" for i in range(TAIL_STEPS)) + " };\n")
    print(f"wrote {OUT_H}: eye rect {eye_rect}, tail rect {tail_rect}")


if __name__ == "__main__":
    main()
