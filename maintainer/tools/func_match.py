"""func_match.py <old generated dir> <new generated dir> <address> [<address> ...] | @<file with addresses>

Finds guest addresses of one build of a game in another build of the same game (2026-12-14, the title updates: the
ports run the PAL discs' code, the updates are for the US discs, so every hooked address moves). Reads both builds'
recompiled code (generated/default/*.cpp: DEFINE_REX_FUNC(sub_X) with one '// <instruction>' comment per
instruction, 'loc_X:' labels) and gives each instruction its address.

A code address: the old function that holds it and its offset in there, then the new function whose instruction list
is the same with addresses masked (OK: branch/call targets and lis/addis/oris immediates masked; LOOSE: every number
masked; NEAR: several or none, but the nearest uniquely matched function before it sits at the same distance in both),
and the new address = new start + the same offset, with the instruction there shown old | new. MANY / NONE otherwise.

A data address (in no function): every old instruction that builds it from a lis (lis rX,hi then addi/ori/load/store
with rX), its function matched as above, and the address the new function builds at the same instruction; the answer
is the most common one with its votes (DATA-OK n/m), DATA-NONE when no reference is found or matched.

Stdlib only, read only. Self-test: the same folder twice maps every address to itself."""
import bisect
import collections
import glob
import hashlib
import os
import re
import sys

FUNC = re.compile(r"^DEFINE_REX_FUNC\(sub_([0-9A-Fa-f]{8})\)")
LABEL = re.compile(r"^loc_([0-9A-Fa-f]{8}):")
INSN = re.compile(r"^\t// (.+)$")
HEX = re.compile(r"0x[0-9a-fA-F]+")
NUM = re.compile(r"-?\b\d+\b")
LIS = re.compile(r"^lis (r\d+),(-?\d+)$")
ADDI = re.compile(r"^(addi|ori) (r\d+),(r\d+),(-?\d+)$")
MEM = re.compile(r"^(l\w+|st\w+) ([rf]\d+),(-?\d+)\((r\d+)\)$")
DEST = re.compile(r"^\w+\.? (r\d+),")


def load(folder):
    """{start: [(addr, text), ...]} for every function of a build."""
    funcs = {}
    for path in sorted(glob.glob(os.path.join(folder, "*.cpp"))):
        cur = None
        addr = 0
        with open(path, encoding="utf-8", errors="replace") as f:
            for line in f:
                m = FUNC.match(line)
                if m:
                    start = int(m.group(1), 16)
                    cur = funcs.setdefault(start, [])
                    addr = start
                    continue
                if cur is None:
                    continue
                m = LABEL.match(line)
                if m:
                    addr = int(m.group(1), 16)
                    continue
                m = INSN.match(line.rstrip("\n"))
                if m:
                    cur.append((addr, m.group(1).strip()))
                    addr += 4
                elif line.startswith("}"):
                    cur = None
    return funcs


def norm_exact(text):
    op = text.split(" ", 1)[0]
    text = HEX.sub("A", text)
    return NUM.sub("N", text) if op in ("lis", "addis", "oris") else text


def norm_loose(text):
    return NUM.sub("N", HEX.sub("A", text))


def digest(insns, how):
    h = hashlib.sha1()
    for _, t in insns:
        h.update(how(t).encode())
        h.update(b"\n")
    return h.hexdigest()


def built_addresses(insns):
    """[(index, address)] for each instruction that completes an address from a lis (simple, ignores branches)."""
    hi = {}
    out = []
    for i, (_, t) in enumerate(insns):
        m = LIS.match(t)
        if m:
            hi[m.group(1)] = (int(m.group(2)) << 16) & 0xFFFFFFFF
            continue
        m = ADDI.match(t)
        if m and m.group(3) in hi:
            imm = int(m.group(4))
            base = hi[m.group(3)]
            out.append((i, (base + (imm if m.group(1) == "addi" else imm & 0xFFFF)) & 0xFFFFFFFF))
        else:
            m = MEM.match(t)
            if m and m.group(4) in hi:
                out.append((i, (hi[m.group(4)] + int(m.group(3))) & 0xFFFFFFFF))
        d = DEST.match(t)
        if d and not t.startswith(("st", "cmp")):
            hi.pop(d.group(1), None)
    return out


class Matcher:
    def __init__(self, old, new):
        self.old, self.new = old, new
        self.old_starts = sorted(old)
        self.exact = self._index(new, norm_exact)
        self.loose = self._index(new, norm_loose)
        self.cache = {}

    @staticmethod
    def _index(funcs, how):
        out = {}
        for start, insns in funcs.items():
            if insns:
                out.setdefault(digest(insns, how), []).append(start)
        return out

    def containing(self, addr):
        i = bisect.bisect_right(self.old_starts, addr) - 1
        while i >= 0:
            s = self.old_starts[i]
            if any(a == addr for a, _ in self.old[s]):
                return s
            if s + 0x40000 < addr:
                break
            i -= 1
        return None

    def match(self, f):
        """(kind, [new starts]) for old function f."""
        if f in self.cache:
            return self.cache[f]
        insns = self.old[f]
        hits = self.exact.get(digest(insns, norm_exact), [])
        kind = "OK"
        if len(hits) != 1:
            lh = self.loose.get(digest(insns, norm_loose), [])
            if not hits and len(lh) == 1:
                hits, kind = lh, "LOOSE"
            elif hits or lh:
                hits, kind = hits or lh, "MANY"
            else:
                kind = "NONE"
        if kind in ("MANY", "NONE"):
            i = self.old_starts.index(f) - 1
            while i >= 0 and f - self.old_starts[i] < 0x10000:
                p = self.old_starts[i]
                ph = self.exact.get(digest(self.old[p], norm_exact), [])
                if len(ph) == 1 and len(self.old[p]) >= 8:
                    cand = ph[0] + (f - p)
                    if cand in self.new and digest(self.new[cand], norm_loose) == digest(insns, norm_loose):
                        hits, kind = [cand], "NEAR"
                    break
                i -= 1
        self.cache[f] = (kind, hits)
        return kind, hits

    # ---- the window fallback: instructions around an address, wherever the functions are cut -------------------------
    def _flat(self):
        if not hasattr(self, "old_text"):
            self.old_text = {a: t for insns in self.old.values() for a, t in insns}
            self.new_text = {a: t for insns in self.new.values() for a, t in insns}
            self.new_starts = sorted(self.new)
        return self.old_text, self.new_text

    def local_delta(self, addr):
        """new - old of the nearest old function (either side) with one exact or loose match of 8+ instructions."""
        i = bisect.bisect_right(self.old_starts, addr)
        for step in range(1, 400):
            for j in (i - step, i + step - 1):
                if 0 <= j < len(self.old_starts):
                    p = self.old_starts[j]
                    if len(self.old[p]) < 8:
                        continue
                    kind, hits = self.match(p)
                    if kind in ("OK", "LOOSE"):
                        return hits[0] - p
        return None

    def window(self, addr, half=16, reach=0x4000):
        """(new address, score, size) of the best place for the instructions around addr, or None."""
        old_text, new_text = self._flat()
        delta = self.local_delta(addr)
        if delta is None:
            return None
        win = [(k, norm_loose(old_text[addr + 4 * k])) for k in range(-half, half) if addr + 4 * k in old_text]
        best, best_score, second = None, -1, -1
        centre = addr + delta
        for cand in range(centre - reach, centre + reach + 1, 4):
            score = sum(1 for k, t in win if norm_loose(new_text.get(cand + 4 * k, "")) == t)
            # ties: the one nearest the expected place
            if score > best_score or (score == best_score and best is not None and
                                      abs(cand - centre) < abs(best - centre)):
                if score > best_score:
                    second = best_score
                best, best_score = cand, score
            elif score > second:
                second = score
        return best, best_score, len(win), second

    def map_code(self, addr):
        """(kind, new address or None, detail) for a code address of the old build."""
        f = self.containing(addr)
        if f is None:
            return "DATA", None, ""
        kind, hits = self.match(f)
        # A tiny function (late starts, stubs: under 8 instructions) has twins all over, and the other build may not
        # decode it at all: two old stubs "matched" one new function (833E0A90, 833E6940, IM 2026-12-14). Its
        # neighbours decide (the window).
        if kind in ("OK", "LOOSE", "NEAR") and len(self.old[f]) >= 8:
            return kind, hits[0] + (addr - f), f"sub_{f:08X}+{addr - f:X} -> sub_{hits[0]:08X}"
        if kind in ("OK", "LOOSE", "NEAR"):
            kind = "TINY"
        w = self.window(addr)
        if w and w[2] and w[1] >= 0.8 * w[2] and w[1] > w[3]:
            return "WINDOW", w[0], f"{w[1]}/{w[2]} insns (next best {w[3]})"
        return kind, None, f"sub_{f:08X}+{addr - f:X} ({len(self.old[f])} insns, {len(hits)} candidates" + \
            (f", window best {w[1]}/{w[2]} at {w[0]:08X}, next {w[3]})" if w else ")")

    def new_containing(self, addr):
        self._flat()
        i = bisect.bisect_right(self.new_starts, addr) - 1
        while i >= 0:
            s = self.new_starts[i]
            if any(a == addr for a, _ in self.new[s]):
                return s
            if s + 0x40000 < addr:
                break
            i -= 1
        return None


def main(argv):
    if len(argv) < 4:
        print(__doc__)
        return 2
    asked = []
    for a in argv[3:]:
        if a.startswith("@"):
            with open(a[1:], encoding="utf-8") as f:
                asked += re.findall(r"0x8[0-9A-Fa-f]{7}|\b8[0-9A-Fa-f]{7}\b", f.read())
        else:
            asked.append(a)
    old, new = load(argv[1]), load(argv[2])
    print(f"old: {len(old)} functions, new: {len(new)} functions")
    m = Matcher(old, new)
    counts = collections.Counter()
    data = []
    seen = set()
    for a in asked:
        addr = int(a, 16)
        if addr in seen:
            continue
        seen.add(addr)
        kind, to, detail = m.map_code(addr)
        if kind == "DATA":
            data.append(addr)
            continue
        counts[kind] += 1
        old_text, new_text = m._flat()
        here = old_text.get(addr, "?")
        if to is not None:
            print(f"{addr:08X} {kind} {detail} = {to:08X}   {here} | {new_text.get(to, '?')}")
        else:
            print(f"{addr:08X} {kind} {detail}   {here}")
    if data:
        wanted = set(data)
        refs = collections.defaultdict(list)  # data address -> [(old function, insn index)]
        for f, insns in old.items():
            for i, a in built_addresses(insns):
                if a in wanted:
                    refs[a].append((f, i))
        for addr in data:
            votes = collections.Counter()
            tried = 0
            for f, i in refs.get(addr, []):
                kind, to, _ = m.map_code(old[f][i][0])  # the referencing instruction, by function or window
                if to is None:
                    continue
                nf = m.new_containing(to)
                if nf is None:
                    continue
                tried += 1
                for j, a in built_addresses(new[nf]):
                    if new[nf][j][0] == to:
                        votes[a] += 1
            if votes:
                best, n = votes.most_common(1)[0]
                counts["DATA-OK"] += 1
                others = "" if len(votes) == 1 else "  others: " + " ".join(f"{a:08X}x{c}" for a, c in
                                                                            votes.most_common()[1:4])
                print(f"{addr:08X} DATA-OK {n}/{tried} of {len(refs.get(addr, []))} refs -> {best:08X}{others}")
            else:
                counts["DATA-NONE"] += 1
                print(f"{addr:08X} DATA-NONE ({len(refs.get(addr, []))} lis refs in the old code)")
    print("summary: " + ", ".join(f"{k} {v}" for k, v in sorted(counts.items())))
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))
