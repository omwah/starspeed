"""Draws the wardens' speaker, a sprite, by hand on the pack's palette, as Aseprite files.

    python3 tools/sprites.py

    sprites/warden.ase        the warden from the chest up, eight 80 x 96 frames, her head in the upper third and her
                              coat running off the bottom of the frame (so that its lower edge never shows): 0-3 at
                              rest (0 and 2 as she is, 1 a breath: her shoulders a pixel higher, 3 a short blink,
                              once in five seconds), 4-7 talking (her head a pixel lower on 5 and 7, no more); tags
                              "idle" (0-3) and "talk" (4-7); a slice "origin" whose pivot is the middle of the
                              frame's bottom row, and a slice "mouth" of one pixel where her mouth goes, keyed
                              where it moves
    sprites/warden_mouth.ase  her mouth, three 12 x 5 frames, each a little more open than the last: shut, parted,
                              open; tags "idle" (0) and "talk" (0-2, to and fro); a slice "origin" at the middle of
                              the lip

scenes/2d/warden.json places her origin at the middle of the bottom of a scene of 80 by 96, the frame's own size: the
plain talk page fits that to its scene frame by its height, so her coat reaches the frame's bottom.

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

FRAME = (80, 96)   # a frame of the warden
MOUTH = (12, 5)    # a frame of her mouth
# Each frame of the warden: how far her head is moved down, whether her shoulders are raised a pixel (a breath),
# and whether her eyes are shut. No part of her moves more than a pixel from one frame to the next.
HEAD = [
    (0, False, False),  # 0 at rest
    (0, True, False),   # 1 a breath: her shoulders a pixel higher
    (0, False, False),  # 2 at rest
    (0, False, True),   # 3 a blink
    (0, False, False),  # 4-7 talking: her head a pixel lower on 5 and 7
    (1, False, False),
    (0, False, False),
    (1, False, False),
]
HEAD_X, HEAD_Y = 40, 34   # the head's middle in a frame at rest: the upper third of the frame
COAT_TOP = 55             # the top of her shoulders at rest
ORIGIN = (40, 95)         # the point of a frame of the warden that is put where she is placed
MOUTH_AT = [(HEAD_X, HEAD_Y + dy + 10) for dy, _, _ in HEAD]   # her mouth, by frame
TICKS = [150, 60, 150, 6, 12, 12, 12, 12]   # each frame of the warden, in ticks of the game's clock
MOUTH_ORIGIN = (6, 2)
MOUTH_TICKS = [4, 5, 6]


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


def warden(dy, breath, blink):
    w, h = FRAME
    rows = blank(w, h)
    # The coat over her shoulders, wider as it goes down and on past the frame's bottom, a lighter edge to the
    # collar and the left side, and its clasps.
    top = COAT_TOP - (1 if breath else 0)
    for y in range(top, h):
        half = 20 + (y - top) * 3 // 7
        for x in range(HEAD_X - half, HEAD_X + half + 1):
            put(rows, x, y, E["navy_3"])
        put(rows, HEAD_X - half, y, E["navy_4"])
    for x in range(HEAD_X - 10, HEAD_X + 11):
        put(rows, x, top, E["edge"])
    for y in range(COAT_TOP + 4, h, 5):
        put(rows, HEAD_X, y, E["amber"])
    # The neck.
    cx, cy = HEAD_X, HEAD_Y + dy
    for y in range(cy + 14, top):
        for x in range(HEAD_X - 6, HEAD_X + 7):
            put(rows, x, y, E["teal_dark"])
    # The head, lit from the left.
    ellipse(rows, cx, cy, 15, 18, E["teal_dark"])
    ellipse(rows, cx - 1, cy, 13, 17, E["teal"])
    # The helmet over the top of it, with its band.
    for y in range(cy - 20, cy - 6):
        for x in range(cx - 16, cx + 17):
            if (x - cx) * (x - cx) * 169 + (y - cy + 7) * (y - cy + 7) * 256 <= 256 * 169:
                put(rows, x, y, E["grey_3"] if x < cx + 5 else E["grey_2"])
    for x in range(cx - 16, cx + 17):
        put(rows, x, cy - 7, E["violet"])
    for x, y in ((cx - 9, cy - 14), (cx - 8, cy - 15), (cx - 7, cy - 16)):
        put(rows, x, y, E["grey_4"])
    # The eyes.
    for ex in (cx - 6, cx + 6):
        for x in range(ex - 1, ex + 2):
            if blink:
                put(rows, x, cy, E["teal_dark"])
            else:
                put(rows, x, cy - 1, E["white"])
                put(rows, x, cy, E["white"])
        if not blink:
            put(rows, ex, cy, E["ink"])
    outline(rows, E["ink"])
    return rows


def mouth(shape):
    """Shut: a line. Parted: the line, a little dark under its middle. Open: lips round a dark opening."""
    w, h = MOUTH
    rows = blank(w, h)
    if shape == 0:
        for x in range(3, 9):
            put(rows, x, 2, E["ink"])
    elif shape == 1:
        for x in range(3, 9):
            put(rows, x, 2, E["ink"])
        for x in range(4, 8):
            put(rows, x, 3, E["red_dark"])
    else:
        for x in range(4, 8):
            put(rows, x, 1, E["ink"])
            put(rows, x, 4, E["ink"])
        for y in (2, 3):
            put(rows, 3, y, E["ink"])
            put(rows, 8, y, E["ink"])
            for x in range(4, 8):
                put(rows, x, y, E["red_dark"])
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
