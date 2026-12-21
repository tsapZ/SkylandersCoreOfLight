"""The README's game cards: one SVG per game, .github/images/cards/<key>.svg. Stdlib only.

    python maintainer/tools/page_cards.py            writes the six cards
    python maintainer/tools/page_cards.py --check    says whether they are up to date (exit 1 if not)

Two measures, both from what really happened, nothing estimated:
- LEVELS: story levels that the last scripted run through the whole story loaded and played without a crash.
- PLAYED: how far people got by hand, as one of STEPS. No percentage: nobody counts that.
Change GAMES when either changes, run this, and keep the README's alt texts in step (--check prints them).
All shapes are drawn here; nothing comes from the games."""
import os
import sys
from xml.sax.saxutils import escape

OUT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..", ".github", "images", "cards")

STEPS = ["First levels", "Most of it", "Final level", "Finished"]

# key, name, year, colour, levels ok, levels, steps reached (1-4), what was played, players online
GAMES = [
    ("ssa", "Spyro's Adventure", 2011, "#5fc05a", 28, 28, 4, "Story and Heroic Challenges", "2 to 4"),
    ("giants", "Giants", 2012, "#f0913a", 24, 24, 3, "Up to the final level, with the arenas", "2"),
    ("sf", "Swap Force", 2013, "#3fa9e6", 18, 18, 3, "Up to the final level, with swappers", "2"),
    ("tt", "Trap Team", 2014, "#e8504f", 23, 23, 2, "17 of 18 chapters, traps and villains", "2"),
    ("sc", "SuperChargers", 2015, "#f2c230", 14, 14, 1, "The first levels and the Academy", "2"),
    ("im", "Imaginators", 2016, "#b678ea", 13, 13, 4, "The whole story", "2"),
]

# A plain sign for each game, 48 x 48 around 0,0: flame, mountain, two halves, crystal, wheel, spark.
SIGNS = {
    "ssa": '<path d="M0-22C4-10 15-7 15 6A15 15 0 0 1-15 6C-15-1-10-5-8-11-5-8-3-6-2-3 1-8 2-14 0-22Z"/>',
    "giants": '<path d="M-23 17-8-14-1-2 6-20 23 17Z"/>',
    "sf": '<path d="M-18-3A18 18 0 0 1 18-3Z"/><path d="M-13 4H23A18 18 0 0 1-13 4Z"/>',
    "tt": '<path d="M0-23 14-8 8 22H-8L-14-8Z"/><path d="M0-23V22M-14-8H14" fill="none" stroke="#141d3f" stroke-width="2.5"/>',
    "sc": '<circle r="17" fill="none" stroke-width="7" stroke="COLOUR"/><path d="M0-16V16M-14-8 14 8M-14 8 14-8" '
          'stroke="COLOUR" stroke-width="4"/>',
    "im": '<path d="M0-24C3-7 7-3 24 0 7 3 3 7 0 24-3 7-7 3-24 0-7-3-3-7 0-24Z"/>',
}

STYLE = """
text{font-family:'Segoe UI',Ubuntu,'Helvetica Neue',Arial,sans-serif;fill:#fff}
.dim{fill:#b4c2e4}
.bar,.step{transform-box:fill-box;transform-origin:left;animation:fill 1.1s cubic-bezier(.2,.7,.2,1) backwards}
@keyframes fill{from{transform:scaleX(0)}}
@media (prefers-reduced-motion:reduce){.bar,.step{animation:none}}
"""


def alt(game):
    _, name, year, _, ok, levels, step, played, players = game
    return "%s (%d): %d of %d story levels run, played by hand: %s (%s). Online co-op: %s players" % (
        name, year, ok, levels, STEPS[step - 1].lower(), played[0].lower() + played[1:], players)


def card(game):
    key, name, year, colour, ok, levels, step, played, players = game
    p = []
    add = p.append
    add('<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 400 300" role="img" aria-label="%s">' %
        escape(alt(game), {'"': "&quot;"}))
    add("<style>%s</style>" % STYLE)
    add('<defs><linearGradient id="rim" x2="0" y2="1"><stop stop-color="#b9d3f2"/><stop offset=".5" stop-color="#5c83b8"/>'
        '<stop offset="1" stop-color="#8fb2dc"/></linearGradient>'
        '<linearGradient id="panel" x2="0" y2="1"><stop stop-color="#26376f"/><stop offset="1" stop-color="#141d3f"/>'
        '</linearGradient><radialGradient id="glow" cx="62" cy="62" r="150" gradientUnits="userSpaceOnUse">'
        '<stop stop-color="%s" stop-opacity=".5"/><stop offset="1" stop-color="%s" stop-opacity="0"/></radialGradient></defs>'
        % (colour, colour))
    # The launcher's stone frame: cut corners, a steel rim, the dark line inside it.
    add('<path d="M24 3H376L397 24V276L376 297H24L3 276V24Z" fill="url(#rim)"/>')
    add('<path d="M27 10H373L390 27V273L373 290H27L10 273V27Z" fill="#0d1430"/>')
    add('<path d="M28 13H372L387 28V272L372 287H28L13 272V28Z" fill="url(#panel)"/>')
    add('<path d="M28 13H372L387 28V272L372 287H28L13 272V28Z" fill="url(#glow)"/>')
    # The sign on its portal.
    add('<circle cx="62" cy="62" r="34" fill="#0d1430" stroke="%s" stroke-width="3"/>' % colour)
    add('<g transform="translate(62 62)" fill="%s">%s</g>' % (colour, SIGNS[key].replace("COLOUR", colour)))
    add('<text x="112" y="60" font-size="27" font-weight="700">%s</text>' % escape(name))
    add('<text x="112" y="85" font-size="16" class="dim">%d</text>' % year)
    # Levels.
    add('<text x="32" y="135" font-size="16" font-weight="600">Story levels that run</text>')
    add('<text x="368" y="135" font-size="16" font-weight="700" text-anchor="end">%d of %d</text>' % (ok, levels))
    add('<rect x="32" y="145" width="336" height="12" rx="6" fill="#0d1430"/>')
    add('<rect class="bar" x="32" y="145" width="%.1f" height="12" rx="6" fill="%s"/>' % (336 * ok / levels, colour))
    # Played by hand: four steps, the reached ones filled.
    add('<text x="32" y="190" font-size="16" font-weight="600">Played by hand</text>')
    add('<text x="368" y="190" font-size="16" font-weight="700" text-anchor="end">%s</text>' % STEPS[step - 1])
    w, gap = 81.0, 4.0
    for i in range(4):
        x = 32 + i * (w + gap)
        add('<rect x="%.1f" y="200" width="%.1f" height="12" rx="3" fill="#0d1430"/>' % (x, w))
        if i < step:
            add('<rect class="step" style="animation-delay:%.2fs" x="%.1f" y="200" width="%.1f" height="12" rx="3" '
                'fill="#f2c14e"/>' % (0.25 + 0.15 * i, x, w))
    add('<text x="32" y="234" font-size="15" class="dim">%s</text>' % escape(played))
    add('<text x="32" y="266" font-size="15" class="dim">Online co-op (beta): <tspan fill="#fff" font-weight="600">%s '
        "players</tspan></text>" % players)
    add("</svg>")
    return "\n".join(p) + "\n"


def main():
    check = "--check" in sys.argv[1:]
    os.makedirs(OUT, exist_ok=True)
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
