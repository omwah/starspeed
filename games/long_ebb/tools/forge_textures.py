"""Draws the two surfaces of the Orrow's forge at Anvil (tools/anvil_station.py): pictures in place of its colours.

    python3 tools/forge_textures.py .

    textures/forge_iron.png    plates of many sizes, worn, sooted and stained with rust: the foundation and the deck
    textures/forge_works.png   the same iron with slots, ledges, pipes and rows of small lit windows: the works

Both join at their edges, and are not wholly solid, so that the darker and the paler iron under them stay apart. Every
number comes from fixed seeds: the same files each time. Needs numpy and Pillow.
"""
import os
import sys

sys.dont_write_bytecode = True

import numpy as np
from PIL import Image

SIDE = 512
# The iron in full light, the soot on it, the rust, and a lit window; and how solid the picture is.
WARM = np.array([92, 85, 79], float)
SOOT = np.array([24, 21, 20], float)
RUST = np.array([124, 70, 36], float)
LIT = np.array([255, 190, 96], float)
SOLID = 0.8


def noise(rng, down, across):
    """Smooth noise from -1 to 1 that joins at its edges."""
    corner = rng.uniform(-1, 1, (down, across))
    v, u = np.meshgrid(np.arange(SIDE) * down / SIDE, np.arange(SIDE) * across / SIDE, indexing="ij")
    y, x = v.astype(int), u.astype(int)
    b, a = v - y, u - x
    b, a = b * b * (3 - 2 * b), a * a * (3 - 2 * a)
    y1, x1 = (y + 1) % down, (x + 1) % across
    return ((corner[y, x] * (1 - a) + corner[y, x1] * a) * (1 - b) + (corner[y1, x] * (1 - a) + corner[y1, x1] * a) * b)


def clouds(rng, cells):
    return sum(noise(rng, cells * 2 ** k, cells * 2 ** k) / 2 ** k for k in range(5)) / 1.6


def plates(rng, least):
    """Rectangles that fill the square, by cutting it again and again: (left, top, right, bottom) each."""
    done, left = [], [(0, 0, SIDE, SIDE)]
    while left:
        x0, y0, x1, y1 = left.pop()
        w, h = x1 - x0, y1 - y0
        if max(w, h) < 2 * least or (max(w, h) < 5 * least and rng.random() < 0.22):
            done.append((x0, y0, x1, y1))
            continue
        cut = rng.uniform(0.3, 0.7)
        if w * rng.uniform(0.7, 1.3) > h:
            x = x0 + 4 * int(w * cut / 4)
            left += [(x0, y0, x, y1), (x, y0, x1, y1)]
        else:
            y = y0 + 4 * int(h * cut / 4)
            left += [(x0, y0, x1, y), (x0, y, x1, y1)]
    return done


def iron(rng, least):
    """The plated wall: how bright it is, and how much of it is rust."""
    tone, rust = np.zeros((SIDE, SIDE)), np.zeros((SIDE, SIDE))
    cells = plates(rng, least)
    for x0, y0, x1, y1 in cells:
        tone[y0:y1, x0:x1] = rng.normal(0, 0.10)
        if rng.random() < 0.12 and (x1 - x0) * (y1 - y0) < 3 * least * least:
            rust[y0:y1, x0:x1] = rng.uniform(0.2, 0.55)
    for x0, y0, x1, y1 in cells:
        # its seam, dark, with a lit edge inside it, and rust that has run from it
        deep = 0.34 if (x1 - x0) * (y1 - y0) > (3 * least) ** 2 else 0.2
        tone[y0, x0:x1] -= deep
        tone[y0:y1, x0] -= deep
        tone[(y0 + 1) % SIDE, x0 + 1:x1] += 0.10
        tone[y0 + 1:y1, (x0 + 1) % SIDE] += 0.07
        if rng.random() < 0.4:
            rust[y0, x0:x1] += 0.5
        if rng.random() < 0.3:
            rust[y0:y1, x0] += 0.5
        for _ in range(rng.integers(0, 4)):
            x, long = int(rng.integers(x0, x1)), int(rng.uniform(0.2, 0.9) * (y1 - y0))
            fall = np.linspace(1, 0, max(long, 1))
            rust[y0:y0 + long, x] += 0.45 * fall[:y1 - y0]
            tone[y0:y0 + long, min(x + 1, SIDE - 1)] -= 0.12 * fall[:y1 - y0]
    grime = clouds(rng, 4)
    tone += 0.22 * grime + 0.10 * noise(rng, 6, 96) + 0.04 * rng.normal(size=(SIDE, SIDE))
    rust += 0.35 * np.clip(clouds(rng, 5) - 0.2, 0, 1)
    return tone, rust, grime, cells


def painted(tone, rust, grime):
    soot = np.clip(0.30 + 0.45 * grime, 0, 0.85)[..., None]
    base = WARM * (1 - soot) + SOOT * soot
    rust = np.clip(rust, 0, 0.75)[..., None]
    return (base * (1 - rust) + RUST * rust) * np.clip(1.12 + tone, 0.15, 1.7)[..., None]


def works(rng, picture, cells):
    """Slots, ledges, pipes and windows, plate by plate."""
    for x0, y0, x1, y1 in cells:
        w, h = x1 - x0, y1 - y0
        what = rng.random()
        if w < 14 or h < 14:
            continue
        if what < 0.14:                                       # a row of slots, a few with light in them
            y = int(rng.integers(y0 + 4, y1 - 6))
            for x in range(x0 + 4, x1 - 5, 7):
                picture[y:y + 4, x:x + 4] = SOOT * 1.3
                if rng.random() < 0.3:
                    picture[y + 1:y + 3, x + 1:x + 4] = LIT * rng.uniform(0.55, 1.0)
        elif what < 0.20:                                     # a dark recess with a lit foot
            a, b = x0 + int(w * rng.uniform(0.1, 0.3)), x1 - int(w * rng.uniform(0.1, 0.3))
            c, d = y0 + int(h * 0.25), y1 - int(h * 0.2)
            picture[c:d, a:b] = SOOT * 1.3
            picture[c, a:b] = WARM * 1.25
            if rng.random() < 0.5:
                picture[d - 3:d - 1, a + 2:b - 2:3] = LIT * 0.8
        elif what < 0.36:                                     # pipes along the wall
            for k in range(int(rng.integers(1, 4))):
                y = min(y0 + 4 + 6 * k, y1 - 3)
                picture[y, x0:x1] = WARM * 1.2
                picture[y + 1, x0:x1] = WARM * 0.8
                picture[y + 2, x0:x1] = SOOT * 0.7
        elif what < 0.60:                                     # windows here and there
            for _ in range(int(rng.integers(1, 5))):
                x, y = int(rng.integers(x0 + 2, x1 - 5)), int(rng.integers(y0 + 2, y1 - 5))
                for k in range(int(rng.integers(1, 5))):      # (one, or a few in a row)
                    if x + 5 * k + 3 < x1:
                        picture[y:y + 3, x + 5 * k:x + 5 * k + 3] = LIT * rng.uniform(0.6, 1.0)
        elif what < 0.68:                                     # a vent: upright ribs
            picture[y0 + 4:y1 - 4, x0 + 4:x1 - 4] = SOOT * 1.4
            picture[y0 + 4:y1 - 4, x0 + 4:x1 - 4:4] = WARM * 0.9


def save(game, name, picture):
    out = np.zeros((SIDE, SIDE, 4), np.uint8)
    out[..., :3] = np.clip(np.round(picture), 0, 255)
    out[..., 3] = round(255 * SOLID)
    Image.fromarray(out).save(os.path.join(game, "textures", name + ".png"), optimize=True)


def main():
    game = sys.argv[1]
    rng = np.random.default_rng(1911)
    tone, rust, grime, _ = iron(rng, 26)
    save(game, "forge_iron", painted(tone, rust, grime))
    rng = np.random.default_rng(1919)
    tone, rust, grime, cells = iron(rng, 18)
    picture = painted(tone, rust, grime)
    works(rng, picture, cells)
    save(game, "forge_works", picture)


if __name__ == "__main__":
    main()
