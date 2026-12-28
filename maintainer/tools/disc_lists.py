"""The lists behind the launcher's "Check game files" (src/disc_contents.h): which files each disc edition we have holds,
their sizes and the start of their SHA-256. Numbers and file names only, nothing of the files' contents. Stdlib only.

    disc_lists.py read <image.iso> <out.json> [--pause-while <file>]
        reads a full disc image once: every file's hash and the whole image's MD5 and SHA-1. Slow (8.7 GB). With
        --pause-while it waits as long as that file exists (another job needs the disk).
    disc_lists.py make <discs.json>
        writes assets/discs/<game>.txt from what `read` left. discs.json: {"ssa": [{"name": "USA, Europe",
        "json": "<out.json>", "md5": "<the image's MD5 at redump.org>"}, ...], ...}. An image whose MD5 isn't redump's is
        refused: a list made from a damaged copy would call every good disc damaged.
    disc_lists.py compare <out.json> <folder>
        a disc unpacked in a folder against what `read` found on the image (names and sizes; --hash: contents too).

The list, one file per game (UTF-8, LF):

    # comment
    disc <bit> <start of default.xex's SHA-256> <name>       one line per edition, bits 0, 1, 2, ...
    <hash> <size> <editions, hex> <path>                      one line per file and content; '/' between folders

A file that is the same on several editions is one line; <editions> has a bit set for each. The hash is the first 16 hex
digits of the SHA-256: 64 bits are plenty against damage, and nobody attacks this. The console's system update folder is
left out, as a disc set up by the launcher leaves it out."""
import argparse
import hashlib
import json
import os
import struct
import sys
import time

SECTOR = 2048
MAGIC = b"MICROSOFT*XBOX*MEDIA"
# Where the game partition starts: a trimmed image, XGD2, XGD3, XGD1.
PARTITIONS = (0, 0xFD90000, 0x2080000, 0x18300000)
SYSTEM_UPDATE = "$systemupdate/"
HASH_DIGITS = 16
GAMES = ("ssa", "giants", "swapforce", "trapteam", "superchargers", "imaginators")
OUT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..", "assets", "discs")


def partition_of(f):
    for base in PARTITIONS:
        f.seek(base + 32 * SECTOR)
        if f.read(20) == MAGIC:
            return base
    raise SystemExit("no Xbox 360 game partition in this image")


def folder_files(f, base, sector, size, prefix):
    """(path, offset in the image, size) of every file below a folder: XDVDFS keeps each folder as a binary tree."""
    f.seek(base + sector * SECTOR)
    table = f.read(size)
    stack, seen = [0], set()
    while stack:
        at = stack.pop()
        if at in seen or at + 14 > len(table):
            continue
        seen.add(at)
        left, right, start, length, attributes, name_length = struct.unpack_from("<HHIIBB", table, at)
        if left == 0xFFFF:
            continue
        name = table[at + 14:at + 14 + name_length].decode("latin-1")
        if attributes & 0x10:
            if length:
                yield from folder_files(f, base, start, length, prefix + name + "/")
        else:
            yield prefix + name, base + start * SECTOR, length
        stack += [x * 4 for x in (left, right) if x]


def read(args):
    began = time.time()
    with open(args.image, "rb") as f:
        base = partition_of(f)
        f.seek(base + 32 * SECTOR + 20)
        root, root_size = struct.unpack("<II", f.read(8))
        files = sorted(folder_files(f, base, root, root_size, ""), key=lambda e: e[1])
        md5, sha1 = hashlib.md5(), hashlib.sha1()
        done, first, at = {}, 0, 0
        f.seek(0)
        while True:
            while args.pause_while and os.path.exists(args.pause_while):
                time.sleep(1)
            chunk = f.read(8 << 20)
            if not chunk:
                break
            md5.update(chunk)
            sha1.update(chunk)
            view, end = memoryview(chunk), at + len(chunk)
            i = first
            while i < len(files) and files[i][1] < end:
                _, start, size = files[i]
                if start + size > at and size:
                    done.setdefault(i, hashlib.sha256()).update(view[max(start - at, 0):min(start + size, end) - at])
                i += 1
            # The files before `first` are complete.
            while first < len(files) and files[first][1] + files[first][2] <= end:
                first += 1
            at = end
    out = []
    for i, (path, start, size) in enumerate(files):
        if start + size > at:
            raise SystemExit("the image ends before %s" % path)
        out.append([path, size, (done[i] if i in done else hashlib.sha256()).hexdigest()])
    result = {"image": os.path.basename(args.image), "bytes": at, "partition": base, "md5": md5.hexdigest(),
              "sha1": sha1.hexdigest(), "files": sorted(out)}
    with open(args.out, "w", encoding="utf-8", newline="\n") as f:
        json.dump(result, f, indent=0)
    print("%s: %d bytes, %d files, MD5 %s, SHA-1 %s, %d s" %
          (result["image"], at, len(out), result["md5"], result["sha1"], time.time() - began))


def disc_files(result):
    """What a list takes of a read image: path -> (hash, size), without the system update."""
    return {path: (sha[:HASH_DIGITS], size) for path, size, sha in result["files"]
            if not path.lower().startswith(SYSTEM_UPDATE)}


def list_text(game, discs):
    """The text of a game's list; `discs`: (name, what `read` wrote) per edition."""
    lines = ["# %s: the files of the disc editions we have. Made by maintainer/tools/disc_lists.py, not by hand." % game]
    rows = {}
    for bit, (name, result) in enumerate(discs):
        files = disc_files(result)
        xex = [v for p, v in files.items() if p.lower() == "default.xex"]
        if not xex:
            raise SystemExit("%s: %s has no default.xex" % (game, name))
        lines.append("disc %d %s %s" % (bit, xex[0][0], name))
        for path, (sha, size) in files.items():
            key = (path.lower(), sha, size)
            before = rows.get(key, (path, 0))
            rows[key] = (before[0], before[1] | 1 << bit)
    for (_, sha, size), (path, mask) in sorted(rows.items(), key=lambda r: (r[0][0], r[1][1])):
        lines.append("%s %d %x %s" % (sha, size, mask, path))
    return "\n".join(lines) + "\n"


def make(args):
    with open(args.discs, encoding="utf-8") as f:
        wanted = json.load(f)
    os.makedirs(OUT, exist_ok=True)
    for game, editions in wanted.items():
        if game not in GAMES:
            raise SystemExit("%s: not one of %s" % (game, ", ".join(GAMES)))
        discs = []
        for edition in editions:
            with open(edition["json"], encoding="utf-8") as f:
                result = json.load(f)
            if not edition.get("md5") or result["md5"].lower() != edition["md5"].lower():
                raise SystemExit("%s, %s: the image's MD5 is %s, redump's is %s. Not used." %
                                 (game, edition["name"], result["md5"], edition.get("md5") or "not given"))
            discs.append((edition["name"], result))
        text = list_text(game, discs)
        with open(os.path.join(OUT, game + ".txt"), "w", encoding="utf-8", newline="\n") as f:
            f.write(text)
        print("%s: %d discs, %d lines, %d KB" % (game, len(discs), text.count("\n"), len(text.encode("utf-8")) >> 10))


def file_hash(path):
    h = hashlib.sha256()
    with open(path, "rb") as f:
        while chunk := f.read(4 << 20):
            h.update(chunk)
    return h.hexdigest()[:HASH_DIGITS]


def compare(args):
    with open(args.json, encoding="utf-8") as f:
        want = disc_files(json.load(f))
    bad = 0
    for path, (sha, size) in sorted(want.items()):
        file = os.path.join(args.folder, *path.split("/"))
        if not os.path.isfile(file):
            why = "missing"
        elif os.path.getsize(file) != size:
            why = "%d bytes, %d on the disc" % (os.path.getsize(file), size)
        elif args.hash and file_hash(file) != sha:
            why = "other contents"
        else:
            continue
        bad += 1
        print("%s: %s" % (path, why))
    print("%d files, %d not as on the disc" % (len(want), bad))
    return 1 if bad else 0


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    sub = parser.add_subparsers(dest="step", required=True)
    p = sub.add_parser("read")
    p.add_argument("image")
    p.add_argument("out")
    p.add_argument("--pause-while")
    p = sub.add_parser("make")
    p.add_argument("discs")
    p = sub.add_parser("compare")
    p.add_argument("json")
    p.add_argument("folder")
    p.add_argument("--hash", action="store_true")
    args = parser.parse_args()
    return {"read": read, "make": make, "compare": compare}[args.step](args) or 0


if __name__ == "__main__":
    sys.exit(main())
