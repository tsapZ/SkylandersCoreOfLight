"""The README's two speed charts: .github/images/cards/fps_pc.svg and fps_players.svg. Stdlib only.

    python maintainer/tools/page_fps.py

PC: each game's hub without the frame limit at 2x, measured on one PC. PLAYERS: the typical FPS per graphics card from
the logs in problem reports; lowest and highest game. The same numbers stand in the README's folded table: change both."""
import os
from xml.sax.saxutils import escape

OUT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..", ".github", "images", "cards")

PC = [("Spyro's Adventure", 173), ("Giants", 137), ("Swap Force", 135), ("Trap Team", 133), ("SuperChargers", 190),
      ("Imaginators", 140)]

# resolution, [(graphics, lowest FPS, highest FPS: over its games and players)]
PLAYERS = [
    ("At 3x (4K)", [("GeForce RTX 4070 Ti SUPER", 124, 124)]),
    ("At 2x (1440p)", [("GeForce RTX 3060 Ti", 118, 120), ("GeForce GTX 1660 SUPER", 91, 140),
                       ("GeForce GTX 1650 SUPER", 55, 55), ("Radeon RX 570", 34, 46)]),
    ("At 1x (720p)", [("GeForce GTX 1650", 55, 60), ("Intel Arc (laptop)", 51, 54), ("Intel Iris Xe (laptop)", 47, 47),
                      ("Steam Deck", 35, 60), ("Intel HD 520 (laptop)", 20, 20)]),
]

STYLE = "text{font-family:'Segoe UI',Ubuntu,'Helvetica Neue',Arial,sans-serif;fill:#fff}.dim{fill:#b4c2e4}"
GOLD, LIGHT, EMPTY = "#f2c14e", "#93804f", "#101c38"
WIDTH, LEFT, RIGHT = 720, 262, 590 # the bars' start and end; the values stand right of them
ROW = 34


def bar(x, y, w, colour):
    """Square at the start, rounded at the end."""
    return '<path d="M%.1f %.1fh%.1fa4 4 0 0 1 4 4v8a4 4 0 0 1-4 4h-%.1fz" fill="%s"/>' % (x, y, w - 4, w - 4, colour)


def chart(title, note, groups, top, alt):
    rows = sum(len(items) for _, items in groups)
    heads = sum(1 for head, _ in groups if head)
    height = 104 + rows * ROW + heads * 38 + 40
    scale = (RIGHT - LEFT) / top
    p = ['<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 %d %d" role="img" aria-label="%s">' %
         (WIDTH, height, escape(alt, {'"': "&quot;"})), "<style>%s</style>" % STYLE,
         '<rect x="2" y="2" width="%d" height="%d" rx="20" fill="#1c2f56" stroke="#5079b0" stroke-width="4"/>' %
         (WIDTH - 4, height - 4),
         '<text x="32" y="46" font-size="24" font-weight="700">%s</text>' % escape(title),
         '<text x="32" y="72" font-size="16" class="dim">%s</text>' % escape(note)]
    y, bars = 100, []
    first = y
    for head, items in groups:
        if head:
            bars.append('<text x="32" y="%d" font-size="16" font-weight="700" fill="%s" style="fill:%s">%s</text>' %
                        (y + 20, GOLD, GOLD, escape(head)))
            y += 38
        for name, low, high in items:
            bars.append('<text x="32" y="%d" font-size="17">%s</text>' % (y + 14, escape(name)))
            bars.append('<rect x="%d" y="%d" width="%d" height="16" rx="4" fill="%s"/>' % (LEFT, y, RIGHT - LEFT, EMPTY))
            if high > low:
                bars.append(bar(LEFT, y, high * scale, LIGHT))
            bars.append(bar(LEFT, y, low * scale, GOLD))
            value = "%d to %d" % (low, high) if high > low else "%d" % low
            bars.append('<text x="%d" y="%d" font-size="17" font-weight="700">%s</text>' % (RIGHT + 14, y + 14, value))
            y += ROW
    x = LEFT + 60 * scale
    p += bars
    p.append('<path d="M%.1f %dV%d" stroke="#fff" stroke-width="2" stroke-dasharray="4 4" opacity=".8"/>' % (x, first - 6, y - 6))
    p.append('<text x="%.1f" y="%d" font-size="15" class="dim" text-anchor="middle">60 FPS</text>' % (x, y + 14))
    p.append("</svg>")
    return "\n".join(p) + "\n"


def main():
    pc_alt = "FPS on my PC without the frame limit: " + ", ".join("%s %d" % g for g in PC)
    players_alt = "Typical FPS on players' PCs. " + " ".join(
        "%s: %s." % (head, ", ".join("%s %s" % (n, "%d to %d" % (a, b) if b > a else a) for n, a, b in items))
        for head, items in PLAYERS)
    for name, text in (
            ("fps_pc", chart("My PC", "Radeon RX 6800 XT, Ryzen 5 5600. At 2x (1440p), frame limit off.",
                             [("", [(n, v, v) for n, v in PC])], 200, pc_alt)),
            ("fps_players", chart("Players' PCs", "From problem reports. Gold: the lowest value, darker: the highest.",
                                  PLAYERS, 150, players_alt))):
        with open(os.path.join(OUT, name + ".svg"), "w", encoding="utf-8", newline="\n") as f:
            f.write(text)
        print(name)
    print(pc_alt)
    print(players_alt)


if __name__ == "__main__":
    main()
