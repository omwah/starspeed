"""The set's own small ships, of 500 triangles each, and The Long Ebb's ships in the set's own light.

Lengths are in metres (24 units of the world to one). +z is the nose, +y up, +x left. Standard library only.
"""

import math
import random

from light import turns
from mesh import add, ball, box, count, cross, dot, loft, mirrored, moved, normal, read, ring_solid, sub, tube, turn_z

LOOKS = {
    "dart": {"skin": (206, 214, 224), "under": (120, 138, 164), "band": (32, 150, 168), "dark": (52, 58, 74),
             "glass": (40, 92, 128), "metal": (134, 136, 146), "burn": (140, 236, 255), "lamp": (150, 240, 255)},
    "talon": {"skin": (196, 96, 46), "under": (120, 60, 44), "band": (238, 206, 150), "dark": (50, 42, 50),
              "glass": (120, 30, 34), "metal": (120, 112, 116), "burn": (255, 190, 96), "lamp": (255, 132, 82)},
}
GLOWING = ("burn", "lamp")


def materials(look):
    out = {}
    for name, rgb in LOOKS[look].items():
        out[name] = {"colours": [rgb], "lamp": True} if name in GLOWING else {"colours": turns(rgb)}
    return out


def _oval(w, h, y=0.0, sides=10, flat=1.0):
    """A ring of a body: `flat` below 1 squares its shoulders."""
    out = []
    for i in range(sides):
        a = 2 * math.pi * (i + 0.5) / sides
        c, s = math.cos(a), math.sin(a)
        out.append((w * math.copysign(abs(c) ** flat, c), y + h * math.copysign(abs(s) ** flat, s)))
    return out


def _wing(root, tip, thick_root, thick_tip, material):
    """A wing from two chords, each (x, y, z of the front, z of the back)."""
    rings = []
    for (x, y, front, back), t in ((root, thick_root), (tip, thick_tip)):
        middle = front + (back - front) * 0.35
        rings.append([(x, y, front), (x, y + t, middle), (x, y + t * 0.2, back), (x, y - t * 0.2, back),
                      (x, y - t, middle)])
    return _outward(ring_solid(rings, material, (False, True)))


def dart():
    """A courier's escort: a long nose, swept wings with a coloured band, two engines and two fins."""
    f = []
    f += loft([(-5.4, _oval(0.85, 0.62, 0.1, 8, 0.7)), (-3.0, _oval(1.25, 0.95, 0.1, 8, 0.7)),
               (0.5, _oval(1.15, 0.92, 0.05, 8, 0.75)), (4.0, _oval(0.72, 0.55, -0.1, 8, 0.85)),
               (7.6, _oval(0.16, 0.13, -0.25, 8))], "skin")
    f = [(p, "under" if normal(p)[1] < -0.45 else m) for p, m in f]
    f += loft([(-0.6, _oval(0.32, 0.15, 0.95, 6)), (0.6, _oval(0.56, 0.44, 0.92, 6)), (2.0, _oval(0.5, 0.38, 0.72, 6)),
               (3.6, _oval(0.14, 0.08, 0.48, 6))], "glass")
    side = _wing((1.0, 0.0, 1.8, -4.2), (3.6, -0.18, -1.2, -4.3), 0.24, 0.13, "skin")
    side += _wing((3.6, -0.18, -1.2, -4.3), (4.5, -0.24, -2.3, -4.4), 0.135, 0.09, "band")
    side += _wing((4.5, -0.24, -2.3, -4.4), (5.6, -0.32, -3.5, -4.5), 0.09, 0.04, "skin")
    # The engine: an intake, a barrel, and a nozzle with the burn in it.
    eng = [(-5.9, 0.50), (-5.0, 0.66), (-1.6, 0.68), (0.4, 0.52)]
    ring = [[(1.55 + r * math.cos(2 * math.pi * i / 8), 0.3 + r * math.sin(2 * math.pi * i / 8), z)
             for i in range(8)] for z, r in eng]
    side += ring_solid(ring[:2], "metal", (False, False)) + ring_solid(ring[1:], "under", (False, False))
    side += ring_solid([ring[-1], [(1.55 + 0.4 * (p[0] - 1.55) / 0.52, 0.3 + 0.4 * (p[1] - 0.3) / 0.52, 0.1)
                                   for p in ring[-1]]], "dark", (False, True))
    side += ring_solid([[(1.55 + 0.40 * math.cos(2 * math.pi * i / 8), 0.3 + 0.40 * math.sin(2 * math.pi * i / 8),
                          -5.6) for i in range(8)], ring[0]], "dark", (True, False))
    side = [(p, "burn" if m == "dark" and len(p) == 8 and normal(p)[2] < -0.9 else m) for p, m in side]
    a = [(1.55, 0.85, -2.6), (1.68, 0.85, -3.9), (1.55, 0.85, -5.2), (1.42, 0.85, -3.9)]
    b = [(2.15, 2.5, -4.7), (2.2, 2.5, -5.2), (2.15, 2.5, -5.7), (2.1, 2.5, -5.2)]
    side += _outward(ring_solid([a, b], "band", (False, True)))   # The fin.
    side += tube((2.6, -0.32, -1.6), (2.6, -0.32, 2.4), 0.11, "metal", 6)
    side += tube((5.6, -0.32, -4.5), (5.6, -0.32, -3.4), 0.09, "lamp", 5)
    f += side + mirrored(side)
    return _to(f, 500, 11, (0.75, 0.9, -4.6, -1.0), "under")


def talon():
    """A raider: a broad blade of a hull, wings swept forward, one great engine and a spine."""
    f = []
    f += loft([(-4.6, _oval(1.5, 0.5, 0, 8, 0.7)), (-2.0, _oval(2.2, 0.8, 0, 8, 0.7)), (1.6, _oval(1.4, 0.7, 0, 8, 0.8)),
               (5.0, _oval(0.75, 0.34, -0.12, 8)), (6.4, _oval(0.2, 0.1, -0.2, 8))], "skin")
    f = [(p, "under" if normal(p)[1] < -0.45 else m) for p, m in f]
    f += loft([(0.4, _oval(0.5, 0.12, 0.72, 6)), (1.5, _oval(0.5, 0.34, 0.62, 6)), (3.4, _oval(0.2, 0.1, 0.36, 6))],
              "glass")
    f += loft([(-5.2, [(-0.18, 0.4), (0.18, 0.4), (0.06, 1.5), (-0.06, 1.5)]),
               (-3.4, [(-0.22, 0.6), (0.22, 0.6), (0.08, 1.75), (-0.08, 1.75)]),
               (0.2, [(-0.16, 0.6), (0.16, 0.6), (0.05, 0.85), (-0.05, 0.85)])], "band")
    ring = [[(r * math.cos(2 * math.pi * i / 10), 0.05 + r * 0.72 * math.sin(2 * math.pi * i / 10), z)
             for i in range(10)] for z, r in ((-6.0, 0.78), (-5.3, 1.12), (-4.2, 1.2))]
    f += ring_solid(ring, "metal", (False, True))
    core = [[(p[0] * 0.8, (p[1] - 0.05) * 0.8 + 0.05, -5.5) for p in ring[0]], ring[0]]
    f += [(p, "burn" if len(p) == 10 else m) for p, m in ring_solid(core, "dark", (True, False))]
    side = _wing((1.6, 0.0, 0.6, -3.6), (4.2, 0.35, 1.8, -1.6), 0.30, 0.16, "skin")
    side += _wing((4.2, 0.35, 1.8, -1.6), (5.4, 0.5, 2.8, 0.2), 0.16, 0.10, "band")
    side += _wing((5.4, 0.5, 2.8, 0.2), (6.3, 0.62, 3.9, 1.9), 0.10, 0.03, "dark")
    side += tube((4.2, 0.35, -1.9), (4.2, 0.35, 3.9), 0.2, "metal", 6)
    side += tube((4.2, 0.35, 3.9), (4.2, 0.35, 4.5), 0.26, "dark", 6)
    side += tube((2.1, -0.1, -5.0), (2.1, -0.1, -2.4), 0.42, "under", 6, 0.3)
    side += tube((2.1, -0.1, -5.25), (2.1, -0.1, -5.0), 0.3, "burn", 6)
    side += tube((6.3, 0.62, 1.9), (6.3, 0.62, 3.0), 0.08, "lamp", 4)
    f += side + mirrored(side)
    return _to(f, 500, 23, (1.3, 0.72, -3.4, -0.4), "under")


def _outward(faces):
    """The faces of a solid whose middle is inside it, each turned to look out."""
    points = [p for row, _ in faces for p in row]
    middle = tuple(sum(p[k] for p in points) / len(points) for k in range(3))
    out = []
    for row, material in faces:
        if dot(normal(row), sub(row[0], middle)) < 0:
            row = list(reversed(row))
        out.append((row, material))
    return out


def _to(faces, target, seed, area, material):
    """Fills the count up to exactly `target` with works on the back: boxes with no floor, then plates."""
    rng = random.Random(seed)
    x, y, z0, z1 = area
    if count(faces) > target:
        raise ValueError("the ship has %d triangles, more than %d" % (count(faces), target))
    while target - count(faces) >= 10:
        w, d, h = rng.uniform(0.08, 0.22), rng.uniform(0.15, 0.5), rng.uniform(0.06, 0.2)
        px, pz = rng.uniform(-x, x), rng.uniform(z0, z1)
        row = box((px - w, y - 0.25, pz - d), (px + w, y + h, pz + d), rng.choice((material, "metal", "dark", "band")))
        faces += [f for f in row if normal(f[0])[1] > -0.9]
    k = 0
    while count(faces) < target:
        n = min(2, target - count(faces))
        pz = z0 + 0.4 * k
        plate = [(-0.1, y + 0.21, pz - 0.1), (-0.1, y + 0.21, pz + 0.1), (0.1, y + 0.21, pz + 0.1),
                 (0.1, y + 0.21, pz - 0.1)]
        faces.append((plate if n == 2 else plate[:3], "band"))
        k += 1
    return faces


def regraded(path, gain=1.45):
    """One of The Long Ebb's ships with each of its colours made a run in the set's own light."""
    faces, found = read(path)
    out = {}
    for name, row in found.items():
        # The file's colours are the ones shown.
        out[name] = {"colours": [row["rgb"]], "lamp": True} if row["glow"] or name in ("tug_burn", "tug_core") else \
            {"colours": turns(row["rgb"], gain=gain)}
    return faces, out


def bolt(rgb, core):
    """A shot: a long thin body of light."""
    f = tube((0, 0, -3.2), (0, 0, -0.4), 0.05, "edge", 8, 0.42) + tube((0, 0, -0.4), (0, 0, 3.2), 0.42, "edge", 8, 0.05)
    f += tube((0, 0, 1.6), (0, 0, 3.6), 0.28, "core", 6, 0.04)
    return f, {"edge": {"colours": [rgb], "lamp": True}, "core": {"colours": [core], "lamp": True}}


def spark(rgb):
    return [(p, "spark") for p, _ in ball(0)], {"spark": {"colours": [rgb], "lamp": True}}
