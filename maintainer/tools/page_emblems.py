"""The emblem with one to six petals lit, for the README's game cards: .github/images/cards/emblem_1.png ... _6.png,
160 px, from assets/ui/morpheus284/icon.png (morpheus284, CC BY 4.0). Needs ffmpeg in the PATH (reads and writes the
PNGs), else stdlib only. Run once; page_cards.py puts the pictures into the cards.

Each petal is found by its own light, not cut out by an angle: the bright cores are the six connected areas, every other
pixel belongs to the nearest core, and a petal that is off loses its light and glow there."""
import math
import os
import subprocess

HERE = os.path.dirname(os.path.abspath(__file__))
SOURCE = os.path.join(HERE, "..", "..", "assets", "ui", "morpheus284", "icon.png")
OUT = os.path.join(HERE, "..", "..", ".github", "images", "cards")
SIZE = 298          # the source's width and height
INNER = 0.74        # the dish inside the metal rim, of the radius
DARK = (9, 33, 72)  # a petal that is off


def smooth(a, b, v):
    t = min(1.0, max(0.0, (v - a) / (b - a)))
    return t * t * (3 - 2 * t)


def main():
    raw = subprocess.run(["ffmpeg", "-v", "error", "-i", SOURCE, "-f", "rawvideo", "-pix_fmt", "rgba", "-"],
                         capture_output=True, check=True).stdout
    assert len(raw) == SIZE * SIZE * 4, len(raw)
    c = (SIZE - 1) / 2
    px = [raw[i:i + 4] for i in range(0, len(raw), 4)]

    def inside(i):
        return math.hypot(i % SIZE - c, i // SIZE - c) < INNER * SIZE / 2

    # The six cores: connected areas of nearly white pixels.
    core = {i for i in range(len(px)) if inside(i) and px[i][0] > 235 and px[i][1] > 200}
    petals = []
    while core:
        todo, area = [core.pop()], []
        while todo:
            i = todo.pop()
            area.append(i)
            for j in (i - 1, i + 1, i - SIZE, i + SIZE):
                if j in core:
                    core.remove(j)
                    todo.append(j)
        if len(area) > 200:
            petals.append(area)
    assert len(petals) == 6, [len(p) for p in petals]

    def clock(area):
        x = sum(i % SIZE for i in area) / len(area) - c
        y = sum(i // SIZE for i in area) / len(area) - c
        return (math.degrees(math.atan2(x, -y)) + 20) % 360  # from the top, clockwise

    petals.sort(key=clock)
    print("petals at", [round(clock(p) - 20) for p in petals])
    edges = []
    for area in petals:
        have = set(area)
        edges.append([(i % SIZE, i // SIZE) for i in area
                      if not {i - 1, i + 1, i - SIZE, i + SIZE} <= have])

    # The dish's own blue by distance from the middle: the median of the pixels without glow in each ring.
    rings = {}
    for i, p in enumerate(px):
        if inside(i) and p[0] < 25:
            rings.setdefault(int(math.hypot(i % SIZE - c, i // SIZE - c) / 8), []).append(p)
    blue = {}
    for r in range(int(SIZE / 16) + 2):
        near = min(rings, key=lambda k: abs(k - r))
        blue[r] = [sorted(p[k] for p in rings[near])[len(rings[near]) // 2] for k in range(3)]

    owner, off = {}, {}
    for i, p in enumerate(px):
        if not inside(i):
            continue
        x, y = i % SIZE, i // SIZE
        owner[i] = min(range(6), key=lambda n: min((x - a) ** 2 + (y - b) ** 2 for a, b in edges[n]))
        base = blue[int(math.hypot(x - c, y - c) / 8)]
        glow, body = smooth(12, 60, p[0]), smooth(150, 235, p[1])
        off[i] = bytes(min(255, round((p[k] * (1 - glow) + base[k] * glow) * (1 - body) + DARK[k] * body))
                       for k in range(3)) + p[3:4]
    for lit in range(1, 7):
        data = b"".join(off[i] if i in owner and owner[i] >= lit else px[i] for i in range(len(px)))
        subprocess.run(["ffmpeg", "-v", "error", "-y", "-f", "rawvideo", "-pix_fmt", "rgba", "-s", "%dx%d" % (SIZE, SIZE),
                        "-i", "-", "-vf", "scale=160:160:flags=lanczos", "-frames:v", "1", "-update", "1",
                        os.path.join(OUT, "emblem_%d.png" % lit)], input=data, check=True)


if __name__ == "__main__":
    main()
