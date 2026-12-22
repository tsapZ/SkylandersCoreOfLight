"""subtitle.py (py -3.8): CORE OF LIGHT as the logo's own subtitle, the way GIANTS and SWAP FORCE sit in theirs: our own block
letters pulled into the arch, chipped edges, a pale line, a hard shadow. No band. Writes subtitle.png (transparent, laid over the
770x366 logo cut at twice its size, with the plate's blue where the old subtitle was) and plain.png (without the game's logo).
subtitle.py <out folder> [the disc's nxebg.jpg, for a preview]"""
import math

import cv2
import numpy as np
from PIL import Image

U = 12          # pixels per letter unit while drawing (a letter is 100 units high)
OUT = 2         # the overlay's size against the logo cut
SS = 3          # supersampling of the overlay
rng = np.random.RandomState(11)


class Glyph:
    """One letter, drawn from boxes with chosen round corners; cut() takes away."""

    def __init__(self, width):
        self.w = width
        self.a = np.zeros(((100 + 20) * U, int((width + 20) * U)), np.uint8)

    def poly(self, pts, v=255):
        cv2.fillPoly(self.a, [np.array([((x + 10) * U, (y + 10) * U) for x, y in pts], np.int32)], v, cv2.LINE_AA)
        return self

    def box(self, x0, y0, x1, y1, r=(0, 0, 0, 0), v=255):
        pts = []
        for (cx, cy, sx, sy), k, start in zip(((x0, y0, 1, 1), (x1, y0, -1, 1), (x1, y1, -1, -1), (x0, y1, 1, -1)), r, (180, 270, 0, 90)):
            if not k:
                pts.append((cx, cy))
                continue
            for i in range(13):
                t = math.radians(start + 90 * i / 12)
                pts.append((cx + sx * k + k * math.cos(t), cy + sy * k + k * math.sin(t)))
        return self.poly(pts, v)

    def cut(self, *a, **k):
        return self.box(*a, v=0, **k)


T, B = 25, 22  # stem and bar


def letter(ch):
    if ch == "C":
        g = Glyph(62).box(0, 0, 62, 100, (22, 12, 12, 22)).cut(T, B, 39, 100 - B, r=(7, 0, 0, 7))
        return g.poly([(39, 37), (63, 31), (63, 69), (39, 63)], 0).poly([(38, B), (39.2, B), (39.2, 100 - B), (38, 100 - B)], 0)
    if ch == "O":
        return Glyph(66).box(0, 0, 66, 100, (22, 22, 22, 22)).cut(T, B, 66 - T, 100 - B, r=(6, 6, 6, 6))
    if ch == "R":
        g = Glyph(66).box(0, 0, 63, 60, (0, 20, 10, 0)).box(0, 0, T, 100)
        g.poly([(30, 50), (52, 50), (63, 62), (66, 100), (41, 100), (38, 66), (30, 60)])
        return g.cut(T, 20, 39, 41, r=(0, 5, 5, 0)).cut(T, 60, 38.5, 101)
    if ch == "E":
        g = Glyph(56).box(0, 0, 56, 100)
        return g.poly([(T, B), (57, B), (57, 37), (T, 40)], 0).poly([(T, 60), (57, 63), (57, 78), (T, 78)], 0).cut(51, 36, 58, 64)
    if ch == "F":
        g = Glyph(55).box(0, 0, 55, 100)
        return g.poly([(T, B), (56, B), (56, 38), (T, 41)], 0).poly([(T, 63), (56, 60), (56, 101), (T, 101)], 0).cut(49, 36, 57, 64)
    if ch == "L":  # its foot runs on under the I
        return Glyph(54).box(0, 0, T, 100).box(0, 100 - B, 54, 100, (0, 0, 9, 0))
    if ch == "I":
        return Glyph(T).box(0, 0, T, 100)
    if ch == "G":
        g = Glyph(66).box(0, 0, 66, 100, (22, 12, 0, 22)).cut(T, B, 42, 100 - B, r=(7, 0, 0, 7))
        return g.poly([(41, 36), (67, 30), (67, 47), (41, 47)], 0).cut(33, 46, 42, 62, v=255) if False else \
            g.poly([(41, 36), (67, 30), (67, 47), (41, 47)], 0).box(34, 47, 45, 63)
    if ch == "H":
        return Glyph(66).box(0, 0, 66, 100).cut(T, -1, 66 - T, 39).cut(T, 61, 66 - T, 101)
    if ch == "T":
        return Glyph(64).box(0, 0, 64, B, (0, 0, 0, 0)).box(20, 0, 20 + T, 100)
    raise KeyError(ch)


def chipped(a, seed):
    """Edges as if knocked against stone: a slight wander and a few bites."""
    r = np.random.RandomState(seed)
    h, w = a.shape
    wander = cv2.resize(r.randn(h // (4 * U) + 2, w // (4 * U) + 2).astype(np.float32), (w, h), interpolation=cv2.INTER_CUBIC)
    fine = cv2.resize(r.randn(h // U + 2, w // U + 2).astype(np.float32), (w, h), interpolation=cv2.INTER_CUBIC)
    inside = cv2.distanceTransform((a > 127).astype(np.uint8), cv2.DIST_L2, 5) - cv2.distanceTransform((a <= 127).astype(np.uint8), cv2.DIST_L2, 5)
    m = (inside + wander * 0.30 * U + fine * 0.10 * U > 0.2 * U).astype(np.uint8) * 255
    contours, _ = cv2.findContours(m, cv2.RETR_CCOMP, cv2.CHAIN_APPROX_NONE)
    for c in contours:
        for _ in range(max(1, int(len(c) / (120 * U)))):
            x, y = c[r.randint(len(c))][0]
            n = 7
            size = r.uniform(1.4, 3.0) * U
            pts = [(x + math.cos(2 * math.pi * i / n) * size * r.uniform(0.55, 1.2),
                    y + math.sin(2 * math.pi * i / n) * size * r.uniform(0.55, 1.5)) for i in range(n)]
            cv2.fillPoly(m, [np.array(pts, np.int32)], 0)
    return m


def line(text, gap=5.5, space=22):
    """The letters in a row: (mask 100 units high plus margins, width in units)."""
    parts, x = [], 0.0
    for i, ch in enumerate(text):
        if ch == " ":
            x += space - gap
            continue
        g = letter(ch)
        if False:
            x -= 63 - T        # over the L's foot
        parts.append((x, chipped(g.a, 40 + i * 7)))
        x += g.w + gap
    width = x - gap
    row = np.zeros((120 * U, int((width + 20) * U) + 2), np.uint8)
    for x, a in parts:
        x0 = int(x * U)
        row[:, x0:x0 + a.shape[1]] = np.maximum(row[:, x0:x0 + a.shape[1]], a[:, :row.shape[1] - x0])
    return row, width


def warp(row, width, size, x0, x1, top, bottom, scale):
    """The row pulled between two curves (y over x, both in the target's units)."""
    h, w = size
    xs = (np.arange(w) + 0.5) / scale
    u = (xs - x0) / (x1 - x0)
    t, b = np.interp(xs, *top), np.interp(xs, *bottom)
    ys = (np.arange(h)[:, None] + 0.5) / scale
    v = (ys - t[None]) / (b - t)[None]
    mx = np.repeat(((u * width + 10) * U)[None], h, 0).astype(np.float32)
    my = ((v * 100 + 10) * U).astype(np.float32)
    small = cv2.GaussianBlur(row, (0, 0), 1.6)
    return cv2.remap(small, mx, my, cv2.INTER_LINEAR, borderValue=0).astype(np.float32) / 255, v


def curve(points):
    """A smooth curve through the measured points."""
    x, y = np.array(points, float).T
    p = np.polyfit(x, y, 4)
    xx = np.linspace(x[0] - 60, x[-1] + 60, 400)
    return xx, np.polyval(p, xx)


def ramp(v, stops):
    v = np.clip(v, 0, 1)
    pos = [s[0] for s in stops]
    cols = np.array([[int(s[1][i:i + 2], 16) for i in (1, 3, 5)] for s in stops], float)
    return np.stack([np.interp(v, pos, cols[:, k]) for k in range(3)], -1)


def over(dst, col, alpha):
    a = alpha[..., None]
    out_a = a + dst[..., 3:] * (1 - a)
    rgb = (np.asarray(col, float) * a + dst[..., :3] * dst[..., 3:] * (1 - a)) / np.maximum(out_a, 1e-6)
    dst[..., :3], dst[..., 3:] = rgb, out_a


def grow(mask, px):
    d = cv2.distanceTransform((mask < 0.5).astype(np.uint8), cv2.DIST_L2, 5)
    return np.clip(px - d + 0.5, 0, 1)


LIGHT = [(0.0, "#fffdf0"), (0.30, "#fff2b4"), (0.55, "#ffce3e"), (0.80, "#fb9a1c"), (1.0, "#e8650f")]


def dress(canvas, m, v, unit):
    """The letters' look: hard shadow to the lower left, pale line, light at the top to fire at the bottom."""
    n = int(4.2 * unit)
    dark = np.zeros_like(m)
    body = grow(m, 0.8 * unit)
    for i in range(n + 1):
        s = np.float32([[1, 0, -i * 0.85], [0, 1, i]])
        dark = np.maximum(dark, cv2.warpAffine(body, s, (m.shape[1], m.shape[0])))
    over(canvas, (13, 14, 26), dark)
    over(canvas, (255, 246, 205), m)
    d = cv2.distanceTransform((m > 0.5).astype(np.uint8), cv2.DIST_L2, 5)
    face = np.clip(d - 0.95 * unit + 0.5, 0, 1)
    over(canvas, ramp(v, LIGHT), face)


def down(canvas, k):
    h, w = canvas.shape[0] // k, canvas.shape[1] // k
    pre = canvas.copy()
    pre[..., :3] *= pre[..., 3:]
    small = pre[:h * k, :w * k].reshape(h, k, w, k, 4).mean((1, 3))
    small[..., :3] /= np.maximum(small[..., 3:], 1e-6)
    small[..., 3] *= 255
    return Image.fromarray(np.clip(small, 0, 255).round().astype(np.uint8), "RGBA")


def subtitle():
    k = OUT * SS                       # pixels per logo pixel
    W, H = 770, 366
    canvas = np.zeros((H * k, W * k, 4))
    # Measured in the disc's picture (at twice the size, from a cut that starts 30 px left of and above the logo's): the free strip between
    # SKYLANDERS' shadow and the discs.
    P = lambda pts: [((x / 2 - 30), (y / 2 - 30)) for x, y in pts]
    top = curve(P([(262, 505), (380, 455), (500, 424), (660, 398), (828, 388), (1000, 398), (1140, 420), (1270, 455), (1398, 506)]))
    bottom = curve(P([(262, 628), (380, 590), (500, 565), (660, 543), (828, 536), (1000, 543), (1140, 562), (1270, 590), (1398, 632)]))
    # The old subtitle's strip in the plate's blue, bright in the middle as the plate is.
    xs = (np.arange(W * k) + 0.5) / k
    ys = (np.arange(H * k)[:, None] + 0.5) / k
    hole_top = np.interp(xs, *curve(P([(256, 484), (380, 448), (500, 418), (640, 379), (828, 377), (1000, 387), (1140, 402), (1270, 445), (1400, 494)])))
    hole_bottom = np.interp(xs, *curve(P([(256, 636), (380, 600), (500, 566), (660, 540), (828, 531), (1000, 540), (1140, 562), (1270, 604), (1400, 656)])))
    inside = np.clip(np.minimum(ys - hole_top[None], hole_bottom[None] - ys) * k + 0.5, 0, 1)
    inside *= ((xs > 262 / 2 - 30 - 3) & (xs < 1402 / 2 - 30 + 1))[None]
    far = np.clip(np.abs(xs - 383) / 300, 0, 1)[None] ** 1.3
    blue = np.array([13, 62, 118])[None, None] * (1 - far[..., None]) + np.array([16, 41, 90])[None, None] * far[..., None]
    over(canvas, np.broadcast_to(blue, canvas.shape[:2] + (3,)), inside)
    row, width = line("CORE OF LIGHT")
    m, v = warp(row, width, canvas.shape[:2], 262 / 2 - 30 + 3, 1398 / 2 - 30 - 1, top, bottom, k)
    dress(canvas, m, v, k * 1.0)
    return down(canvas, SS)


def plain():
    """Without the game's logo (no disc yet): the same letters, larger, on their own plate."""
    k = 3 * SS
    W, H = 640, 190
    canvas = np.zeros((H * k, W * k, 4))
    arch = lambda mid, end: curve([(40 + 560 * i / 8, mid + (end - mid) * ((i - 4) / 4.0) ** 2) for i in range(9)])
    row, width = line("CORE OF LIGHT")
    m, v = warp(row, width, canvas.shape[:2], 40, 600, arch(30, 66), arch(120, 156), k)
    # One plate without holes: grown wide, then taken back.
    wide = grow(m, 24 * k)
    wide = np.clip(cv2.distanceTransform((wide > 0.5).astype(np.uint8), cv2.DIST_L2, 5) - 11.5 * k + 0.5, 0, 1)
    over(canvas, (92, 150, 206), wide)
    over(canvas, (16, 41, 90), np.clip(cv2.distanceTransform((wide > 0.5).astype(np.uint8), cv2.DIST_L2, 5) - 1.6 * k + 0.5, 0, 1))
    dress(canvas, m, v, k * 1.5)
    return down(canvas, SS)


if __name__ == "__main__":
    import os
    import sys

    out = sys.argv[1]
    s = subtitle()
    s.save(os.path.join(out, "subtitle.png"), optimize=True)
    plain().save(os.path.join(out, "plain.png"), optimize=True)
    if len(sys.argv) > 2:  # a look at it over the logo of your own disc; not for the repository
        logo = Image.open(sys.argv[2]).convert("RGB")
        cut = logo.crop((570, 350, 570 + 770, 350 + 366)).resize((1540, 732), Image.LANCZOS).convert("RGBA")
        cut.alpha_composite(s)
        cut.save("subtitle_preview.png")
