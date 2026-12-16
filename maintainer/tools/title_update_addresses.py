"""title_update_addresses.py check|apply <checkout> <map file>

A game's title update has its own exe (skylanders-portal src/xex/title_update.h; 2026-12-14, Imaginators 1.1.0): it
is built from a checkout of the game whose rom\\ holds the update's disc and default.xexp, so its code is the
update's, where most functions and data sit a little elsewhere. The game's hooks (config\\, src\\) name the old
addresses; this moves them, after release.py has synced that checkout to the game's commit.

  check <checkout> <map>   every code address in config\\ and src\\ (0x82000000-0x83FFFFFF, as 0x... or sub_...)
                           has a line in the map; lists the ones without it and exits 1
  apply <checkout> <map>   check, then rewrites every one in place (upper case, as the repositories write them)

The map: "OLD NEW [how found]" per line, hex without 0x, '#' starts a comment. OLD and NEW the same for an address
that stays (a constant, another game's address in a comment). A new hook in the game stops `check` until its
address has a line: tools/func_match.py <game's generated\\default> <update exe's generated\\default> <address>
finds it in the update's code (OK and LOOSE: the same function; WINDOW, NEAR: look at both with
func_match_show.py first). Stdlib only."""
import os
import re
import sys

# Not \b in front: __imp__sub_X is a name too (the rewrite missed those once, and the link failed, 2026-12-14).
ADDR = re.compile(r"(?<![0-9A-Za-z])(0x|sub_)(8[0-9A-Fa-f]{7})(?![0-9A-Fa-f])")
CODE_FROM, CODE_TO = 0x82000000, 0x84000000
SUFFIXES = (".cpp", ".h", ".inc", ".toml")


def load_map(path):
    table = {}
    # utf-8-sig: a map saved by an editor that writes a byte order mark (code review 2026-12-15).
    with open(path, encoding="utf-8-sig") as f:
        for number, line in enumerate(f, 1):
            parts = line.split("#", 1)[0].split()
            if not parts:
                continue
            if len(parts) < 2 or not all(re.fullmatch(r"[0-9A-Fa-f]{8}", p) for p in parts[:2]):
                raise SystemExit(f"{path}:{number}: not 'OLD NEW [how]': {line.strip()}")
            table[parts[0].upper()] = parts[1].upper()
    return table


def files_of(checkout):
    for top in ("config", "src"):
        for root, _, names in os.walk(os.path.join(checkout, top)):
            for name in sorted(names):
                if name.endswith(SUFFIXES):
                    yield os.path.join(root, name)


def unmapped(checkout, table):
    missing = {}
    for path in files_of(checkout):
        with open(path, encoding="utf-8") as f:  # as apply reads it: a file it can't read stops both alike
            for m in ADDR.finditer(f.read()):
                key = m.group(2).upper()
                if CODE_FROM <= int(key, 16) < CODE_TO and key not in table:
                    missing.setdefault(key, os.path.relpath(path, checkout))
    return missing


def check(checkout, table):
    missing = unmapped(checkout, table)
    for key, where in sorted(missing.items()):
        print(f"no line in the map: {key} ({where})")
    return not missing


def apply(checkout, table):
    total = 0
    for path in files_of(checkout):
        with open(path, "rb") as f:
            text = f.read().decode("utf-8")
        count = 0

        def sub(m):
            nonlocal count
            new = table.get(m.group(2).upper())
            if new is None:
                return m.group(0)
            count += 1
            return m.group(1) + new

        out = ADDR.sub(sub, text)
        if out != text:
            with open(path, "wb") as f:
                f.write(out.encode("utf-8"))
        total += count
    print(f"{total} addresses moved to the title update's code")
    return total


def main(argv):
    if len(argv) != 4 or argv[1] not in ("check", "apply"):
        print(__doc__)
        return 2
    table = load_map(argv[3])
    if not check(argv[2], table):
        return 1
    if argv[1] == "apply":
        apply(argv[2], table)
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))
