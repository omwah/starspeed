"""Draws the world of each system of the Shoal: what the cockpit shows as a disc in the window.

    bodies.py <game dir> [name ...] [--sheet <picture.png>]

Writes <game dir>/pictures/bodies/<place>.png for the seven places (or the named ones): 334 x 334,
on the shared palette, clear (entry 0) wherever there is no body, and nothing outside the circle
that touches the picture's four sides (the cockpit draws only that circle);
<game dir>/pictures/bodies/harbour_ark.png, the ark that lies at Harbour's world, a second and
smaller body of that place (166 x 166, by the same rules); and
<game dir>/pictures/bodies/bodies.cuts.json, which says what the pictures are and where their light
comes from. With --sheet it also writes a contact sheet of the pictures as the cockpit's disc
samples them, from its resting size down to a speck, over a dark sky; that sheet is to look at and
is not shipped.

A picture is the place's world alone: the thing the tug has come to (a moon, a world, a comet),
lit from the left, with its night side to the right. Its sun is not in it: the suns are pictures
of their own (suns.py), which the cockpit draws to the left of the world. Every picture's light
comes from exactly the left (LIGHTS: no part of it up or down), so that one rule places every sun.
Harbour has two bodies besides its sun: its world, and the ark, which lies near it (ark.py says
where and how large and ark_mk2.py has her shape; tools/bodies_pair.md has the contract).

Nothing is rendered: every body is worked out point by point from the sums below (spheres, rings
and hollows met by the line of sight, the ark's triangles from ark_mk2.py met the same way, noise from
a whole-number hash with fixed seeds), drawn at three times the size, reduced, and put on the
palette by quantise.py. A soft thing (a corona, a
comet's tail, a ring's thin parts) is not see-through: it is an ordered pattern of drawn and clear
points. The pattern's cells, and the dither's, are two pixels wide, because the cockpit's disc at
rest takes every second pixel of the picture: there they are one pixel wide.
Needs numpy, scipy and Pillow (through quantise.py).
"""
import itertools
import json
import os
import sys

sys.dont_write_bytecode = True

import numpy as np

import ark as A
import ark_mk2 as A2
import quantise as Q

P = Q.pal()
SIZE = 334          # twice the disc's resting width (2 x 83 + 1), so that at rest it takes every second pixel
OVER = 3            # each pixel is the mean of OVER x OVER points
CELL = 2            # the width in pixels of a cell of the two ordered patterns
EDGE = 0.985        # nothing is drawn farther than this from the middle (1 is the picture's side)
PLACES = ("harbour", "margin", "lectern", "anvil", "slag", "shepherd", "lowwater")
# A place's second body, by the place: the name of its picture. Its picture's size is twice its own
# disc's resting width (ark.py: 166, for a disc that rests at a radius of 41).
SECONDS = {"harbour": A.BODY["picture"]}
SIZES = {A.BODY["picture"]: 2 * (2 * A.BODY["rest_radius"] + 1)}
# The ramps each body is drawn in.
RAMPS = {
    "harbour": ("paint", "grey", "glow"),
    "harbour_ark": ("steel", "paint", "grey", "glow"),
    "margin": ("vellid", "dust", "glow"),
    "lectern": ("vellid", "dust", "glow"),
    "anvil": ("grey", "orrow", "glow"),
    "slag": ("orrow", "grey", "glow", "ice"),
    "shepherd": ("ice", "sesh", "signal", "glow", "paint"),
    "lowwater": ("ice", "warden", "steel"),
}
# The seed of each body's noise (a second body's follows the seven places').
SEEDS = {name: 101 + 37 * at for at, name in enumerate(PLACES + tuple(SECONDS.values()))}
# The way from each world to its sun, as the picture is seen: x to the right, y up, z to the eye.
# Every one is from the left with nothing up or down; how far it is turned to the eye is the
# picture's own (it sets how much of the world is in daylight).
LIGHTS = {
    "harbour": (-0.86, 0.0, 0.5),
    "harbour_ark": (-0.86, 0.0, 0.5),
    "margin": (-0.95, 0.0, 0.22),
    "lectern": (-0.95, 0.0, 0.2),
    "anvil": (-0.82, 0.0, 0.5),
    "slag": (-0.9, 0.0, 0.34),
    "shepherd": (-0.9, 0.0, 0.34),
    "lowwater": (-0.85, 0.0, 0.45),
}
# The same for all seven, as the cockpit's picture has it (x to the right, y down): the lit limb is
# the left one.
LIGHT_ON_PICTURE = (-1, 0)
# How the ark lies in her picture: the way her up points (as LIGHTS gives a way) and how far she is
# turned about it from bow-on, as a share of a whole turn (what faces the eye goes to the right).
ARK_VIEW = {"axis": (0.1, 0.96, 0.26), "turned": 0.185}
# How Harbour's world lies in its picture: the way its own axis points (as LIGHTS gives a way). Its
# ground is worked out in its own axes (view_axes), so that its model (bodies3d.py) has the same.
HARBOUR_AXIS = (0.14, 0.95, 0.28)
# The long rift of Harbour's world, in the world's own axes: its middle, the way it runs there, and
# how far it runs each way (as an angle seen from the world's middle); and its two arms: where each
# leaves it (an angle along it), the way it turns off (degrees), and how far it runs.
RIFT = {"middle": (-0.3, -0.12, 1.0), "runs": (1.0, 0.22, 0.0), "reach": 1.0,
        "arms": ((-0.42, 62.0, 0.34), (0.3, -70.0, 0.28))}

F = np.float32


def set_grid(size):
    """Sets the points a picture `size` pixels square is worked out at (OVER x OVER to a pixel)."""
    global N, PX, X, Y, RR
    N = size * OVER
    PX = 2.0 / N
    axis = (np.arange(N, dtype=np.float32) + 0.5) / N * 2 - 1
    X, Y = np.meshgrid(axis, -axis)     # x to the right, y up, the eye far off along +z
    RR = np.sqrt(X * X + Y * Y)


set_grid(SIZE)


# ---------------------------------------------------------------------------------------------
# Noise: a hash of whole numbers, so that it is the same wherever it is run
# ---------------------------------------------------------------------------------------------
def _hash(ix, iy, iz, seed):
    h = (ix * np.uint32(0x8DA6B343)) ^ (iy * np.uint32(0xD8163841)) ^ (iz * np.uint32(0xCB1AB31F))
    h = h ^ np.uint32((seed * 0x9E3779B1) & 0xFFFFFFFF)
    h = h ^ (h >> np.uint32(15))
    h = h * np.uint32(0x2C1B3C6D)
    h = h ^ (h >> np.uint32(12))
    h = h * np.uint32(0x297A2D39)
    h = h ^ (h >> np.uint32(15))
    return h.astype(np.float32) * F(1.0 / 4294967296.0)


def _whole(p):
    f = np.floor(p)
    return f, f.astype(np.int64).astype(np.uint32)


def noise(p, seed):
    """Value noise, 0 to 1, of points (... x 3)."""
    p = np.asarray(p, dtype=np.float32)
    f, i = _whole(p)
    t = p - f
    t = t * t * (3 - 2 * t)
    out = np.zeros(p.shape[:-1], dtype=np.float32)
    for dx, dy, dz in itertools.product((0, 1), repeat=3):
        w = (t[..., 0] if dx else 1 - t[..., 0]) * (t[..., 1] if dy else 1 - t[..., 1]) * \
            (t[..., 2] if dz else 1 - t[..., 2])
        out += w * _hash(i[..., 0] + np.uint32(dx), i[..., 1] + np.uint32(dy), i[..., 2] + np.uint32(dz), seed)
    return out


def fbm(p, seed, octaves=5, gain=0.5, step=2.03):
    """Noise of several sizes laid over each other, 0 to 1."""
    p = np.asarray(p, dtype=np.float32)
    out, weight, total = 0.0, 1.0, 0.0
    for k in range(octaves):
        out = out + weight * noise(p * F(step ** k) + F(7.3 * k), seed + 13 * k)
        total += weight
        weight *= gain
    return out / F(total)


def cells(p, seed):
    """Scattered points, one to a unit cell: the distances to the nearest and the next nearest,
    and a number 0 to 1 of the nearest's own."""
    p = np.asarray(p, dtype=np.float32)
    f, i = _whole(p)
    fr = p - f
    big = np.full(p.shape[:-1], 9.0, dtype=np.float32)
    f1, f2, own = big.copy(), big.copy(), np.zeros(p.shape[:-1], dtype=np.float32)
    for ox, oy, oz in itertools.product((-1, 0, 1), repeat=3):
        cx, cy, cz = i[..., 0] + np.uint32(ox & 0xFFFFFFFF), i[..., 1] + np.uint32(oy & 0xFFFFFFFF), \
            i[..., 2] + np.uint32(oz & 0xFFFFFFFF)
        dx = ox + _hash(cx, cy, cz, seed) - fr[..., 0]
        dy = oy + _hash(cx, cy, cz, seed + 1) - fr[..., 1]
        dz = oz + _hash(cx, cy, cz, seed + 2) - fr[..., 2]
        d = np.sqrt(dx * dx + dy * dy + dz * dz)
        nearer = d < f1
        f2 = np.where(nearer, f1, np.minimum(f2, d))
        own = np.where(nearer, _hash(cx, cy, cz, seed + 3), own)
        f1 = np.where(nearer, d, f1)
    return f1, f2, own


def round_noise(angle, seed, scale, octaves=4, at=0.0):
    """Noise round a circle (it joins up), 0 to 1."""
    return fbm(np.stack([np.cos(angle) * scale, np.sin(angle) * scale, np.full_like(angle, at)], -1), seed, octaves)


def numbers(seed, count):
    """`count` rows of four numbers 0 to 1, the same every time."""
    k = np.arange(count, dtype=np.uint32)
    return np.stack([_hash(k, np.full(count, j, dtype=np.uint32), np.zeros(count, dtype=np.uint32), seed)
                     for j in range(4)], -1)


# ---------------------------------------------------------------------------------------------
# Colour and light
# ---------------------------------------------------------------------------------------------
def ramp(name, t):
    """The colour a ramp of the palette has at `t` (0 its darkest, 1 its lightest), as 0 to 1."""
    first, count = P["ramps"][name]
    table = np.array(P["colours"][first:first + count], dtype=np.float32) / 255.0
    at = np.clip(np.asarray(t, dtype=np.float32), 0, 1) * (count - 1)
    lo = np.clip(np.floor(at).astype(np.int32), 0, count - 2)
    k = (at - lo)[..., None]
    return table[lo] * (1 - k) + table[lo + 1] * k


def mix(a, b, k):
    k = np.clip(k, 0, 1)
    if np.ndim(k) and np.ndim(a) > np.ndim(k) or np.ndim(b) > np.ndim(k):
        k = np.asarray(k)[..., None]
    return a * (1 - k) + b * k


def smooth(lo, hi, v):
    t = np.clip((v - lo) / (hi - lo), 0, 1)
    return t * t * (3 - 2 * t)


def unit(v):
    v = np.asarray(v, dtype=np.float32)
    return v / np.sqrt((v * v).sum(-1, keepdims=True))


def dot(a, b):
    return (a * np.asarray(b, dtype=np.float32)).sum(-1)


def turned(n, about_x=0.0, about_z=0.0):
    """Directions turned about the x axis and then about the z axis (in degrees)."""
    a, b = np.radians(about_x), np.radians(about_z)
    x, y, z = n[..., 0], n[..., 1], n[..., 2]
    y, z = y * np.cos(a) - z * np.sin(a), y * np.sin(a) + z * np.cos(a)
    x, y = x * np.cos(b) - y * np.sin(b), x * np.sin(b) + y * np.cos(b)
    return np.stack([x, y, z], -1).astype(np.float32)


def daylight(n, light, soft=0.12):
    """How lit a point of a world is, 0 to 1: dark past the terminator, which is a little soft."""
    d = dot(n, light)
    return smooth(-soft, soft * 2.5, d) * (0.3 + 0.7 * np.clip(d, 0, 1) ** 0.8)


class Canvas:
    """What is drawn so far: colour (held times its cover) and cover, back to front."""

    def __init__(self):
        self.c = np.zeros((N, N, 3), dtype=np.float32)
        self.a = np.zeros((N, N), dtype=np.float32)

    def over(self, rgb, cover):
        a = np.clip(cover, 0, 1).astype(np.float32)[..., None]
        self.c = self.c * (1 - a) + np.asarray(rgb, dtype=np.float32) * a
        self.a = self.a * (1 - a[..., 0]) + a[..., 0]

    def light(self, rgb, amount):
        """Light added to what is drawn already (a lamp's spill on a surface), not a cover."""
        self.c = np.clip(self.c + np.asarray(rgb, dtype=np.float32) * (np.clip(amount, 0, 1) * self.a)[..., None], 0, 1)


def ball(cx, cy, r):
    """A sphere: its cover and the directions of its surface."""
    dx, dy = X - cx, Y - cy
    d2 = dx * dx + dy * dy
    cover = np.clip((r - np.sqrt(d2)) / PX + 0.5, 0, 1)
    z = np.sqrt(np.clip(r * r - d2, 1e-6, None))
    return cover, unit(np.stack([dx, dy, z], -1))


def spot(cx, cy, r, soft=None):
    """A round spot: 1 inside, 0 outside, the edge `soft` wide (a point of the grid if not given)."""
    d = np.sqrt((X - cx) ** 2 + (Y - cy) ** 2)
    return np.clip((r - d) / (soft or PX) + 0.5, 0, 1)


def halo(cx, cy, r, power=2.0):
    """A glow that falls to nothing at `r`."""
    d = np.sqrt((X - cx) ** 2 + (Y - cy) ** 2)
    return np.clip(1 - d / r, 0, 1) ** power


class Ring:
    """A flat ring about (cx, cy) whose axis is `axis` (leaning to the eye: its z is over 0)."""

    def __init__(self, cx, cy, axis):
        self.axis = a = unit(axis)
        self.x, self.y = X - cx, Y - cy
        self.z = -(a[0] * self.x + a[1] * self.y) / a[2]
        self.at = np.stack([self.x, self.y, self.z], -1)
        self.rho = np.sqrt(self.x ** 2 + self.y ** 2 + self.z ** 2)
        self.e1 = unit(np.cross(a, (0, 0, 1)))
        self.e2 = np.cross(a, self.e1).astype(np.float32)
        self.angle = np.arctan2(dot(self.at, self.e2), dot(self.at, self.e1))

    def seen(self, r):
        """1 where a sphere of radius `r` at the ring's middle does not hide the ring."""
        return 1 - (self.z < 0) * np.clip((r - np.sqrt(self.x ** 2 + self.y ** 2)) / PX + 0.5, 0, 1)

    def shaded(self, r, light):
        """1 where that sphere's shadow lies on the ring."""
        along = dot(self.at, light)
        off = np.sqrt(np.clip(self.rho ** 2 - along ** 2, 0, None))
        return (along < 0) * smooth(r * 1.02, r * 0.94, off)

    def point(self, radius, angle):
        """Where the ring's point at `radius` and `angle` is seen, and how near it is to the eye."""
        p = radius * (np.cos(angle) * self.e1 + np.sin(angle) * self.e2)
        return p[0], p[1], p[2]

    def hoop(self, radius, width):
        """A thin hoop of the ring's circle, as wide wherever it is seen (not thinned by the lean)."""
        k = abs(self.axis[2])
        u, v = self.x * self.e1[0] + self.y * self.e1[1], (self.x * self.e1[1] - self.y * self.e1[0])
        f = np.sqrt((u / radius) ** 2 + (v / (radius * k)) ** 2)
        grad = np.sqrt((u / radius ** 2) ** 2 + (v / (radius * k) ** 2) ** 2) / np.maximum(f, 1e-6)
        return np.clip((width / 2 - np.abs(f - 1) / np.maximum(grad, 1e-6)) / PX + 0.5, 0, 1)


def ring_shadow(n, r, ring, light, cover_of):
    """How much of the light a ring keeps from a sphere's points (`n` its directions, `r` its
    radius): `cover_of(rho, angle)` is the ring's cover."""
    s = n * r
    down = dot(light, ring.axis)
    t = -dot(s, ring.axis) / (down if abs(down) > 1e-4 else 1e-4)
    q = s + t[..., None] * np.asarray(light, dtype=np.float32)
    rho = np.sqrt((q * q).sum(-1))
    angle = np.arctan2(dot(q, ring.e2), dot(q, ring.e1))
    return (t > 0) * cover_of(rho, angle)


def craters(n, seed, count, small, large):
    """Craters on a sphere: how much each point's direction leans (to be added to it before the
    light is worked out) and how much darker its floor is."""
    lean = np.zeros_like(n)
    floor = np.zeros(n.shape[:-1], dtype=np.float32)
    rows = numbers(seed, count)
    for u, v, w, q in rows:
        z = 2 * u - 1
        a = 2 * np.pi * v
        c = np.array([np.sqrt(1 - z * z) * np.cos(a), np.sqrt(1 - z * z) * np.sin(a), z], dtype=np.float32)
        if c[2] < -0.3:
            continue
        size = small + (large - small) * w ** 3
        away = n - c
        d = np.sqrt((away * away).sum(-1))
        t = d / size
        near = t < 1.6
        if not near.any():
            continue
        out = away / np.maximum(d, 1e-6)[..., None]
        # (the bowl leans in to its middle, the rim leans out, and beyond the rim nothing)
        slope = np.where(t < 0.85, -t * 1.5,
                         np.where(t < 1.0, 2.2 * (1 - (t - 0.85) / 0.15), -1.2 * np.clip(1.5 - t, 0, 0.5)))
        lean += out * (slope * near * (0.28 + 0.2 * q))[..., None]
        floor += smooth(1.0, 0.7, t) * (0.05 + 0.08 * q)
    return lean, floor


# ---------------------------------------------------------------------------------------------
# A shape of triangles (the ark)
# ---------------------------------------------------------------------------------------------
def view_axes(axis):
    """A model's own axes as rows, as the eye sees them at the start of a turn: +y along `axis`, +z
    turned to the eye as far as that allows, +x to the right."""
    y = np.asarray(axis, dtype=np.float64)
    y = y / np.sqrt((y * y).sum())
    to_eye = np.array([0.0, 0.0, 1.0])
    z = to_eye - (to_eye * y).sum() * y
    z = z / np.sqrt((z * z).sum())
    return np.stack([np.cross(y, z), y, z])


def turned_y(points, share):
    """Points of a model turned about its +y by `share` of a whole turn: what faces the eye goes to
    the right."""
    c, s = np.cos(2 * np.pi * share), np.sin(2 * np.pi * share)
    x, y, z = points[..., 0], points[..., 1], points[..., 2]
    return np.stack([c * x + s * z, y, -s * x + c * z], -1)


def raster(tris):
    """Which triangle the line of sight meets first at each point of the grid (-1: none), and how
    near the eye it is there. `tris` is T x 3 x 3 as the eye sees them."""
    which = np.full((N, N), -1, dtype=np.int32)
    near = np.full((N, N), -np.inf, dtype=np.float64)
    col = (tris[..., 0] + 1) / 2 * N - 0.5
    row = (1 - tris[..., 1]) / 2 * N - 0.5
    for k in range(len(tris)):
        x, y, z = col[k], row[k], tris[k, :, 2]
        x0, x1 = max(0, int(np.floor(x.min()))), min(N - 1, int(np.ceil(x.max())))
        y0, y1 = max(0, int(np.floor(y.min()))), min(N - 1, int(np.ceil(y.max())))
        area = (x[1] - x[0]) * (y[2] - y[0]) - (x[2] - x[0]) * (y[1] - y[0])
        if x0 > x1 or y0 > y1 or abs(area) < 1e-12:
            continue
        px, py = np.meshgrid(np.arange(x0, x1 + 1, dtype=np.float64), np.arange(y0, y1 + 1, dtype=np.float64))
        wa = ((x[1] - px) * (y[2] - py) - (x[2] - px) * (y[1] - py)) / area
        wb = ((x[2] - px) * (y[0] - py) - (x[0] - px) * (y[2] - py)) / area
        wc = 1 - wa - wb
        deep = wa * z[0] + wb * z[1] + wc * z[2]
        part = near[y0:y1 + 1, x0:x1 + 1]
        on = (wa >= 0) & (wb >= 0) & (wc >= 0) & (deep > part)
        part[on] = deep[on]
        which[y0:y1 + 1, x0:x1 + 1][on] = k
    return which, near


# ---------------------------------------------------------------------------------------------
# The seven places
# ---------------------------------------------------------------------------------------------
def rift_of(own):
    """The long rift of Harbour's world at points given in the world's own axes (... x 3, of length
    1): how deep in it each point is (0 outside, 1 on its floor) and which way its wall leans
    there (to be added to the point's direction before the light is worked out)."""
    own = np.asarray(own, dtype=np.float32)
    middle = unit(RIFT["middle"])
    runs = np.asarray(RIFT["runs"], dtype=np.float32)
    runs = unit(runs - dot(runs, middle) * middle)
    deep = np.zeros(own.shape[:-1], dtype=np.float32)
    lean = np.zeros_like(own)
    cuts = [(middle, runs, RIFT["reach"], 0.05, 0)]
    for at, (where, turn, reach) in enumerate(RIFT["arms"]):
        start = unit(np.cos(where) * middle + np.sin(where) * runs)
        ahead = unit(np.cos(where) * runs - np.sin(where) * middle)
        side = np.cross(start, ahead).astype(np.float32)
        cuts.append((start, unit(np.cos(np.radians(turn)) * ahead + np.sin(np.radians(turn)) * side), reach, 0.03, at + 1))
    for start, way, reach, width, arm in cuts:
        # (the rift runs both ways from its middle; an arm runs one way from where it leaves)
        pole = np.cross(start, way).astype(np.float32)
        along = np.arctan2(dot(own, way), dot(own, start))
        k = along / reach
        inside = ((k > 0) & (k < 1)) if arm else (np.abs(k) < 1)
        taper = np.clip(1 - np.abs(k), 0, 1) ** (0.7 if arm else 0.5)
        wander = 0.05 * np.sin(along * 9.0 + arm) + 0.03 * np.sin(along * 23.0 + 2.0 * arm)
        off = dot(own, pole) - wander * taper
        wide = width * (0.35 + 0.65 * taper) * (1 + 0.3 * np.sin(along * 15.0 + arm))
        t = np.abs(off) / np.maximum(wide, 1e-4)
        lean += pole * (-np.sign(off) * inside * smooth(1.3, 0.9, t) * smooth(0.2, 0.6, t) * smooth(0.0, 0.2, taper) * 0.9)[..., None]
        deep = np.maximum(deep, inside * smooth(1.0, 0.55, t) * smooth(0.0, 0.2, taper))
    return deep, lean


def harbour_ground(own, seed):
    """The ground of Harbour's world at points given in its own axes: how light it is (0 to 1), how
    far it is upland (0 the plains, 1 the dark uplands) and how much pale dust lies on it."""
    own = np.asarray(own, dtype=np.float32)
    rough = fbm(own * 3.4 + 2, seed, 5)
    upland = smooth(0.47, 0.6, fbm(own * 1.45 + 5, seed + 1, 4) + 0.12 * (rough - 0.5))
    # (the wind lays the dust along the parallels)
    dust = smooth(0.5, 0.7, fbm(own * (1.3, 9.0, 1.3) + 8, seed + 2, 4)) * (1 - 0.6 * upland)
    tone = 0.76 + 0.2 * (rough - 0.5) - 0.2 * upland + 0.16 * dust
    return tone, upland, dust


def harbour(cv, seed):
    """Harbour: the world the ark lies at: small, dry and bare. Straw-pale plains and darker
    uplands, pale dust laid along its parallels by the wind, a few old shallow basins, one long
    dry rift with two arms, and a thin gold haze of air on its day limb. Nothing is built on it and
    no lamp burns on its night side."""
    r, light = 0.76, unit(LIGHTS["harbour"])
    axes = view_axes(HARBOUR_AXIS).astype(np.float32)
    # the air: a thin haze beyond the day limb, behind the world
    dayward = smooth(-0.5, 0.5, (X * light[0] + Y * light[1]) / np.maximum(RR, 1e-6))
    cv.over(ramp("glow", 0.74), smooth(r + 0.05, r - 0.005, RR) * (RR > r - 0.02) * dayward * 0.55)
    cover, n = ball(0, 0, r)
    own = n @ axes.T
    tone, upland, dust = harbour_ground(own, seed)
    deep, wall = rift_of(own)
    lean, floor = craters(own, seed + 3, 9, 0.16, 0.36)
    grain = fbm(own * 7.0 + 1, seed + 4, 4)
    bumped = unit(n + (0.3 * lean + wall) @ axes + (grain[..., None] - 0.5) * 0.16)
    lit = daylight(bumped, light, 0.1)
    rim = smooth(0.72, 1.0, np.sqrt(np.clip(1 - n[..., 2] ** 2, 0, 1))) * smooth(0.0, 0.5, dot(n, light))
    tone = (tone - 0.5 * floor - 0.34 * deep) * (0.09 + 0.91 * lit) + 0.2 * rim * lit
    tone = np.clip(tone, 0, 1)
    plain = mix(ramp("paint", tone ** 0.62), ramp("grey", tone ** 0.8), 0.12)
    high = mix(ramp("paint", tone * 0.78), ramp("grey", tone * 0.78), 0.3)
    ground = mix(mix(plain, high, upland), ramp("grey", 0.04 + 0.2 * tone), 0.6 * (1 - smooth(0.0, 0.3, lit)))
    cv.over(ground, cover)
    cv.light(ramp("glow", 0.8), rim * lit * 0.22)


def harbour_ark(cv, seed):
    """Harbour's second body: the ark Patient Hand, crippled: seen from off her right bow with her
    stern to the sun, the wound open on her dark inside, her decks and her bare frames, her four sails
    stowed in the great ring, the drive cold, a few windows, five of the ring's lamps, the lamps of
    the sails' housings and the airlock's still lit."""
    light = unit(LIGHTS["harbour_ark"])
    parts = A2.build(3)
    axes = view_axes(ARK_VIEW["axis"])
    tris = turned_y(np.array(parts.tris), ARK_VIEW["turned"]) @ axes
    which, near = raster(tris)
    cover = (which >= 0).astype(np.float32)
    k = np.clip(which, 0, None)
    face = np.cross(tris[:, 1] - tris[:, 0], tris[:, 2] - tris[:, 0])
    face = (face / np.sqrt((face * face).sum(-1, keepdims=True))).astype(np.float32)
    n = face[k]
    at = np.stack([X, Y, near.clip(-2, 2).astype(np.float32)], -1)
    own = at @ axes.T.astype(np.float32)                    # (the grain is the hull's own, not the picture's)
    grain = fbm(own * 9.0 + 3, seed, 4)
    streak = fbm(own * (40.0, 40.0, 3.0) + 7, seed + 1, 3)
    lit = daylight(unit(n + (grain[..., None] - 0.5) * 0.18), light, 0.05)
    wear = 0.86 + 0.34 * (grain - 0.5) + 0.2 * (streak - 0.5)
    lamps = np.array([m[0] == "lamp" for m in parts.mats])[k]
    tones = np.array([m[2] for m in parts.mats], dtype=np.float32)[k]
    names = np.array([m[1] for m in parts.mats])[k]
    tone = np.where(lamps, tones, tones * wear * (0.13 + 0.87 * lit))
    rgb = np.zeros((N, N, 3), dtype=np.float32)
    for name in sorted(set(m[1] for m in parts.mats)):
        mine = names == name
        rgb[mine] = ramp(name, tone)[mine]
    cv.over(rgb, cover)
    # the lamps' glow on what is about them, where the eye sees the lamp itself
    for place, size, glow in parts.lamps:
        p = turned_y(np.asarray(place), ARK_VIEW["turned"]) @ axes
        c, r = int((p[0] + 1) / 2 * N), int((1 - p[1]) / 2 * N)
        if not (0 <= c < N and 0 <= r < N) or near[r, c] > p[2] + 0.012:
            continue
        cv.light(ramp("glow", 0.5), halo(p[0], p[1], size * 7.0, 1.6) * 0.5)
        cv.over(ramp("glow", 0.6), halo(p[0], p[1], size * 3.2, 1.5) * 0.6)
        cv.over(ramp("glow", glow), spot(p[0], p[1], size * 1.1))


def margin(cv, seed):
    """Margin: a small pale moon, lit from the left, pocked, with the Vellid copy houses' lanterns strung
    along its night side."""
    r, light = 0.8, unit(LIGHTS["margin"])
    cover, n = ball(0, 0, r)
    lean, floor = craters(n, seed, 70, 0.05, 0.33)
    rough = fbm(n * 5.0 + 3, seed + 1, 5)
    seas = smooth(0.48, 0.62, fbm(turned(n, 20, 30) * 1.7 + 9, seed + 2, 4))
    bumped = unit(n + lean + (rough[..., None] - 0.5) * 0.12)
    lit = daylight(bumped, light, 0.06) * smooth(-0.05, 0.1, dot(n, light))
    tone = (0.93 - 0.3 * seas - floor + 0.12 * (rough - 0.5)) * (0.1 + 0.9 * lit)
    cv.over(mix(ramp("vellid", tone), ramp("dust", tone * 0.8), 0.35 * seas * (1 - lit)), cover)
    # the lanterns: towers with covered walks between them, on the dark side by the terminator
    night = smooth(0.02, -0.12, dot(n, light)) * cover
    towers = [(0.3, 0.42), (0.46, 0.2), (0.38, -0.06), (0.55, -0.28), (0.24, -0.38), (0.62, 0.02), (0.12, 0.14),
              (0.47, 0.5), (0.2, -0.62)]
    walks = [(0, 1), (1, 2), (2, 3), (2, 4), (1, 5), (0, 6), (0, 7), (4, 8)]
    lamps = np.zeros((N, N), dtype=np.float32)
    spill = np.zeros((N, N), dtype=np.float32)
    for a, b in walks:
        for k in np.linspace(0.14, 0.86, 6):
            x, y = towers[a][0] + (towers[b][0] - towers[a][0]) * k, towers[a][1] + (towers[b][1] - towers[a][1]) * k
            lamps = np.maximum(lamps, spot(x, y, 0.011))
    for at, (x, y) in enumerate(towers):
        size = 0.03 if at % 3 == 0 else 0.022
        lamps = np.maximum(lamps, spot(x, y, size))
        spill = np.maximum(spill, halo(x, y, size * 4.5, 1.6))
    cv.light(ramp("glow", 0.55), spill * night * 0.55)
    cv.over(ramp("glow", 0.72 + 0.28 * halo(0.38, 0.0, 0.9, 1.0)), lamps * night)


def lectern(cv, seed):
    """Lectern: the library-world, banded in cloud, its night side ruled with the lamps of the
    stacks, and a necklace of archive lanterns round it with one great lantern near."""
    r, light = 0.6, unit(LIGHTS["lectern"])
    ring = Ring(0, 0, (0.2, 0.9, 0.36))
    beads = 26

    def lanterns(front):
        """The necklace's far half or its near half."""
        for k in range(beads):
            x, y, z = ring.point(0.87, 2 * np.pi * (k + 0.35) / beads)
            if (z > 0) != front or (not front and x * x + y * y < (r + 0.02) ** 2):
                continue
            size = 0.03 if k % 4 == 0 else 0.02
            cv.over(ramp("glow", 0.62), halo(x, y, size * 2.6, 1.5) * 0.8)
            cv.over(ramp("glow", 0.7), spot(x, y, size))
            cv.over(ramp("glow", 0.95), spot(x - size * 0.2, y + size * 0.2, size * 0.5))

    lanterns(False)
    cover, n = ball(0, 0, r)
    world = turned(n, -24, 18)                      # its own axis leans
    swirl = fbm(world * (2.2, 2.2, 5.0) + 4, seed, 4) - 0.5
    lat = world[..., 2] + 0.16 * swirl
    bands = fbm(np.stack([lat * 5.5, world[..., 0] * 0.5, world[..., 1] * 0.5], -1) + 11, seed + 1, 4)
    wisps = fbm(world * (2.5, 2.5, 13.0) + 2 * swirl[..., None], seed + 2, 4)
    lit = daylight(n, light, 0.1)
    rim = smooth(0.75, 1.0, np.sqrt(np.clip(1 - n[..., 2] ** 2, 0, 1))) * smooth(0.0, 0.5, dot(n, light))
    tone = (0.5 + 0.55 * (bands - 0.5) + 0.3 * (wisps - 0.5) + 0.25) * (0.09 + 0.91 * lit) + 0.25 * rim * lit
    tint = smooth(0.45, 0.62, fbm(np.stack([lat * 3.1, lat * 0 + 2, lat * 0 + 5], -1), seed + 3, 3))
    cv.over(mix(ramp("vellid", tone), ramp("dust", tone * 0.92), 0.5 * tint), cover)
    # the stacks: lamps in rows along the world's own parallels
    night = smooth(0.0, -0.22, dot(n, light))
    rows = world[..., 2] * 13.0
    along = np.arctan2(world[..., 1], world[..., 0]) * 13.0 / np.pi * np.sqrt(np.clip(1 - world[..., 2] ** 2, 0.05, 1)) * 2.4
    f_row, f_col = rows - np.floor(rows), along - np.floor(along)
    lot = _hash(np.floor(rows).astype(np.int64).astype(np.uint32), np.floor(along).astype(np.int64).astype(np.uint32),
                np.uint32(0), seed + 4)
    patch = smooth(0.34, 0.5, fbm(world * 2.6 + 6, seed + 5, 3))
    lamp = (f_row > 0.2) * (f_row < 0.74) * (f_col > 0.16) * (f_col < 0.8) * (lot < 0.3 + 0.62 * patch) * night
    lamp = lamp * smooth(1.0, 0.86, np.sqrt(np.clip(1 - n[..., 2] ** 2, 0, 1)))
    cv.light(ramp("glow", 0.5), night * patch * 0.16)
    cv.over(ramp("glow", 0.56 + 0.4 * lot / 0.92), lamp * cover)
    lanterns(True)
    # the great lantern: three lit paper bulbs one on another, ribbed and capped
    gx, gy = -0.6, 0.47
    cv.over(ramp("glow", 0.6), halo(gx, gy - 0.02, 0.26, 1.7) * 0.85)
    for k, (dy, size) in enumerate(((-0.105, 0.07), (0.0, 0.06), (0.09, 0.046))):
        bx, by = gx, gy + dy
        body = np.clip((1 - np.sqrt(((X - bx) / size) ** 2 + ((Y - by) / (size * 0.86)) ** 2)) * size / PX + 0.5, 0, 1)
        off = np.sqrt(((X - bx + size * 0.3) / size) ** 2 + ((Y - by - size * 0.2) / size) ** 2)
        shade = 0.98 - 0.42 * np.clip(off, 0, 1)
        cv.over(ramp("glow", shade), body)
        ribs = np.abs((Y - by) / (size * 0.86)) > 0.8
        cv.over(ramp("dust", 0.12), body * ribs)
    cv.over(ramp("dust", 0.1), np.clip((0.012 - np.abs(X - gx)) / PX + 0.5, 0, 1) * (Y > gy + 0.12) * (Y < gy + 0.2))
    cv.over(ramp("dust", 0.1), (np.abs(X - gx) < 0.04) * (np.abs(Y - gy + 0.172) < 0.012))


def anvil(cv, seed):
    """Anvil: the Orrow's moon with a great hollow bitten out of it, the forge fire at the bottom,
    and fire in the cracks of the crust."""
    r, light = 0.76, unit(LIGHTS["anvil"])
    bite_dir = unit((0.74, 0.34, 0.5))
    bite, bite_r = bite_dir * (r * 1.02), r * 0.47
    dx, dy = X, Y
    d2 = dx * dx + dy * dy
    cover = np.clip((r - np.sqrt(d2)) / PX + 0.5, 0, 1)
    z = np.sqrt(np.clip(r * r - d2, 1e-6, None))
    hit = np.stack([dx, dy, z], -1)
    # the hollow: where the line of sight meets the moon inside the bite, it goes on to the bite's far wall
    bx, by = dx - bite[0], dy - bite[1]
    b2 = bx * bx + by * by
    bz = bite[2] - np.sqrt(np.clip(bite_r ** 2 - b2, 0, None))
    in_bite = (b2 < bite_r ** 2) & (((hit - bite) ** 2).sum(-1) < bite_r ** 2)
    wall = np.stack([dx, dy, bz], -1)
    gone = in_bite & ((wall ** 2).sum(-1) > r * r)        # the line leaves the moon: the bite shows the sky
    # (the same, with a soft edge, for the cover)
    edge_in = np.clip((bite_r - np.sqrt(b2)) / PX + 0.5, 0, 1)
    edge_out = np.clip((np.sqrt((wall ** 2).sum(-1)) - r) / PX * 0.5 + 0.5, 0, 1)
    cover = cover * (1 - np.where(in_bite | (edge_in > 0) & (z < bz + 0.02), edge_in * edge_out, 0) * (bz < z + 0.02))
    cover = np.where(gone, 0, cover)
    at = np.where(in_bite[..., None], wall, hit)
    n = np.where(in_bite[..., None], unit(bite - wall), unit(hit))
    sphere_n = unit(at)
    floor_at = bite_dir * (r * 1.02 - bite_r)                # the hollow's deepest point
    heat_d = np.sqrt(((at - floor_at) ** 2).sum(-1))
    # the fire's glow in the sky where the bite is open, behind everything
    cv.over(ramp("glow", 0.5), halo(bite[0] * 0.86, bite[1] * 0.86, bite_r * 1.25, 1.6) * 0.8)
    # the crust
    rough = fbm(sphere_n * 4.5 + 2, seed, 5)
    plates_1, plates_2, plate = cells(sphere_n * 3.1 + 5, seed + 1)
    seam = plates_2 - plates_1
    lean, floor = craters(sphere_n, seed + 2, 34, 0.05, 0.26)
    bumped = unit(n + np.where(in_bite[..., None], 0, lean) + (rough[..., None] - 0.5) * 0.3)
    lit = daylight(bumped, light, 0.08) * smooth(-0.06, 0.1, dot(n, light))
    # (the hollow is shaded by its own lip)
    lit = lit * np.where(in_bite, smooth(-0.1, 0.5, dot(unit(at - floor_at), light)), 1)
    near = np.clip(1 - heat_d / (r * 1.45), 0, 1)
    tone = (0.72 + 0.3 * (rough - 0.5) + 0.22 * (plate - 0.5) - floor - 0.3 * in_bite) * (0.07 + 0.93 * lit)
    rock = mix(ramp("grey", tone * 0.9), ramp("orrow", tone * 0.75), 0.12 + 0.3 * plate + 0.3 * near)
    cv.over(rock, cover)
    # fire: in the seams of the crust, hotter towards the hollow, and the forge at its bottom
    width = 0.012 + 0.07 * near ** 2
    crack = smooth(width, width * 0.35, seam) * smooth(0.08, 0.3, near) * (1 - in_bite)
    crack = crack * smooth(0.42, 0.62, fbm(sphere_n * 2.3 + 8, seed + 3, 3) + 0.5 * near)
    glow_in = smooth(width * 2.5, 0, seam) * smooth(0.1, 0.5, near) * (1 - in_bite) * 0.25
    cv.light(ramp("glow", 0.45), glow_in)
    cv.over(ramp("glow", 0.42 + 0.5 * near * smooth(width, 0, seam)), crack * cover)
    forge = np.clip(1 - heat_d / (bite_r * 1.25), 0, 1) * in_bite
    rills = fbm(at * 14.0, seed + 4, 3)
    cv.over(ramp("glow", 0.2 + 0.82 * forge ** 1.5 + 0.2 * (rills - 0.5)),
            smooth(0.05, 0.45, forge + 0.3 * (rills - 0.5)) * cover)
    # forge-lights round the hollow's lip
    for k, (u, v, w, q) in enumerate(numbers(seed + 6, 14)):
        a = 2 * np.pi * (k + u * 0.6) / 14
        side = unit(np.cross(bite_dir, (0, 0, 1)))
        up = np.cross(bite_dir, side)
        p = unit(bite_dir * np.cos(0.52 + 0.1 * v) + (side * np.cos(a) + up * np.sin(a)) * np.sin(0.52 + 0.1 * v)) * r
        if p[2] < 0.12:
            continue
        cv.over(ramp("glow", 0.6), halo(p[0], p[1], 0.05, 1.5) * 0.7 * cover)
        cv.over(ramp("glow", 0.9), spot(p[0], p[1], 0.012 + 0.006 * w) * cover)


def slag(cv, seed):
    """Slag: the Orrow's ore ground, a scorched world worked into pits, with slag still running in
    its seams (they glow on its night side) and old ice at one pole."""
    r, light = 0.8, unit(LIGHTS["slag"])
    cover, n = ball(0, 0, r)
    world = turned(n, 16, -12)
    rough = fbm(world * 3.6 + 1, seed + 20, 5)
    f1, f2, plate = cells(world * 3.4 + 2, seed + 21)
    g1, g2, _ = cells(world * 7.5 + 4, seed + 23)
    lean, floor = craters(n, seed + 24, 26, 0.05, 0.22)
    bumped = unit(n + lean + (rough[..., None] - 0.5) * 0.3)
    lit = daylight(bumped, light, 0.08) * smooth(-0.06, 0.1, dot(n, light))
    cap = smooth(0.8, 0.87, dot(n, unit((-0.42, 0.8, 0.42))) + 0.12 * (rough - 0.5))
    tone = (0.62 + 0.34 * (rough - 0.5) + 0.2 * (plate - 0.5) - floor) * (0.09 + 0.91 * lit)
    ground = mix(ramp("grey", tone * 0.85), ramp("orrow", tone * 0.8), 0.35 + 0.4 * plate)
    ground = mix(ground, ramp("ice", (0.66 + 0.3 * rough) * (0.1 + 0.9 * lit)), cap)
    cv.over(ground, cover)
    # slag in the seams: wide runs between the plates and thin ones across them, brightest by night
    hot = smooth(0.36, 0.6, fbm(world * 1.9 + 7, seed + 22, 3)) * (1 - cap)
    night = 0.45 + 0.55 * smooth(0.25, -0.1, dot(n, light))
    seam = np.maximum(smooth(0.075, 0.03, f2 - f1), 0.7 * smooth(0.045, 0.015, g2 - g1) * smooth(0.5, 0.7, rough)) * hot
    cv.light(ramp("glow", 0.42), smooth(0.2, 0.0, f2 - f1) * hot * 0.4 * night)
    cv.over(ramp("glow", 0.36 + 0.5 * smooth(0.06, 0.0, f2 - f1) * night), seam * cover * (0.35 + 0.65 * night))


def shepherd(cv, seed):
    """Shepherd: no world, but a comet held in a Sesh riding-ring: three hoops with lamps round the
    outer one, and the comet's tails going off across the sky."""
    cx, cy, r = -0.38, 0.0, 0.25
    light = unit(LIGHTS["shepherd"])                        # the green sun is to the left
    away = unit((1.0, 0.0))
    u = (X - cx) * away[0] + (Y - cy) * away[1]             # along the tail
    v = -(X - cx) * away[1] + (Y - cy) * away[0]            # across it
    inside = smooth(EDGE, EDGE - 0.1, RR)
    # the dust tail: wide, bending, in streaks
    bend = v - 0.3 * u * u
    wide = 0.16 + 0.3 * np.clip(u, 0, 2)
    streak = fbm(np.stack([bend / wide * 2.6, u * 0.7, u * 0 + 3], -1), seed, 4)
    dust = np.exp(-(bend / wide) ** 2 * 2.2) * smooth(-0.05, 0.12, u) * np.clip(1 - u / 1.42, 0, 1) ** 0.9
    dust = np.clip(dust * (0.6 + 1.5 * streak), 0, 1) * inside
    cv.over(mix(ramp("sesh", 0.62 + 0.3 * dust), ramp("ice", 0.9), smooth(0.5, 1.0, dust)), dust * 0.9)
    # the thin straight tail, a little off the other
    turn = np.radians(-13)
    u2, v2 = u * np.cos(turn) - v * np.sin(turn), u * np.sin(turn) + v * np.cos(turn)
    gas = np.exp(-(v2 / (0.018 + 0.035 * np.clip(u2, 0, 2))) ** 2) * smooth(0.0, 0.1, u2) * np.clip(1 - u2 / 1.3, 0, 1)
    cv.over(ramp("signal", 0.6 + 0.4 * gas), gas * 0.85 * inside)
    # the coma
    cv.over(mix(ramp("sesh", 0.8), ramp("ice", 1.0), halo(cx, cy, 0.36, 1.0)[..., None]), halo(cx, cy, 0.48, 2.2) * 0.95)
    # the hoops' far halves, the comet, the hoops' near halves
    hoops = [(Ring(cx, cy, (0.5, 0.78, 0.38)), 0.35, "paint"), (Ring(cx, cy, (-0.42, 0.8, 0.42)), 0.46, "paint"),
             (Ring(cx, cy, (0.16, 0.9, 0.4)), 0.57, "paint")]

    def draw_hoops(front):
        for at, (ring, radius, name) in enumerate(hoops):
            half = (ring.z > 0) == front
            band = ring.hoop(radius, 0.024) * half * (ring.seen(r) if not front else 1)
            shade = 0.5 + 0.4 * np.cos(ring.angle - 2.3) * (1 if front else 0.6)
            cv.over(ramp(name, np.clip(shade, 0.22, 0.95)), band)
            if at == 2:
                for k in range(14):
                    x, y, z = ring.point(radius, 2 * np.pi * (k + 0.5) / 14)
                    x, y = x + cx, y + cy
                    if (z > 0) != front or (not front and (x - cx) ** 2 + (y - cy) ** 2 < r * r):
                        continue
                    cv.over(ramp("glow", 0.62), halo(x, y, 0.06, 1.6) * 0.75)
                    cv.over(ramp("glow", 0.72), spot(x, y, 0.021))
                    cv.over(ramp("glow", 0.97), spot(x, y, 0.011))

    draw_hoops(False)
    # the comet: a lump of ice, not a ball
    angle = np.arctan2(Y - cy, X - cx)
    lump = r * (0.8 + 0.5 * (round_noise(angle, seed + 3, 1.3, 3) - 0.3)) * (1 + 0.16 * np.cos(2 * (angle - 0.5)))
    d = np.sqrt((X - cx) ** 2 + (Y - cy) ** 2)
    cover = np.clip((lump - d) / PX + 0.5, 0, 1)
    n = unit(np.stack([X - cx, Y - cy, np.sqrt(np.clip(lump ** 2 - d * d, 1e-6, None))], -1))
    rough = fbm(n * 3.2 + 4, seed + 4, 5)
    f1, f2, facet = cells(n * 2.6 + 1, seed + 5)
    lean, floor = craters(n, seed + 6, 9, 0.12, 0.34)
    lit = daylight(unit(n + lean + (rough[..., None] - 0.5) * 0.5 + (facet[..., None] - 0.5) * 0.25), light, 0.1)
    tone = (0.9 + 0.3 * (rough - 0.5) + 0.3 * (facet - 0.5) - floor) * (0.12 + 0.88 * lit)
    cv.over(mix(ramp("ice", tone), ramp("sesh", tone * 0.9), 0.3 * (1 - lit)), cover)
    draw_hoops(True)


def lowwater(cv, seed):
    """Lowwater: a world of cracked ice with a broken ring, bergs of free ice by it, and nothing built."""
    r, light = 0.5, unit(LIGHTS["lowwater"])
    ring = Ring(0, 0, (-0.3, 0.88, 0.34))
    inner, outer = 0.66, 0.955

    def ring_cover(rho, angle):
        """The ring: bands, and whole arcs of it gone."""
        k = (rho - inner) / (outer - inner)
        bands = 0.5 + 0.5 * fbm(np.stack([k * 5.0, k * 0 + 1, k * 0 + 2], -1), seed + 1, 3)
        bands = bands * (1 - 0.85 * smooth(0.06, 0.0, np.abs(k - 0.58)))         # a gap in it
        arcs = 0.12 + round_noise(angle, seed + 2, 1.1, 3, at=1.0)
        arcs = arcs + 0.1 * (round_noise(angle + k * 0.5, seed + 3, 14.0, 2) - 0.5)
        broken = smooth(0.4, 0.44, arcs)
        clumps = 0.7 + 0.6 * fbm(np.stack([np.cos(angle) * rho * 16, np.sin(angle) * rho * 16, k * 9], -1), seed + 4, 3)
        return smooth(0.3, 0.42, bands * clumps) * broken * smooth(0.0, 0.05, k) * smooth(1.0, 0.95, k)

    def draw_ring(front):
        half = (ring.z > 0) == front
        cover = ring_cover(ring.rho, ring.angle) * half * (ring.seen(r) if not front else 1)
        k = (ring.rho - inner) / (outer - inner)
        round_it = np.stack([np.cos(ring.angle) * ring.rho * 30, np.sin(ring.angle) * ring.rho * 30, k * 4], -1)
        grain = fbm(round_it, seed + 5, 2)
        tone = (0.55 + 0.4 * grain + 0.15 * np.cos(ring.angle - 0.6)) * (1 - 0.8 * ring.shaded(r, light))
        cv.over(mix(ramp("ice", tone), ramp("warden", tone * 0.9), 0.3), cover)

    draw_ring(False)
    cover, n = ball(0, 0, r)
    world = turned(n, 14, -20)
    f1, f2, plate = cells(world * 3.3 + 3, seed + 6)
    g1, g2, _ = cells(world * 8.5 + 1, seed + 7)
    rough = fbm(world * 4.0 + 5, seed + 8, 5)
    lit = daylight(unit(n + (rough[..., None] - 0.5) * 0.22 + (plate[..., None] - 0.5) * 0.1), light, 0.1)
    lit = lit * (1 - 0.7 * ring_shadow(n, r, ring, light, ring_cover))
    crack = np.maximum(smooth(0.075, 0.02, f2 - f1), 0.55 * smooth(0.05, 0.01, g2 - g1) * smooth(0.4, 0.6, rough))
    tone = (0.78 + 0.2 * (rough - 0.5) + 0.16 * (plate - 0.5)) * (1 - 0.62 * crack)
    rim = smooth(0.8, 1.0, np.sqrt(np.clip(1 - n[..., 2] ** 2, 0, 1))) * lit
    tone = tone * (0.1 + 0.9 * lit) + 0.2 * rim
    ice = mix(ramp("ice", tone), ramp("warden", tone * 0.95), 0.25 + 0.5 * crack)
    cv.over(mix(ice, ramp("steel", tone), 0.25 * (1 - lit)), cover)
    draw_ring(True)
    # five bergs: shards with a lit and a shaded face
    for (x, y, size, lean_by) in ((-0.62, 0.52, 0.085, 0.3), (0.5, 0.6, 0.06, -0.4), (0.7, -0.36, 0.05, 0.2),
                                  (-0.42, -0.66, 0.07, -0.2), (-0.8, -0.08, 0.04, 0.5)):
        px, py = X - x, Y - y
        px, py = px * np.cos(lean_by) - py * np.sin(lean_by), px * np.sin(lean_by) + py * np.cos(lean_by)
        tall = np.where(py > 0, 1.6, 0.9) * size
        shard = np.clip((1 - np.abs(px) / (size * 0.62) - np.abs(py) / tall) * size / PX + 0.5, 0, 1)
        face = np.where(px * np.cos(lean_by) * light[0] > 0, 0.95, 0.5) - 0.2 * (py < 0)
        cv.over(mix(ramp("ice", face), ramp("warden", face), 0.2), shard)


MAKERS = {"harbour": harbour, "harbour_ark": harbour_ark, "margin": margin, "lectern": lectern, "anvil": anvil, "slag": slag,
          "shepherd": shepherd, "lowwater": lowwater}


# ---------------------------------------------------------------------------------------------
# Onto the palette
# ---------------------------------------------------------------------------------------------
def pattern(h, w):
    """The ordered pattern's thresholds, 0 to 1, in cells of CELL pixels."""
    t = np.kron(Q.BAYER8, np.ones((CELL, CELL), dtype=np.float32))
    return ((np.tile(t, (h // t.shape[0] + 1, w // t.shape[1] + 1))[:h, :w]) + 0.5) / 64.0


def indexed(name):
    """A body as palette entries, its picture's size square (SIZE; a second body's is in SIZES):
    entry 0 where there is none."""
    size = SIZES.get(name, SIZE)
    set_grid(size)
    cv = Canvas()
    MAKERS[name](cv, SEEDS[name])
    c = cv.c.reshape(size, OVER, size, OVER, 3).mean(axis=(1, 3))
    a = cv.a.reshape(size, OVER, size, OVER).mean(axis=(1, 3))
    rgb = c / np.maximum(a, 1e-4)[..., None]
    idx = Q.quantise(np.clip(rgb, 0, 1), Q.entries(P, RAMPS[name]), dither=0.03, p=P, cell=CELL)
    # (a soft thing is drawn as a pattern; the last of it is left out, so that no lone points lie far off)
    drawn = (a > pattern(size, size)) & (a > 0.06)
    half = (np.arange(size) + 0.5) / size * 2 - 1
    drawn &= np.sqrt(half[None, :] ** 2 + half[:, None] ** 2) < EDGE
    idx[~drawn] = 0
    return idx


def disc(picture, radius, fade=16):
    """The picture as the cockpit's disc of `radius` shows it: (2 x radius + 1) square, entry 0
    where nothing is drawn. `fade` is 1 to 16, the cockpit's ordered fade (16: all of it)."""
    mask = (0, 8, 2, 10, 12, 4, 14, 6, 3, 11, 1, 9, 15, 7, 13, 5)
    side = min(picture.shape)
    wide = 2 * radius + 1
    out = np.zeros((wide, wide), dtype=np.uint8)
    for dy in range(-radius, radius + 1):
        for dx in range(-radius, radius + 1):
            if dx * dx + dy * dy > radius * radius or mask[((dy + radius) & 3) * 4 + ((dx + radius) & 3)] >= fade:
                continue
            out[dy + radius, dx + radius] = picture[(dy + radius) * side // wide, (dx + radius) * side // wide]
    return out


def cuts():
    """pictures/bodies/bodies.cuts.json: what the pictures are, and where each one's light comes
    from, so that the game can put the place's sun on that side."""
    rows = ["  \"%s\": {\"file\": \"%s.png\", \"light\": %s, \"to_sun\": %s}" % (
        name, name, json.dumps(list(LIGHT_ON_PICTURE)),
        json.dumps([int(np.floor(float(v) * 1000 + 0.5)) for v in unit(LIGHTS[name])])) for name in PLACES]
    # (a place's second body: its own size and resting radius, and where it lies from the world: ark.py)
    seconds = ["  \"%s\": {\"file\": \"%s.png\", \"size\": [%d, %d], \"rest_radius\": %d, \"light\": %s, \"to_sun\": %s, "
               "\"body_radius\": %d, \"place\": %s}" % (
                   place, name, SIZES[name], SIZES[name], (SIZES[name] // 2 - 1) // 2, json.dumps(list(LIGHT_ON_PICTURE)),
                   json.dumps([int(np.floor(float(v) * 1000 + 0.5)) for v in unit(LIGHTS[name])]),
                   A.BODY["body_radius"], json.dumps(list(A.BODY["place"]))) for place, name in SECONDS.items()]
    return ("{\n \"size\": [%d, %d],\n \"rest_radius\": %d,\n \"light\": %s,\n \"bodies\": {\n" % (
        SIZE, SIZE, (SIZE // 2 - 1) // 2, json.dumps(list(LIGHT_ON_PICTURE)))) + ",\n".join(rows) + \
        "\n },\n \"seconds\": {\n" + ",\n".join(seconds) + "\n }\n}\n"


def sheet(game, path):
    """A contact sheet: each body as the disc shows it at rest (radius 83), half faded, and at the
    radii it passes through on the way in, down to the speck (radius 2), over a dark sky."""
    from PIL import Image
    radii = (83, 83, 48, 24, 12, 6, 2)
    fades = (16, 8, 16, 16, 16, 16, 16)
    cell_w, gap = 2 * 83 + 1 + 12, 10
    rows = [gap + sum(2 * r + 1 + gap for r in radii[:k]) for k in range(len(radii))]
    high = rows[-1] + 2 * radii[-1] + 1 + gap
    names = PLACES + tuple(SECONDS.values())
    sky = np.zeros((high, cell_w * len(names), 3), dtype=np.uint8)
    sky[...] = (5, 6, 14)
    stars = numbers(5, 900)
    for u, v, w, _ in stars:
        sky[int(v * (high - 1)), int(u * (sky.shape[1] - 1))] = (60 + int(150 * w),) * 3
    for at, name in enumerate(names):
        picture = Q.read_indexed(os.path.join(game, "pictures", "bodies", name + ".png"))
        for row, radius, fade in zip(rows, radii, fades):
            # (a second body's disc is smaller in the share its picture is)
            radius = max(1, radius * SIZES.get(name, SIZE) // SIZE)
            d = disc(picture, radius, fade)
            x = at * cell_w + (cell_w - d.shape[1]) // 2
            part = sky[row:row + d.shape[0], x:x + d.shape[1]]
            part[d != 0] = Q.to_rgb(d)[d != 0]
    os.makedirs(os.path.dirname(os.path.abspath(path)), exist_ok=True)
    Image.fromarray(sky).save(path)


def main():
    args = sys.argv[1:]
    out = None
    if "--sheet" in args:
        at = args.index("--sheet")
        out = args[at + 1]
        del args[at:at + 2]
    game = args[0]
    for name in args[1:] or PLACES + tuple(SECONDS.values()):
        Q.write_indexed(os.path.join(game, "pictures", "bodies", name + ".png"), indexed(name), P)
        print(name)
    with open(os.path.join(game, "pictures", "bodies", "bodies.cuts.json"), "w", encoding="utf-8", newline="\n") as f:
        f.write(cuts())
    if out:
        sheet(game, out)
        print(out)


if __name__ == "__main__":
    main()
