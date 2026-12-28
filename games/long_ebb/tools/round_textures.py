"""Draws the two round textures (textures/): `ground`, which the worlds wear (craters of three sizes with lit rims,
ridges and broad stains), and `sun_grain`, which the suns wear (cells that boil, dark lanes between them). Each is six
squares one under another, greys about 128, worked out from seeded noise through space, so that it has no seams.

    python3 tools/round_textures.py .

Needs numpy and Pillow. The same files each time. tools/textures.py writes the list they are in.
"""
import os
import sys

import numpy as np
from PIL import Image

SIDE = 512


def ease(t):
    return t * t * t * (t * (6 * t - 15) + 10)


def grey(field, spread):
    for _ in range(4):
        field = field - field.mean()
        field = np.clip(field / field.std() * spread, -120, 120)
    return np.clip(np.round(field - field.mean() + 128), 0, 255).astype(np.uint8)


def ways():
    a = (np.arange(SIDE) + 0.5) / SIDE * 2 - 1
    u, v = np.meshgrid(a, a)
    one = np.ones_like(u)
    squares = [(one, -v, -u), (-one, -v, u), (u, one, v), (u, -one, -v), (u, -v, one), (-u, -v, -one)]
    d = np.concatenate([np.stack(s, axis=-1) for s in squares])
    return d / np.linalg.norm(d, axis=-1, keepdims=True)


def corner(c, i, j, k):
    return ((c[..., 0] + i) * 73856093 ^ (c[..., 1] + j) * 19349663 ^ (c[..., 2] + k) * 83492791) % 4096


def solid(seed, d, size):
    """Smooth noise through space, -1 to 1."""
    table = np.random.default_rng(seed).uniform(-1, 1, 4096)
    p = d * size + 40
    c = np.floor(p).astype(int)
    f = ease(p - c)
    out = 0
    for i in (0, 1):
        for j in (0, 1):
            for k in (0, 1):
                w = np.where(i, f[..., 0], 1 - f[..., 0]) * np.where(j, f[..., 1], 1 - f[..., 1])
                out = out + table[corner(c, i, j, k)] * w * np.where(k, f[..., 2], 1 - f[..., 2])
    return out


def many(seed, d, size, n):
    return sum(solid(seed + i, d, size * 2 ** i) / 2 ** i for i in range(n))


def nearest(seed, d, size):
    """The distance to the nearest of points strewn through space, that to the second, and the nearest's own number."""
    rng = np.random.default_rng(seed)
    table, own = rng.uniform(0, 1, (4096, 3)), rng.uniform(0, 1, 4096)
    p = d * size + 40
    c = np.floor(p).astype(int)
    first = np.full(d.shape[:-1], 9.0)
    second, whose = first.copy(), np.zeros_like(first)
    for i in (-1, 0, 1):
        for j in (-1, 0, 1):
            for k in (-1, 0, 1):
                n = corner(c, i, j, k)
                r = np.linalg.norm(c + (i, j, k) + table[n] - p, axis=-1)
                closer = r < first
                second = np.where(closer, first, np.minimum(second, r))
                whose = np.where(closer, own[n], whose)
                first = np.where(closer, r, first)
    return first, second, whose


def craters(seed, d, size, share):
    """Bowls with a dark floor and a light rim, on `share` of the points."""
    r, other, whose = nearest(seed, d, size)
    wide = 0.16 + 0.24 * (whose / share)
    t = r / wide
    bowl = -1.0 * np.clip((0.95 - t) / 0.25, 0, 1) + 0.9 * np.exp(-((t - 1.08) / 0.14) ** 2) + 0.25 * np.clip((1.9 - t) / 0.8, 0, 1) * (t > 1.08)
    return np.where(whose < share, bowl, 0) * np.clip((other - r) / 0.12, 0, 1)  # (nothing at the edge of its cell)


def ground(d):
    bent = d + 0.10 * np.stack([many(70 + 9 * i, d, 3, 4) for i in range(3)], axis=-1)
    stains = many(91, bent, 2.4, 6)
    ridges = 1 - np.abs(many(131, bent, 5, 4)) * 2.2
    shaken = d + 0.006 * np.stack([many(170 + 9 * i, d, 24, 2) for i in range(3)], axis=-1)
    pits = 1.1 * craters(95, shaken, 5, 0.42) + 0.9 * craters(96, shaken, 11, 0.5) + 0.6 * craters(97, shaken, 24, 0.5)
    return 1.15 * stains + 0.45 * np.clip(ridges, -0.4, 1) + 0.75 * pits


def sun(d):
    """Cells that boil: bright middles, dark lanes between them, over larger storms."""
    bent = d + 0.05 * np.stack([many(170 + 9 * i, d, 5, 3) for i in range(3)], axis=-1)
    a, b, one = nearest(81, bent, 9)
    lanes = ease(np.clip((b - a) / 0.55, 0, 1))
    c, e, _ = nearest(83, bent, 24)
    small = ease(np.clip((e - c) / 0.7, 0, 1))
    storms = many(101, bent, 2.2, 4)
    return 1.1 * lanes + 0.5 * (one - 0.5) + 0.6 * small + 0.45 * storms


def main():
    if len(sys.argv) != 2:
        sys.exit("Give the game's folder: python3 tools/round_textures.py .")
    out = os.path.join(sys.argv[1], "textures")
    os.makedirs(out, exist_ok=True)
    d = ways()
    for name, field in (("ground", ground(d)), ("sun_grain", sun(d))):
        Image.fromarray(grey(field, 52)).save(os.path.join(out, name + ".png"), optimize=True)


main()
