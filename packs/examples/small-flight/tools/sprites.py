"""Draws the wardens' speaker, a sprite, by hand on the pack's palette, as Aseprite files.

    python3 tools/sprites.py

    sprites/warden.ase        the warden from the shoulders up, eight 56 x 72 frames: 0-3 at rest (0 and 2 as she
                              is, 1 a breath, 3 a blink), 4-7 talking (the head nods and turns a little); tags
                              "idle" (0-3) and "talk" (4-7); a slice "origin" whose pivot is her feet's point, and
                              a slice "mouth" of one pixel where her mouth goes, keyed where it moves
    sprites/warden_mouth.ase  her mouth, three 10 x 5 frames: shut, half open, open; tags "idle" (0) and "talk"
                              (0-2, to and fro); a slice "origin" at the middle of the lip

The game reads warden_mouth.ase as it is. warden.ase is brought in as sprites/warden.json and sprites/warden.png by

    starspeed-pack sprite import sprites/warden.ase

which keeps the JSON's mouth layer and its "hit" (an Aseprite file has neither); the game reads that JSON. Each
frame's milliseconds are those that come to the ticks in TICKS and MOUTH_TICKS (the game counts 70 ticks a second).
Index 0 is clear, so no pixel of the warden uses it. The same run writes the same files.
"""
import os
import sys

sys.dont_write_bytecode = True

import aseio
import palette

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(HERE)
E = palette.ENTRY

FRAME = (56, 72)   # a frame of the warden
MOUTH = (10, 5)    # a frame of her mouth
# Each frame of the warden: how far her head is moved (x, y), how far her shoulders are moved down, and
# whether her eyes are shut. The mouth's point (sprites/warden.json) is the head's middle, 7 below it.
HEAD = [
    (0, 0, 0, False),   # 0 at rest
    (0, 1, 1, False),   # 1 a breath: all of her a pixel lower
    (0, 0, 0, False),   # 2 at rest
    (0, 0, 0, True),    # 3 a blink
    (-1, 0, 0, False),  # 4-7 talking
    (0, -1, 0, False),
    (1, 0, 0, False),
    (0, 1, 0, False),
]
HEAD_X, HEAD_Y = 28, 30   # the head's middle in a frame at rest
ORIGIN = (28, 71)         # the point of a frame of the warden that is put where she is placed
MOUTH_AT = [(28, 37), (28, 38), (28, 37), (28, 37), (27, 37), (28, 36), (29, 37), (28, 38)]  # her mouth, by frame
TICKS = [50, 30, 50, 8, 10, 10, 10, 10]   # each frame of the warden, in ticks of the game's clock
MOUTH_ORIGIN = (5, 2)
MOUTH_TICKS = [1, 6, 6]


def blank(w, h):
    return [[0] * w for _ in range(h)]


def put(rows, x, y, colour):
    if 0 <= y < len(rows) and 0 <= x < len(rows[0]):
        rows[y][x] = colour


def ellipse(rows, cx, cy, rx, ry, colour):
    for y in range(cy - ry, cy + ry + 1):
        for x in range(cx - rx, cx + rx + 1):
            if (x - cx) * (x - cx) * ry * ry + (y - cy) * (y - cy) * rx * rx <= rx * rx * ry * ry:
                put(rows, x, y, colour)


def outline(rows, ink):
    """Puts `ink` round every drawn pixel, on the clear ones next to it."""
    h, w = len(rows), len(rows[0])
    edge = [(x, y) for y in range(h) for x in range(w) if rows[y][x] == 0 and any(
        0 <= x + dx < w and 0 <= y + dy < h and rows[y + dy][x + dx] not in (0, ink)
        for dx, dy in ((1, 0), (-1, 0), (0, 1), (0, -1)))]
    for x, y in edge:
        rows[y][x] = ink


def warden(dx, dy, drop, blink):
    w, h = FRAME
    rows = blank(w, h)
    # The shoulders and the coat, with a lighter edge to the collar.
    top = 52 + drop
    for y in range(top, h):
        half = 14 + (y - top) * 2 // 3
        for x in range(HEAD_X - half, HEAD_X + half + 1):
            put(rows, x, y, E["navy_3"])
        put(rows, HEAD_X - half, y, E["navy_4"])
    for x in range(HEAD_X - 6, HEAD_X + 7):
        put(rows, x, top, E["edge"])
    for y in range(top + 3, h, 4):   # the coat's clasps
        put(rows, HEAD_X, y, E["amber"])
    # The neck.
    for y in range(42 + drop, top):
        for x in range(HEAD_X - 4, HEAD_X + 5):
            put(rows, x, y, E["teal_dark"])
    # The head, lit from the left.
    cx, cy = HEAD_X + dx, HEAD_Y + dy + drop
    ellipse(rows, cx, cy, 11, 13, E["teal_dark"])
    ellipse(rows, cx - 1, cy, 9, 12, E["teal"])
    # The helmet over the top of it, with its band.
    for y in range(cy - 14, cy - 5):
        for x in range(cx - 12, cx + 13):
            if (x - cx) * (x - cx) * 81 + (y - cy + 5) * (y - cy + 5) * 144 <= 144 * 81:
                put(rows, x, y, E["grey_3"] if x < cx + 4 else E["grey_2"])
    for x in range(cx - 12, cx + 13):
        put(rows, x, cy - 5, E["violet"])
    put(rows, cx - 7, cy - 10, E["grey_4"])
    put(rows, cx - 6, cy - 11, E["grey_4"])
    # The eyes.
    for ex in (cx - 5, cx + 4):
        if blink:
            for x in range(ex - 1, ex + 2):
                put(rows, x, cy - 1, E["teal_dark"])
        else:
            for x in range(ex - 1, ex + 2):
                put(rows, x, cy - 2, E["white"])
                put(rows, x, cy - 1, E["white"])
            put(rows, ex, cy - 1, E["ink"])
    outline(rows, E["ink"])
    return rows


def mouth(shape):
    w, h = MOUTH
    rows = blank(w, h)
    if shape == 0:      # shut: a line
        for x in range(2, 8):
            put(rows, x, 2, E["ink"])
    else:               # half open, open: dark inside a line of lip
        depth = 1 if shape == 1 else 3
        top = 2 - depth // 2
        for y in range(top, top + depth + 1):
            for x in range(2, 8):
                edge = y in (top, top + depth) or x in (2, 7)
                put(rows, x, y, E["red_dark"] if edge else E["ink"])
    return rows


def milliseconds(ticks):
    """Each frame's milliseconds, so that the game, which ends each frame at the tick nearest the moment it ends
    (counted from the first frame's start, a half rounded up), shows it for its ticks."""
    out, total, ms_total = [], 0, 0
    for t in ticks:
        total += t
        end = (total * 1000 * 2 + 70) // (70 * 2)   # the millisecond nearest the frame's last tick's end
        out.append(end - ms_total)
        ms_total = end
    given, so_far = 0, 0
    for t, ms in zip(ticks, out):   # (the game's own sum, to be sure)
        so_far += ms
        assert (so_far * 70 + 500) // 1000 - given == t
        given += t
    return out


def keys_of(points):
    """A slice of one pixel at each point, keyed on the frames where it moves."""
    keys = []
    for frame, (x, y) in enumerate(points):
        if frame == 0 or points[frame - 1] != (x, y):
            keys.append((frame, x, y, 1, 1, None))
    return keys


def write():
    table = palette.table()
    folder = os.path.join(ROOT, "sprites")
    os.makedirs(folder, exist_ok=True)
    w, h = FRAME
    aseio.write_indexed(
        os.path.join(folder, "warden.ase"), w, h,
        list(zip(milliseconds(TICKS), [warden(*f) for f in HEAD])), table,
        tags=[("idle", 0, 3, 0, 0), ("talk", 4, 7, 0, 0)],
        slices=[("origin", [(0, 0, 0, w, h, ORIGIN)]), ("mouth", keys_of(MOUTH_AT))], layer="warden")
    w, h = MOUTH
    aseio.write_indexed(
        os.path.join(folder, "warden_mouth.ase"), w, h,
        list(zip(milliseconds(MOUTH_TICKS), [mouth(s) for s in range(3)])), table,
        tags=[("idle", 0, 0, 0, 0), ("talk", 0, 2, 2, 0)],
        slices=[("origin", [(0, 0, 0, w, h, MOUTH_ORIGIN)])], layer="mouth")


if __name__ == "__main__":
    write()
