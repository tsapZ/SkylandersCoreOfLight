"""figure_check.py <folder before> <folder after>: reads back the figure files a test run wrote.

Every file that differs between the two folders has to hold save data the games accept, and may not have lost XP.
Play time may start again: Spyro's Adventure takes over a figure whose owner field is empty (most files
only played in the later games), sets it and counts from 0; XP and gold stay (seen in five runs).
Prints "figures ok: <n> written" (exit 0), or one line per bad file and "figures BROKEN" (1), or "figures: none written"
(2: the run never saved a figure, so it proved nothing).

The rules are the library's (skylanders-portal, portal/figure_stats.h): 16-byte blocks, every fourth a sector trailer;
two save areas from blocks 0x08 and 0x24, the newer has the higher sequence byte (+0x09, wraps). Its first block ends
in two CRC-16/CCITT-FALSE: +0x0C over the three data blocks after it, +0x0E over itself with 05 00 in that place.
AES comes from Windows' own bcrypt, so this runs on Windows only; standard library."""
import ctypes
import hashlib
import pathlib
import sys

CONST = b" Copyright (C) 2010 Activision. All Rights Reserved. "
AREAS = (0x08, 0x24)


class Aes:
    def __init__(self):
        self.b = ctypes.WinDLL("bcrypt")
        self.alg = ctypes.c_void_p()
        mode = ctypes.create_unicode_buffer("ChainingModeECB")
        if self.b.BCryptOpenAlgorithmProvider(ctypes.byref(self.alg), ctypes.c_wchar_p("AES"), None, 0) or \
                self.b.BCryptSetProperty(self.alg, ctypes.c_wchar_p("ChainingMode"), mode, ctypes.sizeof(mode), 0):
            raise SystemExit("figures: no AES from Windows")

    def decrypt(self, key, block):
        handle, n = ctypes.c_void_p(), ctypes.c_ulong()
        out = ctypes.create_string_buffer(16)
        if self.b.BCryptGenerateSymmetricKey(self.alg, ctypes.byref(handle), None, 0,
                                             ctypes.create_string_buffer(key, 16), 16, 0):
            raise SystemExit("figures: no AES key from Windows")
        code = self.b.BCryptDecrypt(handle, ctypes.create_string_buffer(bytes(block), 16), 16, None, None, 0, out, 16,
                                    ctypes.byref(n), 0)
        self.b.BCryptDestroyKey(handle)
        if code or n.value != 16:
            raise SystemExit("figures: AES failed")
        return out.raw


def crc16(data):
    crc = 0xFFFF
    for byte in data:
        crc ^= byte << 8
        for _ in range(8):
            crc = ((crc << 1) ^ 0x1021) & 0xFFFF if crc & 0x8000 else (crc << 1) & 0xFFFF
    return crc


def read_area(aes, data, start):
    """(sequence, XP) of a save area, or None when a checksum doesn't match."""
    blocks = []
    for b in [b for b in range(start, start + 6) if b % 4 != 3][:4]:
        key = hashlib.md5(bytes(data[:0x20]) + bytes([b]) + CONST).digest()
        blocks.append(aes.decrypt(key, data[b * 16:b * 16 + 16]))
    head = bytearray(blocks[0])
    body_crc, head_crc = int.from_bytes(head[0x0C:0x0E], "little"), int.from_bytes(head[0x0E:0x10], "little")
    head[0x0E:0x10] = b"\x05\x00"
    if crc16(head) != head_crc or crc16(b"".join(blocks[1:4])) != body_crc:
        return None
    return head[9], int.from_bytes(head[0:3], "little")


def newest(areas):
    good = [a for a in areas if a]
    if len(good) == 2 and (good[0][0] + 1) % 256 == good[1][0]:
        return good[1]
    return good[0] if good else None


def problem(aes, before, after):
    """What is wrong with a written figure file, or "" when nothing is."""
    if len(after) != 1024:
        return "%d bytes instead of 1024" % len(after)
    changed = [s for s in AREAS if before[s * 16:s * 16 + 448] != after[s * 16:s * 16 + 448]]
    areas = {s: read_area(aes, after, s) for s in AREAS}
    for s in changed:
        if not areas[s]:
            return "the save area at block 0x%02X was written, its checksum doesn't match" % s
    new = newest([areas[s] for s in AREAS])
    old = newest([read_area(aes, before, s) for s in AREAS]) if len(before) == 1024 else None
    if old and not new:
        return "no readable save area left"
    if old and new[1] < old[1]:
        return "XP went back from %d to %d" % (old[1], new[1])
    return ""


def main(argv):
    if len(argv) != 2:
        print(__doc__)
        return 3
    sys.stdout.reconfigure(encoding="utf-8", errors="replace")
    before, after = map(pathlib.Path, argv)
    aes, written, bad = Aes(), 0, 0
    for path in sorted(p for p in after.rglob("*") if p.is_file() and p.suffix.lower() in (".dump", ".sky", ".bin")):
        name = path.relative_to(after)
        # A figure the run itself made has nothing to compare with.
        old = (before / name).read_bytes() if (before / name).is_file() else bytes(1024)
        new = path.read_bytes()
        if old == new:
            continue
        written += 1
        text = problem(aes, old, new)
        if text:
            bad += 1
            print("    %s: %s" % (name, text))
    if bad:
        print("figures BROKEN: %d of %d written" % (bad, written))
        return 1
    print("figures ok: %d written" % written if written else "figures: none written")
    return 0 if written else 2


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
