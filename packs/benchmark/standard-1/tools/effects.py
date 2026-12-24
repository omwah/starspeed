"""The sprites of blows and blasts, drawn in the palette's entries: fire, shields struck, plates that turn, embers.

Each is drawn at four times the size of The Long Ebb's, so that it holds up in a picture of 3840 x 2160. Entry 0 lets
what is behind show; an edge is thinned out a pixel at a time. Fixed seeds; standard library only.
"""

import math
import os

import png
import rays
from cockpit import write_json
from heavens import Noise

GLOW, ICE, SIGNAL, STEEL = (66, 95), (194, 207), (162, 175), (18, 31)
WIDE, TALL = 2048, 1472


def _grain(x, y):
    """A number from 0 to 1 for each pixel, even over any small part."""
    return (52.9829189 * ((0.06711056 * x + 0.00583715 * y) % 1.0)) % 1.0


def _pick(run, heat):
    return run[0] + max(0, min(run[1] - run[0], int(heat * (run[1] - run[0]) + 0.5)))


_noise = Noise(77)


def _cloud(x, y, z):
    return _noise.at(x, y, z) + 0.5 * _noise.at(2.1 * x, 2.1 * y, 2 * z + 9) + 0.25 * _noise.at(4.3 * x, 4.3 * y, 3 * z)


def _fire(x, y, t, seed, points):
    """A burst: a star of light, then fire that swells, breaks up and goes dark. x and y are from -1 to 1."""
    r, a = math.hypot(x, y), math.atan2(y, x)
    n = _cloud(x * 2.4 + seed, y * 2.4, t * 1.6 + seed)
    size = 0.30 + 0.52 * t ** 0.5
    body = (1 - r / size) * (1.9 - 1.2 * t) + n * (0.55 + 0.9 * t) - 1.15 * t * t + 0.12
    star = 0.0
    if t < 0.45:
        k = 1 - t / 0.45
        ray = abs(math.sin(a * points / 2 + seed))
        star = k * (1.25 * max(0.0, 1 - r / 0.55) + 1.1 * max(0.0, 1 - r / 0.97) * math.exp(-ray * (3 + 16 * r)))
    heat = max(body * (1 - 0.45 * t), star)
    # Sparks that fly out ahead of it.
    for i in range(points * 2):
        b = i * 2.39996 + seed + 0.9 * math.sin(i * 5.1)
        far = (0.30 + 0.66 * ((math.sin(i * 78.233 + seed) * 4375.85) % 1)) * min(1.0, 0.25 + 1.1 * t)
        along = x * math.cos(b) + y * math.sin(b)
        off = abs(-x * math.sin(b) + y * math.cos(b))
        if 0 < far - along < 0.10 * (1.1 - t) and off < 0.011:
            heat = max(heat, 1.0 - 0.75 * t)
    return heat


def _shield(x, y, t, seed):
    """A ring that runs out over a shield, with its cells lit behind it."""
    r = math.hypot(x, y)
    if r > 0.985:
        return 0.0
    front = 0.12 + 0.84 * t ** 0.62
    ring = math.exp(-((r - front) / (0.030 + 0.03 * (1 - t))) ** 2) * (1.15 - 0.55 * t)
    u, v = x * 7.0, y * 7.0                              # Cells of six sides.
    q, s = u * 0.57735 * 2, v + u * 0.57735
    c = min(abs((k + 0.5) % 1 - 0.5) for k in (q, s, q - s))
    lines = max(0.0, 1 - c * 9) * max(0.0, 1 - abs(r - front * 0.75) * 3.0) * (0.85 - 0.6 * t) if r < front else 0.0
    core = max(0.0, 1 - r / 0.28) * max(0.0, 1 - 2.2 * t) * 1.4
    return max(ring, lines, core)


def _glance(x, y, t, seed):
    a = 0.7 + 0.25 * math.sin(seed)
    along, off = x * math.cos(a) - y * math.sin(a), abs(x * math.sin(a) + y * math.cos(a))
    r = math.hypot(x, y)
    star = max(0.0, 1 - r / 0.5) * max(0.0, 1 - 2.5 * t) * 1.5
    head = 0.95 * min(1.0, 0.2 + t)
    streak = 0.0
    if 0 < head - along < 0.6 and off < 0.035 * (1.1 - t):
        streak = (1 - (head - along) / 0.6) * (1.1 - t)
    return max(star, streak)


def _plate(shape, turn):
    """A plate that turns about two axes: its corners in the picture and how much light it takes."""
    a = 2 * math.pi * turn
    ca, sa = math.cos(a), math.sin(a)
    tilt = 0.6
    ct, st = math.cos(tilt), math.sin(tilt)
    points = []
    for x, y in shape:
        px, py, pz = x * ca, y, -x * sa
        points.append((px * ct - py * st, px * st + py * ct))
        del pz
    n = (sa * ct, sa * st, ca)
    lit = abs(n[0] * -0.5 + n[1] * -0.55 + n[2] * 0.67)
    return points, 0.18 + 0.82 * lit


def _inside(points, x, y):
    """How far a place is inside a polygon (below 0: outside)."""
    found, sign = 1e9, 0
    area = sum(points[i - 1][0] * p[1] - p[0] * points[i - 1][1] for i, p in enumerate(points))
    sign = 1 if area > 0 else -1
    for i, b in enumerate(points):
        a = points[i - 1]
        ex, ey = b[0] - a[0], b[1] - a[1]
        long = math.hypot(ex, ey) or 1e-9
        found = min(found, sign * (ex * (y - a[1]) - ey * (x - a[0])) / long)
    return found


PLATES = {
    "burst.plate.a": [(-0.8, -0.3), (-0.3, -0.7), (0.5, -0.62), (0.86, -0.05), (0.42, 0.66), (-0.52, 0.58)],
    "burst.plate.b": [(-0.75, 0.55), (0.05, -0.8), (0.8, 0.5), (0.2, 0.68)],
    "burst.plate.c": [(-0.86, -0.42), (0.2, -0.6), (0.84, -0.2), (0.7, 0.46), (-0.4, 0.5)],
    "burst.spar": [(-0.95, -0.12), (0.95, -0.12), (0.9, 0.12), (-0.9, 0.12)],
}


def strips():
    """Each strip: its name, its frames, where it begins, the size of a frame, and what draws a place of it."""
    rows = []

    def heat(run, fn, *more, under=0.0):
        def entry(frame, count, x, y, px, py):
            h = fn(x, y, frame / count, *more)
            # The engine lays a plain disc under a blow, that shrinks away: the sprite covers it, with a
            # glow that fades to its rim, or (below 0) with a bubble that is bright at its rim.
            whole = 1.02 - frame / count
            r = math.hypot(x, y) / whole
            if under and r < 1:
                dim = under * (1 - r) ** 1.4 if under > 0 else -under * r ** 4
                if h < dim + 0.05:
                    return _pick(run, dim)
            return _pick(run, min(1.0, h)) if h > 0.02 and min(1.0, h * 3.2 + 0.05) > _grain(px, py) else 0
        return entry
    rows.append(("taken.spark", 8, 0, 0, 128, heat(GLOW, _fire, 1.3, 7, under=0.8)))
    rows.append(("dealt.spark", 8, 1024, 0, 128, heat(GLOW, _fire, 4.1, 6, under=0.8)))
    rows.append(("taken.vent", 8, 0, 128, 128, heat((74, 90), _fire, 8.6, 5)))
    rows.append(("dealt.glance", 8, 1024, 128, 128, heat((8, 16), _glance, 2.0, under=0.8)))
    rows.append(("taken.shield", 8, 0, 256, 256, heat(SIGNAL, _shield, 1.0, under=-0.8)))
    rows.append(("dealt.shield", 8, 0, 512, 256, heat(ICE, _shield, 2.0, under=-0.8)))
    rows.append(("taken.breach", 8, 0, 768, 256, heat(GLOW, _fire, 11.7, 9, under=0.8)))
    rows.append(("dealt.breach", 8, 0, 1024, 256, heat(GLOW, _fire, 17.2, 11)))
    for i, name in enumerate(PLATES):
        def entry(frame, count, x, y, px, py, shape=PLATES[name]):
            points, lit = _plate(shape, (frame + 0.4) / count)
            deep = _inside(points, x, y)
            if deep < 0:
                return 0
            edge = 0.25 if deep < 0.07 and y < 0.1 else 0.0
            seam = -0.16 if abs(x * 0.8 + y * 0.6) < 0.035 else 0.0
            return _pick(STEEL, min(1.0, max(0.0, lit * 0.85 + edge + seam)))
        rows.append((name, 16, (i % 2) * 1024, 1280 + (i // 2) * 64, 64, entry))
    rows.append(("burst.ember", 16, 0, 1408, 64, heat(GLOW, lambda x, y, t: (1 - math.hypot(x, y) / (0.8 - 0.35 * t))
                                                      * (1.5 - 1.1 * t) + 0.3 * _cloud(x * 2, y * 2, t * 3))))
    return rows


def make(palette, out):
    rows = strips()

    def line(y):
        row = bytearray(WIDE)
        for _, count, left, top, size, entry in rows:
            if top <= y < top + size:
                v = 2 * (y - top + 0.5) / size - 1
                for frame in range(count):
                    at = left + frame * size
                    for i in range(1, size - 1):
                        row[at + i] = entry(frame, count, 2 * (i + 0.5) / size - 1, v, at + i, y)
        return bytes(row)
    picture = rays.share(line, TALL, 16)
    png.write(os.path.join(out, "pictures/hit_effects.png"), picture, palette, True)
    cuts = {}
    for name, count, left, top, size, _ in rows:
        for i in range(count):
            cuts["%s.%d" % (name, i)] = [left + i * size, top, size, size]
    write_json(os.path.join(out, "pictures/hit_effects.cuts.json"),
               {"about": "The sprites of a blow and of a blast (tools/effects.py): [x, y, width, height] in the sheet's own"
                " pixels, a strip's frames in order, the middle of each where the blow is; entry 0 is clear.",
                "sheet": "hit_effects", "size": [WIDE, TALL], "cuts": cuts,
                "strips": {name: {"frames": ["%s.%d" % (name, i) for i in range(count)], "frame": [size, size],
                                  "centre": [size // 2, size // 2], "loops": name in PLATES or name == "taken.vent"}
                           for name, count, _, _, size, _ in rows}})
