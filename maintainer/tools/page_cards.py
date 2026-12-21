"""The README's game cards: one SVG per game, .github/images/cards/<key>.svg. Stdlib only.

    python maintainer/tools/page_cards.py            writes the six cards
    python maintainer/tools/page_cards.py --check    says whether they are up to date (exit 1 if not)

Two measures, both from what really happened, nothing estimated:
- LEVELS: story levels that the last scripted run through the whole story loaded and played without a crash.
- PLAYED: how far people got by hand, as one of STEPS. No percentage: nobody counts that.
Change GAMES when either changes, run this, and keep the README's alt texts in step (it prints them).

The emblem is the launcher's own (morpheus284, CC BY 4.0, credited in the README; cards/emblem.png is
assets/ui/morpheus284/icon.png at 160 px): the first game has one petal lit, the sixth all six. Nothing here comes from
the games."""
import base64
import math
import os
import sys
from xml.sax.saxutils import escape

OUT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..", ".github", "images", "cards")

STEPS = ["First levels", "Most of it", "Final level", "Finished"]

# key, name, year, levels ok, levels, steps reached (1-4), what was played, players online
GAMES = [
    ("ssa", "Spyro's Adventure", 2011, 28, 28, 4, "Story and Heroic Challenges", "2 to 4"),
    ("giants", "Giants", 2012, 24, 24, 3, "Up to the final level, with the arenas", "2"),
    ("sf", "Swap Force", 2013, 18, 18, 3, "Up to the final level, with swappers", "2"),
    ("tt", "Trap Team", 2014, 23, 23, 2, "17 of 18 chapters, traps and villains", "2"),
    ("sc", "SuperChargers", 2015, 14, 14, 1, "The first levels and the Academy", "2"),
    ("im", "Imaginators", 2016, 13, 13, 4, "The whole story", "2"),
]

STYLE = "text{font-family:'Segoe UI',Ubuntu,'Helvetica Neue',Arial,sans-serif;fill:#fff}.dim{fill:#b4c2e4}"
GOLD, EMPTY = "#f2c14e", "#101c38"


def alt(game):
    _, name, year, ok, levels, step, played, players = game
    return "%s (%d): %d of %d story levels run, played by hand: %s (%s). Online co-op: %s players" % (
        name, year, ok, levels, STEPS[step - 1].lower(), played[0].lower() + played[1:], players)


def emblem(number, x, y, size):
    """The emblem with its petals dark, and over it the first `number` ones lit, clockwise from the top."""
    with open(os.path.join(OUT, "emblem.png"), "rb") as f:
        data = base64.b64encode(f.read()).decode()
    r = size / 2
    cx, cy, inner = x + r, y + r, r * 0.8
    start, end = math.radians(-120), math.radians(-120 + 60 * number)
    if number >= 6:
        lit = '<circle cx="%.1f" cy="%.1f" r="%.1f"/>' % (cx, cy, inner)
    else:
        lit = '<path d="M%.1f %.1fL%.2f %.2fA%.1f %.1f 0 %d 1 %.2f %.2fZ"/>' % (
            cx, cy, cx + inner * math.cos(start), cy + inner * math.sin(start), inner, inner, number > 3,
            cx + inner * math.cos(end), cy + inner * math.sin(end))
    return ('<defs><image id="e" x="%.1f" y="%.1f" width="%.1f" height="%.1f" href="data:image/png;base64,%s"/>'
            '<clipPath id="lit">%s</clipPath><clipPath id="in"><circle cx="%.1f" cy="%.1f" r="%.1f"/></clipPath>'
            '<filter id="off" color-interpolation-filters="sRGB"><feColorMatrix values=".16 0 0 0 .03 0 .2 0 0 .07 0 0 .1 0 .2 '
            '0 0 0 1 0"/></filter></defs><use href="#e"/><g clip-path="url(#in)"><use href="#e" filter="url(#off)"/></g>'
            '<g clip-path="url(#lit)"><use href="#e"/></g>' % (x, y, size, size, data, lit, cx, cy, inner))


def card(game):
    key, name, year, ok, levels, step, played, players = game
    number = GAMES.index(game) + 1
    p = []
    add = p.append
    add('<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 400 300" role="img" aria-label="%s">' %
        escape(alt(game), {'"': "&quot;"}))
    add("<style>%s</style>" % STYLE)
    add('<rect x="2" y="2" width="396" height="296" rx="20" fill="#1c2f56" stroke="#5079b0" stroke-width="4"/>')
    add(emblem(number, 28, 24, 76))
    add('<text x="120" y="60" font-size="27" font-weight="700">%s</text>' % escape(name))
    add('<text x="120" y="85" font-size="16" class="dim">Game %d, %d</text>' % (number, year))
    add('<text x="32" y="135" font-size="16" font-weight="600">Story levels that run</text>')
    add('<text x="368" y="135" font-size="16" font-weight="700" text-anchor="end">%d of %d</text>' % (ok, levels))
    add('<rect x="32" y="145" width="336" height="10" rx="3" fill="%s"/>' % EMPTY)
    add('<rect x="32" y="145" width="%.1f" height="10" rx="3" fill="%s"/>' % (336 * ok / levels, GOLD))
    # Played by hand: four steps, the reached ones filled.
    add('<text x="32" y="190" font-size="16" font-weight="600">Played by hand</text>')
    add('<text x="368" y="190" font-size="16" font-weight="700" text-anchor="end">%s</text>' % STEPS[step - 1])
    w, gap = 81.0, 4.0
    for i in range(4):
        add('<rect x="%.1f" y="200" width="%.1f" height="10" rx="3" fill="%s"/>' %
            (32 + i * (w + gap), w, GOLD if i < step else EMPTY))
    add('<text x="32" y="233" font-size="15" class="dim">%s</text>' % escape(played))
    add('<text x="32" y="266" font-size="15" class="dim">Online co-op (beta): <tspan fill="#fff" font-weight="600">%s '
        "players</tspan></text>" % players)
    add("</svg>")
    return "\n".join(p) + "\n"


def main():
    check = "--check" in sys.argv[1:]
    old = []
    for game in GAMES:
        path, text = os.path.join(OUT, game[0] + ".svg"), card(game)
        if check:
            have = open(path, encoding="utf-8").read() if os.path.isfile(path) else ""
            if have != text:
                old.append(game[0])
        else:
            with open(path, "w", encoding="utf-8", newline="\n") as f:
                f.write(text)
        print("%s: %s" % (game[0], alt(game)))
    if old:
        sys.exit("not up to date: %s (run it without --check)" % ", ".join(old))


if __name__ == "__main__":
    main()
