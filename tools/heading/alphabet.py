"""alphabet.py (py -3.8): the launcher's heading letters, the same hand as CORE OF LIGHT (subtitle.py), as one picture with three
layers (shadow, pale line, face; each only a mask, the launcher colours them) and the table for the C++ side.
alphabet.py <heading.png> <heading_letters.inc>"""
import sys

import cv2
import numpy as np
from PIL import Image

import subtitle as s
from subtitle import B, T, U, Glyph

PX = 128            # a letter's height in the picture
PAD = 14            # units round each letter (the shadow lies in it)
WIDTH = 2048


def digit(ch):
    r5 = (5, 5, 5, 5)
    if ch == "0":
        return Glyph(61).box(0, 0, 61, 100, (22, 22, 22, 22)).cut(T, B, 61 - T, 100 - B, r=r5)
    if ch == "1":
        return Glyph(42).box(17, 0, 42, 100).poly([(18, 0), (18, 34), (0, 36), (0, 20)])
    if ch == "2":
        g = Glyph(60).box(0, 0, 60, 100, (12, 22, 0, 0)).poly([(-1, 22), (35, 22), (35, 39), (-1, 35)], 0)
        return g.poly([(25, 60), (61, 58), (61, 78), (25, 78)], 0)
    if ch == "3":
        g = Glyph(60).box(0, 0, 60, 100, (8, 20, 22, 8)).poly([(-1, 21), (35, 21), (35, 40), (-1, 34)], 0)
        return g.poly([(-1, 66), (35, 60), (35, 79), (-1, 79)], 0).cut(-1, 30, 12, 70).poly([(61, 44), (54, 50), (61, 56)], 0)
    if ch == "4":
        return Glyph(66).box(32, 0, 57, 100).box(0, 0, 23, 64).box(0, 45, 66, 66)
    if ch == "5":
        g = Glyph(60).box(0, 0, 60, 100, (0, 0, 22, 10)).poly([(T, 21), (61, 21), (61, 38), (T, 38)], 0)
        return g.poly([(-1, 67), (35, 60), (35, 79), (-1, 79)], 0)
    if ch == "6":
        g = Glyph(61).box(0, 0, 61, 100, (22, 10, 22, 22)).poly([(T, 21), (62, 21), (62, 35), (T, 39)], 0)
        return g.cut(T, 58, 37, 80, r=r5)
    if ch == "7":
        return Glyph(58).poly([(0, 0), (58, 0), (58, 26), (38, 100), (11, 100), (30, 24), (0, 24)])
    if ch == "8":
        g = Glyph(62).box(0, 0, 62, 100, (20, 20, 22, 22)).cut(T, 20, 37, 40, r=r5).cut(T, 60, 37, 80, r=r5)
        return g.poly([(63, 44), (56, 50), (63, 56)], 0).poly([(-1, 44), (6, 50), (-1, 56)], 0)
    g = Glyph(61).box(0, 0, 61, 100, (22, 22, 22, 10)).poly([(-1, 65), (36, 61), (36, 79), (-1, 79)], 0)  # 9
    return g.cut(T, 20, 37, 42, r=r5)


def extra(ch):
    if ch == "A":
        return Glyph(65).box(0, 0, 65, 100, (22, 22, 0, 0)).cut(T, 21, 65 - T, 45, r=(5, 5, 0, 0)).cut(T, 65, 65 - T, 101)
    if ch == "B":
        g = Glyph(64).box(0, 0, 64, 100, (0, 18, 20, 0)).cut(T, 20, 40, 40, r=(0, 5, 5, 0)).cut(T, 60, 40, 80, r=(0, 5, 5, 0))
        return g.poly([(65, 43), (57, 50), (65, 57)], 0)
    if ch == "D":
        return Glyph(66).box(0, 0, 66, 100, (0, 25, 25, 0)).cut(T, B, 41, 100 - B, r=(0, 7, 7, 0))
    if ch == "J":
        g = Glyph(56).box(31, 0, 56, 90).box(0, 58, 56, 100, (0, 0, 22, 20))
        return g.cut(22, 50, 31, 100 - B, r=(0, 0, 5, 5))
    if ch == "K":
        return Glyph(67).box(0, 0, T, 100).poly([(24, 42), (40, 0), (67, 0), (48, 49), (68, 100), (41, 100), (24, 58)])
    if ch == "M":
        return Glyph(91).box(0, 0, 91, 100, (0, 18, 0, 0)).cut(T, B, 33, 101).cut(58, B, 66, 101)
    if ch == "N":
        return Glyph(66).box(0, 0, 66, 100, (0, 22, 0, 0)).cut(T, B, 41, 101, r=(0, 6, 0, 0))
    if ch == "P":
        return Glyph(63).box(0, 0, 63, 65, (0, 20, 20, 0)).box(0, 0, T, 100).cut(T, 20, 39, 45, r=(0, 5, 5, 0))
    if ch == "Q":
        return s.letter("O").poly([(36, 70), (52, 64), (70, 106), (50, 106)])
    if ch == "S":
        g = Glyph(61).box(0, 0, 61, 100, (22, 10, 22, 10))
        return g.poly([(T, 21), (62, 21), (62, 33), (T, 39)], 0).poly([(-1, 67), (36, 61), (36, 79), (-1, 79)], 0)
    if ch == "U":
        return Glyph(66).box(0, 0, 66, 100, (0, 0, 22, 22)).cut(T, -1, 41, 100 - B, r=(0, 0, 6, 6))
    if ch == "V":
        return Glyph(70).poly([(0, 0), (26, 0), (35, 56), (44, 0), (70, 0), (50, 100), (20, 100)])
    if ch == "W":
        return Glyph(91).box(0, 0, 91, 100, (0, 0, 18, 18)).cut(T, -1, 33, 100 - B).cut(58, -1, 66, 100 - B)
    if ch == "X":
        return Glyph(70).poly([(0, 0), (27, 0), (35, 27), (43, 0), (70, 0), (51, 50), (70, 100), (43, 100), (35, 73), (27, 100), (0, 100),
                               (19, 50)])
    if ch == "Y":
        return Glyph(68).poly([(0, 0), (27, 0), (34, 33), (41, 0), (68, 0), (47, 62), (47, 100), (21, 100), (21, 62)])
    if ch == "Z":
        return Glyph(60).poly([(0, 0), (60, 0), (60, 25), (30, 78), (60, 78), (60, 100), (0, 100), (0, 75), (30, 22), (0, 22)])
    if ch in "0123456789":
        return digit(ch)
    if ch == "'":
        return Glyph(22).poly([(0, 0), (22, 0), (18, 30), (6, 30)])
    if ch == "-":
        return Glyph(34).box(0, 40, 34, 61)
    if ch == "!":
        return Glyph(T).poly([(0, 0), (25, 0), (21, 66), (4, 66)]).box(0, 77, T, 100)
    if ch == ".":
        return Glyph(T).box(0, 77, T, 100)
    base = {"\u00c4": "A", "\u00d6": "O", "\u00dc": "U"}.get(ch)
    if base:  # the letter lower, two square dots over it
        g = make(base)
        a, h = g.a, 120 * U
        low = cv2.resize(a[10 * U:110 * U], (a.shape[1], 80 * U), interpolation=cv2.INTER_AREA)
        g.a = np.zeros_like(a)
        g.a[30 * U:110 * U] = low
        return g.box(9, -1, 28, 14).box(g.w - 28, -1, g.w - 9, 14)
    return None


def make(ch):
    try:
        return s.letter(ch)
    except KeyError:
        return extra(ch)


def layers(ch, i):
    """(shadow, line, face) masks of one letter with PAD round it, and its width in units."""
    g = make(ch)
    a = cv2.copyMakeBorder(s.chipped(g.a, 40 + i * 7), *([(PAD - 10) * U] * 4), cv2.BORDER_CONSTANT, value=0)
    k = PX / 100.0 * 3
    m = cv2.resize(cv2.GaussianBlur(a, (0, 0), 1.6), (int(round(a.shape[1] / U * k)), int(round(a.shape[0] / U * k))),
                   interpolation=cv2.INTER_AREA).astype(np.float32) / 255
    unit = k * 0.92
    dark, body = np.zeros_like(m), s.grow(m, 0.9 * unit)
    for j in range(int(7.5 * unit) + 1):
        dark = np.maximum(dark, cv2.warpAffine(body, np.float32([[1, 0, -j * 0.85], [0, 1, j]]), (m.shape[1], m.shape[0])))
    d = cv2.distanceTransform((m > 0.5).astype(np.uint8), cv2.DIST_L2, 5)
    face = np.clip(d - 1.7 * unit + 0.5, 0, 1)
    small = [cv2.resize(x, (int(round(m.shape[1] / 3.0)), int(round(m.shape[0] / 3.0))), interpolation=cv2.INTER_AREA) for x in (dark, m, face)]
    return small, g.w


if __name__ == "__main__":
    chars = "ABCDEFGHIJKLMNOPQRSTUVWXYZ\u00c4\u00d6\u00dc'-!.0123456789"
    x = y = 0
    row_h = int(round((100 + 2 * PAD) * PX / 100.0))
    cells, table = [], []
    for i, ch in enumerate(chars):
        parts, w = layers(ch, i)
        for p in parts:
            if x + p.shape[1] + 2 > WIDTH:
                x, y = 0, y + row_h + 2
            cells.append((x, y, p))
            if p is parts[0]:
                table.append([ord(ch), w, p.shape[1]])
            table[-1] += [x, y]
            x += p.shape[1] + 2
    height = (y + row_h + 3) // 4 * 4 + 4
    alpha = np.zeros((height, WIDTH), np.float32)
    for cx, cy, p in cells:
        alpha[cy:cy + p.shape[0], cx:cx + p.shape[1]] = np.maximum(alpha[cy:cy + p.shape[0], cx:cx + p.shape[1]], p)
    im = Image.fromarray((alpha * 255).round().astype(np.uint8), "L")
    white = Image.new("L", im.size, 255)
    Image.merge("LA", (white, im)).save(sys.argv[1], optimize=True)
    with open(sys.argv[2], "w", newline="\n") as f:
        f.write("// Made by tools/heading/alphabet.py with heading.png: the letters' places in it. {code point, width in units (a letter is 100\n"
                "// high), width in the picture, then x and y of the shadow, the line and the face}.\n")
        f.write("constexpr int kHeadingPicture[2] = {%d, %d};\nconstexpr int kHeadingCell = %d;  // a cell's height\n" % (WIDTH, height, row_h))
        f.write("constexpr float kHeadingPad = %d;    // units round each letter in its cell\nconstexpr int kHeadingLetters[][9] = {\n" % PAD)
        for t in table:
            f.write("    {%s},\n" % ", ".join(str(v) for v in t))
        f.write("};\n")
    print(WIDTH, height, len(table))
    im.save("alphabet_view.png")
