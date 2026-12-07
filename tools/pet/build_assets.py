#!/usr/bin/env python3
"""Build Mè's animation assets.

Outputs
  data/me.pak             every asset in ONE LittleFS file (LittleFS gives each file whole 8 KB
                          blocks; 60 separate files wasted ~250 KB). Layout:
                            "MEPK" | 16-byte ASCII version | u32 payload length | blobs
                          blobs (offsets/lengths are in MeAssets.h, relative to the file start):
                            pal          256 x u16 RGB565 (native value, little-endian), day
                            paln         the same 256 indices at night (the light off, moonlight):
                                         every picture is rendered by day and by night with the same
                                         shapes, and the palette is quantized on (day, night) pairs.
                                         The firmware blends pal -> paln at dusk / dawn.
                            <clip>       MEC2 clip
                            r_<POSE>     rest image of the cat area (1-frame MEC2)
                            fan_<model>  MEF1 fan file
                          the firmware refuses a pak whose version differs from ME_ASSET_VERSION.
  src/me/MeAssets.h       clip table + blob offsets for the firmware (generated)
  tools/pet/.out/expected.json  per-frame screen hashes for the host decoder test

Clip file format "MEC2" (all integers little-endian):
  header : "MEC2" | u16 frames | u16 reserved | u16 bx, by, bw, bh (union of all rects)
  frame  : u16 duration_ms | u16 nrects | u32 zbytes
           nrects x (u16 x, y, w, h)
           zbytes of raw DEFLATE (window 2^WBITS) that inflates to the palette
           indices (1 byte/pixel) of every rect, rects in order, row-major.
  nrects == 0 -> frame changes nothing, only waits duration_ms (zbytes == 0).
  nrects == 0xFFFF -> loop record: u16 count | 0xFFFF | u32 offset of an earlier frame record,
           relative to the start of this clip.
           Jump there `count` more times, then continue after this record (no nesting).
  nrects == 0xFFFD -> sprite frame: u16 ms | 0xFFFD | u32 offset of a sprite record in blob "sprites"
           | i16 dx | i16 dy. Draws that sprite shifted by (dx, dy). Offset bit 31 set: draw it
           mirrored left-right within its rect (Mè facing left reuses her facing-right poses).
sprites blob: every whole-cat pose used by moving clips, stored once, in its own tight rect:
  u16 0 | 0xFFFE | u32 zbytes | i16 0 | i16 0 | u16 x, y, w, h | zbytes (raw DEFLATE, rect indices)
  A sprite is drawn shifted by (dx, dy), clipped to the screen and to rows >= FAN_BAND_H;
           its wall pixels (index == wall[y], the plain room's colour of that source row) are
           replaced by the room at the destination (wall + grass tuft, blob "scene").
           The decoder paints the bounding box of (this sprite's box) and (the box the previous
           sprite frame drew), the part outside this sprite with the room, so the previous pose is
           erased. After any other frame (and at clip start) the previous box is the whole cat
           area CAT_RECT. Invariant (asserted): after a sprite frame the screen equals the room
           outside the sprite's box.
scene blob: 320 x u8 wall index per screen row, then the room inside the tuft rect ME_BUSH_* (row-major).
           The header frame count counts records; playback ends at end of file.
  Cat clips never touch rows y < FAN_BAND_H (the fan band); rest images cover y >= FAN_BAND_H.

Fan file format "MEF1", 48-byte header:
  "MEF1" | u16 nframes | u16 nangles | u16 nphase[4] | u16 ms[4] (per speed 0..3)
  | u16 ind_rect[4] (x,y,w,h) | u16 head_rect[4] | i8 wdir | u8 aim[7] (breeze at Mè per angle, 0..255)
  then nframes frame records exactly like MEC2 frames, each self-contained (absolute pixels):
    frame 0            the whole band (0,0,240,FAN_BAND_H), speed 0, angle 0
    frames 1..4        indicator rect for speed 0..3
    then for angle a, speed s, phase p: head rect
         index = 5 + a * sum(nphase) + sum(nphase[:s]) + p
  Head and indicator rects are disjoint, so any frame can be drawn at any time.

Usage: python3 tools/pet/build_assets.py [--preview DIR] [--jobs N]
"""
import argparse
import hashlib
import json
import os
import struct
import sys
import zlib
from multiprocessing import Pool
from pathlib import Path

import numpy as np
from PIL import Image

sys.path.insert(0, str(Path(__file__).resolve().parent))
import catmodel  # noqa: E402
import fans  # noqa: E402
from clips import CLIPS, FAN_SIDES, GROUPS, expand  # noqa: E402
from poses import REST  # noqa: E402

ROOT = Path(__file__).resolve().parents[2]
DATA = ROOT / "data"
PAK = DATA / "me.pak"
HDR = ROOT / "src" / "me" / "MeAssets.h"
OUT = Path(__file__).resolve().parent / ".out"
REST_NAMES = list(REST.keys())
W, H = catmodel.W, catmodel.H
WBITS = 12      # deflate window 4 KB -> firmware needs a 4 KB dictionary ring
BAND = 8        # rows per dirty band
FS_SIZE = 0x2FA000      # eagle.flash.4m3m.ld: _FS_end - _FS_start = 3048 KB
FS_BLOCK = 0x2000
# headroom: 2 superblocks + directory pairs + config files + copy-on-write spares
FS_BUDGET = FS_SIZE - 96 * 1024
BH = catmodel.FAN_BAND_H
CAT_RECT = (0, BH, W, H - BH)
BAND_RECT = (0, 0, W, BH)


def key_of(p):
    return tuple((k, round(float(p[k]), 4)) for k in sorted(p))


def _render_job(item):
    """-> key, (day, night) RGB images of a pose."""
    k, p = item
    bush = k[0] != NOBUSH  # sprite frames: plain wall, the firmware puts the room back
    return k, tuple(np.asarray(catmodel.render(p, bush=bush, night=n)) for n in (False, True))


NOBUSH = ("~nobush", 1)  # first element of a sprite render key (sorts after pose params)


def sprite_key(p):
    return (NOBUSH,) + key_of(p)


def _fan_job(item):
    mi, sp, ai, phase, blur = item
    return item, fans.render_pair(fans.MODELS[mi], sp, ai, phase, blur)


def diff_rect(imgs, ref):
    d = np.zeros(ref.shape[:2], bool)
    for im in imgs:
        d |= (im != ref).any(-1) if im.ndim == 3 else (im != ref)
    if not d.any():
        return None
    ys, xs = np.nonzero(d)
    return int(xs.min()), int(ys.min()), int(xs.max() - xs.min() + 1), int(ys.max() - ys.min() + 1)


def disjoint(a, b):
    return a[0] + a[2] <= b[0] or b[0] + b[2] <= a[0] or a[1] + a[3] <= b[1] or b[1] + b[3] <= a[1]


def fan_jobs():
    jobs = []
    for mi, m in enumerate(fans.MODELS):
        tab = m.table()
        for sp in range(4):  # indicator states, head at rest
            jobs.append((mi, sp, 0, 0.0, 0.0))
        for sp, ai, ph, kw in fans.states(m):  # head states, indicator at 0
            jobs.append((mi, 0, ai, float(kw["phase"]), float(kw["blur"])))
    return list(dict.fromkeys(jobs))


FAN_COLORS = 56  # palette entries reserved for the fan band (small, saturated details: LEDs, blades)
# Cat colours: measured on a pose subset (2026-12-07), 128 joint colours deflate ~2 % smaller than
# the old 200-colour day-only median cut AND halve its error (p99.9 50 -> 16 by day, 113 -> 14 at
# night). More colours = more index noise in the fur = bigger files. The rest of the 256 is unused.
CAT_COLORS = 128


# --- joint day/night palette ---------------------------------------------------------------
# Every pixel is a pair (day RGB, night RGB). The palette is quantized in that 6-D space, so one
# index never stands for two pixels that look alike by day but differ at night (a cat edge and the
# wall, a shadow and the floor): the firmware gets the night picture by swapping palettes.

def pair_keys(day, night):
    """(..., 3) uint8 x2 -> (...) uint64 keys of the 6-D colour."""
    d, n = day.astype(np.uint64), night.astype(np.uint64)
    return ((d[..., 0] << 40) | (d[..., 1] << 32) | (d[..., 2] << 24) |
            (n[..., 0] << 16) | (n[..., 1] << 8) | n[..., 2])


def key_vecs(keys):
    return np.stack([(keys >> np.uint64(s)) & np.uint64(255) for s in (40, 32, 24, 16, 8, 0)], -1).astype(np.float32)


def unique_pairs(pairs):
    """[(day img, night img)] -> (6-D colours float32 (m, 6), pixel counts (m,))."""
    keys = np.concatenate([pair_keys(d, n).ravel() for d, n in pairs])
    u, c = np.unique(keys, return_counts=True)
    return key_vecs(u), c.astype(np.float64)


def nearest(x, centres, chunk=1 << 15):
    """Index of the nearest centre (squared euclidean) for each row of x."""
    centres = centres.astype(np.float32)
    cc = (centres ** 2).sum(1)
    out = np.empty(len(x), np.int64)
    for i in range(0, len(x), chunk):
        xs = x[i:i + chunk]
        out[i:i + chunk] = np.argmin(cc[None, :] - 2 * xs @ centres.T, axis=1)
    return out


def median_cut6(x, w, n):
    """Weighted median cut of the 6-D colours x into n boxes -> (n, 6) weighted means.
    The box to split is the one with the largest sqrt(weight) * range, so small saturated
    details (eyes, LEDs) get colours too, not only the large flat areas."""
    boxes = [np.arange(len(x))]
    info = []

    def stat(b):
        if len(b) < 2:
            return (-1.0, 0)
        rng = x[b].max(0) - x[b].min(0)
        d = int(np.argmax(rng))
        return (float(np.sqrt(w[b].sum()) * rng[d]), d)

    info = [stat(boxes[0])]
    while len(boxes) < n:
        bi = int(np.argmax([i[0] for i in info]))
        score, bd = info[bi]
        if score <= 0:
            break
        b = boxes.pop(bi)
        info.pop(bi)
        o = b[np.argsort(x[b, bd], kind="stable")]
        cw = np.cumsum(w[o])
        k = int(np.clip(np.searchsorted(cw, cw[-1] / 2), 1, len(o) - 1))
        for part in (o[:k], o[k:]):
            boxes.append(part)
            info.append(stat(part))
    cen = np.array([(x[b] * w[b, None]).sum(0) / w[b].sum() for b in boxes], np.float32)
    if len(cen) < n:
        cen = np.vstack([cen, np.repeat(cen[:1], n - len(cen), 0)])
    return cen


def lloyd(x, w, cen, iters=4, fixed=(), frozen=()):
    """A few weighted k-means steps; rows in `fixed` keep their day colour (exact keys),
    rows in `frozen` keep both colours (the wall gradient)."""
    fixed, frozen = list(fixed), list(frozen)
    for _ in range(iters):
        a = nearest(x, cen)
        tot = np.bincount(a, w, len(cen))
        new = np.stack([np.bincount(a, w * x[:, j], len(cen)) for j in range(6)], -1) / np.maximum(tot, 1e-9)[:, None]
        if fixed:
            new[fixed, :3] = cen[fixed, :3]
        if frozen:
            new[frozen] = cen[frozen]
        cen = np.where((tot > 0)[:, None], new, cen).astype(np.float32)
    return cen


def wall_colours(day, night):
    """The plain wall's gradient (one colour per row, day and night): one entry per distinct
    RGB565 step, so the wall shows every step the display can and never bands coarser."""
    d, n = day[:, 0].astype(np.uint16), night[:, 0].astype(np.uint16)
    code = to565(d).astype(np.uint32) << 16 | to565(n)
    out = []
    for c in dict.fromkeys(code.tolist()):  # top to bottom
        m = code == c
        out.append(np.concatenate([d[m].mean(0), n[m].mean(0)]))
    return np.array(out, np.float32)


def make_palette(cat_pairs, fan_pairs, wall):
    """256 (day, night) colours: joint median cut of the cat images and, separately, of the fan
    bands (so the few fan pixels are not drowned out by hundreds of cat frames), the wall
    gradient (frozen), plus the exact fan key colours (day exact; their night colour is learnt)."""
    keys = np.array(fans.KEY_COLORS, np.float32)
    nk = len(keys)
    cx, cw = unique_pairs(cat_pairs)
    fx, fw = unique_pairs(fan_pairs)
    cat = median_cut6(cx, np.sqrt(cw), CAT_COLORS)
    fan = median_cut6(fx, np.sqrt(fw), FAN_COLORS - nk)
    key6 = np.hstack([keys, keys * np.array(catmodel.NIGHT_TINT, np.float32)])
    nspare = 256 - CAT_COLORS - FAN_COLORS - len(wall)
    assert nspare >= 0, f"{len(wall)} wall colours do not fit"
    spare = np.repeat(cat[:1], nspare, 0)  # duplicates of entry 0: never chosen
    cen = np.vstack([cat, fan, wall, spare, key6])
    w0 = CAT_COLORS + FAN_COLORS - nk
    x, w = np.vstack([cx, fx]), np.concatenate([cw, fw])
    cen = lloyd(x, w, cen, fixed=range(256 - nk, 256), frozen=range(w0, w0 + len(wall)))
    assert len(cen) == 256
    return np.clip(np.round(cen), 0, 255).astype(np.uint16)


def to565(pal):
    return (((pal[:, 0] >> 3) << 11) | ((pal[:, 1] >> 2) << 5) | (pal[:, 2] >> 3)).astype(np.uint16)


def quantize(day, night, pal6):
    """Index image of a (day, night) picture pair: nearest palette entry in 6-D."""
    k = pair_keys(day, night)
    u, inv = np.unique(k.ravel(), return_inverse=True)
    return nearest(key_vecs(u), pal6)[inv].reshape(k.shape).astype(np.uint8)


def pal_error(pal6, items):
    """items: [(idx, day, night)] -> (day errs, night errs) per pixel, max over channels."""
    de = np.concatenate([np.abs(pal6[i, :3].astype(np.int16) - d).max(-1).ravel() for i, d, n in items])
    ne = np.concatenate([np.abs(pal6[i, 3:].astype(np.int16) - n).max(-1).ravel() for i, d, n in items])
    return de, ne


def deflate(raw):
    co = zlib.compressobj(9, zlib.DEFLATED, -WBITS, 9)
    return co.compress(raw) + co.flush()


def inflate(z):
    return zlib.decompress(z, -WBITS)


def frame_rects(prev, cur):
    """Dirty rects: per band of BAND rows, the min/max changed column."""
    d = prev != cur
    rects = []
    for y0 in range(0, H, BAND):
        sub = d[y0:y0 + BAND]
        if not sub.any():
            continue
        xs = np.nonzero(sub.any(0))[0]
        ys = np.nonzero(sub.any(1))[0]
        rects.append((int(xs.min()), y0 + int(ys.min()), int(xs.max() - xs.min() + 1), int(ys.max() - ys.min() + 1)))
    return rects


LOOP = 0xFFFF


SPRITE, SPRITE_REF = 0xFFFE, 0xFFFD
SCENE = {}  # "wall": (H,) wall index per row, "room": (H, W) empty room indices (set in main)
BANK = {}   # "rect": shared sprite rect, "offs": sprite key -> offset in "bytes" (the sprites blob)


RESET_BOX = (0, BH, W, H)  # what a sprite frame after a non-sprite frame erases (CAT_RECT)


def sprite_box(x, y, w, h, dx, dy):
    """Screen box (x0, y0, x1, y1) a sprite covers, clipped to the screen below the fan band."""
    return (max(0, x + dx), max(BH, y + dy), min(W, x + dx + w), min(H, y + dy + h))


def composite(scr, data, x, y, dx, dy, last):
    """Draw sprite pixels `data` (h x w, source rect at x, y) shifted by (dx, dy), exactly as the
    firmware decoder does; returns the new `last` box. last = box drawn by the previous sprite
    frame (RESET_BOX after other frames): the union box is painted, room outside the sprite."""
    wall, room = SCENE["wall"], SCENE["room"]
    h, w = data.shape
    c = sprite_box(x, y, w, h, dx, dy)
    cur_ok = c[2] > c[0] and c[3] > c[1]
    boxes = [b for b in ((c if cur_ok else None), last) if b and b[2] > b[0] and b[3] > b[1]]
    if not boxes:
        return c
    d = (min(b[0] for b in boxes), min(b[1] for b in boxes), max(b[2] for b in boxes), max(b[3] for b in boxes))
    scr[d[1]:d[3], d[0]:d[2]] = room[d[1]:d[3], d[0]:d[2]]
    if cur_ok:
        x0, y0, x1, y1 = c
        src = data[y0 - y - dy:y1 - y - dy, x0 - x - dx:x1 - x - dx]
        key = wall[y0 - dy:y1 - dy][:, None]
        scr[y0:y1, x0:x1] = np.where(src == key, room[y0:y1, x0:x1], src)
    return c


def encode_frames(start, frames, full=None, loops=()):
    """frames: [(idx_img, ms)] or sprite frames [(idx_img_without_bush, ms, dx, dy, sprite_id)]
    -> (clip bytes, union rect, simulated screens). full: a fixed rect stored whole in every frame.
    loops: [(first, end, times)] frame ranges played `times` times (stored once)."""
    prev = start
    body = b""
    offs = []
    sims = []
    ends = {e: (s0, t) for s0, e, t in loops}
    ux0 = uy0 = 10 ** 9
    ux1 = uy1 = -1

    def mark(x, y, w, h):
        nonlocal ux0, uy0, ux1, uy1
        ux0, uy0, ux1, uy1 = min(ux0, x), min(uy0, y), max(ux1, x + w), max(uy1, y + h)

    last = RESET_BOX
    for fi, f in enumerate(frames):
        img, ms = f[0], f[1]
        if fi in ends:
            s0, t = ends.pop(fi)
            # the body is replayed on top of its own end state: it must equal the state before it
            before = start if s0 == 0 else sims[s0 - 1]
            assert np.array_equal(prev, before), "loop body does not return to its start state"
            body += struct.pack("<HHI", t - 1, LOOP, 16 + offs[s0])
        offs.append(len(body))
        assert 0 < ms < 65536
        if len(f) > 2:  # sprite
            _, _, dx, dy, sid, mir = f
            assert not any(s0 <= fi < e for s0, e, _ in loops), "sprite inside a loop"
            x, y, w, h = srect = BANK["rects"][sid]
            assert y + dy >= BH, f"sprite reaches into the fan band (dy {dy})"
            data = img[y:y + h, x:x + w]
            ref = BANK["offs"][sid]
            if mir:
                # img is the screen-mirrored pose at dx; the firmware mirrors within the rect,
                # which lands 2x + w - W columns further right: shift back by that
                data = np.fliplr(img)[y:y + h, x:x + w][:, ::-1]
                dx -= 2 * x + w - W
                ref |= 0x80000000
            body += struct.pack("<HHIhh", ms, SPRITE_REF, ref, dx, dy)
            scr = prev.copy()
            before = last
            last = composite(scr, data, x, y, dx, dy, last)
            # invariant: nothing but the room outside the sprite's own box
            out = np.ones((H, W), bool)
            out[:BH] = False
            if last[2] > last[0] and last[3] > last[1]:
                out[last[1]:last[3], last[0]:last[2]] = False
            if not np.array_equal(scr[out], SCENE["room"][out]):
                ys_, xs_ = np.nonzero(out & (scr != SCENE["room"]))
                raise AssertionError(f"sprite frame {fi} (dx {dx} dy {dy}, rect {srect}) leaves residue at x {xs_.min()}..{xs_.max()} y {ys_.min()}..{ys_.max()}")
            bs = [b for b in (last, before) if b[2] > b[0] and b[3] > b[1]]
            if bs:
                mark(min(b[0] for b in bs), min(b[1] for b in bs),
                     max(b[2] for b in bs) - min(b[0] for b in bs), max(b[3] for b in bs) - min(b[1] for b in bs))
        else:
            rects = [full] if full else frame_rects(prev, img)
            if rects:
                raw = b"".join(img[y:y + h, x:x + w].tobytes() for x, y, w, h in rects)
                z = deflate(raw)
                body += struct.pack("<HHI", ms, len(rects), len(z))
                body += b"".join(struct.pack("<HHHH", *r) for r in rects) + z
                for r in rects:
                    mark(*r)
            else:
                body += struct.pack("<HHI", ms, 0, 0)
            scr = prev.copy()
            for x, y, w, h in rects:
                scr[y:y + h, x:x + w] = img[y:y + h, x:x + w]
            last = RESET_BOX
        sims.append(scr)
        prev = scr
    if ends:  # loop that ends at the last frame
        (s0, t), = ends.values()
        assert len(frames) in [e for _, e, _ in loops]
        before = start if s0 == 0 else sims[s0 - 1]
        assert np.array_equal(prev, before), "loop body does not return to its start state"
        body += struct.pack("<HHI", t - 1, LOOP, 16 + offs[s0])
    if ux1 < 0:
        ux0 = uy0 = ux1 = uy1 = 0
    head = b"MEC2" + struct.pack("<HHHHHH", len(frames) + len(loops), 0, ux0, uy0, ux1 - ux0, uy1 - uy0)
    return head + body, (ux0, uy0, ux1 - ux0, uy1 - uy0), sims


def decode_clip(buf, start):
    """Independent reference decoder -> [(idx_screen, ms)]."""
    assert buf[:4] == b"MEC2"
    out, off = decode_frames(buf, 16, None, start)
    assert off == len(buf), "trailing bytes"
    return out


def decode_frames(buf, off, n, start):
    """n records, or until the end of buf when n is None (follows loop records)."""
    scr = start.copy()
    remaining = None
    rec = 0
    out = []
    last = RESET_BOX
    while (rec < n) if n is not None else (off < len(buf)):
        rec += 1
        ms, nr, zb = struct.unpack_from("<HHI", buf, off)
        off += 8
        if nr == LOOP:
            assert zb < off - 8, "loop must jump backwards"
            if remaining is None:
                remaining = ms
            if remaining > 0:
                remaining -= 1
                off = zb
            else:
                remaining = None
            continue
        if nr == SPRITE_REF:
            dx, dy = struct.unpack_from("<hh", buf, off)
            off += 4
            mir, zb = zb >> 31, zb & 0x7FFFFFFF
            bank = BANK["bytes"]
            _, typ, z2, _, _, x, y, w, h = struct.unpack_from("<HHIhhHHHH", bank, zb)
            assert typ == SPRITE
            raw = inflate(bank[zb + 20:zb + 20 + z2])
            assert len(raw) == w * h and x + w <= W and y + h <= H
            data = np.frombuffer(raw, np.uint8).reshape(h, w)
            last = composite(scr, data[:, ::-1] if mir else data, x, y, dx, dy, last)
            out.append((scr.copy(), ms))
            continue
        last = RESET_BOX
        rects = [struct.unpack_from("<HHHH", buf, off + 8 * i) for i in range(nr)]
        off += 8 * nr
        if nr:
            raw = inflate(buf[off:off + zb])
            assert len(raw) == sum(w * h for _, _, w, h in rects)
            p = 0
            for x, y, w, h in rects:
                assert x + w <= W and y + h <= H
                scr[y:y + h, x:x + w] = np.frombuffer(raw[p:p + w * h], np.uint8).reshape(h, w)
                p += w * h
        off += zb
        out.append((scr.copy(), ms))
    return out, off


FAN_HDR = struct.Struct("<4sHH4H4H4H4Hb7B")
assert FAN_HDR.size == 48


def encode_fan(m, band):
    """band: {(sp, ai, phase, blur): idx image (BH x W)} for model m -> (bytes, info)."""
    tab = m.table()
    base = band[(0, 0, 0.0, 0.0)]
    ind = diff_rect([band[(sp, 0, 0.0, 0.0)] for sp in range(4)], base)
    heads = [(sp, ai, ph, band[(0, ai, float(kw["phase"]), float(kw["blur"]))]) for sp, ai, ph, kw in fans.states(m)]
    head = diff_rect([h for *_, h in heads], base)
    assert ind and head, m.name
    assert disjoint(ind, head), f"fan {m.name}: indicator {ind} overlaps head {head}"
    # the sky window covers plain wall only, in every state (the firmware draws it over frame 0)
    x, y, w, h = m.window
    assert 0 <= x and x + w <= W and 0 <= y and y + h <= BH, f"fan {m.name}: window {m.window} off the band"
    wall_band = np.broadcast_to(SCENE["wall"][:BH, None], (BH, W))
    for k, im in band.items():
        assert np.array_equal(im[y:y + h, x:x + w], wall_band[y:y + h, x:x + w]), f"fan {m.name}: window over the fan {k}"
    frames = [(base, BAND_RECT, 1000)] + [(band[(sp, 0, 0.0, 0.0)], ind, 1000) for sp in range(4)]
    frames += [(h, head, tab[sp]["ms"]) for sp, ai, ph, h in heads]
    nph = [tab[sp]["n"] for sp in range(4)]
    assert len(m.yaws) <= 7 and len(frames) == 5 + len(m.yaws) * sum(nph)
    body = b""
    for img, (x, y, w, h), ms in frames:
        z = deflate(img[y:y + h, x:x + w].tobytes())
        body += struct.pack("<HHI", ms, 1, len(z)) + struct.pack("<HHHH", x, y, w, h) + z
    aim = [round(a * 255) for a in m.aim] + [0] * (7 - len(m.aim))
    hdr = FAN_HDR.pack(b"MEF1", len(frames), len(m.yaws), *nph, *[tab[sp]["ms"] for sp in range(4)],
                       *ind, *head, m.wdir, *aim)
    buf = hdr + body
    # roundtrip: decode every frame from a blank band, compare its rect with the source image
    dec, off = decode_frames(buf, FAN_HDR.size, len(frames), np.zeros((H, W), np.uint8))
    assert off == len(buf)
    for (img, (x, y, w, h), _), (scr, _) in zip(frames, dec):
        assert np.array_equal(scr[y:y + h, x:x + w], img[y:y + h, x:x + w]), f"fan {m.name} roundtrip"
    return buf, dict(ind=ind, head=head, frames=len(frames), nph=nph)


def screen_hash(idx, pal565):
    return hashlib.sha1(pal565[idx].astype("<u2").tobytes()).hexdigest()


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--preview", help="write decoded GIF previews to this directory")
    ap.add_argument("--jobs", type=int, default=os.cpu_count())
    args = ap.parse_args()

    expanded = {c["name"]: expand(c) for c in CLIPS}
    poses = {key_of(p): p for p in REST.values()}
    for fr in expanded.values():
        for p, *rest in fr:
            if rest[1:] and p["side"] < 0:  # facing left: stored once, as the facing-right pose
                p = dict(p, side=1)
            poses[sprite_key(p) if rest[1:] else key_of(p)] = p
    nframes = sum(len(f) for f in expanded.values())
    print(f"{len(CLIPS)} clips, {nframes} frames, {len(poses)} unique poses")
    fjobs = fan_jobs()
    with Pool(args.jobs) as pool:
        both = dict(pool.map(_render_job, poses.items(), chunksize=2))
        fboth = dict(pool.map(_fan_job, fjobs, chunksize=2))
    rgb = {k: v[0] for k, v in both.items()}
    nrgb = {k: v[1] for k, v in both.items()}
    frgb = {k: v[0] for k, v in fboth.items()}
    fnrgb = {k: v[1] for k, v in fboth.items()}
    del both, fboth
    print(f"{len(fjobs)} fan band images")

    # the cat lives below the fan band: every cat image must equal the plain background there
    bg_band = np.asarray(catmodel.render(REST["SIT"]))[:BH]
    for k, im in rgb.items():
        assert np.array_equal(im[:BH], bg_band), "cat pose draws into the fan band"
    room_rgb = {b: np.asarray(catmodel.render_scene(b)) for b in (False, True)}
    room_nrgb = {b: np.asarray(catmodel.render_scene(b, night=True)) for b in (False, True)}

    keys = sorted(rgb)  # deterministic palette input
    fkeys = sorted(frgb)
    pal6 = make_palette([(rgb[k][BH:], nrgb[k][BH:]) for k in keys] +
                        [(room_rgb[b][BH:], room_nrgb[b][BH:]) for b in (False, True)],
                        [(frgb[k], fnrgb[k]) for k in fkeys],
                        wall_colours(room_rgb[False], room_nrgb[False]))
    pal565, paln565 = to565(pal6[:, :3]), to565(pal6[:, 3:])
    idx = {k: quantize(rgb[k], nrgb[k], pal6) for k in keys}
    plain = quantize(room_rgb[False], room_nrgb[False], pal6)
    room = quantize(room_rgb[True], room_nrgb[True], pal6)
    wall = plain[:, 0].copy()
    assert (plain == wall[:, None]).all(), "plain wall must be one palette colour per row"
    bx, by, bw, bh = diff_rect([room], np.broadcast_to(wall[:, None], (H, W)))  # the tuft, as drawn
    assert by >= BH, "the grass tuft reaches into the fan band"
    SCENE["wall"], SCENE["room"] = wall, room
    # sprite poses drawn without the tuft: wall pixels must really be the wall (key colour)
    for k in idx:
        if k[0] == NOBUSH:
            assert (idx[k][:BH] == wall[:BH, None]).all()
    fidx = {k: quantize(frgb[k], fnrgb[k], pal6) for k in fkeys}
    rest_idx = {n: idx[key_of(p)] for n, p in REST.items()}

    de, ne = pal_error(pal6, [(idx[k][BH:], rgb[k][BH:], nrgb[k][BH:]) for k in keys] +
                       [(fidx[k], frgb[k], fnrgb[k]) for k in fkeys])
    print(f"palette error (max channel) day: mean {de.mean():.2f} p99.9 {np.percentile(de, 99.9):.0f} max {de.max()}"
          f" | night: mean {ne.mean():.2f} p99.9 {np.percentile(ne, 99.9):.0f} max {ne.max()}")

    files = {"pal": pal565.astype("<u2").tobytes(), "paln": paln565.astype("<u2").tobytes(),
             "scene": wall.tobytes() + room[by:by + bh, bx:bx + bw].tobytes()}
    expected = {"rest": {}, "clips": {}}
    blank = np.zeros((H, W), np.uint8)

    rest_dec = {}  # rest image decoded onto a blank screen, as the firmware/host test start
    for n in REST_NAMES:
        buf, _, _ = encode_frames(blank, [(rest_idx[n], 1)], full=CAT_RECT)
        dec = decode_clip(buf, blank)
        assert np.array_equal(dec[-1][0][BH:], rest_idx[n][BH:]), f"rest {n} roundtrip"
        files[f"r_{n}"] = buf
        expected["rest"][n] = screen_hash(dec[-1][0], pal565)
        rest_dec[n] = dec[-1][0]

    table = []
    def frames_of(seq):
        out = []
        for p, ms, *mv in seq:
            if mv:
                mir = p["side"] < 0
                k = sprite_key(dict(p, side=1) if mir else p)
                out.append((np.fliplr(idx[k]) if mir else idx[k], ms, mv[0], mv[1], k, mir))
            else:
                out.append((idx[key_of(p)], ms))
        return out

    # the sprite bank: every pose drawn as a sprite, once, with one shared rect
    unrolled = {c["name"]: frames_of(expand(c, unroll=False)[0]) for c in CLIPS}
    skeys = sorted({f[4] for fr in unrolled.values() for f in fr if len(f) > 2})
    # (each pose also unmirrored at dx 0, so the rect holds what is stored as well as what is shown)
    # each pose in its own tight rect (only what differs from the plain wall)
    wall = SCENE["wall"]
    BANK["rects"] = {}
    for k in skeys:
        ys, xs = np.nonzero(idx[k] != wall[:, None])
        BANK["rects"][k] = (int(xs.min()), int(ys.min()), int(xs.max() + 1 - xs.min()), int(ys.max() + 1 - ys.min()))
    bank, BANK["offs"] = b"", {}
    for k in skeys:
        BANK["offs"][k] = len(bank)
        x, y, w, h = BANK["rects"][k]
        z = deflate(idx[k][y:y + h, x:x + w].tobytes())
        bank += struct.pack("<HHIhhHHHH", 0, SPRITE, len(z), 0, 0, x, y, w, h) + z
    BANK["bytes"] = bank
    files["sprites"] = bank
    print(f"sprite bank: {len(skeys)} poses, {len(bank) / 1024:.1f} KB, rect px avg "
          f"{sum(w * h for _, _, w, h in BANK['rects'].values()) // len(skeys)}")

    for c in CLIPS:
        once, loops = expand(c, unroll=False)
        start = rest_idx[c["start"]]
        buf, rect, sims = encode_frames(start, frames_of(once), loops=loops)
        assert rect[1] >= BH or rect == (0, 0, 0, 0), f"{c['name']}: draws into the fan band {rect}"
        # unrolled reference screens: the stored frames with loop bodies repeated
        ref, pos = [], 0
        for s0, s1, t in loops:
            ref += sims[pos:s1] + sims[s0:s1] * (t - 1)
            pos = s1
        ref += sims[pos:]
        fr = expanded[c["name"]]
        dec = decode_clip(buf, start)
        assert len(dec) == len(fr) == len(ref)
        for (a, _), b in zip(dec, ref):
            assert np.array_equal(a, b), f"{c['name']}: decode mismatch"
        for (a, _), (p, *mv) in zip(dec, fr):  # plain frames must show exactly their pose
            if len(mv) == 1:
                assert np.array_equal(a, idx[key_of(p)]), f"{c['name']}: frame != pose"
        assert np.array_equal(dec[-1][0], rest_idx[c["end"]]), f"{c['name']}: last frame != rest {c['end']}"
        files[c["name"]] = buf
        dec_fw = decode_clip(buf, rest_dec[c["start"]])
        expected["clips"][c["name"]] = {"start": c["start"], "frames": [screen_hash(a, pal565) for a, _ in dec_fw],
                                        "ms": [ms for _, ms in dec_fw]}
        table.append((c, rect, sum(f[1] for f in fr), len(buf), len(fr)))

    fan_info = []
    for mi, m in enumerate(fans.MODELS):
        band = {(sp, ai, ph, bl): fidx[(j, sp, ai, ph, bl)] for (j, sp, ai, ph, bl) in fidx if j == mi}
        buf, info = encode_fan(m, band)
        files[f"fan_{m.name}"] = buf
        fan_info.append((m, info, len(buf)))
        dec, _ = decode_frames(buf, FAN_HDR.size, info["frames"], np.zeros((H, W), np.uint8))
        expected.setdefault("fans", {})[m.name] = [screen_hash(s, pal565) for s, _ in dec]

    h = hashlib.sha1()
    for name in sorted(files):
        h.update(name.encode())
        h.update(files[name])
    version = h.hexdigest()[:16]
    order = sorted(files)
    blob, pos = {}, 24
    for name in order:
        blob[name] = (pos, len(files[name]))
        pos += len(files[name])
    pak = b"MEPK" + version.encode() + struct.pack("<I", pos - 24) + b"".join(files[n] for n in order)
    assert len(pak) == pos and len(version) == 16
    total = len(pak)
    # LittleFS: whole blocks per file (+ CTZ skip-list pointers, < 8 bytes per block)
    fs_est = -(-int(total * 1.001) // FS_BLOCK) * FS_BLOCK
    if fs_est > FS_BUDGET:
        for name in sorted(files, key=lambda n: -len(files[n])):
            print(f"  {name:24} {len(files[name]) / 1024:7.1f} KB")
    assert fs_est <= FS_BUDGET, f"assets need ~{fs_est // 1024} KB of LittleFS, budget {FS_BUDGET // 1024} KB"

    DATA.mkdir(parents=True, exist_ok=True)
    old = DATA / "me"  # previous multi-file layout
    if old.is_dir():
        for f in old.glob("*"):
            f.unlink()
        old.rmdir()
    PAK.write_bytes(pak)
    OUT.mkdir(exist_ok=True)
    expected["version"] = version
    json.dump(expected, open(OUT / "expected.json", "w"), indent=0)

    HDR.parent.mkdir(parents=True, exist_ok=True)
    with open(HDR, "w") as f:
        f.write("// Generated by tools/pet/build_assets.py - do not edit\n#pragma once\n#include <stdint.h>\n"
                "#ifdef ARDUINO\n#include <pgmspace.h>\n#define ME_PROGMEM PROGMEM\n#define ME_MEMCPY memcpy_P\n"
                "#else\n#include <string.h>\n#define ME_PROGMEM\n#define ME_MEMCPY memcpy\n#endif\n\n")
        f.write(f'#define ME_ASSET_VERSION "{version}"\n#define ME_WBITS {WBITS}\n')
        f.write('#define ME_PAK_PATH "/me.pak"\n#define ME_PAK_HEADER 24\n')
        f.write(f"#define ME_PAK_SIZE {len(pak)}\n\n")
        f.write("struct MeBlob {\n  uint32_t off;\n  uint32_t len;\n};\n\n")
        f.write("enum MePose : uint8_t { " + ", ".join(f"POSE_{n}" for n in REST_NAMES) + ", POSE_COUNT };\n")
        f.write("enum MeGroup : uint8_t { " + ", ".join(f"G_{g}" for g in GROUPS) + ", G_COUNT };\n\n")
        f.write(f"#define ME_FAN_BAND_H {BH}\n")
        f.write("// fan side a clip is for: 0 none, 'L' fan on the left, 'R' right, 'D' ceiling, 'C' centre\n")
        name_len = max(len(c["name"]) for c, _, _, _, _ in table) + 1
        f.write("// clip table lives in flash: read a row with meClip(c), never index ME_CLIPS_P directly\n")
        f.write(f"struct MeClipInfo {{\n  char name[{name_len}];\n  MePose start;\n  MePose end;\n  MeGroup group;\n"
                "  char fan;\n  uint32_t durationMs;\n  MeBlob blob;\n  bool sprite;  // needs the scene (MeScene)\n};\n\n")
        o, n_ = blob["pal"]
        f.write(f"inline const MeBlob ME_PAL_BLOB = {{{o}, {n_}}};\n")
        o, n_ = blob["paln"]
        f.write(f"inline const MeBlob ME_PALN_BLOB = {{{o}, {n_}}};  // night colours of the same indices\n")
        o, n_ = blob["sprites"]
        f.write(f"inline const MeBlob ME_SPRITES_BLOB = {{{o}, {n_}}};  // whole-cat poses of moving clips\n")
        o, n_ = blob["scene"]
        f.write(f"// room behind sprite frames: 320 wall indices, then the tuft rect\n"
                f"inline const MeBlob ME_SCENE_BLOB = {{{o}, {n_}}};\n"
                f"#define ME_BUSH_X {bx}\n#define ME_BUSH_Y {by}\n#define ME_BUSH_W {bw}\n#define ME_BUSH_H {bh}\n")
        f.write("inline const MeBlob ME_REST_BLOB[POSE_COUNT] = { " +
                ", ".join("{%d, %d}" % blob[f"r_{n}"] for n in REST_NAMES) + " };\n")
        f.write("inline const char* const ME_POSE_NAMES[POSE_COUNT] = { " +
                ", ".join(f'"{n}"' for n in REST_NAMES) + " };\n")
        f.write("inline const char* const ME_GROUP_NAMES[G_COUNT] = { " +
                ", ".join(f'"{g}"' for g in GROUPS) + " };\n\n")
        f.write(f"#define ME_CLIP_COUNT {len(table)}\n")
        f.write("inline const MeClipInfo ME_CLIPS_P[ME_CLIP_COUNT] ME_PROGMEM = {\n")
        for c, rect, dur, _, _ in table:
            fan = f"'{c['fan']}'" if c["fan"] else "0"
            o, n_ = blob[c["name"]]
            spr = "true" if any(st[0] == "sprite" for st in c["steps"]) else "false"
            f.write(f'  {{"{c["name"]}", POSE_{c["start"]}, POSE_{c["end"]}, G_{c["group"]}, {fan}, {dur}, '
                    f'{{{o}, {n_}}}, {spr}}},\n')
        f.write("};\n")
        f.write("inline MeClipInfo meClip(int c) {\n  MeClipInfo ci;\n"
                "  ME_MEMCPY(&ci, &ME_CLIPS_P[c], sizeof ci);\n  return ci;\n}\n\n")
        f.write(f"#define ME_FAN_COUNT {len(fan_info)}\n")
        f.write("// fan models, one per day (day-of-year % ME_FAN_COUNT)\n")
        f.write("inline const char* const ME_FAN_NAMES[ME_FAN_COUNT] = { " +
                ", ".join(f'"{m.name}"' for m, _, _ in fan_info) + " };\n")
        f.write("// sky window of each fan model's band: x, y, w, h (plain wall, drawn by MeSky)\n")
        f.write("inline const uint16_t ME_FAN_WINDOW[ME_FAN_COUNT][4] = { " +
                ", ".join("{%d, %d, %d, %d}" % m.window for m, _, _ in fan_info) + " };\n")
        f.write("inline const MeBlob ME_FAN_BLOB[ME_FAN_COUNT] = { " +
                ", ".join("{%d, %d}" % blob[f"fan_{m.name}"] for m, _, _ in fan_info) + " };\n")

    print(f"{'clip':16} {'from':7} {'to':7} {'group':8} {'frames':>6} {'ms':>6} {'KB':>6}")
    for c, rect, dur, size, nf in table:
        print(f"{c['name']:16} {c['start']:7} {c['end']:7} {c['group']:8} {nf:6} {dur:6} {size / 1024:6.1f}")
    for m, info, size in fan_info:
        print(f"fan {m.name:5} frames {info['frames']:3} ind {info['ind']} head {info['head']} {size / 1024:6.1f} KB")
    print(f"total {total / 1024:.0f} KB, LittleFS estimate {fs_est / 1024:.0f} KB of budget {FS_BUDGET / 1024:.0f} KB, "
          f"{len(files)} files, version {version}")

    if args.preview:
        pv = Path(args.preview)
        pv.mkdir(parents=True, exist_ok=True)
        def rgb_of(p5):
            return np.stack([((p5 >> 11) & 31) << 3, ((p5 >> 5) & 63) << 2, (p5 & 31) << 3], -1).astype(np.uint8)
        for c in CLIPS:
            start = rest_idx[c["start"]]
            o, n_ = blob[c["name"]]
            dec = decode_clip(PAK.read_bytes()[o:o + n_], start)
            for sfx, p5 in (("", pal565), ("_night", paln565)):
                pal_rgb = rgb_of(p5)
                ims = [Image.fromarray(pal_rgb[start])] + [Image.fromarray(pal_rgb[a]) for a, _ in dec]
                durs = [400] + [ms for _, ms in dec]
                durs[-1] += 600
                ims[0].save(pv / f"{c['name']}{sfx}.gif", save_all=True, append_images=ims[1:], duration=durs, loop=0)
        for sfx, p5 in (("", pal565), ("_night", paln565)):  # each fan's full band
            rows = [fidx[(mi, 2, 1 if len(m.yaws) > 1 else 0, 0.0, 0.0)] if (mi, 2, 1, 0.0, 0.0) in fidx
                    else fidx[(mi, 0, 0, 0.0, 0.0)] for mi, m in enumerate(fans.MODELS)]
            Image.fromarray(rgb_of(p5)[np.concatenate(rows, 0)]).save(pv / f"fans{sfx}.png")
        print(f"previews in {pv}")


if __name__ == "__main__":
    main()
