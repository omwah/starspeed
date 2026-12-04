"""Checks a ledger of the game against its files.

    check_ledger_pictures.py [area ...]      (default: every ledger/*.toml)

    check_ledger_pictures.py --systems       (only the system page's seven pictures)

    check_ledger_pictures.py --bodies        (only the seven far-off bodies of the cockpit's window)

For each ledger: every file it lists must be there with the SHA-256 it gives, and every file in
the directories the ledger names (`directories`) must be listed. With the pictures' ledger, and
alone with --systems, the seven pictures of the system page (pictures/systems/<place>.png) are
also read: each must be there, 864 x 552, 8 bits to a pixel on the shared palette, and name only
the palette's steady colours (not the clear entry, the cycled runs, the unused entries or the
toolkit's). So are the seven far-off bodies the cockpit shows as a disc (pictures/bodies/<place>.png),
alone with --bodies: each must be there, 334 x 334 on the shared palette, name only the clear entry
and the steady colours, have a body drawn in it, and be clear outside the circle that touches its
four sides (the disc shows nothing else). Fails, naming each fault; with --systems or --bodies, ends
with status 77 when the pictures are Git LFS pointers that have not been fetched. Standard library only (tomllib: Python 3.11 or later).
"""
import glob
import hashlib
import json
import os
import struct
import sys
import zlib

sys.dont_write_bytecode = True
import tomllib

GAME = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
SYSTEMS = ("harbour", "margin", "lectern", "anvil", "slag", "shepherd", "lowwater")
SYSTEM_SIZE = (864, 552)
BODY_SIZE = (334, 334)
POINTER = b"version https://git-lfs"


def read_indexed(data):
    """An 8-bit palette PNG as (width, height, palette bytes, the entries row by row), or a string
    saying why it is not one."""
    if data[:8] != b"\x89PNG\r\n\x1a\n":
        return "not a PNG"
    at, head, plte, packed = 8, None, b"", b""
    while at + 8 <= len(data):
        size, kind = struct.unpack(">I4s", data[at:at + 8])
        body = data[at + 8:at + 8 + size]
        if kind == b"IHDR":
            head = struct.unpack(">IIBBBBB", body)
        elif kind == b"PLTE":
            plte = body
        elif kind == b"IDAT":
            packed += body
        at += 12 + size
    if head is None:
        return "no header"
    width, height, depth, colour, _, _, interlace = head
    if (depth, colour, interlace) != (8, 3, 0):
        return "not 8 bits to a pixel on a palette (depth %d, colour type %d)" % (depth, colour)
    raw = zlib.decompress(packed)
    if len(raw) != height * (width + 1):
        return "its rows are not its size"
    rows, before = [], bytes(width)
    for y in range(height):
        kind = raw[y * (width + 1)]
        row = bytearray(raw[y * (width + 1) + 1:(y + 1) * (width + 1)])
        if kind == 1:
            for x in range(1, width):
                row[x] = (row[x] + row[x - 1]) & 255
        elif kind == 2:
            for x in range(width):
                row[x] = (row[x] + before[x]) & 255
        elif kind == 3:
            for x in range(width):
                row[x] = (row[x] + (((row[x - 1] if x else 0) + before[x]) >> 1)) & 255
        elif kind == 4:
            for x in range(width):
                a, b, c = (row[x - 1] if x else 0), before[x], (before[x - 1] if x else 0)
                p = a + b - c
                pa, pb, pc = abs(p - a), abs(p - b), abs(p - c)
                row[x] = (row[x] + (a if pa <= pb and pa <= pc else b if pb <= pc else c)) & 255
        elif kind != 0:
            return "a row with an unknown filter"
        before = bytes(row)
        rows.append(before)
    return width, height, plte, rows


def check_systems():
    """The system page's pictures: (how many were read, the faults, whether any is an unfetched pointer)."""
    return check_places("systems", SYSTEM_SIZE, False)


def check_bodies():
    """The far-off bodies' pictures: the same three."""
    return check_places("bodies", BODY_SIZE, True)


def check_places(folder, size, clear):
    """The pictures of one folder, one to a place: of `size`, on the shared palette, naming only its
    steady colours; with `clear`, the clear entry too, where nothing is: all round the circle that
    touches the picture's sides, and not everywhere."""
    with open(os.path.join(GAME, "tools", "palette.json")) as f:
        pal = json.load(f)
    steady = set()
    for name, (first, count) in pal["ramps"].items():
        if name not in pal["cycled"]:
            steady.update(range(first, first + count))
    shared = bytes(v for c in pal["colours"] for v in c)
    faults, pointers = [], False
    for place in SYSTEMS:
        path = "pictures/%s/%s.png" % (folder, place)
        full = os.path.join(GAME, path)
        if not os.path.isfile(full):
            faults.append("%s: missing" % path)
            continue
        with open(full, "rb") as f:
            data = f.read()
        if data.startswith(POINTER):
            pointers = True
            faults.append("%s: a Git LFS pointer (run `git lfs pull`)" % path)
            continue
        got = read_indexed(data)
        if isinstance(got, str):
            faults.append("%s: %s" % (path, got))
            continue
        width, height, plte, rows = got
        if (width, height) != size:
            faults.append("%s: %d x %d, not %d x %d" % ((path, width, height) + size))
        if plte != shared:
            faults.append("%s: its palette is not the shared palette" % path)
        used = set()
        for row in rows:
            used.update(row)
        stray = sorted(used - steady - ({pal["clear"]} if clear else set()))
        if stray:
            faults.append("%s: names entries that are not the palette's steady colours: %s" % (path, stray[:12]))
        if clear:
            # (twice the distance from the middle, in half pixels, against the picture's width)
            outside = sum(1 for y, row in enumerate(rows) for x, entry in enumerate(row)
                          if entry != pal["clear"] and (2 * x + 1 - width) ** 2 + (2 * y + 1 - height) ** 2 > width * width)
            if outside:
                faults.append("%s: %d pixels are drawn outside the disc" % (path, outside))
            drawn = sum(1 for row in rows for entry in row if entry != pal["clear"])
            if drawn * 20 < width * height:
                faults.append("%s: hardly anything is drawn in it" % path)
    return len(SYSTEMS), faults, pointers


def check(area):
    faults = []
    with open(os.path.join(GAME, "ledger", area + ".toml"), "rb") as f:
        doc = tomllib.load(f)
    listed = set()
    for entry in doc.get("file", []):
        path = entry["path"]
        listed.add(path)
        full = os.path.join(GAME, path)
        if not os.path.isfile(full):
            faults.append("%s: listed but missing" % path)
            continue
        with open(full, "rb") as f:
            digest = hashlib.sha256(f.read()).hexdigest()
        if digest != entry["sha256"]:
            faults.append("%s: hash %s, ledger says %s" % (path, digest[:12], entry["sha256"][:12]))
        if entry.get("licence") != "CC0-1.0":
            faults.append("%s: no CC0-1.0 licence line" % path)
        if not os.path.isfile(os.path.join(GAME, entry["generator"])):
            faults.append("%s: generator %s is missing" % (path, entry["generator"]))
        for needed in entry.get("inputs", []):
            if not os.path.isfile(os.path.join(GAME, needed)):
                faults.append("%s: input %s is missing" % (path, needed))
    for d in doc.get("directories", doc.get("dirs", [])):
        for root, _, files in os.walk(os.path.join(GAME, d)):
            for name in files:
                rel = os.path.relpath(os.path.join(root, name), GAME).replace(os.sep, "/")
                if rel not in listed:
                    faults.append("%s: in a ledger directory but not listed" % rel)
    if area == "pictures":
        faults += check_systems()[1] + check_bodies()[1]
    return len(listed), faults


def main():
    if sys.argv[1:] == ["--systems"]:
        count, faults, pointers = check_systems()
        for fault in faults:
            print("systems: %s" % fault)
        print("systems: %d pictures, %s" % (count, "%d faults" % len(faults) if faults else "all 864 x 552 on the palette"))
        sys.exit(77 if pointers else 1 if faults else 0)
    if sys.argv[1:] == ["--bodies"]:
        count, faults, pointers = check_bodies()
        for fault in faults:
            print("bodies: %s" % fault)
        print("bodies: %d pictures, %s" % (count, "%d faults" % len(faults) if faults else "all 334 x 334 on the palette"))
        sys.exit(77 if pointers else 1 if faults else 0)
    areas = sys.argv[1:] or sorted(os.path.splitext(os.path.basename(p))[0]
                                   for p in glob.glob(os.path.join(GAME, "ledger", "*.toml")))
    failed = False
    for area in areas:
        count, faults = check(area)
        for fault in faults:
            print("%s: %s" % (area, fault))
        print("%s: %d files, %s" % (area, count, "%d faults" % len(faults) if faults else "all as the ledger says"))
        failed = failed or bool(faults)
    sys.exit(1 if failed else 0)


if __name__ == "__main__":
    main()
