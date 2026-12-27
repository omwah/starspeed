"""Draws the textures of the pack: textures/plate.png (grey hull plates that the courier and the depot wear) and
textures/chevron.png (a marking for the courier's sides). textures/textures.json lists them and content/model_looks.json
says who wears them.

    python3 tools/textures.py

The same files each time. Standard library only.
"""
import os
import random
import struct
import sys
import zlib

sys.dont_write_bytecode = True

import pngio

HERE = os.path.dirname(os.path.abspath(__file__))
OUT = os.path.join(os.path.dirname(HERE), "textures")
SIDE = 64


def smooth_noise(rng, cells):
    """A side x side field from -1 to 1 that joins at its edges: random numbers on `cells` x `cells` corners."""
    corner = [[rng.uniform(-1, 1) for _ in range(cells)] for _ in range(cells)]

    def ease(t):
        return t * t * (3 - 2 * t)

    field = []
    for y in range(SIDE):
        row, v = [], y * cells / SIDE
        for x in range(SIDE):
            u = x * cells / SIDE
            x0, y0, a, b = int(u), int(v), ease(u % 1), ease(v % 1)
            x1, y1 = (x0 + 1) % cells, (y0 + 1) % cells
            top = corner[y0][x0] * (1 - a) + corner[y0][x1] * a
            low = corner[y1][x0] * (1 - a) + corner[y1][x1] * a
            row.append(top * (1 - b) + low * b)
        field.append(row)
    return field


def plate():
    """Two rows of plates, the second half a plate along, each a little lighter or darker, with worn patches."""
    rng = random.Random(7)
    broad, fine = smooth_noise(rng, 4), smooth_noise(rng, 16)
    tone = [[rng.uniform(-14, 14) for _ in range(2)] for _ in range(2)]
    rows = []
    for y in range(SIDE):
        row = []
        for x in range(SIDE):
            line, along = y // 32, (x + 16 * (y // 32)) % SIDE
            v = 128 + tone[line][along // 32] + 22 * broad[y][x] + 10 * fine[y][x]
            # (The seams: a dark line, and a light edge beside it.)
            if y % 32 == 0 or along % 32 == 0:
                v -= 70
            elif y % 32 == 1 or along % 32 == 1:
                v += 26
            row.append(v)
        rows.append(row)
    mean = sum(map(sum, rows)) / SIDE ** 2
    rows = [[max(0, min(255, round(v - mean + 128))) for v in row] for row in rows]
    pngio.write_indexed(os.path.join(OUT, "plate.png"), SIDE, SIDE, rows, [(v, v, v) for v in range(256)])


def chevron():
    """Two white strokes that point to the bow (to the right), clear about them."""
    raw = bytearray()
    for y in range(SIDE):
        raw.append(0)
        for x in range(SIDE):
            off = x + abs(y - SIDE / 2 + 0.5) - 32
            painted = 6 <= y < SIDE - 6 and (0 <= off < 11 or 18 <= off < 29)
            raw += bytes((236, 232, 220, 255 if painted else 0))
    with open(os.path.join(OUT, "chevron.png"), "wb") as out:
        out.write(pngio.SIGNATURE + pngio._chunk(b"IHDR", struct.pack(">IIBBBBB", SIDE, SIDE, 8, 6, 0, 0, 0)) +
                  pngio._chunk(b"IDAT", zlib.compress(bytes(raw), 9)) + pngio._chunk(b"IEND", b""))


if __name__ == "__main__":
    os.makedirs(OUT, exist_ok=True)
    plate()
    chevron()
