"""Checks the launcher's language files (lang/<language>.txt, written as skylanders-portal's lang/README.md says) against its code.

  python lang/check.py [--lib <skylanders-portal>] [--missing <language>] [--longest <language>]

Ends with 1 when a text a player reads has no line in a language file, neither here nor in the library's file of that language,
and doesn't stand in lang/known_gaps.txt; when a line here belongs to no text in the code any more, stands there twice, or has
other places for values than the English. --missing prints the missing texts as entries to fill in, --longest the ones that grew
most against the English. --lib: default thirdparty/skylanders-portal. Reading the files and most of the code is the library's
lang/check.py; what is special here is in own_texts(). Stdlib only.
"""
import importlib.util
import pathlib
import re
import sys

HERE = pathlib.Path(__file__).resolve().parent
SRC = HERE.parent / "src"

# Helpers that take a text in both languages: at which place the English ones stand and how far away the German is.
PAIRS = {"say": [(1, -1)], "text": [(1, -1)], "stop": [(1, 1)], "count": [(3, -2), (4, -2)], "Switch": [(1, 1), (3, 1)], "Choice": [(1, 1), (3, 1)],
         "Button": [(1, 1), (3, 1)], "Make": [(3, 1), (5, 1)]}
SETTINGS = {"hub_settings.cpp", "ds3_settings.cpp", "shared_graphics.cpp", "game_settings.cpp"}


def own_texts(lib, path):
    """(English, German or None, line) beyond what the library's check finds:
      say(de, en), text(de, en), stop(log, en, de) and the makers of settings rows (PAIRS)
      {"value", "en", "de"} and GameSettingsPage x{"en", "de", ..} in the files of the settings
      en = "..", names_en = "..", and lists kWhatEn[] = {..}, labels_en[4] = {..}"""
    toks, found = lib.tokens(path.read_text(encoding="utf-8")), []
    is_str = lambda t: isinstance(t, lib.Str)

    def add(en, de=None):
        if en is not None and re.search(r"[^\W\d_]", lib.PLACE.sub("", en)):
            found.append((str(en), None if de is None else str(de), en.line))

    for i, t in enumerate(toks):
        if is_str(t) or i + 2 >= len(toks):
            continue
        after = toks[i + 1]
        if t in PAIRS and not is_str(after) and after == "(":
            args = lib.arguments(toks, i + 1)
            for at, step in PAIRS[t]:
                if max(at, at + step) < len(args):
                    add(lib.alone(args[at]), lib.alone(args[at + step]))
        elif t == "GameSettingsPage" and not is_str(toks[i + 2]) and toks[i + 2] == "{":
            args = lib.arguments(toks, i + 2)
            if len(args) >= 2:
                add(lib.alone(args[0]), lib.alone(args[1]))
        elif t == "{" and path.name in SETTINGS and is_str(after):
            args = lib.arguments(toks, i)
            if len(args) == 3 and all(lib.alone(a) is not None for a in args):
                add(lib.alone(args[1]), lib.alone(args[2]))
        elif re.search(r"(^|_)en$", t) and not is_str(after) and after == "=" and is_str(toks[i + 2]):
            if toks[i - 1] != ".":  # x.en = is the library's
                add(toks[i + 2])
        elif re.search(r"(_en|[a-z]En)$", t) and not is_str(after) and after in ("[", "="):
            j = i + 1
            while j < len(toks) and not is_str(toks[j]) and toks[j] not in ("=", ";", ")", ","):
                j += 1
            if j + 1 < len(toks) and not is_str(toks[j]) and toks[j] == "=":
                if is_str(toks[j + 1]):
                    add(toks[j + 1])
                elif toks[j + 1] == "{":
                    for a in lib.arguments(toks, j + 1):
                        add(lib.alone(a))
    return found


def main(argv):
    options = {"--lib": str(HERE.parent / "thirdparty" / "skylanders-portal"), "--missing": "", "--longest": ""}
    if len(argv) % 2 or any(a not in options for a in argv[::2]):
        print(__doc__)
        return 2
    options.update(zip(argv[::2], argv[1::2]))
    library = pathlib.Path(options["--lib"]) / "lang"
    spec = importlib.util.spec_from_file_location("portal_lang_check", library / "check.py")
    lib = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(lib)
    has_letters = lambda text: re.search(r"[^\W\d_]{2}", lib.PLACE.sub("", text))

    files = {p.stem: p for p in sorted(HERE.glob("*.txt")) if p.stem != "known_gaps"}
    in_library = {name: {} for name in files}
    whole = set()
    for name in files:
        path = library / files[name].name
        if path.exists():
            in_library[name] = {(en, de): to for _, en, de, to, _ in lib.read_language(path)[0] if to}
        whole |= {en for en, _ in in_library[name]} | {en for _, en, _, _, _ in lib.read_language(files[name])[0]}

    known, order = {}, []  # trimmed English -> {trimmed German or None}
    for path in lib.sources([SRC]):
        for en, de, line in lib.texts(path) + own_texts(lib, path):
            # As texts.cpp looks a text up: as a whole, else line by line; "Player 2" by its words.
            pairs = [(en, de)]
            if "\n" in en.strip() and en.strip() not in whole:
                lines, german = en.split("\n"), (de or "").split("\n")
                pairs = list(zip(lines, german if len(lines) == len(german) else [None] * len(lines)))
            for one, other in pairs:
                one = one.strip()
                if not has_letters(one) or re.sub(r"\s*\d+$", "", one) in whole and one not in whole:
                    continue
                if one not in known:
                    known[one] = set()
                    order.append((path.name, one))
                known[one].add(other.strip() if other is not None else None)

    gaps = [l.strip() for l in (HERE / "known_gaps.txt").read_text(encoding="utf-8").splitlines()]
    gap_files = {l[1:-1] for l in gaps if l.startswith("[")}
    gap_texts = {l.replace("\\n", "\n") for l in gaps if l and l[0] not in "[#"}
    bad = 0
    for name, path in files.items():
        entries, wrong = lib.read_language(path)
        have = {}
        for _, en, de, to, line in entries:
            if (en, de) in have:
                wrong.append(f"{path.name}:{line}: twice: {en[:70]}")
            have[(en, de)] = to
            if en not in known:
                wrong.append(f"{path.name}:{line}: not in the code any more: {en[:70]}")
            elif de is not None and de not in known[en]:
                wrong.append(f"{path.name}:{line}: the code has another German text beside it: {en[:50]} / {de[:50]}")
            if to and not lib.same_places(en, to):
                wrong.append(f"{path.name}:{line}: the places for values differ: {en[:60]}")
            if to and in_library[name].get((en, de)) == to:
                wrong.append(f"{path.name}:{line}: the library's file has the same line: {en[:60]}")
        done = {en for (en, _), to in [*have.items(), *in_library[name].items()] if to}
        missing = [(where, en) for where, en in order if en not in done]
        open_ones = [(where, en) for where, en in missing if where not in gap_files and en not in gap_texts]
        print(f"{path.name}: {len(known)} texts, {len(have)} here, {len(known) - len(have) - len(missing)} from the library's file, "
              f"{len(missing)} missing, {len(missing) - len(open_ones)} of them known gaps")
        for w in wrong:
            print("  " + w)
        if name != options["--missing"]:
            for where, en in open_ones[:20]:
                print(f"  no line for ({where}): {lib.escape(en)[:100]}")
        bad += len(wrong) + len(open_ones)
        if name == options["--longest"]:
            for (en, _), to in sorted(have.items(), key=lambda e: len(e[0][0]) - len(e[1]))[:40]:
                print(f"  {len(en)} -> {len(to)}: {to}")
        if name == options["--missing"]:
            last = None
            for where, en in open_ones:
                if where != last:
                    print(f"\n[{where}]")
                    last = where
                print("en: " + lib.escape(en))
    return 1 if bad else 0


if __name__ == "__main__":
    sys.stdout.reconfigure(encoding="utf-8")
    sys.exit(main(sys.argv[1:]))
