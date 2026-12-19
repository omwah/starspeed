"""Draws the wardens' speaker, a sprite, by hand on the pack's palette.

    python3 tools/sprites.py

    sprites/warden.png        the warden from the shoulders up, eight 56 x 72 frames in a row: 0-3 at rest
                              (0 and 2 as she is, 1 a breath, 3 a blink), 4-7 talking (the head nods and
                              turns a little)
    sprites/warden_mouth.png  her mouth, three 10 x 5 frames in a row: shut, half open, open

The frames, their ticks, the tags and the point the mouth is put at are in sprites/warden.json and
sprites/warden_mouth.json, written by hand: keep FRAME, HEAD and MOUTH below in step with them. Index 0 of a
sheet is clear, so no pixel of the warden uses it. The same run writes the same files.
"""
import os
import sys

sys.dont_write_bytecode = True

import palette
import pngio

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


def sheet(frames, size):
    w, h = size
    rows = blank(w * len(frames), h)
    for i, frame in enumerate(frames):
        for y in range(h):
            rows[y][i * w:(i + 1) * w] = frame[y]
    return rows


def write():
    table = palette.table()
    folder = os.path.join(ROOT, "sprites")
    os.makedirs(folder, exist_ok=True)
    body = sheet([warden(*f) for f in HEAD], FRAME)
    pngio.write_indexed(os.path.join(folder, "warden.png"), FRAME[0] * len(HEAD), FRAME[1], body, table)
    lips = sheet([mouth(s) for s in range(3)], MOUTH)
    pngio.write_indexed(os.path.join(folder, "warden_mouth.png"), MOUTH[0] * 3, MOUTH[1], lips, table)


if __name__ == "__main__":
    write()
