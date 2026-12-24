"""The ark, from The Long Ebb's own model, with as much detail put on her as a number of triangles allows.

The shape is `games/long_ebb/models/ark.glb`. Its faces are put together to the flat places they are parts of, and on
each place come plates in a pattern that is never quite regular; on the plates come frames about the windows, pipes,
vents, hatches, masts, tiles and rivets. Everything is put in one list, the large things first, and a model of n
triangles is the shape and as much of the list as n leaves room for. So each model of the ladder has all that the one
before it has, and more. Fixed seed; standard library only.
"""

import math
import random

from mesh import add, box, count, cross, dot, frame, mul, normal, read, ring_solid, sub, tube, unit

COLOURS = {
    "hull": (150, 166, 186), "hull_b": (128, 145, 170), "hull_c": (176, 186, 198), "navy": (62, 80, 112),
    "rust": (206, 104, 44), "rust_b": (176, 82, 34), "cream": (222, 204, 172), "iron": (84, 88, 100),
    "soot": (46, 48, 58), "void": (20, 22, 30), "glass": (34, 48, 74), "pipe": (188, 150, 104),
    "lamp": (255, 214, 128), "lamp_warm": (255, 190, 92), "lamp_white": (255, 240, 200),
}
LAMPS = ("lamp", "lamp_warm", "lamp_white")
_NAMES = {
    "e18_19_20_21_22": "navy", "e18_20_21_23_24": "hull_b", "e18_21_23_24_26": "hull", "e19_21_24_26_28": "hull",
    "e1_1_2_2_2": "void", "e1_2_2_3_3": "glass", "e1_2_3_3_4": "soot", "e2_3_3_4_5": "iron", "e2_3_4_5_6": "iron",
    "e34_36_38_40_41": "rust", "e34_37_39_40_42": "rust", "e35_37_39_41_43": "rust_b", "e87": "lamp_warm",
    "e90": "lamp", "e93": "lamp_white",
}
_PLATED = ("hull", "hull_b", "navy", "rust", "rust_b", "iron")
_OTHER = {"hull": ("hull", "hull", "hull_b", "hull_c"), "hull_b": ("hull", "hull_b", "hull_b", "hull_c"),
          "navy": ("navy", "navy", "hull_b"), "rust": ("rust", "rust", "rust_b", "cream"),
          "rust_b": ("rust_b", "rust"), "iron": ("iron", "iron", "soot")}


class Place:
    """A flat place of the ship: its frame (o, u, v, n), its triangles in that frame, and what already lies on it."""

    def __init__(self, material, n, triangles):
        self.material, self.n = material, n
        self.u, self.v = frame(n, (0.0, 0.0, 1.0))
        self.o = triangles[0][0]
        self.flat = [[self.to(p) for p in t] for t in triangles]
        self.box = (min(p[0] for t in self.flat for p in t), min(p[1] for t in self.flat for p in t),
                    max(p[0] for t in self.flat for p in t), max(p[1] for t in self.flat for p in t))
        self.taken = []

    def to(self, p):
        d = sub(p, self.o)
        return (dot(d, self.u), dot(d, self.v))

    def at(self, x, y, h=0.0):
        return tuple(self.o[k] + self.u[k] * x + self.v[k] * y + self.n[k] * h for k in range(3))

    def inside(self, x, y):
        for a, b, c in self.flat:
            s = (b[0] - a[0]) * (y - a[1]) - (b[1] - a[1]) * (x - a[0])
            t = (c[0] - b[0]) * (y - b[1]) - (c[1] - b[1]) * (x - b[0])
            r = (a[0] - c[0]) * (y - c[1]) - (a[1] - c[1]) * (x - c[0])
            if (s >= -1e-9 and t >= -1e-9 and r >= -1e-9) or (s <= 1e-9 and t <= 1e-9 and r <= 1e-9):
                return True
        return False

    def free(self, x0, y0, x1, y1):
        for a0, b0, a1, b1 in self.taken:
            if x0 < a1 and x1 > a0 and y0 < b1 and y1 > b0:
                return False
        for i in range(4):
            for j in range(4):
                if not self.inside(x0 + (x1 - x0) * i / 3, y0 + (y1 - y0) * j / 3):
                    return False
        return True

    def raised(self, x0, y0, x1, y1, h0, h1, slope, material):
        """A plate: four sides that lean in by `slope`, and a top."""
        low = [self.at(x0, y0, h0), self.at(x1, y0, h0), self.at(x1, y1, h0), self.at(x0, y1, h0)]
        s = slope
        high = [self.at(x0 + s, y0 + s, h1), self.at(x1 - s, y0 + s, h1), self.at(x1 - s, y1 - s, h1),
                self.at(x0 + s, y1 - s, h1)]
        return ring_solid([low, high], material, (False, True))

    def bump(self, x, y, h, size, tall, material):
        """A rivet: a low point of four faces."""
        r = [self.at(x - size, y, h), self.at(x, y - size, h), self.at(x + size, y, h), self.at(x, y + size, h)]
        top = self.at(x, y, h + tall)
        return [([r[i], r[(i + 1) % 4], top], material) for i in range(4)]


def source(path):
    """The shape's faces, by the set's own materials, with the four triangles of each window made two."""
    faces, _ = read(path)
    return [(points, _NAMES[name]) for points, name in faces]


def places(faces):
    """The flat places the plates go on, the largest first, with the windows and lamps on each as places taken."""
    groups, small = {}, []
    for points, material in faces:
        n = normal(points)
        d = dot(n, points[0])
        if material in _PLATED:
            groups.setdefault((material, round(n[0], 2), round(n[1], 2), round(n[2], 2), round(d, 4)), []).append(points)
        else:
            small.append((points, n, d))
    out = []
    for key in sorted(groups):
        triangles = groups[key]
        place = Place(key[0], normal(triangles[0]), triangles)
        d = dot(place.n, triangles[0][0])
        for points, n, e in small:
            if dot(n, place.n) > 0.995 and -0.001 < e - d < 0.01:
                row = [place.to(p) for p in points]
                g = 0.0016
                place.taken.append((min(p[0] for p in row) - g, min(p[1] for p in row) - g,
                                    max(p[0] for p in row) + g, max(p[1] for p in row) + g))
        out.append(place)
    return out


def _split(rng, x0, y0, x1, y1, size, out):
    w, h = x1 - x0, y1 - y0
    if w <= size and h <= size * 1.7:
        out.append((x0, y0, x1, y1))
        return
    if w / size > h / (size * 1.7):
        k = x0 + w * rng.uniform(0.38, 0.62)
        _split(rng, x0, y0, k, y1, size, out)
        _split(rng, k, y0, x1, y1, size, out)
    else:
        k = y0 + h * rng.uniform(0.38, 0.62)
        _split(rng, x0, y0, x1, k, size, out)
        _split(rng, x0, k, x1, y1, size, out)


def _plate(rng, place, x0, y0, x1, y1, h, small, out):
    """What is put on one plate (its top at height h), each thing a (rank, faces)."""
    w, t = x1 - x0, y1 - y0
    m = rng.choice(_OTHER[place.material])
    kind = rng.random()
    e = 0.0012
    if w < 0.006 or t < 0.006:
        return
    # Rivets along the edges.
    step = 0.0042
    row = []
    k = max(1, int((w - 2 * e) / step))
    for i in range(k + 1):
        for y in (y0 + e, y1 - e):
            row.append(place.bump(x0 + e + (w - 2 * e) * i / k, y, h, 0.00042, 0.00034, m))
    k = max(1, int((t - 2 * e) / step))
    for i in range(1, k):
        for x in (x0 + e, x1 - e):
            row.append(place.bump(x, y0 + e + (t - 2 * e) * i / k, h, 0.00042, 0.00034, m))
    out.append((3.0 + rng.random(), [f for b in row for f in b]))
    a0, b0, a1, b1 = x0 + 0.0024, y0 + 0.0024, x1 - 0.0024, y1 - 0.0024
    if a1 - a0 < 0.004 or b1 - b0 < 0.004:
        return
    if kind < 0.40:      # Tiles.
        nx = max(1, round((a1 - a0) / small))
        ny = max(1, round((b1 - b0) / (small * 1.5)))
        for j in range(ny):
            line = []
            for i in range(nx):
                if rng.random() < 0.06:
                    continue
                g = small * 0.07
                c = m if rng.random() < 0.9 else rng.choice(_OTHER[place.material])
                line += place.raised(a0 + (a1 - a0) * i / nx + g, b0 + (b1 - b0) * j / ny + g,
                                     a0 + (a1 - a0) * (i + 1) / nx - g, b0 + (b1 - b0) * (j + 1) / ny - g,
                                     h, h + rng.uniform(0.00025, 0.0006), 0.0002, c)
            out.append((2.6 + rng.random() * 1.9, line))
    elif kind < 0.56:    # A vent: a dark recess's rim with slats.
        rim = place.raised(a0, b0, a1, b1, h, h + 0.0006, 0.0006, "soot")
        n = max(3, int((b1 - b0) / 0.0021))
        slats = []
        for j in range(n):
            y = b0 + 0.0009 + (b1 - b0 - 0.0018) * j / n
            slats += place.raised(a0 + 0.0009, y, a1 - 0.0009, y + 0.0012, h + 0.0006, h + 0.0014, 0.0003, m)
        out.append((1.7 + rng.random() * 0.6, rim))
        out.append((2.2 + rng.random() * 0.8, slats))
    elif kind < 0.72:    # Pipes along the plate, on saddles.
        n = max(1, min(5, int((a1 - a0) / 0.0045)))
        for i in range(n):
            x = a0 + (a1 - a0) * (i + 0.5) / n
            r = rng.uniform(0.0006, 0.0011)
            c = rng.choice(("pipe", m, "iron"))
            pipe = tube(place.at(x, b0, h + r * 1.2), place.at(x, b1, h + r * 1.2), r, c, 8)
            saddles = []
            for j in range(max(2, int((b1 - b0) / 0.012))):
                y = b0 + (b1 - b0) * (j + 0.5) / max(2, int((b1 - b0) / 0.012))
                saddles += place.raised(x - r * 1.5, y - 0.0007, x + r * 1.5, y + 0.0007, h, h + r * 2.4, 0.0003, "iron")
            out.append((1.9 + rng.random() * 0.8, pipe))
            out.append((2.6 + rng.random() * 0.8, saddles))
    elif kind < 0.86:    # Boxes of works.
        for _ in range(max(2, int((a1 - a0) * (b1 - b0) / 5.5e-5))):
            bw, bt = rng.uniform(0.0016, 0.0055), rng.uniform(0.0016, 0.0075)
            bw, bt = min(bw, a1 - a0), min(bt, b1 - b0)
            x, y = rng.uniform(a0, a1 - bw), rng.uniform(b0, b1 - bt)
            tall = rng.uniform(0.0007, 0.0026)
            c = rng.choice((m, m, "iron", "soot", "pipe"))
            out.append((2.0 + rng.random() * 1.5, place.raised(x, y, x + bw, y + bt, h, h + tall, 0.0002, c)
                        + place.raised(x + bw * 0.2, y + bt * 0.2, x + bw * 0.8, y + bt * 0.8, h + tall, h + tall + 0.0004,
                                       0.0002, c)))
    else:                # A round hatch with a wheel, and tiles beside it.
        r = min(a1 - a0, b1 - b0) * 0.42
        cx, cy = (a0 + a1) / 2, (b0 + b1) / 2
        rings = [(r, 0.0), (r * 0.94, 0.0009), (r * 0.78, 0.0009), (r * 0.74, 0.0005)]
        solid = ring_solid([[place.at(cx + q * math.cos(2 * math.pi * i / 16), cy + q * math.sin(2 * math.pi * i / 16),
                                      h + z) for i in range(16)] for q, z in rings], m, (False, True))
        out.append((1.8 + rng.random() * 0.5, solid))
        bolts = []
        for i in range(12):
            a = 2 * math.pi * i / 12
            bolts += place.bump(cx + r * 0.86 * math.cos(a), cy + r * 0.86 * math.sin(a), h + 0.0009, 0.0005, 0.0005, "iron")
        out.append((2.6 + rng.random(), bolts))


def _masts(rng, spots):
    """Masts and dishes on the hull's upper places."""
    out = []
    for place, x, y in spots:
        base, n = place.at(x, y, 0.0), place.n
        tall = rng.uniform(0.02, 0.06)
        faces = tube(base, add(base, mul(n, 0.004)), 0.0035, "iron", 8)
        faces += tube(add(base, mul(n, 0.004)), add(base, mul(n, tall)), 0.0010, "cream", 6, 0.0005)
        for k in (0.45, 0.7, 0.88):
            c = add(base, mul(n, tall * k))
            arm = 0.010 * (1.2 - k)
            faces += tube(sub(c, mul(place.v, arm)), add(c, mul(place.v, arm)), 0.0005, "iron", 4)
        out.append((1.2 + rng.random() * 0.5, faces))
        tip = add(base, mul(n, tall))
        out.append((1.3 + rng.random() * 0.5, tube(tip, add(tip, mul(n, 0.0022)), 0.0011, "lamp_white", 6)))
    return out


def details(shape, seed):
    """Everything that can be put on the shape, in the order it is put on: a list of rows of faces."""
    rng = random.Random(seed)
    out = []
    tops = []
    for place in places(shape):
        x0, y0, x1, y1 = place.box
        if (x1 - x0) * (y1 - y0) < 5e-5:
            continue
        cells = []
        _split(rng, x0, y0, x1, y1, 0.030, cells)
        work = [(c, 0) for c in cells]
        while work:
            (a0, b0, a1, b1), deep = work.pop()
            g = 0.00055
            if place.free(a0 + g, b0 + g, a1 - g, b1 - g):
                w, t = a1 - a0, b1 - b0
                if rng.random() < 0.05 and w * t > 2e-4:
                    if place.n[1] > 0.5:
                        tops.append((place, (a0 + a1) / 2, (b0 + b1) / 2))
                    continue
                h = rng.choice((0.0009, 0.0013, 0.0018))
                c = rng.choice(_OTHER[place.material])
                out.append((max(0.0, 1.0 - 500 * w * t) + 0.3 * rng.random(),
                            place.raised(a0 + g, b0 + g, a1 - g, b1 - g, 0.0, h, 0.0005, c)))
                _plate(rng, place, a0 + g + 0.0005, b0 + g + 0.0005, a1 - g - 0.0005, b1 - g - 0.0005, h, 0.0039, out)
            elif deep < 4 and max(a1 - a0, b1 - b0) > 0.007:
                if a1 - a0 > (b1 - b0) * 0.75:
                    k = (a0 + a1) / 2
                    work += [((a0, b0, k, b1), deep + 1), ((k, b0, a1, b1), deep + 1)]
                else:
                    k = (b0 + b1) / 2
                    work += [((a0, b0, a1, k), deep + 1), ((a0, k, a1, b1), deep + 1)]
        # A frame about each window, with a sill.
        seen = set()
        for a0, b0, a1, b1 in place.taken:
            key = (round(a0, 4), round(b0, 4))
            if key in seen or (a1 - a0) > 0.03 or (b1 - b0) > 0.03 or (a1 - a0) < 0.007:
                continue
            seen.add(key)
            f, h = 0.0011, 0.0036
            bars = place.raised(a0, b0, a0 + f, b1, 0, h, 0.0003, "cream")
            bars += place.raised(a1 - f, b0, a1, b1, 0, h, 0.0003, "cream")
            bars += place.raised(a0 + f, b0, a1 - f, b0 + f, 0, h, 0.0003, "cream")
            bars += place.raised(a0 + f, b1 - f, a1 - f, b1, 0, h, 0.0003, "cream")
            out.append((1.05 + rng.random() * 0.9, bars))
    rng.shuffle(tops)
    out += _masts(rng, tops[:26])
    order = sorted(range(len(out)), key=lambda i: (out[i][0], i))
    return [out[i][1] for i in order]


def build(path, target, seed=20261223, made=None):
    """The ark in as near `target` triangles as can be (never more), and all that could still be put on her."""
    shape = source(path)
    if count(shape) > target:   # The plainest ark: some of the dark windows are left out.
        rng = random.Random(seed)
        dark = {}
        for i, (points, material) in enumerate(shape):
            if material == "glass":
                dark.setdefault(i // 2, []).append(i)
        keys = sorted(dark)
        rng.shuffle(keys)
        gone = set()
        for key in keys:
            if count(shape) - len(gone) <= target:
                break
            gone.update(dark[key])
        return [f for i, f in enumerate(shape) if i not in gone]
    faces = list(shape)
    have = count(faces)
    for row in made if made is not None else details(shape, seed):
        n = count(row)
        if have + n <= target:
            faces += row
            have += n
        if have == target:
            break
    return faces
