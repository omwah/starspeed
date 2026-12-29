"""Draws the textures of the pack: textures/plate.png (large grey plates, which the depot wears), textures/panels.png
(the ships' plating: plates of many sizes with seams, rivets and streaks), textures/paint.png (worn paint, for their
painted parts), textures/chevron.png (a marking for the courier) and textures/claws.png (one for the raiders). textures/textures.json lists them and content/model_looks.json
says who wears them.

    python3 tools/textures.py

The same files each time. Standard library only.
"""
import math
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
FINE = 128  # the side of the ships' own two patterns


def smooth_noise(rng, cells, side=SIDE, tall=None):
    """A side x side field from -1 to 1 that joins at its edges: random numbers on `cells` x `cells` corners
    (`tall`: so many down, where that is another number)."""
    tall = tall or cells
    corner = [[rng.uniform(-1, 1) for _ in range(cells)] for _ in range(tall)]

    def ease(t):
        return t * t * (3 - 2 * t)

    field = []
    for y in range(side):
        row, v = [], y * tall / side
        for x in range(side):
            u = x * cells / side
            x0, y0, a, b = int(u), int(v), ease(u % 1), ease(v % 1)
            x1, y1 = (x0 + 1) % cells, (y0 + 1) % tall
            top = corner[y0][x0] * (1 - a) + corner[y0][x1] * a
            low = corner[y1][x0] * (1 - a) + corner[y1][x1] * a
            row.append(top * (1 - b) + low * b)
        field.append(row)
    return field


def write_grey(name, rows):
    """Writes a grey picture, its mean brought to 128."""
    side = len(rows)
    mean = sum(map(sum, rows)) / side ** 2
    rows = [[max(0, min(255, round(v - mean + 128))) for v in row] for row in rows]
    pngio.write_indexed(os.path.join(OUT, name), side, side, rows, [(v, v, v) for v in range(256)])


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
    write_grey("plate.png", rows)


# The ships' plating, in blocks of 16 pixels, eight by eight: each letter is one plate, whole across the picture's edges.
PLATES = ("AAABBCCC",
          "AAABBCCC",
          "DDEEEEFF",
          "DDEEEEFF",
          "GGGHHIIF",
          "GGGHHIIF",
          "JKKKKLLJ",
          "JKKKKLLJ")
# (`G` is a grating: bars across it. `H` and `L` are hatches: a second seam inside the first.)


def panels():
    """Plates of many sizes, each lighter or darker than its neighbours, a seam and a lit edge about each, rivets along
    the seams, and dirt drawn out along the hull."""
    rng = random.Random(11)
    tone = {letter: rng.uniform(-20, 20) for letter in sorted(set("".join(PLATES)))}
    broad, streaks = smooth_noise(rng, 4, FINE), smooth_noise(rng, 4, FINE, 32)
    at = lambda x, y: PLATES[(y // 16) % 8][(x // 16) % 8]
    rows = []
    for y in range(FINE):
        row = []
        for x in range(FINE):
            own = at(x, y)
            v = 128 + tone[own] + 14 * broad[y][x] + 12 * streaks[y][x]

            def edge(d):
                """Whether another plate lies `d` pixels away to the left or above."""
                return at((x - d) % FINE, y) != own or at(x, (y - d) % FINE) != own

            def beside(d):
                """Whether another plate lies `d` pixels to the left or the right."""
                return at((x - d) % FINE, y) != own or at((x + d) % FINE, y) != own

            def over(d):
                """Whether another plate lies `d` pixels above or below."""
                return at(x, (y - d) % FINE) != own or at(x, (y + d) % FINE) != own

            def about(d):
                return beside(d) or over(d)

            if edge(1):
                v -= 82
            elif edge(2):
                v += 34
            elif own == "G" and 3 < y % 32 < 28:
                v += -48 if y % 4 < 2 else 12
            elif own in "HL" and about(6) and not about(5):
                v -= 44
            elif about(4) and not about(3) and (y % 8 == 4 if beside(4) else x % 8 == 4):
                v += 46  # (a rivet)
            row.append(v)
        rows.append(row)
    write_grey("panels.png", rows)


def paint():
    """Worn paint: soft patches, long scratches along the hull, chips along a few seams."""
    rng = random.Random(23)
    broad, fine, streaks = smooth_noise(rng, 4, FINE), smooth_noise(rng, 32, FINE), smooth_noise(rng, 6, FINE, 64)
    rows = [[128 + 20 * broad[y][x] + 8 * fine[y][x] + 12 * streaks[y][x] for x in range(FINE)] for y in range(FINE)]
    for y in range(FINE):
        for x in range(FINE):
            line = min(x % 64, y % 64)
            if line == 0:
                rows[y][x] -= 64
            elif line == 1:
                rows[y][x] += 22
            elif line < 7 and fine[y][x] + 0.8 * broad[y][x] > 0.62 + 0.05 * line:
                rows[y][x] += 58  # (a chip, down to the metal)
    for _ in range(14):
        x, y, long, much = rng.randrange(FINE), rng.randrange(FINE), rng.randrange(10, 44), rng.choice((-26, 34))
        for i in range(long):
            rows[y][(x + i) % FINE] += much
    write_grey("paint.png", rows)


def write_mark(name, colour, painted):
    """Writes a marking: `colour` where `painted(x, y)`, clear elsewhere."""
    raw = bytearray()
    for y in range(SIDE):
        raw.append(0)
        for x in range(SIDE):
            raw += bytes((*colour, 255 if painted(x, y) else 0))
    with open(os.path.join(OUT, name), "wb") as out:
        out.write(pngio.SIGNATURE + pngio._chunk(b"IHDR", struct.pack(">IIBBBBB", SIDE, SIDE, 8, 6, 0, 0, 0)) +
                  pngio._chunk(b"IDAT", zlib.compress(bytes(raw), 9)) + pngio._chunk(b"IEND", b""))


def chevron():
    """Two white strokes that point to the bow (to the right), clear about them."""
    def painted(x, y):
        off = x + abs(y - SIDE / 2 + 0.5) - 32
        return 6 <= y < SIDE - 6 and (0 <= off < 11 or 18 <= off < 29)

    write_mark("chevron.png", (236, 232, 220), painted)


def claws():
    """Three slashes, each thin at its ends."""
    def painted(x, y):
        t = (y - 4) / (SIDE - 8)
        if not 0 <= t < 1:
            return False
        lean = x - 14 * (1 - t) + 4
        return any(abs(lean - middle) < 5 * math.sin(math.pi * t) ** 0.7 for middle in (9, 27, 45))

    write_mark("claws.png", (222, 206, 178), painted)


if __name__ == "__main__":
    os.makedirs(OUT, exist_ok=True)
    plate()
    panels()
    paint()
    chevron()
    claws()
