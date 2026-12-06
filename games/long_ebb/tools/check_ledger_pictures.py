"""Checks a ledger of the game against its files.

    check_ledger_pictures.py [area ...]      (default: every ledger/*.toml)

    check_ledger_pictures.py --systems       (only the system page's seven pictures)
    check_ledger_pictures.py --compass       (only the star compass's sheet)

    check_ledger_pictures.py --bodies        (only the seven worlds of the cockpit's window)
    check_ledger_pictures.py --suns          (only the seven suns of the cockpit's window)

For each ledger: every file it lists must be there with the SHA-256 it gives, and every file in
the directories the ledger names (`directories`) must be listed. With the pictures' ledger, and
alone with --systems, the seven pictures of the system page (pictures/systems/<place>.png) are
also read: each must be there, 864 x 552, 8 bits to a pixel on the shared palette, and name only
the palette's steady colours (not the clear entry, the cycled runs, the unused entries or the
toolkit's). So are the seven worlds the cockpit shows as a disc (pictures/bodies/<place>.png),
alone with --bodies: each must be there, 334 x 334 on the shared palette, name only the clear entry
and the steady colours, have a body drawn in it, and be clear outside the circle that touches its
four sides (the disc shows nothing else); pictures/bodies/bodies.cuts.json must give their size and
say that each is lit from exactly the left, and the six that are balls must be brighter in their
left third than in their right; a place's second body (the ark at Harbour, pictures/bodies/harbour_ark.png)
is held to the same, at the size its cuts give, which must be twice its resting disc's width. So are the seven suns (pictures/suns/<place>.png with
pictures/suns/suns.cuts.json), alone with --suns: 114 x 114, the same rules, each in the one ramp
its cuts name, a whole disc in the middle as wide as the cuts say, darker to its limb, and a corona
that opens evenly under the cockpit's ordered fade (at a quarter, a half and three quarters of the
fade that share of what the whole disc draws is drawn, to within a twelfth). The star compass's sheet (pictures/compass_sheet.png with pictures/compass.cuts.json)
is read too, and alone with --compass: its size, palette and entries, that every frame is where the
cuts say, that each needle frame points where its number says and keeps inside the glass, that no
needle is in the warning colour, that the clock's face is red at the days of its red zone and at no
others, that the bead climbs with its number and that
the plate's well is plain black. Fails, naming each fault; with --systems, --bodies, --suns or --compass, ends with
status 77 when the pictures are Git LFS pointers that have not been fetched. Standard library only (tomllib: Python 3.11 or later).
"""
import glob
import hashlib
import json
import math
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
SUN_SIZE = (114, 114)
# The worlds that are balls: lit from the left, the left third of each is the brighter.
BALLS = ("harbour", "margin", "lectern", "anvil", "slag", "lowwater")
# The places that have a second body beside their world, and its picture.
SECONDS = {"harbour": "harbour_ark"}
# The cockpit's ordered fade: a pixel of a disc is drawn where its number here is under the fade.
FADE = (0, 8, 2, 10, 12, 4, 14, 6, 3, 11, 1, 9, 15, 7, 13, 5)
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


def rows_of(path):
    """A picture's rows of entries, or None if it cannot be read (check_places says why)."""
    try:
        with open(os.path.join(GAME, path), "rb") as f:
            got = read_indexed(f.read())
    except OSError:
        return None
    return None if isinstance(got, str) else got[3]


def lightness(pal, entry):
    red, green, blue = pal["colours"][entry]
    return 0.2126 * red + 0.7152 * green + 0.0722 * blue


def check_bodies():
    """The worlds' pictures: the same three."""
    count, faults, pointers = check_places("bodies", BODY_SIZE, True)
    if pointers:
        return count, faults, pointers
    with open(os.path.join(GAME, "tools", "palette.json")) as f:
        pal = json.load(f)
    path = "pictures/bodies/bodies.cuts.json"
    try:
        with open(os.path.join(GAME, path)) as f:
            doc = json.load(f)
    except (OSError, ValueError) as e:
        return count, faults + ["%s: %s" % (path, e)], pointers
    if doc.get("size") != list(BODY_SIZE) or doc.get("light") != [-1, 0] or list(doc.get("bodies", {})) != list(SYSTEMS):
        faults.append("%s: not the seven pictures of %d x %d lit from the left" % ((path,) + BODY_SIZE))
    for place, cut in doc.get("bodies", {}).items():
        to_sun = cut.get("to_sun", [0, 0, 0])
        if cut.get("file") != place + ".png" or cut.get("light") != [-1, 0] or to_sun[0] >= 0 or to_sun[1] != 0:
            faults.append("%s: %s is not lit from exactly the left" % (path, place))
    seconds = doc.get("seconds", {})
    if list(seconds) != list(SECONDS):
        faults.append("%s: the second bodies are not %s" % (path, ", ".join(SECONDS)))
    for place, cut in seconds.items():
        name, rest, to_sun = SECONDS.get(place), cut.get("rest_radius", 0), cut.get("to_sun", [0, 0, 0])
        size = (2 * (2 * rest + 1),) * 2
        if cut.get("file") != "%s.png" % name or cut.get("size") != list(size) or rest < 2 or rest >= doc.get("rest_radius", 0):
            faults.append("%s: the second body of %s is not a picture twice its resting disc, smaller than the world's" % (path, place))
            continue
        if cut.get("light") != [-1, 0] or to_sun[0] >= 0 or to_sun[1] != 0:
            faults.append("%s: the second body of %s is not lit from exactly the left" % (path, place))
        more, found, _ = check_places("bodies", size, True, (name,))
        count += more
        faults += found
    for place in BALLS:
        rows = rows_of("pictures/bodies/%s.png" % place)
        if rows is None:
            continue
        third = len(rows[0]) // 3
        left = [lightness(pal, e) for row in rows for e in row[:third] if e]
        right = [lightness(pal, e) for row in rows for e in row[-third:] if e]
        if not left or not right or sum(left) / len(left) < 1.3 * sum(right) / len(right):
            faults.append("pictures/bodies/%s.png: its left third is not the lit one" % place)
    return count, faults, pointers


def check_suns():
    """The suns' pictures: the same three."""
    count, faults, pointers = check_places("suns", SUN_SIZE, True)
    if pointers:
        return count, faults, pointers
    with open(os.path.join(GAME, "tools", "palette.json")) as f:
        pal = json.load(f)
    path = "pictures/suns/suns.cuts.json"
    try:
        with open(os.path.join(GAME, path)) as f:
            doc = json.load(f)
    except (OSError, ValueError) as e:
        return count, faults + ["%s: %s" % (path, e)], pointers
    rest = doc.get("rest_radius", 0)
    if doc.get("size") != list(SUN_SIZE) or SUN_SIZE[0] != 2 * (2 * rest + 1) or list(doc.get("suns", {})) != list(SYSTEMS):
        faults.append("%s: not the seven pictures of %d x %d, twice the resting disc" % ((path,) + SUN_SIZE))
        return count, faults, pointers
    for place, cut in doc["suns"].items():
        rows = rows_of("pictures/suns/%s.png" % place)
        if rows is None or cut.get("ramp") not in pal["ramps"]:
            faults.append("%s: %s names no picture or no ramp" % (path, place))
            continue
        first, many = pal["ramps"][cut["ramp"]]
        side = len(rows)
        if any(e and not first <= e < first + many for row in rows for e in row):
            faults.append("pictures/suns/%s.png: names entries outside the ramp %s" % (place, cut["ramp"]))

        def away(x, y):
            return math.hypot(x + 0.5 - side / 2, y + 0.5 - side / 2)

        # (the sun's own disc: whole to a pixel inside its edge, and brighter in its middle than at its limb)
        disc = cut.get("disc", 0) * side / 2
        inside = [(x, y) for y in range(side) for x in range(side) if away(x, y) < disc - 1.5]
        if not inside or any(not rows[y][x] for x, y in inside):
            faults.append("pictures/suns/%s.png: the sun's disc is not whole" % place)
            continue
        middle = [lightness(pal, rows[y][x]) for x, y in inside if away(x, y) < disc * 0.4]
        limb = [lightness(pal, rows[y][x]) for x, y in inside if away(x, y) > disc * 0.85]
        if not middle or not limb or sum(middle) / len(middle) <= sum(limb) / len(limb):
            faults.append("pictures/suns/%s.png: the sun is not darker to its limb" % place)
        # (the corona under the fade, as the disc draws the picture at rest)
        wide = 2 * rest + 1
        shown = {}
        for fade in (4, 8, 12, 16):
            shown[fade] = sum(
                1 for dy in range(-rest, rest + 1) for dx in range(-rest, rest + 1)
                if (disc / 2 + 1) ** 2 < dx * dx + dy * dy <= rest * rest
                and FADE[((dy + rest) & 3) * 4 + ((dx + rest) & 3)] < fade
                and rows[(dy + rest) * side // wide][(dx + rest) * side // wide])
        if shown[16] < 300:
            faults.append("pictures/suns/%s.png: has next to no corona" % place)
        for fade in (4, 8, 12):
            if abs(shown[fade] / max(1, shown[16]) - fade / 16) > 1 / 12:
                faults.append("pictures/suns/%s.png: its corona does not open evenly (%d of %d at fade %d)" % (
                    place, shown[fade], shown[16], fade))
    return count, faults, pointers


def check_places(folder, size, clear, names=SYSTEMS):
    """The pictures of one folder, one to a place (or the named ones): of `size`, on the shared
    palette, naming only its steady colours; with `clear`, the clear entry too, where nothing is:
    all round the circle that touches the picture's sides, and not everywhere."""
    with open(os.path.join(GAME, "tools", "palette.json")) as f:
        pal = json.load(f)
    steady = set()
    for name, (first, count) in pal["ramps"].items():
        if name not in pal["cycled"]:
            steady.update(range(first, first + count))
    shared = bytes(v for c in pal["colours"] for v in c)
    faults, pointers = [], False
    for place in names:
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
    return len(names), faults, pointers


def check_compass():
    """The star compass's sheet: (how many frames were read, the faults, whether it is an unfetched pointer)."""
    path = "pictures/compass_sheet.png"
    try:
        with open(os.path.join(GAME, "pictures", "compass.cuts.json")) as f:
            doc = json.load(f)
        with open(os.path.join(GAME, path), "rb") as f:
            data = f.read()
        with open(os.path.join(GAME, "tools", "palette.json")) as f:
            pal = json.load(f)
    except (OSError, ValueError) as e:
        return 0, ["the compass's files: %s" % e], False
    if data.startswith(POINTER):
        return 0, ["%s: a Git LFS pointer (run `git lfs pull`)" % path], True
    got = read_indexed(data)
    if isinstance(got, str):
        return 0, ["%s: %s" % (path, got)], False
    width, height, plte, rows = got
    faults = []
    if [width, height] != doc["size"]:
        faults.append("%s: %d x %d, not the cuts' %s" % (path, width, height, doc["size"]))
        return 0, faults, False
    if plte != bytes(v for c in pal["colours"] for v in c):
        faults.append("%s: its palette is not the shared palette" % path)
    steady = {0}
    for name, (first, count) in pal["ramps"].items():
        if name not in pal["cycled"]:
            steady.update(range(first, first + count))
    used = set()
    for row in rows:
        used.update(row)
    if sorted(used) != doc["entries"]:
        faults.append("%s: the entries it names are not the cuts' list" % path)
    if used - steady:
        faults.append("%s: names entries that are not the palette's steady colours: %s" % (path, sorted(used - steady)[:12]))
    stop = range(pal["ramps"]["stop"][0], pal["ramps"]["stop"][0] + pal["ramps"]["stop"][1])
    black = pal["ramps"]["grey"][0]
    side, count, cuts = doc["frame"][0], doc["needles"], doc["cuts"]
    middle = side / 2.0

    def pixels(name):
        x, y, w, h = cuts[name]
        return [(i, j, rows[y + j][x + i]) for j in range(h) for i in range(w) if rows[y + j][x + i]]

    names = (["needle_%d" % k for k in range(count)] + ["face", "face_dim", "needle_stowed", "pip"] +
             ["elevation_%d" % e for e in range(doc["elevations"])])
    for name in names + ["strip", "strip_dim"]:
        if name not in cuts:
            faults.append("%s: no cut '%s'" % (path, name))
    if faults:
        return 0, faults, False
    for name in names:
        if cuts[name][2:] != [side, side]:
            faults.append("%s: %s is not %d x %d" % (path, name, side, side))
    for k in range(count):
        name = "needle_%d" % k
        got = pixels(name)
        if any(math.hypot(i + 0.5 - middle, j + 0.5 - middle) > 25.5 for i, j, _ in got):
            faults.append("%s: %s reaches over the bezel" % (path, name))
        # (the blade is the long arm: the mean place of what is not the black line is on it)
        blade = [(i + 0.5 - middle, j + 0.5 - middle) for i, j, v in got if v != black]
        if not blade:
            faults.append("%s: %s is empty" % (path, name))
            continue
        mx, my = sum(p[0] for p in blade) / len(blade), sum(p[1] for p in blade) / len(blade)
        off = (math.degrees(math.atan2(mx, -my)) - k * 360.0 / count + 180) % 360 - 180
        if math.hypot(mx, my) < 3 or abs(off) > 360.0 / count / 2:
            faults.append("%s: %s points %.1f degrees from its place" % (path, name, off))
        # (the needle is one colour all the way round: the red of the last days is the face's)
        if any(v in stop for _, _, v in got):
            faults.append("%s: %s is in the warning colour" % (path, name))
    # the clock's face: red inside the rim where the needle stands on the days of the red zone, and none before
    fx, fy = cuts["face"][:2]
    for day in range(doc["days"] + 1):
        turn = math.radians((day * (count - 1) * 2 + doc["days"]) // (2 * doc["days"]) * 360.0 / count)
        i, j = int(middle + 23.0 * math.sin(turn)), int(middle - 23.0 * math.cos(turn))
        near = {rows[fy + j + dj][fx + i + di] for dj in (-1, 0, 1) for di in (-1, 0, 1)}
        red = any(v in stop for v in near)
        if red != (day >= doc["red_from"]):
            faults.append("%s: the face is %sred at day %d" % (path, "" if red else "not ", day))
    for name in ("face", "face_dim"):
        x, y, _, _ = cuts[name]
        whole = all(bool(rows[y + j][x + i]) if away <= 31 else not rows[y + j][x + i]
                    for j in range(side) for i in range(side)
                    for away in [math.hypot(i + 0.5 - middle, j + 0.5 - middle)] if away <= 31 or away >= 33)
        if not whole:
            faults.append("%s: %s is not a whole disc, clear round it" % (path, name))
    if any(j > 9 for _, j, _ in pixels("pip")) or not pixels("pip"):
        faults.append("%s: the lamp is not at the top" % path)
    before = None
    for e in range(doc["elevations"]):
        got = pixels("elevation_%d" % e)
        if not got or any(math.hypot(i + 0.5 - middle, j + 0.5 - middle) > 31 or i < middle for i, j, _ in got):
            faults.append("%s: elevation_%d is not a bead on the right of the bezel" % (path, e))
            continue
        at = sum(j + 0.5 for _, j, _ in got) / len(got)
        if before is not None and at >= before - 2:
            faults.append("%s: elevation_%d is not above the one before" % (path, e))
        if e == doc["level"] and abs(at - middle) > 1:
            faults.append("%s: the level bead is not level" % path)
        before = at
    wx, wy, ww, wh = doc["strip"]["well"]
    for name in ("strip", "strip_dim"):
        x, y, w, h = cuts[name]
        if [w, h] != doc["strip"]["size"]:
            faults.append("%s: %s is not the plate's size" % (path, name))
        elif any(rows[y + wy + j][x + wx + i] != black for j in range(wh) for i in range(ww)):
            faults.append("%s: the well of %s is not plain black" % (path, name))
    # the empty seat: a whole disc as the faces are, with nothing of a lit dial in it
    if "socket" not in cuts:
        faults.append("%s: no cut 'socket'" % path)
    else:
        x, y, w, h = cuts["socket"]
        whole = [w, h] == [side, side] and all(
            bool(rows[y + j][x + i]) if away <= 31 else not rows[y + j][x + i]
            for j in range(side) for i in range(side)
            for away in [math.hypot(i + 0.5 - middle, j + 0.5 - middle)] if away <= 31 or away >= 33)
        if not whole:
            faults.append("%s: socket is not a whole disc, clear round it" % path)
        go = range(pal["ramps"]["go"][0], pal["ramps"]["go"][0] + pal["ramps"]["go"][1])
        if any(v in go for _, _, v in pixels("socket")):
            faults.append("%s: the empty seat has a lamp or a gate in it" % path)
    gauge_count, gauge_faults = check_gauges(pal, steady)
    return len(names) + 3 + gauge_count, faults + gauge_faults, False


def check_gauges(pal, steady):
    """The two gauges' sheet: (how many frames were read, the faults)."""
    path = "pictures/gauge_sheet.png"
    try:
        with open(os.path.join(GAME, "pictures", "gauge.cuts.json")) as f:
            doc = json.load(f)
        with open(os.path.join(GAME, path), "rb") as f:
            data = f.read()
    except (OSError, ValueError) as e:
        return 0, ["the gauges' files: %s" % e]
    if data.startswith(POINTER):
        return 0, []
    got = read_indexed(data)
    if isinstance(got, str):
        return 0, ["%s: %s" % (path, got)]
    width, height, plte, rows = got
    faults = []
    if [width, height] != doc["size"]:
        return 0, ["%s: %d x %d, not the cuts' %s" % (path, width, height, doc["size"])]
    if plte != bytes(v for c in pal["colours"] for v in c):
        faults.append("%s: its palette is not the shared palette" % path)
    used = set()
    for row in rows:
        used.update(row)
    if sorted(used) != doc["entries"]:
        faults.append("%s: the entries it names are not the cuts' list" % path)
    if used - steady:
        faults.append("%s: names entries that are not the palette's steady colours: %s" % (path, sorted(used - steady)[:12]))
    side, count, columns, cuts = doc["frame"][0], doc["needles"], doc["columns"], doc["cuts"]
    middle, black = side / 2.0, pal["ramps"]["grey"][0]
    faces = [name for name in cuts if name.startswith("face_")]
    if len(faces) < 1 or cuts.get("face_thrusters") != [0, side * (count // columns), side, side]:
        faults.append("%s: the thrusters' face is not the first cell under the needles" % path)
    for k in range(count):
        name = "needle_%d" % k
        if cuts.get(name) != [(k % columns) * side, (k // columns) * side, side, side]:
            faults.append("%s: %s is not at cell (%d, %d)" % (path, name, k % columns, k // columns))
            continue
        x, y = cuts[name][:2]
        got = [(i, j, rows[y + j][x + i]) for j in range(side) for i in range(side) if rows[y + j][x + i]]
        blade = [(i + 0.5 - middle, j + 0.5 - middle) for i, j, v in got if v != black]
        if not blade or any(math.hypot(i + 0.5 - middle, j + 0.5 - middle) > 13.4 for i, j, _ in got):
            faults.append("%s: %s is empty or reaches over the bezel" % (path, name))
            continue
        # (the needles sweep from the lowest left to the lowest right, over the top)
        mx, my = sum(p[0] for p in blade) / len(blade), sum(p[1] for p in blade) / len(blade)
        want = -doc["sweep"] / 2 + doc["sweep"] * k / (count - 1)
        off = (math.degrees(math.atan2(mx, -my)) - want + 180) % 360 - 180
        if math.hypot(mx, my) < 1.5 or abs(off) > doc["sweep"] / (count - 1) / 2:
            faults.append("%s: %s points %.1f degrees from its place" % (path, name, off))
    for name in faces:
        x, y, w, h = cuts[name]
        whole = [w, h] == [side, side] and all(
            bool(rows[y + j][x + i]) if away <= 17 else not rows[y + j][x + i]
            for j in range(side) for i in range(side)
            for away in [math.hypot(i + 0.5 - middle, j + 0.5 - middle)] if away <= 17 or away >= 19)
        if not whole:
            faults.append("%s: %s is not a whole disc, clear round it" % (path, name))
    return count + len(faces), faults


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
        faults += check_systems()[1] + check_bodies()[1] + check_suns()[1]
        faults += check_compass()[1]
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
        print("bodies: %d pictures, %s" % (count, "%d faults" % len(faults) if faults else
                                           "the worlds 334 x 334 and the ark 166 x 166 on the palette"))
        sys.exit(77 if pointers else 1 if faults else 0)
    if sys.argv[1:] == ["--suns"]:
        count, faults, pointers = check_suns()
        for fault in faults:
            print("suns: %s" % fault)
        print("suns: %d pictures, %s" % (count, "%d faults" % len(faults) if faults else "all 114 x 114 on the palette"))
        sys.exit(77 if pointers else 1 if faults else 0)
    if sys.argv[1:] == ["--compass"]:
        count, faults, pointers = check_compass()
        for fault in faults:
            print("compass: %s" % fault)
        print("compass: %d frames, %s" % (count, "%d faults" % len(faults) if faults else "all as the cuts say"))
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
