"""settings_doc.py [Repo ...] [--out <folder>] [--check]: writes each game's docs/settings.md, the page for players that
says what every setting does, from the game itself: its release build is asked for its settings pages
(--settings_schema=<file>, skylanders-portal settings_schema.h), the same texts as in the F4 menu, so the page can't
drift away from the menu. Run it after a release build with new or changed settings.

The game runs from a scratch folder (hard links of its exe and DLLs, and the settings file its setup writes on a PC
with a normal graphics card, installer/settings_template.toml), with its own --user_data_root: the values are the ones
a fresh install starts with, and nobody's settings are read. It quits by
itself before it opens a window or reads the disc.

--out writes <folder>/<Repo>.md instead of the repositories' docs; --check only says which pages are out of date (exit 1).
Standard library only."""
import json
import os
import shutil
import subprocess
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
TOOLS = os.environ.get("SKYLANDERS_TOOLS") or os.path.abspath(os.path.join(HERE, "..", "..", ".."))
GAMES = {
    "SSARecomp": ("Spyro's Adventure", "ssarecompiled"),
    "GiantsRecomp": ("Giants", "giantsrecompiled"),
    "SwapForceRecomp": ("Swap Force", "swapforcerecompiled"),
    "TrapTeamRecomp": ("Trap Team", "trapteamrecompiled"),
    "SuperChargersRecomp": ("SuperChargers", "superchargersrecompiled"),
    "ImaginatorsRecomp": ("Imaginators", "imaginatorsrecompiled"),
}
# What this PC puts into a list (its monitors and graphics cards) or works out for itself says nothing to a reader.
FROM_THE_PC = {
    "monitor": "Automatic, or one of your monitors",
    "d3d12_adapter": "Automatic, or one of your graphics cards",
    "vulkan_device": "Automatic, or one of your graphics cards",
}
AUTOMATIC = {"resolution"}
# What the setup fills in on a PC with a normal graphics card (installer/<Repo>.iss).
SETUP = {"__LANGUAGE__": "auto", "__PORTAL_MODE__": "hybrid", "__RESOLUTION__": "1920x1080", "__RESOLUTION_SCALE__": "2"}
PAGE_NAMES = {"Controls": "Menu buttons"}  # the menu's own name for it, beside its Keyboard and Controller pages

INTRO = """# Settings in {game}

Every setting of the game, page by page, with what it starts with. You find them in two places, and it's the same list:

- **In the game:** F4, or Back + RB on a controller.
- **In Core of Light:** Y (or Tab) on the game's card, before you start it.

You don't have to change anything: the game starts with the *Quality* preset and finds your portal and controller by
itself. "Next start" means the change shows after you start the game again.

## Which settings for my PC?

| Your PC | Set this |
|---|---|
| **Weak or old** (laptop without its own graphics card, handheld) | *Preset* **Performance**. Still not smooth? *Frame rate limit* **30**, that's what the console did. |
| **Normal gaming PC** | *Preset* **Quality**, that's how it starts (on a weak graphics card the setup picks *Performance*). |
| **Strong, with a 4K screen** | *Preset* **Best**. It draws nine times the pixels of the console, so it needs a strong graphics card. |

Turn on *Frame rate display* to see what your PC manages, then go one step up or down.

If the picture looks broken, try *Graphics interface* first, and please [tell me](https://github.com/tsapZ/{repo}/issues)
which card you have.
"""
OUTRO = """
## More

- The menu also has a **Keyboard** page (every key of the game, yours to change) and a **Controller** page.
- *Advanced* has the raw list of every setting there is, also on F11. Most of it is for looking into problems.
- Something is unclear or missing here? [Ask](https://github.com/tsapZ/{repo}/issues) or come to the
  [Discord](https://discord.gg/{invite}).

<sub>This page is made from the game's own menu texts (Core of Light, `maintainer/settings_doc.py`).</sub>
"""


def schema(repo):
    """The settings pages of the repository's release build, as a fresh install has them."""
    exe = GAMES[repo][1] + ".exe"
    build = os.path.join(TOOLS, repo, repo, "out", "build", "win-amd64-release")
    if not os.path.exists(os.path.join(build, exe)):
        sys.exit("no release build of %s: %s" % (repo, os.path.join(build, exe)))
    # Beside the build, so that hard links work (same drive); outside every repository.
    parent = os.path.join(os.environ.get("LOCALAPPDATA", tempfile.gettempdir()), "SkylandersDev", "runs")
    os.makedirs(parent, exist_ok=True)
    with tempfile.TemporaryDirectory(prefix="settings_doc_", dir=parent) as scratch:
        app, data, out = (os.path.join(scratch, n) for n in ("app", "data", "schema.json"))
        os.makedirs(app)
        os.makedirs(data)
        for name in os.listdir(build):
            if name == exe or name.lower().endswith(".dll"):
                try:
                    os.link(os.path.join(build, name), os.path.join(app, name))
                except OSError:
                    shutil.copy2(os.path.join(build, name), os.path.join(app, name))
        with open(os.path.join(TOOLS, repo, repo, "installer", "settings_template.toml"), encoding="utf-8") as f:
            toml = f.read()
        for mark, value in SETUP.items():
            toml = toml.replace(mark, value)
        if "__" in toml:
            sys.exit("%s: a placeholder of the setup's settings file isn't known here" % repo)
        with open(os.path.join(app, repo.lower() + ".toml"), "w", encoding="utf-8") as f:
            f.write(toml)
        subprocess.run([os.path.join(app, exe), "--settings_schema=" + out, "--user_data_root=" + data],
                       cwd=app, timeout=60, check=False)
        if not os.path.exists(out):
            sys.exit("%s wrote no settings pages" % exe)
        with open(out, encoding="utf-8") as f:
            return json.load(f)


def cell(text):
    text = text.replace("\\", "\\\\").replace("&", "&amp;").replace("<", "&lt;").replace(">", "&gt;")
    return text.replace("|", "\\|").replace("*", "\\*").replace("\n\n", "\n").replace("\n", "<br>").strip()


def choices(setting):
    cvar = setting.get("cvar", "")
    if cvar in FROM_THE_PC:
        return FROM_THE_PC[cvar]
    options = setting.get("options", [])
    value = setting.get("current") if setting.get("preset") else setting.get("value", "")
    if cvar in AUTOMATIC and options:
        value = options[0]["value"]
    if setting.get("type") == "bool" and not options:
        return "**On** / Off" if value == "true" else "On / **Off**"

    def same(a, b):
        try:
            return float(a) == float(b)
        except (TypeError, ValueError):
            return a == b

    names = ["**%s**" % cell(o["en"]) if same(o["value"], value) else cell(o["en"]) for o in options]
    # A long row of numbers (the volume): its ends and what it starts with.
    if len(names) > 9 and all(any(c.isdigit() for c in o["en"]) for o in options[1:]):
        kept = [n for i, n in enumerate(names) if i in (0, len(names) - 1) or n.startswith("**")]
        return " ... ".join(kept)
    return " / ".join(names) if names else "**%s**" % cell(str(value))


def page(repo, data, invite):
    out = [INTRO.format(game=GAMES[repo][0], repo=repo)]
    for p in data["pages"]:
        rows = [s for s in p["settings"] if s.get("en") and s.get("help_en")]
        if not rows:
            continue
        out.append("\n## %s\n\n| Setting | Choices (**bold** = how it starts) | What it does |\n|---|---|---|\n"
                   % PAGE_NAMES.get(p["en"], p["en"]))
        for s in rows:
            after = "<br><sub>Next start</sub>" if s.get("restart") else ""
            out.append("| **%s**%s | %s | %s |\n" % (cell(s["en"]), after, choices(s), cell(s["help_en"])))
    out.append(OUTRO.format(repo=repo, invite=invite))
    return "".join(out)


def discord_invite():
    """The invite the launcher's README links, so that there is one place to change it."""
    text = open(os.path.join(HERE, "..", "README.md"), encoding="utf-8").read()
    at = text.find("discord.gg/")
    if at < 0:
        sys.exit("no Discord link in Core of Light's README.md")
    link = text[at + len("discord.gg/"):]
    return link[:next(i for i, c in enumerate(link) if not c.isalnum())]


def main(argv):
    out_dir = argv[argv.index("--out") + 1] if "--out" in argv else None
    repos = [a for a in argv if a in GAMES] or list(GAMES)
    invite = discord_invite()
    stale = 0
    for repo in repos:
        text = page(repo, schema(repo), invite)
        path = os.path.join(out_dir, repo + ".md") if out_dir else os.path.join(TOOLS, repo, repo, "docs", "settings.md")
        old = open(path, encoding="utf-8").read() if os.path.exists(path) else ""
        if old == text:
            print("%s: up to date" % repo)
            continue
        stale += 1
        if "--check" in argv:
            print("%s: OUT OF DATE" % repo)
            continue
        os.makedirs(os.path.dirname(path), exist_ok=True)
        with open(path, "w", encoding="utf-8", newline="\n") as f:
            f.write(text)
        print("%s: written, %d lines" % (repo, text.count("\n")))
    return 1 if stale and "--check" in argv else 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
