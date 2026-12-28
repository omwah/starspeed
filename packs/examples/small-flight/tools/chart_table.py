"""Draws the star map's background, pictures/chart_table.png: a dark blue sky with a band of violet haze, on the pack's
palette (tools/palette.py), with the Python standard library alone.

    python3 tools/chart_table.py        # writes pictures/chart_table.png, 640 x 360

It has no lines, rings or stars: the game draws the systems over it in three dimensions and turns them, and whatever were
painted here would stay behind. The small stars behind the map are the game's own (`dust` in content/star_map.json)
and turn with it. The haze keeps to a slant from the lower left to the upper right and stays dark, so that the systems,
their lines and every word read on it. The same picture each time.
"""
import math
import os
import random
import sys

sys.dont_write_bytecode = True

import palette
import pngio

WIDTH, HEIGHT = 640, 360
SEED = 41
GROUND, GLOW, HAZE, HEART = (12, 14, 38), (15, 28, 72), (30, 27, 78), (52, 41, 104)


def field(rng, cell):
    """Smooth noise from -1 to 1 whose features are about `cell` pixels wide. Its lattice lies at an angle of its own, so
    that no edge of the haze runs level or upright."""
    size, turn = 64, rng.uniform(0.35, 1.2)
    grid = [[rng.uniform(-1, 1) for _ in range(size)] for _ in range(size)]
    c, s = math.cos(turn) / cell, math.sin(turn) / cell
    ease = lambda t: t * t * (3 - 2 * t)

    def at(x, y):
        x, y = x * c - y * s, x * s + y * c
        i, j = math.floor(x), math.floor(y)
        a, b = ease(x - i), ease(y - j)
        i, j, right, under = i % size, j % size, (i + 1) % size, (j + 1) % size
        return ((grid[j][i] * (1 - a) + grid[j][right] * a) * (1 - b) +
                (grid[under][i] * (1 - a) + grid[under][right] * a) * b)

    return at


def picture():
    rng = random.Random(SEED)
    layers = [(field(rng, cell), weight) for cell, weight in ((150, 1.0), (70, 0.55), (32, 0.3), (15, 0.14))]
    bend = field(rng, 200)
    # (Only the blues and violets of the palette that are no brighter than the haze's heart.)
    usable = [(slot, c) for slot, c in zip(palette.SCENIC_SLOTS, palette.scenic())
              if c[2] >= c[1] + 14 and c[1] <= c[2] * 0.6 and c[2] > c[0] and sum(c) < 215]
    mix = lambda a, b, t: [p + (q - p) * t for p, q in zip(a, b)]
    cache, rows = {}, []
    for y in range(HEIGHT):
        row = []
        for x in range(WIDTH):
            noise = sum(at(x, y) * weight for at, weight in layers)
            # How far the pixel is from the slant, which wanders a little.
            off = (y - 180 + 0.42 * (x - 320) + 46 * bend(x, y)) / 92
            band = math.exp(-off * off)
            middle = math.exp(-(((x - 320) / 330) ** 2 + ((y - 175) / 190) ** 2))
            haze = max(0.0, min(1.0, band * (0.42 + 0.62 * noise)))
            colour = mix(GROUND, GLOW, 0.75 * middle)
            colour = mix(colour, HAZE, min(1.0, 1.7 * haze))
            colour = mix(colour, HEART, max(0.0, haze - 0.5) * 1.3)
            # A grain of a few steps, so that the few colours of the palette do not lie in bands.
            colour = [c + rng.uniform(-3.5, 3.5) for c in colour]
            key = tuple(int(c) for c in colour)
            if key not in cache:
                cache[key] = min(usable, key=lambda e: (sum(w * (p - q) ** 2 for w, p, q in zip((2, 3, 1.5), e[1], key)),
                                                        e[0]))[0]
            row.append(cache[key])
        rows.append(row)
    return rows


def write(out, table):
    pngio.write_indexed(os.path.join(out, "pictures/chart_table.png"), WIDTH, HEIGHT, picture(), table)


if __name__ == "__main__":
    write(os.path.dirname(os.path.dirname(os.path.abspath(__file__))), palette.table())
