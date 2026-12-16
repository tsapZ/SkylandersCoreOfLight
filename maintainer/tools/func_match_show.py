"""func_match_show.py <old generated dir> <new generated dir> <old addr>:<new addr> [...] [-n 12]: the instructions
around an old address and around a candidate new address side by side (2026-12-14, the title updates: the addresses
func_match.py leaves open are checked by hand). '=' marks lines that are the same with every number masked; a line
of new code that is in no decoded function shows '-'. Stdlib only, read only."""
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from func_match import load, norm_loose  # noqa: E402


def main(argv):
    n = 12
    if "-n" in argv:
        i = argv.index("-n")
        n = int(argv[i + 1])
        argv = argv[:i] + argv[i + 2:]
    if len(argv) < 4:
        print(__doc__)
        return 2
    old = {a: t for insns in load(argv[1]).values() for a, t in insns}
    new = {a: t for insns in load(argv[2]).values() for a, t in insns}
    for pair in argv[3:]:
        a, b = (int(x, 16) for x in pair.split(":"))
        print(f"==== {a:08X} -> {b:08X} (shift {b - a:+X})")
        same = 0
        for k in range(-n, n):
            o, w = old.get(a + 4 * k, "-"), new.get(b + 4 * k, "-")
            eq = o != "-" and w != "-" and norm_loose(o) == norm_loose(w)
            same += eq
            mark = ">" if k == 0 else " "
            print(f"{mark}{a + 4 * k:08X} {o:<34.34} {'=' if eq else ' '} {b + 4 * k:08X} {w}")
        print(f"     {same} of {2 * n} the same")
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))
