"""The busy room: a market hall on a station, drawn by following rays in plain Python (standard library only).

The room is laid out in 640 x 360 units and drawn at 4 pixels a unit. The program draws a picture one pixel to a unit, but an
actor at the room's scale, so what must be sharp is an actor whose sprite is drawn four times as large and shown at 25
percent: the hall itself, its foreground pieces, the animated things and the people. `scale` gives 25 percent at the
line Y25, so whatever does not walk is put on that line, with its origin moved to make up for it.

Places in the hall are in metres: x to the right, y up, z away from the eye. The eye is at (0, EYE, 0) and looks along z,
with the horizon at line HORIZON of the room (a view camera's shifted lens: what is upright stays upright).
"""

import json
import math
import os

import png
from cockpit import write_json
from mesh import add, box, dot, frame, lathe, moved, mul, normal, ring_solid, sub, tube, turn_x, turn_y, turn_z, unit
from rays import Tree, share
from robot import Robot

WIDE, HIGH, FINE = 640, 360, 4
FOCAL, EYE, HORIZON = 686.0, 3.4, 100.0
FAR, NEAR = (230, 14), (345, 26)
Y25 = next(y for y in range(FAR[0], NEAR[0]) if FAR[1] + (NEAR[1] - FAR[1]) * (y - FAR[0]) // (NEAR[0] - FAR[0]) == 25)
MIDDLE = 320      # Whatever does not walk is put at this place across too, which is on the floor people walk on.
UP = turn_x(-math.pi / 2)


def spot(x, y, z):
    """Where a place in the hall is in the room, in units."""
    return WIDE / 2 + FOCAL * x / z, HORIZON + FOCAL * (EYE - y) / z


# --- numbers with no order to see, the same every time ---

def grain(*key):
    h = 2166136261
    for k in key:
        h = ((h ^ (int(k) & 0xffffffff)) * 16777619) & 0xffffffff
    h ^= h >> 15
    h = (h * 0x2c1b3c6d) & 0xffffffff
    h ^= h >> 12
    return ((h * 0x297a2d39) & 0xffffffff) / 4294967296.0


def cloud(x, y, seed):
    i, j = math.floor(x), math.floor(y)
    u, v = x - i, y - j
    u, v = u * u * (3 - 2 * u), v * v * (3 - 2 * v)
    a, b = grain(i, j, seed), grain(i + 1, j, seed)
    c, d = grain(i, j + 1, seed), grain(i + 1, j + 1, seed)
    return (a + (b - a) * u) * (1 - v) + (c + (d - c) * u) * v


def clouds(x, y, seed, times=4):
    total = most = 0.0
    k = 1.0
    for n in range(times):
        total += k * cloud(x, y, seed + n)
        most += k
        x, y, k = x * 2.03 + 7.1, y * 2.03 + 3.7, k * 0.5
    return total / most


# --- what things are made of: colour (linear), light of its own, shine, how worn ---

STUFF = {
    "floor": ((0.115, 0.12, 0.135), 0, 0.34, 0.5), "wall": ((0.16, 0.17, 0.2), 0, 0, 0.5),
    "rib": ((0.1, 0.11, 0.14), 0, 0.06, 0.4), "dark": ((0.03, 0.032, 0.04), 0, 0.05, 0.3),
    "steel": ((0.3, 0.32, 0.36), 0, 0.18, 0.4), "brass": ((0.55, 0.33, 0.1), 0, 0.28, 0.35),
    "rust": ((0.5, 0.17, 0.045), 0, 0.03, 0.6), "wood": ((0.26, 0.125, 0.05), 0, 0.05, 0.5),
    "wood2": ((0.17, 0.078, 0.032), 0, 0.03, 0.5), "cream": ((0.68, 0.58, 0.42), 0, 0, 0.3),
    "red": ((0.46, 0.06, 0.035), 0, 0, 0.3), "teal": ((0.035, 0.3, 0.3), 0, 0, 0.3),
    "violet": ((0.2, 0.12, 0.33), 0, 0, 0.3), "ochre": ((0.6, 0.31, 0.05), 0, 0, 0.3),
    "cloth": ((0.34, 0.27, 0.19), 0, 0, 0.5), "leaf": ((0.06, 0.2, 0.05), 0, 0.04, 0.5),
    "clay": ((0.4, 0.16, 0.08), 0, 0, 0.4), "glass": ((0.05, 0.16, 0.17), 0, 0.35, 0.0),
    "warm": ((1.0, 0.66, 0.3), 5.0, 0, 0), "bulb": ((1.0, 0.6, 0.24), 3.4, 0, 0),
    "cool": ((0.3, 0.95, 1.0), 2.2, 0, 0), "space": ((0, 0, 0), 1.0, 0, 0), "hall": ((0.4, 0.85, 0.9), 0.9, 0, 0),
    "paint": ((0.55, 0.3, 0.03), 0, 0.05, 0.7),
}

# The lamps that light the hall: place, how wide, colour, strength.
LAMPS = [
    ((-5.0, 7.6, 4.0), 1.6, (1.0, 0.82, 0.6), 88.0),      # The great key light, over the eye's left shoulder.
    ((-0.6, 4.3, 23.2), 2.6, (0.32, 0.75, 1.0), 46.0),    # The window.
    ((-3.3, 3.25, 15.6), 0.25, (1.0, 0.62, 0.28), 7.5),   # Under the awnings.
    ((2.55, 3.25, 15.6), 0.25, (1.0, 0.62, 0.28), 7.5),
    ((4.7, 3.6, 11.0), 0.25, (1.0, 0.66, 0.34), 7.0),     # Over the bench.
    ((-7.3, 4.2, 20.5), 0.4, (0.35, 0.9, 1.0), 8.0),
    ((7.6, 2.2, 21.0), 0.5, (0.3, 0.9, 1.0), 10.0),       # The passage at the right.
]


class Hall:
    """The faces of the hall, each with its stuff and the piece it belongs to."""

    def __init__(self):
        self.faces, self.piece = [], "hall"

    def put(self, faces):
        self.faces += [(points, stuff, self.piece) for points, stuff in faces]

    def at(self, faces, x, y, z, turn=None, scale=1.0):
        self.put(moved(faces, (x, y, z), scale, turn))


def turned(profile, stuff, sides=28):
    """A thing turned on a lathe that stands up: rows of (height, radius)."""
    return moved(lathe(profile, stuff, sides, (True, True)), turn=UP)


def jar(stuff, high, wide, lid="brass"):
    return turned([(0, wide * .8), (high * .06, wide), (high * .7, wide), (high * .85, wide * .62)], stuff, 20) \
        + turned([(high * .85, wide * .7), (high, wide * .7), (high * 1.04, wide * .3)], lid, 20)


def pot(stuff, high, wide):
    return turned([(0, wide * .5), (high * .2, wide * .85), (high * .5, wide), (high * .78, wide * .7),
                   (high * .88, wide * .5), (high, wide * .62)], stuff, 24)


def crate(x, y, z, w, h, d, stuff, trim, turn=0.0):
    """A crate with a frame of battens, standing at (x, y, z) by the middle of its foot."""
    t = min(w, h, d) * 0.09
    out = box((-w / 2, 0, -d / 2), (w / 2, h, d / 2), stuff)
    for sx in (-1, 1):
        for sz in (-1, 1):
            cx, cz = sx * (w / 2 - t / 2), sz * (d / 2 - t / 2)
            out += box((cx - t * .8, -0.001, cz - t * .8), (cx + t * .8, h + .012, cz + t * .8), trim)
    for sz in (-1, 1):
        for y0 in (0, h - t * 1.6):
            cz = sz * d / 2
            out += box((-w / 2, y0, cz - t * .3), (w / 2, y0 + t * 1.6, cz + t * .3), trim)
        slope = tube((-w / 2 + t, t, sz * d / 2), (w / 2 - t, h - t, sz * d / 2), t * .7, trim, 4)
        out += slope
    return moved(out, (x, y, z), turn=turn_y(turn))


def stall(hall, x, z, wide, stripes, goods, name):
    """A stall: a counter, posts and a striped awning (the piece `name`, which is in front of who sells), and shelves."""
    x0, x1 = x - wide / 2, x + wide / 2
    hall.piece = name
    hall.put(box((x0, 0.08, z), (x1, 0.98, z + .7), "wood"))
    hall.put(box((x0 - .06, 0, z - .05), (x1 + .06, .1, z + .75), "wood2"))
    hall.put(box((x0 - .12, .98, z - .14), (x1 + .12, 1.07, z + .8), "wood2"))
    hall.put(tube((x0 - .12, 1.02, z - .15), (x1 + .12, 1.02, z - .15), .03, "brass", 10))
    n = 6
    for i in range(n):
        a = x0 + (i + .08) * wide / n
        b = x0 + (i + .92) * wide / n
        hall.put(box((a, .2, z - .035), (b, .88, z), "wood2"))
        hall.put(box((a + .05, .26, z - .06), (b - .05, .82, z - .02), "dark" if i in (1, 4) else "wood"))
    for px in (x0 - .02, x1 + .02):
        hall.put(tube((px, 1.0, z + .05), (px, 3.3, z + .05), .045, "brass", 12))
        hall.at(turned([(0, .02), (.05, .08), (.12, .08), (.2, .01)], "brass", 14), px, 3.3, z + .05)
    # The awning: strips of cloth over a curve, with a scalloped edge.
    strips = 12
    curve = [(z + 1.7, 3.95), (z + 1.0, 3.86), (z + .3, 3.62), (z - .25, 3.28), (z - .42, 3.1)]
    for i in range(strips):
        a, b = x0 - .25 + i * (wide + .5) / strips, x0 - .25 + (i + 1) * (wide + .5) / strips
        stuff = stripes[i % 2]
        for (za, ya), (zb, yb) in zip(curve, curve[1:]):
            hall.put([([(a, ya, za), (b, ya, za), (b, yb, zb), (a, yb, zb)], stuff)])
        zb, yb = curve[-1]
        r = (b - a) / 2
        edge = [((a + b) / 2 - r * math.cos(t * math.pi / 10), yb - .06 - r * .95 * math.sin(t * math.pi / 10), zb)
                for t in range(11)]
        hall.put([([(a, yb, zb)] + edge + [(b, yb, zb)], stuff)])
    hall.put(tube((x0 - .25, 3.1, z - .43), (x1 + .25, 3.1, z - .43), .025, "brass", 8))
    # On the counter, at its two ends: who sells stands between.
    for i, (faces, gx, gz) in enumerate(goods):
        hall.at(faces, x + gx, 1.07, z + gz)
    hall.piece = "hall"
    hall.put(box((x0, 0, z + 2.3), (x1, 3.7, z + 2.4), "wood2"))
    for k in range(3):
        y = 1.35 + k * .72
        hall.put(box((x0 + .05, y, z + 1.95), (x1 - .05, y + .05, z + 2.3), "wood"))
        at, i = x0 + .2, 0
        while at < x1 - .2:
            s = grain(int(x * 10), k, i, 5)
            kind = int(grain(int(x * 10), k, i, 6) * 6)
            stuff = ("teal", "clay", "ochre", "violet", "cream", "red")[int(grain(int(x * 10), k, i, 7) * 6)]
            w = .09 + .07 * s
            thing = jar("glass" if kind == 0 else stuff, .3 + .2 * s, w) if kind < 2 else pot(stuff, .28 + .22 * s, w * 1.2) \
                if kind < 4 else box((-w, 0, -w), (w, .22 + .25 * s, w), stuff)
            hall.at(thing, at + w, y + .05, z + 2.1)
            at += 2 * w + .06
            i += 1
    hall.put(moved(turned([(0, .02), (.1, .16), (.2, .19), (.22, .05), (.3, .03)], "brass"), (x, 3.2, z + .7)))
    hall.put(moved(turned([(0, .02), (.03, .09), (.08, .11), (.12, .06)], "warm"), (x, 3.13, z + .7)))


def fern(hall, x, y, z, big, seed):
    """Leaves out of a pot, each a strip that bends over."""
    for i in range(26):
        a = i * 2.399963 + seed
        long = big * (.65 + .5 * grain(seed, i, 1))
        lean = .35 + .75 * grain(seed, i, 2)
        side = (-math.sin(a), 0.0, math.cos(a))
        rows = []
        for k in range(7):
            t = k / 6
            out = long * lean * t
            rise = long * (t * 1.15 - .75 * lean * t * t)
            w = big * .075 * math.sin(math.pi * (.12 + .88 * t)) + .002
            c = (x + out * math.cos(a), y + rise, z + out * math.sin(a))
            rows.append((add(c, mul(side, w)), sub(c, mul(side, w))))
        for (a0, a1), (b0, b1) in zip(rows, rows[1:]):
            hall.put([([a0, a1, b1, b0], "leaf")])


def build():
    hall = Hall()
    put, at = hall.put, hall.at
    # The shell of the hall.
    put([([(-14, 0, 4), (14, 0, 4), (14, 0, 25), (-14, 0, 25)], "floor")])
    put([([(-9, 0, 4), (-9, 0, 25), (-9, 9, 25), (-9, 9, 4)], "wall"), ([(9, 0, 4), (9, 9, 4), (9, 9, 25), (9, 0, 25)], "wall")])
    put([([(-14, 8, 4), (-14, 8, 25), (14, 8, 25), (14, 8, 4)], "dark")])
    # The far wall, with a round hole for the window.
    cx, cy, r, n = -.6, 4.05, 2.75, 72
    ring = [(cx + r * math.cos(2 * math.pi * i / n), cy + r * math.sin(2 * math.pi * i / n)) for i in range(n)]
    for i in range(n):
        a, b = ring[i], ring[(i + 1) % n]

        def rim(p):
            dx, dy = p[0] - cx, p[1] - cy
            k = min((9.2 - cx * (1 if dx > 0 else -1)) / abs(dx) if abs(dx) > 1e-9 else 1e9,
                    ((8.2 - cy) if dy > 0 else cy + .2) / abs(dy) if abs(dy) > 1e-9 else 1e9)
            return (cx + dx * k, cy + dy * k, 24.0)
        put([([(a[0], a[1], 24.0), (b[0], b[1], 24.0), rim(b), rim(a)], "wall")])
    put([([(cx - 4, cy - 4, 24.9), (cx + 4, cy - 4, 24.9), (cx + 4, cy + 4, 24.9), (cx - 4, cy + 4, 24.9)], "space")])
    for radius, depth, thick, stuff in ((r + .1, 23.8, .2, "steel"), (r + .42, 23.9, .12, "brass"), (r * .62, 24.4, .05, "rib")):
        rows = []
        for i in range(n):
            a = 2 * math.pi * i / n
            rows.append([(cx + (radius + thick * math.cos(t)) * math.cos(a), cy + (radius + thick * math.cos(t)) * math.sin(a),
                          depth + thick * math.sin(t)) for t in [2 * math.pi * k / 12 for k in range(12)]])
        put(ring_solid(rows + [rows[0]], stuff, (False, False)))
    for i in range(8):
        a = math.pi * (i + .5) / 4
        put(tube((cx + r * .62 * math.cos(a), cy + r * .62 * math.sin(a), 24.4), (cx + r * math.cos(a), cy + r * math.sin(a), 24.4),
                 .055, "rib", 8))
    for i in range(24):
        a = 2 * math.pi * i / 24
        put(tube((cx + (r + .42) * math.cos(a), cy + (r + .42) * math.sin(a), 23.7),
                 (cx + (r + .42) * math.cos(a), cy + (r + .42) * math.sin(a), 23.95), .05, "steel", 8))
    # Ribs and panels of the far wall, and a dado.
    for x in (-8.6, -6.6, -4.4, 3.2, 5.4):
        put(box((x - .16, 0, 23.6), (x + .16, 8, 24), "rib"))
        put(box((x - .05, .3, 23.55), (x + .05, 7.6, 23.6), "steel"))
    put(box((-9, 0, 23.75), (5.4, 1.1, 24), "rib"))
    put(box((-9, 1.1, 23.7), (5.4, 1.18, 24), "brass"))
    # A passage in the far wall at the right, lit from within.
    put(box((5.75, 0, 23.93), (8.35, 3.5, 23.97), "hall"))
    for x in (5.65, 8.45):
        put(box((x - .16, 0, 23.4), (x + .16, 3.6, 24), "rust"))
    put(box((5.5, 3.5, 23.4), (8.6, 3.95, 24), "rust"))
    put(box((5.7, 3.62, 23.36), (8.4, 3.82, 23.4), "dark"))
    for k in range(5):
        put(box((5.8, .5 + k * .66, 23.88), (8.3, .56 + k * .66, 23.95), "rib"))
    # Pipes and beams under the roof, and ribs on the side walls.
    for side in (-1, 1):
        for k, (x, y, rad, stuff) in enumerate(((8.3, 5.9, .28, "rust"), (7.7, 6.35, .16, "steel"), (8.55, 5.3, .13, "brass"),
                                                (7.25, 6.45, .1, "teal"))):
            put(tube((side * x, y, 5), (side * x, y, 24), rad, stuff, 18))
            for z in range(8, 24, 3):
                put(tube((side * x, y, z + k * .4), (side * x, y, z + .14 + k * .4), rad * 1.25, "steel", 18))
        for z in (12.5, 15.5, 18.5, 21.5):
            put(box((side * 8.8 - .2, 0, z - .2), (side * 8.8 + .2, 8, z + .2), "rib"))
    for z in (13.2, 17.4, 21.6):
        put(box((-9, 5.62 + (z - 13.2) * .1, z - .16), (9, 6.0 + (z - 13.2) * .1, z + .16), "rib"))
        put(box((-9, 5.56 + (z - 13.2) * .1, z - .24), (9, 5.62 + (z - 13.2) * .1, z + .24), "steel"))
    # Strings of bulbs between the stalls.
    for (ax, ay, az), (bx, by, bz), dip in (((-8.6, 5.2, 19), (-.6, 5.5, 17.4), 1.0), ((-.6, 5.5, 17.4), (8.6, 5.1, 19), 1.05),
                                            ((-6.4, 5.0, 13.2), (.2, 5.55, 13.2), .8), ((.2, 5.55, 13.2), (6.4, 4.9, 13.2), .85)):
        steps, last = 34, None
        for i in range(steps + 1):
            t = i / steps
            p = (ax + (bx - ax) * t, ay + (by - ay) * t - dip * 4 * t * (1 - t), az + (bz - az) * t)
            if last:
                put(tube(last, p, .012, "dark", 5, caps=(False, False)))
            if i % 3 == 1:
                at(turned([(-.15, .01), (-.12, .045), (-.07, .055), (-.02, .025)], "bulb", 12), *p)
                at(turned([(-.03, .03), (.02, .03)], "dark", 8), *p)
            last = p
    # The two stalls.
    stall(hall, -3.3, 15.0, 3.3, ("violet", "cream"), [
        (jar("glass", .42, .13), -1.42, .3), (jar("ochre", .3, .11), -1.12, .5), (pot("clay", .3, .13), 1.42, .35),
        (jar("teal", .24, .1), 1.16, .16)], "stall_left")
    stall(hall, 2.55, 15.0, 3.1, ("teal", "cream"), [
        (pot("teal", .36, .15), -1.3, .35), (jar("glass", .3, .1), -1.02, .2), (jar("glass", .46, .12), 1.34, .4),
        (pot("ochre", .22, .12), 1.08, .2)], "stall_right")
    # The bench at the right, heavy and full of tools, with its lamp.
    hall.piece = "bench"
    put(box((3.0, .86, 10.6), (6.6, 1.04, 11.6), "wood"))
    put(box((2.94, .88, 10.54), (6.6, .94, 10.6), "steel"))
    for x in (3.15, 4.9, 6.4):
        put(box((x, 0, 10.68), (x + .22, .86, 10.9), "wood2"))
    put(box((3.15, .5, 10.72), (6.6, .6, 11.4), "wood2"))
    put(box((3.4, .1, 10.8), (4.7, .47, 11.4), "rust"))
    put(box((3.45, .22, 10.77), (4.65, .27, 10.8), "steel"))
    at(crate(0, 0, 0, .6, .32, .5, "wood", "wood2"), 5.6, .6 - .5, 11.0)
    at(jar("clay", .2, .1), 5.3, .6, 10.95)
    # A turbine being mended, a vice and a jar of spanners.
    at(moved(lathe([(-.3, .1), (-.26, .2), (-.1, .24), (.1, .2), (.24, .24), (.3, .22)], "steel", 30, (True, True)),
             turn=turn_y(1.1)), 3.42, 1.3, 11.05)
    at(moved(lathe([(.3, .06), (.36, .09), (.46, .02)], "brass", 24, (True, True)), turn=turn_y(1.1)), 3.42, 1.3, 11.05)
    # Its bands, and the blades in its mouth, which is toward the eye.
    for z, rad in ((-.27, .205), (-.02, .245), (.2, .245)):
        at(moved(lathe([(z - .025, rad), (z - .02, rad + .018), (z + .02, rad + .018), (z + .025, rad)], "brass", 30, (True, True)),
                 turn=turn_y(1.1)), 3.42, 1.3, 11.05)
    at(moved(lathe([(-.315, .17), (-.3, .17)], "dark", 30, (True, True)), turn=turn_y(1.1)), 3.42, 1.3, 11.05)
    for i in range(10):
        a = 2 * math.pi * i / 10
        c, e = (.05 * math.cos(a), .05 * math.sin(a)), (.165 * math.cos(a + .35), .165 * math.sin(a + .35))
        at(moved(tube((c[0], c[1], -.325), (e[0], e[1], -.325), .013, "steel", 6), turn=turn_y(1.1)), 3.42, 1.3, 11.05)
    at(moved(lathe([(-.36, .015), (-.33, .05), (-.31, .055)], "brass", 20, (True, True)), turn=turn_y(1.1)), 3.42, 1.3, 11.05)
    put(box((3.2, 1.04, 10.9), (3.64, 1.1, 11.2), "dark"))
    at(turned([(0, .09), (.22, .1), (.24, .08)], "red", 20), 6.05, 1.04, 11.2)
    for i in range(5):
        a = i * 1.3
        put(tube((6.05, 1.1, 11.2), (6.05 + .1 * math.cos(a), 1.5 + .05 * (i % 3), 11.2 + .08 * math.sin(a)), .014, "steel", 6))
    hall.piece = "hall"
    # The lamp over the bench hangs behind who works there.
    put(tube((4.7, 3.7, 12.6), (4.7, 6.2, 12.6), .015, "dark", 6))
    at(turned([(0, .34), (.05, .33), (.2, .16), (.3, .07), (.36, .05)], "rust", 32), 4.7, 3.55, 12.6)
    at(turned([(0, .02), (.02, .14), (.08, .17), (.1, .1)], "warm", 24), 4.7, 3.5, 12.6)
    # Behind the bench: a tall rack of parts and barrels.
    for x in (4.2, 5.9, 7.6):
        put(box((x, 0, 14.2), (x + .1, 3.1, 14.3), "steel"))
    for k in range(4):
        y = .4 + k * .8
        put(box((4.2, y, 13.8), (7.7, y + .06, 14.4), "steel"))
        at_x, i = 4.45, 0
        while at_x < 7.5:
            s = grain(k, i, 91)
            stuff = ("rust", "steel", "ochre", "teal", "wood", "brass")[int(grain(k, i, 92) * 6)]
            w = .12 + .12 * s
            at(box((-w, 0, -.2), (w, .25 + .3 * s, .2), stuff) if i % 3 else turned([(0, w), (.4 + .1 * s, w), (.44 + .1 * s, w * .6)], stuff, 24),
               at_x + w, y + .06, 14.05)
            at_x += 2 * w + .08
            i += 1
    # The step the warden's desk stands on, and what is about it.
    put(box((-6.4, 0, 10.7), (-2.75, .14, 12.4), "rib"))
    put(box((-6.4, .1, 10.66), (-2.72, .145, 10.72), "paint"))
    put(tube((-5.9, .14, 13.0), (-5.9, 2.9, 13.0), .05, "steel", 14))
    put(box((-6.5, 2.0, 12.9), (-5.2, 2.9, 12.98), "dark"))
    put(box((-6.55, 1.95, 12.92), (-5.15, 2.95, 13.02), "rust"))
    # Crates, barrels and a plant along the walls and by the window.
    put(crate(-1.1, 0, 21.6, 1.2, .9, .9, "wood", "wood2", .2))
    put(crate(-1.0, .9, 21.6, .8, .6, .7, "rust", "steel", -.15))
    put(crate(.35, 0, 21.9, .9, .7, .8, "teal", "steel", -.3))
    for x, z, h, stuff in ((6.1, 19.0, 1.1, "rust"), (6.9, 19.6, 1.1, "steel"), (-7.6, 18.2, 1.2, "ochre"), (-6.9, 18.9, 1.1, "rust")):
        at(turned([(0, .36), (.03, .4), (h * .3, .4), (h * .32, .43), (h * .36, .4), (h * .64, .4), (h * .66, .43), (h * .7, .4),
                   (h, .4), (h + .02, .36)], stuff, 36), x, 0, z)
    # What stands before the walkers. Each piece is drawn again over them.
    hall.piece = "pillar"
    at(turned([(0, .62), (.3, .62), (.42, .46), (8, .46)], "rib", 40), -4.35, 0, 8.6)
    for y in (.75, 1.5, 2.6, 3.7):
        at(turned([(0, .475), (.03, .5), (.12, .5), (.15, .475)], "brass", 40), -4.35, y, 8.6)
    hall.piece = "crates"
    put(crate(3.75, 0, 8.7, 1.1, .62, .8, "wood", "wood2", .16))
    put(crate(3.95, .62, 8.75, .7, .42, .6, "rust", "steel", -.2))
    hall.piece = "planter"
    at(turned([(0, .3), (.05, .34), (.4, .42), (.46, .46), (.52, .46), (.52, .38), (.44, .36)], "clay", 40), 2.25, 0, 8.55)
    fern(hall, 2.25, .44, 8.55, .72, 11)
    hall.piece = "rail"
    for x in (-3.3, -2.3, -1.3):
        at(turned([(0, .13), (.04, .13), (.06, .045), (.8, .045), (.84, .08), (.9, .08), (.95, .02)], "brass", 24), x, 0, 8.5)
    for a, b in ((-3.3, -2.3), (-2.3, -1.3)):
        last = None
        for i in range(15):
            t = i / 14
            p = (a + (b - a) * t, .8 - .22 * 4 * t * (1 - t), 8.5)
            if last:
                put(tube(last, p, .032, "red", 10, caps=(False, False)))
            last = p
    return hall.faces


# --- the light ---

_scene = {}


def _space(d, o):
    """What is seen through the window: dark sky, stars and a blue world."""
    x, y = d[0] / d[2], d[1] / d[2]
    wx, wy, wr = (x + .056) / .135, (y - .0) / .135, 0
    wx, wy = (x + .068) / .112, (y + .012) / .112
    q = wx * wx + wy * wy
    c = (.004, .008, .016)
    neb = clouds(x * 14 + 9, y * 14, 33)
    c = (c[0] + .02 * max(0, neb - .45), c[1] + .07 * max(0, neb - .42), c[2] + .11 * max(0, neb - .4))
    if q < 1:
        wz = math.sqrt(1 - q)
        lit = max(0.0, -.62 * wx + .55 * wy + .56 * wz)
        u, v = math.atan2(wx, wz) * 2.1 + 4, wy * 2.4
        land = clouds(u, v, 71, 5)
        base = (.012, .15, .26) if land < .5 else (.42, .19, .06) if land < .6 else (.2, .1, .04)
        mist = max(0.0, min(1.0, (clouds(u * 1.3 + 5, v * 2.4, 80, 5) - .57) * 6))
        base = tuple(b + (.72 - b) * mist for b in base)
        edge = (1 - wz) ** 3
        return tuple(b * lit * 2.7 + e * edge * (lit * 1.4 + .05) for b, e in zip(base, (.1, .5, 1.0)))
    halo = max(0.0, 1 - (math.sqrt(q) - 1) * 9)
    side = max(0.0, (-.62 * wx + .55 * wy) / math.sqrt(q) * .8 + .3)
    c = tuple(a + b * halo ** 2 * side * .5 for a, b in zip(c, (.1, .5, 1.0)))
    gx, gy = math.floor(x * 900), math.floor(y * 900)
    if grain(gx, gy, 5) > .9972:
        k = grain(gx, gy, 6) ** 2 * 1.6
        c = tuple(a + k * b for a, b in zip(c, (.9, .95, 1.0)))
    return c


def _worn(stuff, p, n, colour, how):
    """The stuff's colour at a place: seams, stains and scratches."""
    if abs(n[1]) > .7:
        u, v = p[0], p[2]
    elif abs(n[0]) > .7:
        u, v = p[2], p[1]
    else:
        u, v = p[0], p[1]
    k = 1.0
    if stuff == "floor":
        tu, tv = u / 1.15 + 40, v / 1.15 + 40
        i, j = math.floor(tu), math.floor(tv)
        fu, fv = tu - i, tv - j
        k = .82 + .36 * grain(i, j, 3)
        if min(fu, 1 - fu, fv, 1 - fv) < .014:
            return mul(colour, .28)
        d = math.hypot(p[0] + .2, (p[2] - 12.2) * 1.0)
        if 2.0 < d < 2.14 or 2.24 < d < 2.28:
            if clouds(u * 5, v * 5, 12) > .4:
                return mul((.42, .22, .04), k * .8)
        k *= .7 + .6 * clouds(u * 1.7, v * 1.7, 21)
        return mul(colour, k)
    if stuff == "wall":
        tu, tv = u / 1.1 + 40, v / 1.5 + 40
        i, j = math.floor(tu), math.floor(tv)
        fu, fv = tu - i, tv - j
        if min(fu, 1 - fu) < .016 or min(fv, 1 - fv) < .012:
            return mul(colour, .35)
        k = .85 + .3 * grain(i, j, 4)
        if min(abs(fu - .06), abs(fu - .94)) < .014 and min(abs(fv - .05), abs(fv - .95)) < .011:
            k *= 1.7
    elif stuff in ("wood", "wood2"):
        long, wide = (u, v) if abs(n[1]) > .7 or stuff == "wood2" else (v, u)
        k = .7 + .6 * clouds(long * 1.5, wide * 22, 44, 3)
        if (wide / .17) % 1 < .05:
            k *= .5
    stain = clouds(u * 2.3 + 3, v * 2.3, 55, 4)
    return mul(colour, k * (1 - how * .75 * max(0.0, min(1.0, (stain - .42) * 3.2))))


def _light(p, n, key, soft):
    """The light that falls on a place, by colour."""
    tree = _scene["tree"]
    r = g = b = 0.0
    start = add(p, mul(n, .004))
    own, turn = key >> 4, key & 15      # The pixel, and which of its rays this is: they share the lamp out between them.
    for i, (place, wide, colour, power) in enumerate(LAMPS):
        a = 2 * math.pi * (grain(own, i, 1) + turn * .618034)
        z = 2 * ((grain(own, i, 2) + (turn + .5) / SHARP) % 1) - 1
        s = math.sqrt(1 - z * z) * wide
        to = (place[0] + s * math.cos(a) - p[0], place[1] + s * math.sin(a) - p[1], place[2] + z * wide * .3 - p[2])
        far = math.sqrt(dot(to, to))
        d = mul(to, 1 / far)
        fall = dot(n, d)
        if fall <= 0:
            continue
        k = power * fall / (far * far + (9.0 if i == 1 else 1.0)) * (2.4 if i < 2 else 1.0)
        if k < .004 or tree.blocked(start, d, far - .3):
            continue
        r, g, b = r + k * colour[0], g + k * colour[1], b + k * colour[2]
    # The light of the hall itself, less where things are close about the place.
    if soft:
        u, v = frame(n)
        a, z = 2 * math.pi * (grain(own, 91) + turn * .618034), (grain(own, 92) + (turn + .5) / SHARP) % 1
        s = math.sqrt(z)
        d = add(add(mul(u, s * math.cos(a)), mul(v, s * math.sin(a))), mul(n, math.sqrt(1 - z)))
        got = tree.hit(start, d, 2.6)
        open_ = 1.0 if not got else (got[0] / 2.6) ** .7
    else:
        open_ = .6
    up = .5 + .5 * n[1]
    r += open_ * (.036 + .058 * up)
    g += open_ * (.045 + .064 * up)
    b += open_ * (.075 + .08 * up)
    return r, g, b


def _see(o, d, key, deep=0):
    """(colour, number of the piece's face, distance) along a ray."""
    got = _scene["tree"].hit(o, d, 200.0)
    if not got:
        return (.004, .006, .012), -1, 99.0
    far, i = got
    stuff, n = _scene["what"][i]
    colour, glow, shine, how = STUFF[stuff]
    p = add(o, mul(d, far))
    if stuff == "space":
        return _space(d, o), i, far
    if glow:
        k = glow
        if stuff == "hall":
            k *= .25 + .75 * max(0.0, 1 - abs(p[0] - 7.05) / 1.6) * (.4 + p[1] * .22)
        return mul(colour, k), i, far
    if dot(n, d) > 0:
        n = mul(n, -1)
    c = _worn(stuff, p, n, colour, how)
    l = _light(p, n, key, not deep)
    out = [c[k] * l[k] for k in range(3)]
    if shine:
        facing = -dot(n, d)
        rough = .035 if stuff == "floor" else .09
        jog = tuple(rough * (grain(key, k, 77) - .5) for k in range(3))
        if stuff == "floor":
            jog = add(jog, (0.0, 0.0, .02 * (clouds(p[0] * 3, p[2] * 3, 60) - .5)))
        m = unit(add(n, jog))
        back = unit(sub(d, mul(m, 2 * dot(d, m))))
        k = shine * (.35 + .65 * (1 - facing) ** 3) * (1.7 if stuff == "floor" else 1.0)
        if not deep and dot(back, n) > 0:
            seen = _see(add(p, mul(n, .004)), back, key + 240000176, 1)[0]
            tint = (1, 1, 1) if stuff in ("floor", "glass") else tuple(min(1.0, x * 2.2) for x in colour)
            for j in range(3):
                out[j] += k * seen[j] * tint[j]
    haze = 1 - math.exp(-max(0.0, far - 10) * .012)
    air = (.05, .1, .14)
    return tuple(a + (b - a) * haze for a, b in zip(out, air)), i, far


SHARP = 4                 # Rays through each pixel, and how far down it each is (they are evenly spread across it).
DOWN = (1, 3, 0, 2)


def _ray(u, v):
    return unit(((u - WIDE / 2) / FOCAL, (HORIZON - v) / FOCAL, 1.0))


def _line(y):
    row, pieces = [], bytearray()
    for x in range(WIDE * FINE):
        r = g = b = 0.0
        votes = {}
        for s in range(SHARP):
            u = (x + (s + .5) / SHARP) / FINE
            v = (y + (DOWN[s] + .5) / SHARP) / FINE
            c, i, _ = _see((0, EYE, 0), _ray(u, v), (y * 10007 + x) * 16 + s)
            # Each ray is held to white before the mean is taken, so that the edge of a lamp is smooth.
            r, g, b = r + min(c[0], 1.6), g + min(c[1], 1.6), b + min(c[2], 1.6)
            what = _scene["piece"][i] if i >= 0 else 0
            votes[what] = votes.get(what, 0) + 1
        row += (r / SHARP, g / SHARP, b / SHARP)
        pieces.append(max(votes, key=lambda k: (votes[k], k)))
    return row, bytes(pieces)


def tone(c):
    """A linear colour as the screen's 0 to 255, with the brightest parts eased in."""
    x = max(0.0, c * 1.18)
    x = x * (1 + x * .16) / (1 + x * .75)
    return 255 * min(1.0, x) ** (1 / 2.2)


DITHER = (0, 8, 2, 10, 12, 4, 14, 6, 3, 11, 1, 9, 15, 7, 13, 5)


def _glows():
    """The bright things' halos on the picture: (u, v, reach, colour)."""
    out = [(*spot(-3.3, 3.17, 15.7), 34, (1.0, .58, .24), .32), (*spot(2.55, 3.17, 15.7), 34, (1.0, .58, .24), .32),
           (*spot(4.7, 3.52, 12.6), 52, (1.0, .6, .27), .42), (*spot(-.6, 4.05, 24), 120, (.1, .42, .62), .11),
           (*spot(7.05, 1.8, 24), 60, (.15, .7, .8), .16)]
    for points, stuff, _ in _scene["faces"]:
        if stuff == "bulb" and len(points) > 4 and normal(points)[1] > .5:
            q = points[0]
            out.append((*spot(*q), 9, (1.0, .52, .18), .3))
    return out


def _calm(y):
    """A line with the speckle of the light taken out: the mean of the pixels about each that are of nearly its colour."""
    lines, reach = _scene["lines"], _scene["reach"]
    about = [(j, lines[y + j * reach][0]) for j in (-2, -1, 0, 1, 2) if 0 <= y + j * reach < len(lines)]
    here, piece = lines[y]
    wide, out = len(here) // 3, []
    steps = [i * reach * 3 for i in (-2, -1, 0, 1, 2)]
    for x in range(wide):
        at = x * 3
        r, g, b = here[at], here[at + 1], here[at + 2]
        # Colours are held against each other by how far apart they look: a dark place shows a small difference.
        k = 3.6 / (reach * (r + g + b + .06))
        k *= k
        wr = wg = wb = whole = 0.0
        for _, line in about:
            for i in steps:
                q = at + i
                if q < 0 or q >= wide * 3:
                    continue
                pr, pg, pb = line[q], line[q + 1], line[q + 2]
                w = 1 - k * ((pr - r) ** 2 + (pg - g) ** 2 + (pb - b) ** 2)
                if w > 0:
                    whole += w
                    wr, wg, wb = wr + w * pr, wg + w * pg, wb + w * pb
        out += (wr / whole, wg / whole, wb / whole)
    return out, piece


def paint(palette):
    """The hall as rows of palette entries, and which piece each pixel is of."""
    faces = build()
    triangles, what, piece = [], [], []
    names = ["hall"] + sorted({f[2] for f in faces} - {"hall"})
    for points, stuff, of in faces:
        n = normal(points)
        n = unit(n)
        for k in range(1, len(points) - 1):
            triangles.append((points[0], points[k], points[k + 1]))
            what.append((stuff, n))
            piece.append(names.index(of))
    triangles = [tuple(tuple(map(float, p)) for p in t) for t in triangles]
    _scene.update(tree=Tree(triangles), what=what, piece=piece, faces=faces)
    print("room: %d triangles" % len(triangles), flush=True)
    lines = share(_line, HIGH * FINE, 4)
    for reach in (1, 2):
        _scene["lines"], _scene["reach"] = lines, reach
        lines = share(_calm, HIGH * FINE, 8)
    glows = _glows()
    near = png.Nearest(palette, range(1, 224))
    _scene["lines"], _scene["near"], _scene["glows"] = lines, near, glows
    rows = share(_ink, HIGH * FINE, 8)
    return rows, [p for _, p in lines], names


def _ink(y):
    line, _ = _scene["lines"][y]
    near, out = _scene["near"], bytearray()
    v = (y + .5) / FINE
    glows = [(gu, reach, c, k * math.exp(-((v - gv) / reach) ** 2 * 3)) for gu, gv, reach, c, k in _scene["glows"]
             if abs(v - gv) < reach * 1.4]
    for x in range(WIDE * FINE):
        u = (x + .5) / FINE
        c = [line[x * 3], line[x * 3 + 1], line[x * 3 + 2]]
        for gu, reach, gc, k in glows:
            if abs(u - gu) < reach * 1.4:
                e = k * math.exp(-((u - gu) / reach) ** 2 * 3)
                c = [c[i] + e * gc[i] for i in range(3)]
        dark = 1 - .32 * (((u - 320) / 380) ** 2 + ((v - 185) / 260) ** 2)
        jog = (DITHER[(y & 3) * 4 + (x & 3)] - 7.5) * .45
        out.append(near(*(max(0, min(255, tone(i * dark) + jog)) for i in c)))
    return out


# --- the actors ---

WAYS = ("s", "n", "e", "w")


def costume(path, sheet, frames, stand, walk=None, talk=None, hit=None):
    """Writes a sprite an actor can wear. `stand` and the others are {way: (from, to)}, or one pair for every way."""
    tags = {}
    for action, runs in (("stand", stand), ("walk", walk or stand), ("talk", talk)):
        if runs is None:
            continue
        for way in WAYS:
            if isinstance(runs, tuple):
                tags["%s_%s" % (action, way)] = {"from": runs[0], "to": runs[1]}
            elif way in runs:
                tags["%s_%s" % (action, way)] = {"from": runs[way][0], "to": runs[way][1]}
                if way == "e":
                    tags["%s_e" % action]["mirror_as"] = "%s_w" % action
    write_json(path, {"format": 1, "sheet": sheet, "frames": frames, "tags": tags})


def pack(pieces, wide=4096):
    """Puts pictures on one sheet, in rows: (rows of the sheet, each picture's corner)."""
    places, x, y, tall = [], 0, 0, 0
    for p in pieces:
        w, h = len(p[0]), len(p)
        if x + w > wide:
            x, y, tall = 0, y + tall, 0
        places.append((x, y))
        x, tall = x + w, max(tall, h)
    most = max(px + len(p[0]) for (px, _), p in zip(places, pieces))
    rows = [bytearray(most) for _ in range(y + tall)]
    for (px, py), p in zip(places, pieces):
        for j, row in enumerate(p):
            rows[py + j][px:px + len(row)] = row
    return rows, places


def _bounds(piece):
    ys = [y for y, row in enumerate(piece) if any(row)]
    xs = [x for x in range(len(piece[0])) if any(row[x] for row in piece)]
    return xs[0], ys[0], xs[-1] + 1, ys[-1] + 1


# The people who stand: Long Ebb sprite, the size of its picture here, the middle of its foot in the room, the lines cut away.
PEOPLE = [("vellid", .62, (178, 211), 551), ("sesh", .62, (430, 214), 600), ("orrow", .78, (574, 247), 584),
          ("warden", .74, (78, 318), 623)]


def _shrunk(i):
    rows, palette, (x0, y0, w, h), size, near = _scene["shrink"][i]
    out = []
    span = 1 / size
    for y in range(int(h * size)):
        row = bytearray()
        ys = [min(h - 1, int((y + k / 3 + 1 / 6) * span)) for k in range(3)]
        for x in range(int(w * size)):
            r = g = b = seen = 0
            for sy in ys:
                line = rows[y0 + sy]
                for k in range(3):
                    e = line[x0 + min(w - 1, int((x + k / 3 + 1 / 6) * span))]
                    if e:
                        c = palette[e]
                        r, g, b, seen = r + c[0], g + c[1], b + c[2], seen + 1
            row.append(near(r / seen, g / seen, b / seen) if seen >= 5 else 0)
        out.append(row)
    return out


def people(ebb, set_, palette):
    near = png.Nearest(palette, range(1, 224))
    for name, size, (u, v), foot in PEOPLE:
        with open(os.path.join(ebb, "sprites/%s.json" % name), encoding="utf-8") as f:
            old = json.load(f)
        _, _, rows, own = png.read(os.path.join(ebb, "sprites", old["sheet"]))
        cuts = sorted({tuple(f["cut"]) for f in old["frames"]}, key=lambda c: (c[1], c[0]))
        _scene["shrink"] = [(rows, own, c, size, near) for c in cuts]
        small = share(_shrunk, len(cuts), 1)
        sheet, places = pack(small)
        png.write(os.path.join(set_, "sprites/%s.png" % name), sheet, palette, True)
        w, h = len(small[0][0]), len(small[0])
        frames = []
        for f in old["frames"]:
            x, y = places[cuts.index(tuple(f["cut"]))]
            frames.append({"cut": [x, y, w, h], "origin": [w // 2 + (MIDDLE - u) * FINE, round(foot * size + (Y25 - v) * FINE)], "ticks": f["ticks"]})
        tags = old["tags"]
        idle, talk = ((tags[t]["from"], tags[t]["to"]) for t in ("idle", "talk"))
        costume(os.path.join(set_, "sprites/%s.json" % name), name + ".png", frames, idle, talk=talk)
        print("room: %s, %d pictures of %d x %d" % (name, len(cuts), w, h), flush=True)


COATS = {"porter": {"Main": "rust", "Grey": "steel", "Black": "dark", "Eye": "cool"},
         "steward": {"Main": "teal", "Grey": "cream", "Black": "dark", "Eye": "cool"},
         "courier": {"Main": "ochre", "Grey": "rib", "Black": "dark", "Eye": "cool"}}
TALL = 352        # Pixels from the walker's foot to the top of its head, at 100 percent.


def _rounded(rows):
    """Faces with a normal at each corner, run on over the edges that are not sharp: (points, stuff, three normals)."""
    faces, about = [], {}
    for points, stuff in rows:
        n = normal(points)
        faces.append((points, stuff, unit(n), n))
        for p in points:
            about.setdefault(tuple(round(c, 4) for c in p), []).append((unit(n), n))
    out = []
    for points, stuff, flat, _ in faces:
        corners = []
        for p in points:
            total = (0.0, 0.0, 0.0)
            for one, whole in about[tuple(round(c, 4) for c in p)]:
                if dot(one, flat) > .68:
                    total = add(total, whole)
            corners.append(unit(total))
        out.append((points, stuff, corners))
    return out


def _between(points, corners, p):
    """The normal at a place of a face, between those of its corners."""
    a, b, c = points
    e, f, g = sub(b, a), sub(c, a), sub(p, a)
    ee, ef, ff, ge, gf = dot(e, e), dot(e, f), dot(f, f), dot(g, e), dot(g, f)
    k = ee * ff - ef * ef or 1e-12
    v, w = (ff * ge - ef * gf) / k, (ee * gf - ef * ge) / k
    return unit(add(add(mul(corners[0], 1 - v - w), mul(corners[1], v)), mul(corners[2], w)))


def _walker(i):
    faces, w, h, ox, oy = _scene["poses"][i]
    tree = Tree([f[0] for f in faces])
    tilt = math.radians(12)
    ahead = (0.0, -math.sin(tilt), -math.cos(tilt))        # The eye is on the robot's +z side, a little above.
    top = (0.0, math.cos(tilt), -math.sin(tilt))
    key, rim = unit((-.55, .8, .62)), unit((.5, .45, -.85))
    k = 4.39 / TALL
    out = []
    for y in range(h):
        row = []
        for x in range(w):
            votes, lit = {}, [0.0, 0.0, 0.0]
            for s in range(4):
                px, py = (x + (s + .5) / 4 - ox) * k, (oy - y - (DOWN[s] + .5) / 4) * k
                o = add(add((px, 0.0, 0.0), mul(top, py)), mul(ahead, -20))
                got = tree.hit(o, ahead)
                if not got:
                    continue
                points, stuff, corners = faces[got[1]]
                n = _between(points, corners, add(o, mul(ahead, got[0])))
                if dot(n, ahead) > 0:
                    n = mul(n, -1)
                p = add(o, mul(ahead, got[0] - .003))
                a = max(0.0, dot(n, key))
                if a and tree.blocked(p, key):
                    a = 0.0
                c = max(0.0, dot(n, rim))
                if c and tree.blocked(p, rim):
                    c = 0.0
                up = .5 + .5 * n[1]
                sheen = max(0.0, dot(unit(sub(key, ahead)), n)) ** 40 * (a > 0)
                votes[stuff] = votes.get(stuff, 0) + 1
                if stuff == "Eye":
                    # A lens with a light behind it: bright in the middle, and a glint of the key light.
                    f = -dot(n, ahead)
                    f = (.12 + 2.6 * max(0.0, f - .5) ** 2) * (1 if f < .93 else .35) + 5 * max(0.0, dot(n, unit((-.4, .5, .8))) - .9)
                    lit = [v + f for v in lit]
                    continue
                for j, (kc, rc, fc) in enumerate(((1.0, .35, .1), (.83, .8, .12), (.62, 1.05, .19))):
                    lit[j] += a * kc * 1.9 + c * rc * 1.5 + fc * (.6 + up) + sheen * 1.2 * kc
            seen = sum(votes.values())
            row.append((max(votes, key=lambda m: (votes[m], m)),) + tuple(l / seen for l in lit) if seen >= 2 else None)
        out.append(row)
    return out


def walkers(set_, palette):
    """The three who walk: one robot from three sides, walking and standing, in three coats of paint."""
    robot = Robot(os.path.join(set_, "sources/robot.glb"))
    steps, w, h, ox, oy = 12, 400, 408, 200, 380
    long = robot.length("Walking")
    poses, runs, stand, walk = [], [], {}, {}
    turns = {"s": 0.0, "n": math.pi, "e": math.pi / 2}
    for action, name, count, whole in (("walk", "Walking", steps, long), ("stand", "Idle", 6, robot.length("Idle"))):
        for way, turn in turns.items():
            first = len(poses)
            for i in range(count):
                faces = []
                for a, b, c, stuff in robot.pose(name, whole * i / count):
                    t = turn_y(turn)
                    faces.append(((t(a), t(b), t(c)), stuff))
                poses.append((_rounded(faces), w, h, ox, oy))
                ticks = round(70 * whole * (i + 1) / count) - round(70 * whole * i / count)
                runs.append(ticks)
            (walk if action == "walk" else stand)[way] = (first, len(poses) - 1)
    _scene["poses"] = poses
    drawn = share(_walker, len(poses), 1)
    near = png.Nearest(palette, range(1, 224))
    shade = near(14, 16, 20)
    for coat, stuffs in COATS.items():
        pictures = []
        for pose in drawn:
            rows = []
            for y, line in enumerate(pose):
                row = bytearray(w)
                for x, at in enumerate(line):
                    if at:
                        c = STUFF[stuffs[at[0]]][0]
                        gain = {"Black": 1.6, "Eye": 1.0}.get(at[0], 1.25)
                        row[x] = near(*(min(255, tone(c[j] * at[j + 1] * gain)) for j in range(3)))
                    elif ((x - ox) / 96) ** 2 + ((y - oy + 2) / 19) ** 2 < 1:
                        row[x] = shade
                rows.append(row)
            pictures.append(rows)
        sheet, places = pack(pictures)
        png.write(os.path.join(set_, "sprites/%s.png" % coat), sheet, palette, True)
        frames = [{"cut": [x, y, w, h], "origin": [ox, oy], "ticks": t} for (x, y), t in zip(places, runs)]
        costume(os.path.join(set_, "sprites/%s.json" % coat), coat + ".png", frames, stand, walk)
    print("room: walkers, %d pictures of %d x %d" % (len(poses), w, h), flush=True)


# --- the small things that move ---

class Pad:
    """A small picture drawn in units with soft edges against its own ground, at 4 pixels a unit."""

    def __init__(self, w, h, near):
        self.w, self.h, self.near = w * FINE, h * FINE, near
        self.at = [[None] * self.w for _ in range(self.h)]

    def fill(self, inside, colour):
        """Paints where inside(u, v) says: 0 to 1, or a colour function's place."""
        for y in range(self.h):
            for x in range(self.w):
                u, v = (x + .5) / FINE, (y + .5) / FINE
                k = inside(u, v)
                if k <= 0:
                    continue
                c = colour(u, v) if callable(colour) else colour
                old = self.at[y][x]
                if old is None:
                    if k >= .5:
                        self.at[y][x] = c
                elif k >= 1:
                    self.at[y][x] = c
                else:
                    self.at[y][x] = tuple(a + (b - a) * k for a, b in zip(old, c))

    def rows(self):
        return [bytearray(0 if c is None else self.near(*(max(0, min(255, i)) for i in c)) for c in row) for row in self.at]


def _disc(cx, cy, r):
    return lambda u, v: max(0.0, min(1.0, (r - math.hypot(u - cx, v - cy)) * FINE + .5))


def _box(x0, y0, x1, y1):
    return lambda u, v: 1.0 if x0 <= u < x1 and y0 <= v < y1 else 0.0


def _stroke(ax, ay, bx, by, r):
    dx, dy = bx - ax, by - ay
    q = dx * dx + dy * dy or 1e-9

    def inside(u, v):
        t = max(0.0, min(1.0, ((u - ax) * dx + (v - ay) * dy) / q))
        return max(0.0, min(1.0, (r - math.hypot(u - ax - t * dx, v - ay - t * dy)) * FINE + .5))
    return inside


def lamp_frames(near, colour, seed):
    """A signal lamp in a steel ring: on, off, and the fades between."""
    out = []
    for i, k in enumerate((1.0, .75, .4, .15, .1, .45)):
        p = Pad(6, 6, near)
        p.fill(_disc(3, 3, 2.9), lambda u, v: tuple(c * (1.25 - .18 * v) for c in (72, 78, 92)))
        p.fill(_disc(3, 3, 2.1), (16, 18, 24))
        p.fill(_disc(3, 3, 1.85), lambda u, v: tuple(c * (.16 + .84 * k) * (1.0 - .1 * math.hypot(u - 3, v - 3)) for c in colour))
        p.fill(_disc(2.4, 2.3, .55), tuple(min(255, c * (.3 + .8 * k) + 90 * k) for c in colour))
        out.append((p.rows(), (26, 4, 4, 22, 5, 4)[i] + int(grain(seed, i) * 9)))
    return out


def screen_frames(near, colour, seed, w=22, h=15):
    """A screen: a trace that runs, bars that rise and fall, or lines of words that go up."""
    out = []
    kind = seed % 3
    for i in range(12):
        p = Pad(w, h, near)
        p.fill(_box(0, 0, w, h), lambda u, v: tuple(c * (1.2 - .5 * v / h) for c in (66, 70, 82)))
        p.fill(_box(1, 1, w - 1, h - 1), (9, 12, 17))
        p.fill(_box(1.5, 1.5, w - 1.5, h - 1.5), lambda u, v: tuple(c * (.12 + .05 * (v % 1 < .5)) for c in colour))
        if kind == 0:
            for gx in range(4, w - 2, 4):
                p.fill(_box(gx, 1.5, gx + .25, h - 1.5), tuple(c * .3 for c in colour))
            last = None
            for k in range(41):
                t = k / 40
                a = 2 * math.pi * (t * 2 + i / 12)
                q = (2 + (w - 4) * t, h / 2 - (h * .27) * (math.sin(a) + .4 * math.sin(a * 2 + seed)) / 1.3)
                if last:
                    p.fill(_stroke(*last, *q, .42), colour)
                last = q
        elif kind == 1:
            n = 7
            for k in range(n):
                tall = (h - 4) * (.3 + .6 * abs(math.sin(math.pi * (i / 12) + k * 1.7 + seed)))
                x = 2.4 + k * (w - 4.4) / n
                p.fill(_box(x, h - 2 - tall, x + (w - 4.4) / n - .6, h - 2),
                       lambda u, v, c=colour: tuple(q * (1.15 - .6 * v / h) for q in c))
        else:
            for k in range(6):
                y = 2.4 + ((k * 2.2 - i * 2.2 * 6 / 12 / 1) % 13.2)
                if y < h - 2.6:
                    row = (k + 0) % 6
                    x = 2.4
                    while x < w - 4:
                        long = 1.2 + 3 * grain(seed, row, int(x * 4))
                        p.fill(_box(x, y, min(w - 2.4, x + long), y + 1), tuple(c * (.7 + .3 * (row % 2)) for c in colour))
                        x += long + .9
        out.append((p.rows(), 6 + seed % 3))
    return out


def fan_frames(near, r=11):
    out = []
    for i in range(6):
        p = Pad(2 * r, 2 * r, near)
        p.fill(_disc(r, r, r - .1), lambda u, v: tuple(c * (1.35 - .035 * (u + v)) for c in (74, 78, 90)))
        p.fill(_disc(r, r, r - 1.4), lambda u, v: (12 + v * .5, 15 + v * .6, 21 + v * .8))
        turn = i / 6 * 2 * math.pi / 5

        def blade(u, v):
            q = math.hypot(u - r, v - r)
            a = (math.atan2(v - r, u - r) - turn - .09 * q) % (2 * math.pi / 5)
            return 1.0 if 1.6 < q < r - 2 and a < .72 else 0.0
        p.fill(blade, lambda u, v: tuple(c * (1.3 - .045 * (u + v)) for c in (150, 96, 50)))
        p.fill(_disc(r, r, 2.3), lambda u, v: tuple(c * (1.9 - .05 * (u + v)) for c in (120, 124, 134)))
        for k in range(4):
            a = math.pi * k / 4 + .3
            p.fill(_stroke(r - (r - 1) * math.cos(a), r - (r - 1) * math.sin(a), r + (r - 1) * math.cos(a), r + (r - 1) * math.sin(a), .2),
                   (44, 47, 56))
        out.append((p.rows(), 3))
    return out


def jar_frames(near, colour, seed):
    """A lit jar with bubbles that rise."""
    out = []
    w, h = 9, 14
    for i in range(10):
        p = Pad(w, h, near)
        p.fill(_box(1.6, 0, w - 1.6, 2.4), lambda u, v: tuple(c * (1.35 - .13 * u) for c in (168, 112, 48)))

        def glass(u, v):
            d = max(abs(u - w / 2) - (w / 2 - 2.6), 0), max(abs(v - 8) - 3.8, 0)
            return max(0.0, min(1.0, (2.2 - math.hypot(*d)) * FINE + .5))
        p.fill(glass, lambda u, v: tuple(c * (.35 + .75 * math.exp(-((u - 4) / 3) ** 2) * (.45 + .055 * v)) for c in colour))
        p.fill(_stroke(1.7, 5, 1.7, 10.5, .3), tuple(min(255, c * .7 + 110) for c in colour))
        for k in range(4):
            y = 13 - ((i / 10 + grain(seed, k)) % 1) * 9.5
            x = 2.6 + 4 * grain(seed, k, 2) + .4 * math.sin(y + k)
            p.fill(_disc(x, y, .45 + .35 * grain(seed, k, 3)), tuple(min(255, c * .6 + 120) for c in colour))
        out.append((p.rows(), 7))
    return out


def dial_frames(near, seed):
    out = []
    for i in range(12):
        p = Pad(12, 12, near)
        p.fill(_disc(6, 6, 5.9), lambda u, v: tuple(c * (1.4 - .06 * (u + v)) for c in (176, 118, 52)))
        p.fill(_disc(6, 6, 4.8), lambda u, v: (226 - v * 5, 214 - v * 5, 186 - v * 5))
        for k in range(9):
            a = math.pi * (.8 + 1.4 * k / 8)
            p.fill(_stroke(6 + 3.5 * math.cos(a), 6 + 3.5 * math.sin(a), 6 + 4.3 * math.cos(a), 6 + 4.3 * math.sin(a), .16),
                   (190, 40, 24) if k > 6 else (40, 34, 30))
        a = math.pi * (1.5 + .45 * math.sin(2 * math.pi * i / 12) + .13 * math.sin(4 * math.pi * i / 12 + seed))
        p.fill(_stroke(6 - math.cos(a), 6 - math.sin(a), 6 + 3.6 * math.cos(a), 6 + 3.6 * math.sin(a), .3), (150, 28, 18))
        p.fill(_disc(6, 6, .8), (60, 44, 30))
        out.append((p.rows(), 6 + seed % 2))
    return out


def pennant_frames(near, one, two, seed):
    """A cloth that hangs from a rod and moves in the air of the vents."""
    out = []
    w, h = 18, 38
    for i in range(12):
        p = Pad(w, h, near)
        turn = 2 * math.pi * i / 12

        def bend(v):
            return 1.7 * (v / h) ** 1.4 * math.sin(turn - v * .16)

        def cloth(u, v):
            x = u - bend(v)
            foot = h - 1 - 5.5 * (1 - abs(x - 9) / 7)
            return 1.0 if 2.2 < x < 15.8 and 1.2 < v < foot else 0.0

        def dye(u, v):
            x = u - bend(v)
            k = .86 + .3 * math.sin(turn - v * .16 + (x - 9) * .22) * (v / h) + .1 * (1 - v / h)
            mark = abs(math.hypot(x - 9, (v - 14)) - 3.6) < .75 or math.hypot(x - 9, v - 14) < 1.3
            c = two if mark or x < 3.7 or x > 14.3 else one
            return tuple(q * k for q in c)
        p.fill(cloth, dye)
        p.fill(_stroke(1, 1, 17, 1, .75), (186, 126, 58))
        out.append((p.rows(), 8))
    return out


def steam_frames(near, seed):
    """A plume that rises out of a grating, wider and thinner as it goes, and comes round again."""
    out = []
    w, h, n, tile = 30, 52, 16, 6

    def curl(x, y, k):
        # A cloud that is the same again every `tile` steps up, so that the plume's last picture runs on into its first.
        total = 0.0
        for f, part in ((1, .6), (2, .4)):
            i, j = math.floor(x * f), math.floor(y * f)
            a, b = x * f - i, y * f - j
            a, b = a * a * (3 - 2 * a), b * b * (3 - 2 * b)
            c = [grain(i + q, (j + p) % (tile * f), k + f) for p in (0, 1) for q in (0, 1)]
            total += part * ((c[0] + (c[1] - c[0]) * a) * (1 - b) + (c[2] + (c[3] - c[2]) * a) * b)
        return total

    for i in range(n):
        p = Pad(w, h, near)

        def deep(u, v):
            t = (h - 1 - v) / (h - 2)
            if not 0 <= t <= 1:
                return -1.0
            up = t * tile - i / n * tile
            middle = w / 2 + 4.5 * t * (curl(.5, up, 9 + seed) - .5) * 2
            half = 2.0 + 10.5 * t ** .8
            side = 1 - abs(u - middle) / half
            return side * 1.25 - .15 - 1.25 * t * t - .75 * (curl(u / 6.5 + 3, up, seed) - .28)
        p.fill(lambda u, v: 1.0 if deep(u, v) > 0 else 0.0,
               lambda u, v: tuple(a + b * min(1.0, deep(u, v) * 1.35) for a, b in zip((66, 84, 100), (104, 104, 100))))
        out.append((p.rows(), 7))
    return out


TEAL, AMBER, GREEN, RED, BLUE = (70, 226, 224), (255, 176, 66), (112, 226, 110), (246, 74, 48), (110, 166, 250)


def things():
    """The 48 small things: (sprite, u, v of the middle of its foot, layer)."""
    rows = []
    # Signal lamps along the far wall's ribs, over the passage and on the board's frame: 16.
    for k, x in enumerate((-8.6, -6.6, -4.4, 3.2, 5.4)):
        for j, y in enumerate((4.85, 6.35)):
            u, v = spot(x, y, 23.5)
            rows.append((("lamp_teal", "lamp_amber")[(k + j) % 2], u, v, -4))
    for k in range(4):
        u, v = spot(6.35 + k * .55, 3.6, 23.3)
        rows.append((("lamp_green", "lamp_red")[k % 2], u, v, -4))
    rows += [("lamp_red", 27, 128, -4), ("lamp_green", 36, 128, -4)]
    # Screens: on the board behind the warden, on the counters' fronts and high on the far wall: 9.
    rows += [("screen_words", 31, 145, -4), ("screen_trace", 31, 161, -4), ("screen_bars", 31, 177, -4)]
    rows += [("screen_bars", 130, 237, -1), ("screen_words", 201, 237, -1), ("screen_trace", 401, 237, -1), ("screen_words", 472, 237, -1),
             ("screen_trace", 131, 42, -4), ("screen_bars", 484, 42, -4)]
    # Fans high on the far wall: 4.
    for x, y in ((-7.6, 5.2), (-5.5, 5.2), (4.3, 5.2), (7.05, 5.2)):
        rows.append(("fan", *spot(x, y, 23.7), -4))
    # Lit jars on the counters and the bench: 7.
    rows += [("jar_teal", 121, 201, -1), ("jar_violet", 235, 201, -1), ("jar_amber", 133, 202, -1), ("jar_teal", 372, 201, -1),
             ("jar_green", 496, 201, -1), ("jar_amber", 384, 202, -1), ("jar_violet", 632, 243, -1)]
    # Dials on the pipes and the bench: 4.
    rows += [("dial", 556, 80, -4), ("dial", 538, 262, -1), ("dial", 62, 84, -4), ("dial", 552, 262, -1)]
    # Cloths under the beam: 4.
    rows += [("pennant_red", 38, 76, -3), ("pennant_teal", 262, 62, -3), ("pennant_ochre", 344, 62, -3), ("pennant_red", 604, 84, -3)]
    # Steam from the floor's gratings: 4.
    rows += [("steam", 262, 236, -4), ("steam_b", 348, 236, -4), ("steam_b", 86, 240, -4), ("steam", 520, 240, -4)]
    return rows


def small(set_, palette):
    near = png.Nearest(palette, range(1, 224))
    made = {"lamp_teal": lamp_frames(near, TEAL, 1), "lamp_amber": lamp_frames(near, AMBER, 2), "lamp_green": lamp_frames(near, GREEN, 3),
            "lamp_red": lamp_frames(near, RED, 4), "screen_trace": screen_frames(near, TEAL, 3), "screen_bars": screen_frames(near, AMBER, 4),
            "screen_words": screen_frames(near, GREEN, 5), "fan": fan_frames(near), "jar_teal": jar_frames(near, TEAL, 1),
            "jar_violet": jar_frames(near, (176, 128, 236), 2), "jar_amber": jar_frames(near, AMBER, 3), "jar_green": jar_frames(near, GREEN, 4),
            "dial": dial_frames(near, 1), "pennant_red": pennant_frames(near, (150, 36, 24), (226, 186, 120), 1),
            "pennant_teal": pennant_frames(near, (22, 112, 114), (226, 200, 146), 2),
            "pennant_ochre": pennant_frames(near, (188, 116, 30), (70, 34, 22), 3), "steam": steam_frames(near, 1), "steam_b": steam_frames(near, 2)}
    pictures = [rows for frames in made.values() for rows, _ in frames]
    order = sorted(range(len(pictures)), key=lambda i: (-len(pictures[i]), i))
    sheet, places = pack([pictures[i] for i in order], 2048)
    where = {i: p for i, p in zip(order, places)}
    png.write(os.path.join(set_, "sprites/things.png"), sheet, palette, True)
    at = 0
    sizes = {}
    for name, frames in made.items():
        h, w = len(frames[0][0]), len(frames[0][0][0])
        sizes[name] = (w, h)
        rows = [{"cut": [*where[at + i], w, h], "ticks": t} for i, (_, t) in enumerate(frames)]
        at += len(frames)
        _sprites[name] = rows
    return sizes


_sprites = {}


def still(rows, mask):
    """The pixels of a picture where the mask is, cut close: (rows, x, y)."""
    piece = [bytearray(a if m else 0 for a, m in zip(row, line)) for row, line in zip(rows, mask)]
    x0, y0, x1, y1 = _bounds(piece)
    return [row[x0:x1] for row in piece[y0:y1]], x0, y0


def _core(mask):
    """The largest box of whole units that lies all inside a piece: the part of it the program itself draws again over who
    walks behind it (from its plain picture, under the fine one)."""
    fits = [[all(mask[y * FINE + j][x * FINE + i] for j in range(FINE) for i in range(FINE)) for x in range(WIDE)]
            for y in range(HIGH)]
    best, tall = (0, None), [0] * WIDE
    for y in range(HIGH):
        tall = [t + 1 if f else 0 for t, f in zip(tall, fits[y])]
        for x in range(WIDE):
            low = tall[x]
            for right in range(x, WIDE):
                low = min(low, tall[right])
                if not low:
                    break
                best = max(best, (low * (right - x + 1), (x, y + 1 - low, right + 1, y + 1)))
    return best[1]


def make(ebb, set_):
    for name in ("sprites", "rooms", "pictures"):
        os.makedirs(os.path.join(set_, name), exist_ok=True)
    palette = png.read(os.path.join(ebb, "pictures/cockpit.png"))[3]
    rows, pieces, names = paint(palette)
    png.write(os.path.join(set_, "sprites/hall.png"), rows, palette)
    plain = [bytearray(rows[y * FINE + 2][x * FINE + 2] for x in range(WIDE)) for y in range(HIGH)]
    png.write(os.path.join(set_, "pictures/hall.png"), plain, palette)
    actors = []

    def actor(name, costume_, layer, **more):
        actors.append(dict({"id": name, "costume": costume_, "at": [MIDDLE, Y25], "layer": layer}, **more))

    def plate(name, x, y, w, h):
        costume(os.path.join(set_, "sprites/%s.json" % name), name + ".png",
                [{"cut": [0, 0, w, h], "origin": [MIDDLE * FINE - x, Y25 * FINE - y], "ticks": 700}], (0, 0))

    plate("hall", 0, 0, WIDE * FINE, HIGH * FINE)
    actor("hall", "hall", -5)
    sizes = small(set_, palette)
    count = {}
    later = []
    for name, u, v, layer in things():
        count[name] = count.get(name, 0) + 1
        u, v = round(u), round(v)
        # Each thing has a sprite of its own, since its origin says where it is; the picture is one for all.
        own = "%s_%d" % (name, count[name])
        path = os.path.join(set_, "sprites/%s.json" % own)
        w, h = sizes[name]
        frames = [dict(f, origin=[w // 2 + (MIDDLE - u) * FINE, h + (Y25 - v) * FINE]) for f in _sprites[name]]
        costume(path, "things.png", frames, (0, len(frames) - 1))
        later.append((own, own, layer))
    for row in later:
        if row[2] < -2:
            actor(*row)
    people(ebb, set_, palette)
    for name in ("vellid", "sesh", "orrow"):
        actor(name, name, -2)
    fronts = {}
    for i, name in enumerate(names):
        if name == "hall":
            continue
        cut, x, y = still(rows, [bytes(p == i for p in line) for line in pieces])
        png.write(os.path.join(set_, "sprites/%s.png" % name), cut, palette, True)
        plate(name, x, y, len(cut[0]), len(cut))
        fronts[name] = _core([bytes(p == i for p in line) for line in pieces])
        if name in ("bench", "stall_left", "stall_right"):
            actor(name, name, -1)
    for row in later:
        if row[2] == -1:
            actor(*row)
    actor("warden", "warden", -1)
    for name in ("planter", "crates", "pillar", "rail"):
        actor(name, name, 1)
    walkers(set_, palette)
    lanes = [("porter", [250, 262], "e"), ("steward", [420, 318], "w"), ("courier", [330, 338], "w")]
    for name, at, way in lanes:
        actors.append({"id": name, "costume": name, "at": at, "facing": way, "speed": 300, "layer": 0})
    behind = []
    for name in ("planter", "crates", "pillar", "rail"):
        x0, y0, x1, y1 = fronts[name]
        behind.append({"poly": [[x0, y0], [x1, y0], [x1, y1], [x0, y1]], "baseline": HIGH})
    write_json(os.path.join(set_, "rooms/hall.json"), {
        "format": 2, "space": [WIDE, HIGH], "shape": "square", "backdrop": "hall", "seed": 1,
        "walkable": [{"outline": [[140, 258], [505, 258], [505, 300], [530, 346], [60, 346], [150, 316]]}],
        "scale": {"far": list(FAR), "near": list(NEAR)}, "walk_behinds": behind, "actors": actors})
    print("room: %d actors, %d of them small things" % (len(actors), len(later)), flush=True)
