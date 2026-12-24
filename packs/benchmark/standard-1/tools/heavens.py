"""The sky and the world behind the set's scenes: a ball seen from inside, with clouds of dust and stars on it, and
the lit side of a world of sea, land, cloud and ice. Fixed seed; standard library only."""

import math
import random

from light import tone
from mesh import add, cross, dot, frame, mul, normal, sub, unit


class Noise:
    """Smooth noise in three dimensions, from -1 to 1, and its sum over octaves."""

    def __init__(self, seed):
        rng = random.Random(seed)
        self.p = list(range(256))
        rng.shuffle(self.p)
        self.p += self.p
        self.g = [unit((rng.gauss(0, 1), rng.gauss(0, 1), rng.gauss(0, 1))) for _ in range(256)]

    def at(self, x, y, z):
        i, j, k = math.floor(x), math.floor(y), math.floor(z)
        fx, fy, fz = x - i, y - j, z - k
        i, j, k = i & 255, j & 255, k & 255
        u, v, w = (t * t * t * (t * (t * 6 - 15) + 10) for t in (fx, fy, fz))
        p, g = self.p, self.g
        total = 0.0
        for a in (0, 1):
            wa = u if a else 1 - u
            for b in (0, 1):
                wb = v if b else 1 - v
                for c in (0, 1):
                    q = g[p[p[p[i + a] + j + b] + k + c]]
                    total += wa * wb * (w if c else 1 - w) * (q[0] * (fx - a) + q[1] * (fy - b) + q[2] * (fz - c))
        return total * 1.5

    def sum(self, p, octaves, scale, ridge=False):
        total, size, most = 0.0, 1.0, 0.0
        for _ in range(octaves):
            n = self.at(p[0] * scale, p[1] * scale, p[2] * scale)
            total += size * ((1 - 2 * abs(n)) if ridge else n)
            most += size
            size *= 0.5
            scale *= 2.03
        return total / most


def globe(n, keep=lambda p: True):
    """The triangles of a unit ball, each of an icosahedron's faces cut n ways, where `keep` says so."""
    g = (1 + math.sqrt(5)) / 2
    p = [unit(q) for q in ((-1, g, 0), (1, g, 0), (-1, -g, 0), (1, -g, 0), (0, -1, g), (0, 1, g), (0, -1, -g),
                           (0, 1, -g), (g, 0, -1), (g, 0, 1), (-g, 0, -1), (-g, 0, 1))]
    out = []
    for a, b, c in ((0, 11, 5), (0, 5, 1), (0, 1, 7), (0, 7, 10), (0, 10, 11), (1, 5, 9), (5, 11, 4), (11, 10, 2),
                    (10, 7, 6), (7, 1, 8), (3, 9, 4), (3, 4, 2), (3, 2, 6), (3, 6, 8), (3, 8, 9), (4, 9, 5), (2, 4, 11),
                    (6, 2, 10), (8, 6, 7), (9, 8, 1)):
        a, b, c = p[a], p[b], p[c]

        def at(i, j):
            k = n - i - j
            return unit(tuple(round((a[m] * k + b[m] * i + c[m] * j) / n, 9) for m in range(3)))
        for i in range(n):
            for j in range(n - i):
                rows = [[at(i, j), at(i + 1, j), at(i, j + 1)]]
                if i + j < n - 1:
                    rows.append([at(i + 1, j), at(i + 1, j + 1), at(i, j + 1)])
                out += [t for t in rows if keep(unit(add(add(t[0], t[1]), t[2])))]
    return out


def _mix(a, b, t):
    return tuple(a[k] + (b[k] - a[k]) * t for k in range(3))


def fewer(faces, materials, most):
    """The same with at most so many colours (each is a part to draw): the least used go to the nearest of the rest."""
    uses = {}
    for _, m in faces:
        uses[m] = uses.get(m, 0) + 1
    kept = sorted(uses, key=lambda m: (-uses[m], m))[:most]
    plain = [m for m in kept if not materials[m].get("lamp")]
    kept = set(kept) | {m for m in uses if materials[m].get("lamp")}

    def middle(m):
        return materials[m]["colours"][len(materials[m]["colours"]) // 2]
    to = {}
    for m in uses:
        c = middle(m)
        to[m] = m if m in kept else min(plain, key=lambda k: (sum((a - b) ** 2 for a, b in zip(middle(k), c)), k))
    return [(t, to[m]) for t, m in faces], {m: materials[m] for m in sorted(kept)}


def sky(seed=5, n=56, stars=2600, bright=(0.94, 0.04, -0.30)):
    """The ball of the sky: rust and teal clouds along a band, thickest at `bright`."""
    noise, warp = Noise(seed), Noise(seed + 1)
    bright = unit(bright)
    pole = unit((0.34, 0.90, 0.12))
    faces, materials = [], {}

    def colour(p):
        q = add(p, mul((warp.sum(p, 3, 1.7), warp.sum(add(p, (5, 0, 0)), 3, 1.7), warp.sum(add(p, (0, 5, 0)), 3, 1.7)),
                       0.55))
        band = math.exp(-(dot(p, pole) / 0.40) ** 2)
        near = max(0.0, 0.25 + 0.75 * dot(p, bright)) ** 2
        cloud = max(0.0, noise.sum(q, 3, 1.35) * 1.35 + 0.46) * (0.18 + 0.82 * band) * (0.35 + 1.0 * near)
        lane = max(0.0, noise.sum(add(q, (9, 2, 1)), 3, 1.7, True) - 0.25) * band
        warm = max(0.0, min(1.0, noise.sum(add(q, (1, 7, 3)), 2, 1.1) * 2.6 + 0.10 + 0.25 * near))
        c = _mix((5, 8, 17), _mix((24, 88, 112), (128, 66, 48), warm), min(1.0, cloud * 1.15))
        c = _mix(c, _mix((70, 150, 160), (226, 150, 92), warm), min(1.0, max(0.0, cloud - 0.45) * 0.95))
        return mul(c, 1 - min(0.72, lane * 1.5))

    for t in globe(n):
        c = colour(unit(add(add(t[0], t[1]), t[2])))
        c = tuple(int(round(v / 2.0) * 2) for v in c)
        name = "sky_%03d_%03d_%03d" % c
        materials[name] = {"colours": [c]}
        faces.append((list(reversed(t)), name))
    faces, materials = fewer(faces, materials, 110)
    rng = random.Random(seed)
    tints = ((255, 250, 240), (190, 208, 240), (255, 214, 168), (120, 136, 170), (84, 92, 120))
    for i, c in enumerate(tints):
        materials["star_%d" % i] = {"colours": [c]}
    for i in range(stars):
        p = unit((rng.gauss(0, 1), rng.gauss(0, 1), rng.gauss(0, 1)))
        if rng.random() > 0.35 + 0.65 * math.exp(-(dot(p, pole) / 0.35) ** 2):
            continue
        u, v = frame(p)
        k = 0 if i < 40 else 1 if i < 160 else 2 if i < 260 else 3 if i < 1200 else 4
        size = (0.00125, 0.0009, 0.0009, 0.0007, 0.0006)[k] * rng.uniform(0.8, 1.25)
        at = mul(p, 0.985)
        corners = [add(at, mul(u, -size)), add(at, mul(v, -size)), add(at, mul(u, size)), add(at, mul(v, size))]
        if dot(normal(corners), p) > 0:
            corners.reverse()
        faces.append((corners, "star_%d" % k))
    return faces, materials


def world(seed=31, n=46, sun=(-0.66, 0.62, -0.42), toward=(-0.70, 0.30, 0.71)):
    """The side of a world that is seen from `toward`, in the light of `sun`; both are in the model's own axes."""
    noise, warp, cloud = Noise(seed), Noise(seed + 1), Noise(seed + 2)
    sun, toward = unit(sun), unit(toward)
    looks = {"deep": (26, 74, 110), "sea": (38, 112, 138), "shoal": (84, 160, 160), "sand": (206, 158, 104),
             "land": (168, 98, 58), "high": (118, 66, 48), "ice": (222, 230, 236), "cloud": (236, 232, 226)}
    faces, materials = [], {}
    for t in globe(n, lambda p: dot(p, toward) > -0.12):
        p = unit(add(add(t[0], t[1]), t[2]))
        q = add(p, mul((warp.sum(p, 3, 2.0), warp.sum(add(p, (3, 0, 0)), 3, 2.0), warp.sum(add(p, (0, 3, 0)), 3, 2.0)),
                       0.35))
        h = noise.sum(q, 6, 1.6) * 1.9
        streak = (p[0] * 1.0, p[1] * 2.6, p[2] * 1.0)
        c = cloud.sum(add(streak, mul((warp.sum(p, 4, 3.1),) * 3, 0.6)), 6, 1.9) * 1.7
        kind = "deep" if h < -0.25 else "sea" if h < 0.08 else "shoal" if h < 0.16 else "sand" if h < 0.25 else \
            "land" if h < 0.62 else "high"
        if abs(p[1]) > 0.86 + 0.1 * noise.sum(p, 3, 6.0):
            kind = "ice"
        if c > 0.36:
            kind = "cloud"
        day = dot(p, sun)
        edge = 1 - max(0.0, dot(p, toward))
        shade = max(0.0, min(1.0, 0.04 + 1.0 * max(0.0, day + 0.08) ** 0.8))
        air = max(0.0, edge - 0.45) ** 1.4 * max(0.0, min(1.0, day + 0.35)) * 1.9
        level = min(11, round(shade * 11))
        haze = min(4, round(air * 4))
        name = "%s_%02d_%d" % (kind, level, haze)
        if name not in materials:
            base = tone(looks[kind], 0.02 + 0.98 * level / 11)
            row = _mix(base, (150, 206, 226), 0.17 * haze)
            materials[name] = {"colours": [[round(v) for v in row]]}
        faces.append((t, name))
    return fewer(faces, materials, 96)
