"""Builds the ship and object models and their collision boxes.

Run inside Blender:

    blender --background --factory-startup --python tools/ships.py -- [name ...]

With no names every model is built. Writes models/<name>.glb and content/ships.json beside this
script's directory. Colours come from tools/ships_colours.json, each of them an entry of
tools/palette.json (tools/colours.py makes it so and checks it).

Conventions, the same for every model (see tools/models.md):
  1 unit is 1 metre; +Y is up; +Z is forward (the nose); +X is the left; the origin is the
  centre of mass.
"""

import json
import math
import os
import struct
import sys

sys.dont_write_bytecode = True
import tempfile

import bmesh
import bpy

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(HERE)

# How far below the tug's centre of mass the fight's rules put a craft as it is launched, in metres (the flown
# craft and the ram, and the homing craft): the tug's cradle is built about the first, so the craft is drawn
# leaving from it.
LAUNCH_DROP = 100 / 24
HOMING_DROP = 50 / 24


# ---------------------------------------------------------------- shapes
# A shape is (points, faces): points are (x, y, z) with x across, y up, z forward.


def lathe(sides, rings, start=None):
    """A solid of `sides`-sided rings along z. A ring is (z, rx, ry[, cx, cy]); rx 0 is a point.
    With four sides rx and ry are the half width and half height of a rectangle."""
    if start is None:
        start = 45.0 if sides == 4 else 0.0
    grow = math.sqrt(2.0) if sides == 4 else 1.0
    points, faces, loops = [], [], []
    for ring in rings:
        z, rx, ry = ring[0], ring[1], ring[2]
        cx, cy = (ring[3], ring[4]) if len(ring) > 3 else (0.0, 0.0)
        if rx == 0:
            loops.append([len(points)])
            points.append((cx, cy, z))
            continue
        loop = []
        for k in range(sides):
            a = math.radians(start) + 2 * math.pi * k / sides
            loop.append(len(points))
            points.append((cx + rx * grow * math.cos(a), cy + ry * grow * math.sin(a), z))
        loops.append(loop)
    for a, b in zip(loops, loops[1:]):
        for k in range(sides):
            n = (k + 1) % sides
            if len(a) == 1 and len(b) == 1:
                continue
            if len(a) == 1:
                faces.append((a[0], b[k], b[n]))
            elif len(b) == 1:
                faces.append((a[k], a[n], b[0]))
            else:
                faces.append((a[k], a[n], b[n], b[k]))
    if len(loops[0]) > 1:
        faces.append(tuple(reversed(loops[0])))
    if len(loops[-1]) > 1:
        faces.append(tuple(loops[-1]))
    return points, faces


def box(centre, size):
    cx, cy, cz = centre
    sx, sy, sz = size
    return lathe(4, [(cz - sz / 2, sx / 2, sy / 2, cx, cy), (cz + sz / 2, sx / 2, sy / 2, cx, cy)])


def ball(centre, radius, sides=8, bands=4, stretch=(1.0, 1.0, 1.0)):
    rings = []
    for i in range(bands + 1):
        a = math.pi * i / bands
        r = radius * math.sin(a)
        z = -radius * math.cos(a) * stretch[2]
        rings.append((z, 0 if i in (0, bands) else r * stretch[0], r * stretch[1]))
    return move(lathe(sides, rings), centre)


def gem(centre, radius, length=None):
    """A small eight-faced solid, pointed along z."""
    length = radius if length is None else length
    return move(lathe(4, [(-length, 0, 0), (0, radius, radius), (length, 0, 0)], start=0.0), centre)


def tube(sides, z0, z1, outer0, outer1, inner0, inner1, centre=(0.0, 0.0), start=None):
    """An open pipe along z from z0 to z1: a wall between an inner and an outer ring at each end. A
    ring is a radius or (rx, ry); with four sides these are the half width and half height."""
    if start is None:
        start = 45.0 if sides == 4 else 0.0
    grow = math.sqrt(2.0) if sides == 4 else 1.0
    points = []
    for z, ring in ((z0, outer0), (z1, outer1), (z0, inner0), (z1, inner1)):
        rx, ry = ring if isinstance(ring, tuple) else (ring, ring)
        for k in range(sides):
            a = math.radians(start) + 2 * math.pi * k / sides
            points.append((centre[0] + rx * grow * math.cos(a), centre[1] + ry * grow * math.sin(a), z))
    faces = []
    for k in range(sides):
        n = (k + 1) % sides
        o0, o1, i0, i1 = 0, sides, 2 * sides, 3 * sides
        faces.append((o0 + k, o0 + n, o1 + n, o1 + k))
        faces.append((i0 + n, i0 + k, i1 + k, i1 + n))
        faces.append((o0 + n, o0 + k, i0 + k, i0 + n))
        faces.append((o1 + k, o1 + n, i1 + n, i1 + k))
    return points, faces


def beam(p0, p1, width, height=None):
    """A bar of rectangular section from p0 to p1."""
    height = width if height is None else height
    d = [b - a for a, b in zip(p0, p1)]
    length = math.sqrt(sum(c * c for c in d))
    d = [c / length for c in d]
    up = (0.0, 1.0, 0.0) if abs(d[1]) < 0.9 else (1.0, 0.0, 0.0)
    s = _cross(up, d)
    sl = math.sqrt(sum(c * c for c in s))
    s = [c / sl for c in s]
    u = _cross(d, s)
    points = []
    for p in (p0, p1):
        for a, b in ((-1, -1), (1, -1), (1, 1), (-1, 1)):
            points.append(tuple(p[i] + a * s[i] * width / 2 + b * u[i] * height / 2 for i in range(3)))
    faces = [(0, 1, 2, 3), (7, 6, 5, 4)]
    for k in range(4):
        n = (k + 1) % 4
        faces.append((k, 4 + k, 4 + n, n))
    return points, faces


def plate(outline, thickness, plane="xz", at=0.0):
    """A flat piece: `outline` is (x, z) points seen from above for plane "xz" (at height `at`), or
    (z, y) points seen from the side for plane "zy" (at x = `at`)."""
    n = len(outline)
    points = []
    for side in (-0.5, 0.5):
        for a, b in outline:
            if plane == "xz":
                points.append((a, at + side * thickness, b))
            else:
                points.append((at + side * thickness, b, a))
    faces = [tuple(range(n)), tuple(range(2 * n - 1, n - 1, -1))]
    for k in range(n):
        m = (k + 1) % n
        faces.append((k, m, n + m, n + k))
    return points, faces


def _cross(a, b):
    return [a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0]]


def _map(shape, f):
    return [f(*p) for p in shape[0]], shape[1]


def move(shape, by):
    return _map(shape, lambda x, y, z: (x + by[0], y + by[1], z + by[2]))


def mirror(shape):
    return _map(shape, lambda x, y, z: (-x, y, z))


def along_x(shape):
    """Turns a shape made along z to lie along x."""
    return _map(shape, lambda x, y, z: (z, y, x))


def along_y(shape):
    """Turns a shape made along z to stand along y."""
    return _map(shape, lambda x, y, z: (x, z, y))


def roll(shape, degrees, pivot=(0.0, 0.0)):
    """Turns about the forward axis."""
    c, s = math.cos(math.radians(degrees)), math.sin(math.radians(degrees))
    px, py = pivot
    return _map(shape, lambda x, y, z: (px + (x - px) * c - (y - py) * s, py + (x - px) * s + (y - py) * c, z))


def ribbon(points, width, plane="zy", at=0.0, thickness=0.12):
    """A flat streamer that follows `points`, `width` deep: for plane "zy" the points are (z, y) and it hangs
    below them; for plane "xz" they are (x, z) and it lies to their -x side."""
    if plane == "zy":
        outline = list(points) + [(z, y - width) for z, y in reversed(points)]
    else:
        outline = list(points) + [(x - width, z) for x, z in reversed(points)]
    return plate(outline, thickness, plane=plane, at=at)


def place(turn, point):
    """Where `turn` (a function of a shape) puts one point."""
    return turn(([point], []))[0][0]


def yaw(shape, degrees, pivot=(0.0, 0.0)):
    """Turns about the up axis, about the point (x, z): a positive turn swings what is astern of it to -x."""
    c, s = math.cos(math.radians(degrees)), math.sin(math.radians(degrees))
    px, pz = pivot
    return _map(shape, lambda x, y, z: (px + (x - px) * c + (z - pz) * s, y, pz - (x - px) * s + (z - pz) * c))


def pitch(shape, degrees, pivot=(0.0, 0.0)):
    """Turns about the axis across, about the point (y, z): a positive turn raises what is ahead of it."""
    c, s = math.cos(math.radians(degrees)), math.sin(math.radians(degrees))
    py, pz = pivot
    return _map(shape, lambda x, y, z: (x, py + (y - py) * c + (z - pz) * s, pz - (y - py) * s + (z - pz) * c))


# ---------------------------------------------------------------- a model


class Model:
    def __init__(self, name, about):
        self.name = name
        self.about = about
        self.parts = []  # (shape, colour, box name, bevel width)
        self.marks = {}  # places worth naming (where craft leave from), written beside the boxes

    def add(self, shape, colour, box_name, bevel=0.0):
        self.parts.append((shape, colour, box_name, bevel))

    def pair(self, shape, colour, box_left, box_right=None, bevel=0.0):
        """The shape (made on the +x side, which is the left looking forward) and its mirror image."""
        self.add(shape, colour, box_left, bevel)
        self.add(mirror(shape), colour, box_right or box_left, bevel)


def hammer():
    m = Model("hammer", "Orrow capital ship: a forged hammer, its eight-sided head across the bow with a great gun "
                        "in it, slag pots along the shaft and a furnace with three bells and two stacks astern")
    flat = 22.5  # eight sides with a flat top, bottom, front and back

    def across(rings, colour, box_name="head"):
        """A forging that lies across the bow, mirrored: a ring is (x, half length, half height)."""
        m.pair(move(along_x(lathe(8, rings, start=flat)), (0, 0, 26)), colour, box_name)

    # The head: one forging from face to face, swollen in the middle where the shaft enters it.
    m.add(move(along_x(lathe(8, [(-15.2, 6.2, 5.4), (-14.0, 8.0, 7.0), (-8.5, 8.0, 7.0), (-7.5, 9.0, 7.8),
                                 (7.5, 9.0, 7.8), (8.5, 8.0, 7.0), (14.0, 8.0, 7.0), (15.2, 6.2, 5.4)], start=flat)),
               (0, 0, 26)), "orrow_iron", "head")
    # The striking faces, still hot, and a riveted band behind each.
    across([(15.0, 5.7, 4.9), (15.7, 5.2, 4.4)], "orrow_ember")
    across([(11.6, 8.5, 7.5), (13.4, 8.5, 7.5)], "orrow_plate")
    for dz, dy in ((0.0, 7.0), (5.6, 4.95), (7.9, 0.0), (-5.6, 4.95)):
        m.pair(gem((12.5, dy, 26 + dz), 0.5), "orrow_iron", "head")
    # The great gun in the middle of the bow: a housing, an open barrel with a band, and the lit breech.
    m.add(lathe(8, [(33.8, 3.6, 3.6), (35.6, 3.2, 3.2), (36.2, 2.6, 2.6)], start=flat), "orrow_iron", "head")
    m.add(tube(8, 36.0, 40.0, 2.3, 2.0, 1.4, 1.5, start=flat), "orrow_plate", "head")
    m.add(lathe(8, [(37.3, 2.6, 2.6), (38.1, 2.6, 2.6)], start=flat), "orrow_iron", "head")
    m.add(lathe(8, [(37.0, 1.4, 1.4), (37.3, 1.4, 1.4)], start=flat), "orrow_glow", "head")
    # Armour slabs on the bow either side of the gun, each with a seam across it.
    m.pair(box((5.6, 0, 34.7), (3.4, 5.6, 0.9)), "orrow_plate", "head", bevel=0.25)
    m.pair(box((5.6, 0.3, 34.75), (3.5, 0.35, 1.0)), "orrow_soot", "head")
    # The citadel on the crown: two tiers, a lit slit, a mast with a yard and a lamp.
    m.add(box((0, 8.3, 25.6), (6.4, 2.4, 6.0)), "orrow_iron", "head", bevel=0.5)
    m.add(box((0, 10.2, 25.0), (4.0, 1.6, 3.6)), "orrow_plate", "head", bevel=0.3)
    m.add(box((0, 10.3, 26.85), (3.0, 0.5, 0.2)), "orrow_glow", "head")
    m.add(beam((0, 10.8, 24.0), (0, 15.0, 22.8), 0.4), "orrow_iron", "head")
    m.add(beam((-1.6, 13.4, 23.26), (1.6, 13.4, 23.26), 0.3), "orrow_iron", "head")
    m.add(gem((0, 15.2, 22.75), 0.45), "orrow_ember", "head")
    # A twin gun on each arm of the head.
    m.pair(move(along_y(lathe(6, [(6.3, 1.7, 1.7), (7.7, 1.3, 1.3)])), (10.0, 0, 26)), "orrow_plate", "head")
    for x in (9.5, 10.5):
        m.pair(beam((x, 7.2, 26.6), (x, 7.6, 30.8), 0.4), "orrow_soot", "head")
    # Slag that ran down the bow and set there.
    m.pair(box((9.4, -0.6, 33.45), (0.7, 4.0, 0.3)), "orrow_slag", "head")
    m.pair(box((10.6, 0.9, 33.45), (0.45, 2.4, 0.3)), "orrow_slag", "head")
    # The gussets that brace the head to the shaft.
    m.pair(plate([(3.8, 18.7), (12.5, 18.7), (3.8, 6.0)], 1.6), "orrow_plate", "head")

    # The shaft: a square girder in forged hoops, a conduit along its back and a keel under it.
    m.add(lathe(4, [(-28, 3.2, 3.2), (18.5, 4, 4)]), "orrow_plate", "shaft", bevel=0.6)
    for z in (12, -1, -14):
        m.add(lathe(8, [(z - 1.1, 6.2, 6.2), (z + 1.1, 6.2, 6.2)], start=flat), "orrow_iron", "shaft")
    m.add(lathe(6, [(-27, 0.9, 0.9, 0, 3.7), (17.5, 0.9, 0.9, 0, 4.5)]), "orrow_iron", "shaft")
    m.add(box((0, 5.4, -20), (4, 3, 7)), "orrow_iron", "shaft", bevel=0.5)
    m.add(box((0, 6.0, -16.4), (3, 0.9, 0.4)), "orrow_glow", "shaft")
    m.add(plate([(17.0, -3.6), (8.0, -7.0), (-6.0, -8.6), (-22.0, -6.4), (-27.0, -3.0)], 0.9, plane="zy"),
          "orrow_iron", "shaft")
    m.add(box((0, -8.3, -5.5), (1.2, 0.5, 3.0)), "orrow_ember", "shaft")
    m.add(box((0, -5.6, 4.0), (1.05, 3.4, 0.8)), "orrow_slag", "shaft")
    m.add(box((0, -5.4, -15.0), (1.05, 2.6, 0.6)), "orrow_slag", "shaft")
    # The slag pots: two a side on yokes, each brim full and glowing, with a run of slag down its flank.
    for z in (5.5, -7.5):
        m.pair(move(along_y(lathe(6, [(-2.8, 1.5, 1.5), (-1.2, 2.7, 2.7), (1.6, 2.9, 2.9)], start=30.0)), (7.8, 0, z)),
               "orrow_iron", "shaft")
        m.pair(move(along_y(lathe(6, [(1.5, 2.3, 2.3), (1.9, 2.1, 2.1)], start=30.0)), (7.8, 0, z)), "orrow_ember",
               "shaft")
        m.pair(beam((3.5, 0.6, z), (6.0, 0.6, z), 1.2, 1.6), "orrow_plate", "shaft")
        m.pair(box((10.25, -0.2, z + 0.4), (0.3, 2.6, 0.7)), "orrow_slag", "shaft")

    # The furnace astern: an eight-sided block, three open bells with lit throats, two banded stacks, a grille
    # of slats over the fire on each flank and two skegs beneath.
    m.add(lathe(8, [(-27.0, 5.0, 4.6), (-28.8, 8.4, 6.8), (-35.5, 8.4, 6.8), (-36.8, 7.6, 5.2)], start=flat),
          "orrow_iron", "stern")
    for x in (-5, 0, 5):
        m.add(tube(6, -41.0, -36.4, 2.5, 1.8, 2.0, 1.3, (x, 0)), "orrow_plate", "stern")
        m.add(lathe(6, [(-39.7, 1.75, 1.75, x, 0), (-39.4, 1.7, 1.7, x, 0)]), "orrow_ember", "stern")
    m.pair(move(along_y(lathe(6, [(6.0, 1.6, 1.6), (12.0, 1.1, 1.1)])), (4.5, 0, -32)), "orrow_plate", "stern")
    m.pair(move(along_y(lathe(6, [(11.9, 0.8, 0.8), (12.3, 0.8, 0.8)])), (4.5, 0, -32)), "orrow_ember", "stern")
    m.pair(box((7.9, 0, -32.2), (0.4, 4.6, 5.6)), "orrow_ember", "stern")
    for z in (-30.3, -32.2, -34.1):
        m.pair(box((8.15, 0, z), (0.5, 5.0, 0.7)), "orrow_iron", "stern")
    m.pair(roll(plate([(-28.5, -5.0), (-36.0, -5.0), (-39.5, -10.5), (-33.0, -10.5)], 0.7, plane="zy", at=4.5), 20,
                (4.5, -5.0)), "orrow_iron", "stern")
    return m


def spark():
    m = Model("spark", "Orrow escort: a small forged hammer, an iron hull with a gun bar across its nose, two "
                       "stacks, an open bell astern and swept fins with a pod at each tip")
    flat = 22.5

    def bar(rings, colour):
        return move(along_x(lathe(8, rings, start=flat)), (0, 0, 5.6)), colour, "bar"

    # The hull: an eight-sided forging, deepest at the shoulders.
    m.add(lathe(8, [(-5.0, 2.0, 1.5), (-3.6, 2.7, 1.9), (0.8, 2.4, 1.7), (4.9, 1.2, 0.9)], start=flat), "orrow_iron",
          "body")
    # The bar across the nose: hot faces, a collar where the hull meets it, a band and a gun under each arm.
    m.add(*bar([(-3.9, 0.85, 0.75), (-3.5, 1.15, 1.0), (3.5, 1.15, 1.0), (3.9, 0.85, 0.75)], "orrow_plate"))
    m.pair(*bar([(3.85, 0.72, 0.62), (4.05, 0.6, 0.5)], "orrow_ember"))
    m.add(*bar([(-1.0, 1.4, 1.25), (1.0, 1.4, 1.25)], "orrow_iron"))
    m.pair(*bar([(2.5, 1.3, 1.15), (3.0, 1.3, 1.15)], "orrow_iron"))
    m.add(box((0, 0, 6.95), (0.9, 0.7, 0.2)), "orrow_glow", "bar")
    m.pair(box((2.0, -1.1, 5.4), (0.7, 0.6, 1.6)), "orrow_iron", "bar")
    m.pair(beam((2.0, -1.15, 5.8), (2.0, -1.15, 8.0), 0.3), "orrow_soot", "bar")
    # The bell, open astern, with its lit throat.
    m.add(tube(8, -7.2, -4.8, 1.9, 1.3, 1.5, 0.9, start=flat), "orrow_plate", "body")
    m.add(lathe(8, [(-6.0, 1.16, 1.16), (-5.8, 1.1, 1.1)], start=flat), "orrow_ember", "body")
    # The pilot's slit under a hood, and the two stacks behind it.
    m.add(box((0, 1.5, 1.2), (1.2, 0.5, 2.2)), "orrow_glow", "body")
    m.add(box((0, 1.78, -1.2), (2.0, 0.5, 2.8)), "orrow_plate", "body", bevel=0.15)
    for x in (-0.9, 0.9):
        m.add(move(along_y(lathe(6, [(1.5, 0.45, 0.45), (3.1, 0.33, 0.33)])), (x, 0, -3.5)), "orrow_plate", "body")
        m.add(move(along_y(lathe(6, [(3.05, 0.24, 0.24), (3.2, 0.24, 0.24)])), (x, 0, -3.5)), "orrow_ember", "body")
    # Riveted skirts on the flanks, a keel with a lamp, and slag down one skirt.
    m.pair(plate([(-4.4, -0.9), (0.2, -0.8), (0.2, 0.8), (-4.4, 0.9)], 0.25, plane="zy", at=2.45), "orrow_plate",
           "body")
    for z in (-3.8, -2.1, -0.4):
        m.pair(gem((2.6, 0.45, z), 0.16), "orrow_iron", "body")
    m.pair(box((2.6, -0.25, -1.3), (0.12, 1.0, 0.4)), "orrow_slag", "body")
    m.add(plate([(-4.5, -1.5), (1.5, -1.3), (-0.5, -2.6), (-3.8, -2.6)], 0.3, plane="zy"), "orrow_iron", "body")
    m.add(box((0, -2.5, -2.1), (0.42, 0.25, 1.6)), "orrow_ember", "body")

    # The fins: swept and drooped, an iron leading edge, a streak of slag and a pod with a lit tail at the tip.
    def drooped(shape):
        return roll(shape, -9, (2.2, 0.0))

    m.pair(drooped(plate([(2.2, -0.5), (5.4, -4.0), (5.4, -6.8), (2.3, -5.0)], 0.4)), "orrow_plate", "fins")
    m.pair(drooped(beam((2.2, 0, -0.5), (5.4, 0, -4.0), 0.4, 0.6)), "orrow_iron", "fins")
    m.pair(drooped(box((3.9, 0.22, -4.3), (0.5, 0.1, 1.9))), "orrow_slag", "fins")
    m.pair(drooped(lathe(6, [(-7.3, 0.36, 0.36, 5.4, 0), (-6.6, 0.52, 0.52, 5.4, 0), (-3.6, 0.52, 0.52, 5.4, 0),
                             (-2.7, 0, 0, 5.4, 0)])), "orrow_iron", "fins")
    m.pair(drooped(lathe(6, [(-7.45, 0.28, 0.28, 5.4, 0), (-7.25, 0.28, 0.28, 5.4, 0)])), "orrow_ember", "fins")
    return m


def skiff():
    m = Model("skiff", "Sesh raider: a slim canoe with an upswept prow under two raked sails spread in a V, a float "
                       "on arched outriggers each side, and streamers of kelp astern")
    up = 90.0  # six sides with a ridge above and a keel below

    # The hull, its deck, a gold strake down each flank and the tube of its drive.
    m.add(lathe(6, [(-7.2, 0.5, 0.45, 0, 0.75), (-5.0, 1.2, 0.9, 0, 0.2), (0, 1.6, 1.25), (4.5, 1.15, 0.95, 0, 0.1),
                    (7.4, 0.5, 0.45, 0, 0.75), (9.4, 0, 0, 0, 1.7)], start=up), "sesh_hull", "hull")
    m.add(plate([(0.7, -4.5), (0.95, 0), (0.6, 4.2), (-0.6, 4.2), (-0.95, 0), (-0.7, -4.5)], 0.5, at=1.05),
          "sesh_dark", "hull")
    m.pair(beam((1.05, 0.3, -5.0), (1.42, 0.1, 0), 0.2, 0.3), "sesh_trim", "hull")
    m.pair(beam((1.42, 0.1, 0), (1.0, 0.2, 4.5), 0.2, 0.3), "sesh_trim", "hull")
    m.add(tube(6, -8.5, -6.9, 0.78, 0.56, 0.56, 0.4, (0, 0.75), start=up), "sesh_trim", "hull")
    m.add(lathe(6, [(-7.6, 0.44, 0.44, 0, 0.75), (-7.4, 0.42, 0.42, 0, 0.75)], start=up), "sesh_sail", "hull")
    # The prow: a lantern at its tip and a harpoon on the foredeck.
    m.add(gem((0, 1.85, 9.45), 0.35, 0.5), "sesh_trim", "hull")
    m.add(box((0, 1.45, 5.0), (0.5, 0.45, 1.2)), "sesh_kelp", "hull")
    m.add(beam((0, 1.6, 5.4), (0, 2.0, 8.6), 0.16), "sesh_trim", "hull")
    # A lump of comet ice lashed down aft.
    m.add(ball((0, 1.5, -3.4), 0.7, sides=6, bands=3, stretch=(1.0, 0.8, 1.3)), "sesh_sail", "hull")
    m.add(beam((-0.8, 1.55, -3.4), (0.8, 1.55, -3.4), 0.2, 1.3), "sesh_kelp", "hull")
    # The keel and a streamer of kelp from the stern.
    m.add(plate([(-2.0, -1.0), (3.0, -1.0), (1.0, -2.6), (-1.0, -3.6), (-2.6, -3.4)], 0.25, plane="zy"), "sesh_dark",
          "hull")
    m.add(ribbon([(-7.0, 0.2), (-8.2, -0.25), (-9.4, 0.25), (-10.6, -0.2)], 0.5), "sesh_kelp", "hull")

    # The sails: one each side, raked back and leaning out, each
    # swung out astern, on a mast and a boom, with two battens and a patch.
    def leaning(shape):
        return roll(yaw(shape, -22, (0.5, 2.6)), -12, (0.5, 1.0))

    m.pair(leaning(plate([(-4.0, 1.4), (2.3, 1.4), (-1.5, 8.0), (-6.5, 9.5)], 0.2, plane="zy", at=0.5)), "sesh_sail",
           "sail")
    m.pair(leaning(beam((0.5, 1.0, 2.6), (0.5, 9.9, -6.9), 0.3)), "sesh_trim", "sail")
    m.pair(leaning(beam((0.5, 1.3, 2.4), (0.5, 1.3, -4.4), 0.25)), "sesh_trim", "sail")
    m.pair(leaning(beam((0.5, 3.2, 1.26), (0.5, 4.2, -4.86), 0.36, 0.2)), "sesh_trim", "sail")
    m.pair(leaning(beam((0.5, 5.2, 0.11), (0.5, 6.6, -5.6), 0.36, 0.2)), "sesh_trim", "sail")
    m.pair(leaning(plate([(-3.5, 1.9), (-1.5, 1.9), (-1.8, 3.0), (-3.6, 2.9)], 0.3, plane="zy", at=0.5)), "sesh_kelp",
           "sail")

    # The floats: each with an upturned bow, a gold band, a lamp, a fin and a streamer, on two arched struts with
    # a web of sailcloth between them.
    float_ = move(lathe(6, [(-6.2, 0, 0, 0, 0.5), (-4.0, 0.55, 0.5), (-1.0, 0.75, 0.62), (2.5, 0.65, 0.55),
                            (4.6, 0.3, 0.28, 0, 0.35), (5.8, 0, 0, 0, 0.9)], start=up), (5.4, -0.6, -1))
    m.pair(float_, "sesh_dark", "float_left", "float_right")
    m.pair(move(lathe(6, [(-0.3, 0.84, 0.71), (0.8, 0.82, 0.69)], start=up), (5.4, -0.6, -1)), "sesh_trim",
           "float_left", "float_right")
    m.pair(gem((5.4, 0.35, 4.85), 0.26, 0.4), "sesh_trim", "float_left", "float_right")
    m.pair(plate([(-4.5, -1.0), (-0.5, -1.0), (-3.5, -2.2)], 0.2, plane="zy", at=5.4), "sesh_hull", "float_left",
           "float_right")
    m.pair(ribbon([(5.65, -7.0), (5.25, -8.1), (5.75, -9.2), (5.3, -10.3)], 0.5, plane="xz", at=-0.2), "sesh_kelp",
           "float_left", "float_right")
    for z in (1.6, -2.4):
        m.pair(beam((1.0, 0.6, z), (3.2, 1.2, z), 0.28), "sesh_hull", "float_left", "float_right")
        m.pair(beam((3.2, 1.2, z), (5.4, -0.1, z), 0.28), "sesh_hull", "float_left", "float_right")
    m.pair(roll(plate([(1.0, 1.5), (3.2, 1.5), (3.2, -2.3), (1.0, -2.3)], 0.1, at=0.6), 15.3, (1.0, 0.6)), "sesh_sail",
           "float_left", "float_right")
    return m


def kite():
    m = Model("kite", "Vellid courier: a folded-paper moth, its fore wings creased and eyed and its hind wings "
                      "drooped, with a sail on its back, a lantern on a pole at the bow, one under each wing tip "
                      "and three on its tail")
    up = 90.0

    def lantern(x, y, z, r, colour_box):
        """A paper lantern hanging with its top at (x, y, z): a cap, the lit paper and a foot."""
        m.add(move(along_y(lathe(6, [(-0.2 * r, 0.3 * r, 0.3 * r), (-0.7 * r, r, r), (-2.1 * r, r, r),
                                     (-2.6 * r, 0.35 * r, 0.35 * r)])), (x, y, z)), "vellid_lamp", colour_box)
        m.add(move(along_y(lathe(6, [(-0.3 * r, 0.6 * r, 0.6 * r), (0.0, 0.45 * r, 0.45 * r)])), (x, y, z)),
              "vellid_frame", colour_box)

    # The body: a head, the thorax, and an abdomen of three bands stepping down to a point.
    m.add(lathe(6, [(2.0, 0.9, 0.8), (4.5, 1.35, 1.15), (7.5, 1.0, 0.9), (9.2, 0.5, 0.45)], start=up), "vellid_body",
          "body")
    m.add(lathe(6, [(9.0, 0.75, 0.7), (10.2, 0.75, 0.7), (11.0, 0, 0)], start=up), "vellid_frame", "body")
    for z0, z1, r0, r1, colour in ((2.2, -1.5, 1.15, 1.0, "vellid_frame"), (-1.3, -4.6, 0.95, 0.8, "vellid_body"),
                                   (-4.4, -7.4, 0.75, 0.55, "vellid_frame")):
        m.add(lathe(6, [(z1, r1, r1 * 0.9), (z0, r0, r0 * 0.9)], start=up), colour, "body")
    m.add(lathe(6, [(-9.4, 0, 0), (-7.2, 0.5, 0.45)], start=up), "vellid_body", "body")
    # The feelers, each with a lit tip, and the courier's lantern on its pole.
    m.pair(beam((0.4, 0.5, 10.2), (2.0, 1.6, 12.2), 0.26), "vellid_frame", "body")
    m.pair(beam((2.0, 1.6, 12.2), (4.2, 1.9, 13.2), 0.2), "vellid_frame", "body")
    m.pair(gem((4.3, 1.9, 13.25), 0.3), "vellid_lamp", "body")
    m.add(beam((0, 0.6, 10.4), (0, 2.2, 13.6), 0.26), "vellid_frame", "body")
    lantern(0, 2.0, 13.5, 0.8, "body")
    # The sail on its back: a mast raked aft, a boom, the cloth with one batten and the archive's seal.
    m.add(plate([(3.2, 1.3), (-6.0, 6.6), (-8.5, 1.2)], 0.2, plane="zy"), "vellid_vein", "body")
    m.add(beam((0, 1.0, 3.5), (0, 6.9, -6.3), 0.32), "vellid_frame", "body")
    m.add(beam((0, 1.1, 3.4), (0, 1.0, -8.8), 0.28), "vellid_frame", "body")
    m.add(beam((0, 3.9, -1.3), (0, 3.4, -7.4), 0.34, 0.18), "vellid_frame", "body")
    m.add(move(along_x(lathe(6, [(-0.17, 0.8, 0.8), (0.17, 0.8, 0.8)])), (0, 2.3, -3.6)), "vellid_eye", "body")

    # The fore wings: folded once, the inner leaf raised and the outer leaf falling away, the whole set nose up,
    # with dark spars along the leading edge and the crease, a pale vein, and an eye that is a lamp.
    pivot = (1.0, 0.3)
    rise, lie = 30.0, -12.0
    crease = (1.0 + 7.0 * math.cos(math.radians(rise)), 0.3 + 7.0 * math.sin(math.radians(rise)))

    def set_(shape):
        return pitch(shape, 12, (0.3, 2.0))

    def inner(shape):
        return set_(roll(shape, rise, pivot))

    def outer(shape):
        return set_(move(roll(shape, lie, (8.0, 0.3)), (crease[0] - 8.0, crease[1] - 0.3, 0.0)))

    m.pair(inner(plate([(1.0, 7.0), (8.0, 4.6), (8.0, -3.0), (1.0, -1.5)], 0.25, at=0.3)), "vellid_wing", "wing_left",
           "wing_right")
    m.pair(outer(plate([(8.0, 4.6), (15.5, 1.8), (13.5, -2.6), (8.0, -3.0)], 0.25, at=0.3)), "vellid_wing",
           "wing_left", "wing_right")
    m.pair(inner(beam((1.0, 0.3, 7.0), (8.0, 0.3, 4.6), 0.45, 0.4)), "vellid_frame", "wing_left", "wing_right")
    m.pair(inner(beam((1.0, 0.48, 2.4), (8.0, 0.48, 0.8), 0.35, 0.16)), "vellid_vein", "wing_left", "wing_right")
    m.pair(outer(beam((8.0, 0.3, 4.6), (15.5, 0.3, 1.8), 0.45, 0.4)), "vellid_frame", "wing_left", "wing_right")
    m.pair(outer(beam((8.0, 0.3, 4.7), (8.0, 0.3, -3.1), 0.4, 0.45)), "vellid_frame", "wing_left", "wing_right")
    m.pair(outer(beam((15.5, 0.3, 1.8), (13.5, 0.3, -2.6), 0.3, 0.34)), "vellid_frame", "wing_left", "wing_right")
    m.pair(outer(move(along_y(lathe(8, [(0.36, 1.8, 1.8), (0.52, 1.8, 1.8)])), (11.4, 0, 1.0))), "vellid_eye",
           "wing_left", "wing_right")
    m.pair(outer(move(along_y(lathe(6, [(0.45, 0.95, 0.95), (0.64, 0.95, 0.95)])), (11.4, 0, 1.0))), "vellid_vein",
           "wing_left", "wing_right")
    m.pair(outer(gem((11.4, 0.7, 1.0), 0.42)), "vellid_lamp", "wing_left", "wing_right")
    m.pair(outer(move(along_y(lathe(8, [(0.08, 1.8, 1.8), (0.24, 1.8, 1.8)])), (11.4, 0, 1.0))), "vellid_eye",
           "wing_left", "wing_right")
    # A lantern on a cord under each wing tip.
    tip = place(outer, (14.6, 0.2, 0.6))
    for side, box_name in ((1, "wing_left"), (-1, "wing_right")):
        m.add(beam((side * tip[0], tip[1], tip[2]), (side * tip[0], tip[1] - 1.6, tip[2]), 0.14), "vellid_frame",
              box_name)
        lantern(side * tip[0], tip[1] - 1.6, tip[2], 0.65, box_name)

    # The hind wings: smaller, drooped, each with a spar and a tail.
    def drooped(shape):
        return pitch(roll(shape, -22, (1.0, 0.0)), 14, (0.0, -1.5))

    m.pair(drooped(plate([(1.0, -1.2), (7.5, -3.2), (9.5, -9.8), (7.0, -8.0), (4.5, -8.8), (1.0, -5.5)], 0.22)),
           "vellid_wing", "wing_left", "wing_right")
    m.pair(drooped(beam((1.0, 0.12, -2.0), (9.4, 0.12, -9.6), 0.36, 0.22)), "vellid_frame", "wing_left",
           "wing_right")
    m.pair(drooped(beam((1.0, 0.12, -3.4), (4.6, 0.12, -8.6), 0.26, 0.2)), "vellid_vein", "wing_left", "wing_right")

    # The tail: a cord with three lanterns on it, each smaller than the last, and a red tassel.
    m.add(beam((0, 0, -9.0), (0, -1.5, -21.0), 0.3), "vellid_frame", "tail")
    for z, y, r in ((-12.5, -0.44, 0.75), (-16.0, -0.88, 0.62), (-19.3, -1.29, 0.5)):
        m.add(lathe(6, [(z - 1.5 * r, 0, 0, 0, y), (z - 0.6 * r, r, r, 0, y), (z + 0.6 * r, r, r, 0, y),
                        (z + 1.5 * r, 0, 0, 0, y)], start=up), "vellid_lamp", "tail")
        m.add(lathe(6, [(z - 0.16 * r, 1.08 * r, 1.08 * r, 0, y), (z + 0.16 * r, 1.08 * r, 1.08 * r, 0, y)],
                    start=up), "vellid_frame", "tail")
    m.add(gem((0, -1.52, -21.2), 0.4, 0.7), "vellid_eye", "tail")
    return m


def gnat():
    m = Model("gnat", "The tug's homing craft: a thin dart with a red seeker behind a probe, a dark motor with an "
                      "open nozzle, four swept fins with hazard tips and four vanes")
    flat = 22.5
    # The body: white, a dark motor case aft of a seam, a hazard band, and a grey collar under the seeker.
    m.add(lathe(8, [(-1.4, 0.25, 0.25), (0.8, 0.25, 0.25)], start=flat), "human_white", "body")
    m.add(lathe(8, [(-1.42, 0.265, 0.265), (-0.75, 0.265, 0.265)], start=flat), "human_grey", "body")
    m.add(lathe(8, [(-0.75, 0.275, 0.275), (-0.68, 0.275, 0.275)], start=flat), "human_dark", "body")
    m.add(lathe(8, [(0.3, 0.28, 0.28), (0.58, 0.28, 0.28)], start=flat), "human_hazard", "body")
    m.add(lathe(8, [(0.76, 0.275, 0.275), (0.88, 0.26, 0.26)], start=flat), "human_grey", "body")
    # The seeker: a red nose with a lamp for an eye and a probe ahead of it.
    m.add(lathe(8, [(0.86, 0.24, 0.24), (1.2, 0.18, 0.18), (1.46, 0.08, 0.08)], start=flat), "human_signal", "body")
    m.add(lathe(8, [(1.45, 0.085, 0.085), (1.56, 0, 0)], start=flat), "human_lamp", "body")
    m.add(beam((0, 0, 1.5), (0, 0, 1.75), 0.03), "human_dark", "body")
    # The nozzle: open astern, with a lit throat.
    m.add(tube(8, -1.75, -1.4, 0.24, 0.2, 0.19, 0.14, start=flat), "human_dark", "body")
    m.add(lathe(8, [(-1.56, 0.16, 0.16), (-1.5, 0.15, 0.15)], start=flat), "human_lamp", "body")
    # A cable duct along the back and two lugs for the rail it is launched from.
    m.add(beam((0, 0.25, -0.6), (0, 0.25, 0.7), 0.08, 0.06), "human_grey", "body")
    for z in (-0.35, 0.15):
        m.add(box((0, -0.27, z), (0.1, 0.08, 0.14)), "human_dark", "body")
    # The fins: four swept ones aft, each with a hazard tip, and four small vanes forward.
    fin = plate([(0.22, -0.5), (0.85, -1.2), (0.85, -1.55), (0.22, -1.4)], 0.06)
    tip = plate([(0.7, -1.03), (0.85, -1.2), (0.85, -1.55), (0.7, -1.51)], 0.085)
    vane = plate([(0.22, 0.22), (0.5, -0.02), (0.5, -0.2), (0.22, -0.2)], 0.05)
    for k in range(4):
        m.add(roll(fin, 45 + 90 * k), "human_grey", "body")
        m.add(roll(tip, 45 + 90 * k), "human_hazard", "body")
        m.add(roll(vane, 90 * k), "human_dark", "body")
    return m


def hornet():
    m = Model("hornet", "The tug's flown craft: a one-seat skiff of ark salvage, a banded engine behind a "
                        "narrow waist, with two pairs of wings")
    flat = 22.5  # eight sides with a flat top, bottom and flanks

    # The fore hull: the seat and the nose, drooping to a grey cap and a probe.
    m.add(lathe(8, [(0.1, 0.34, 0.32), (0.45, 0.62, 0.56), (1.2, 0.66, 0.58, 0, -0.02), (1.9, 0.52, 0.44, 0, -0.08),
                    (2.45, 0.33, 0.27, 0, -0.15)], start=flat), "human_white", "body")
    m.add(lathe(8, [(2.44, 0.325, 0.265, 0, -0.15), (2.85, 0.14, 0.12, 0, -0.2), (3.0, 0, 0, 0, -0.21)], start=flat),
          "human_grey", "body")
    m.add(lathe(8, [(2.38, 0.36, 0.3, 0, -0.145), (2.48, 0.345, 0.285, 0, -0.155)], start=flat), "human_dark", "body")
    m.add(beam((0, -0.21, 2.95), (0, -0.21, 3.3), 0.05), "human_dark", "body")
    # The canopy: a bubble in a dark sill with a hoop, and the headrest fairing behind it.
    m.add(ball((0, 0.47, 1.45), 0.36, sides=8, bands=4, stretch=(0.86, 0.86, 1.9)), "human_lamp", "body")
    m.add(lathe(8, [(0.8, 0.3, 0.1, 0, 0.47), (1.5, 0.36, 0.1, 0, 0.44), (2.1, 0.2, 0.08, 0, 0.36)], start=flat),
          "human_dark", "body")
    m.add(lathe(8, [(1.14, 0.3, 0.3, 0, 0.47), (1.21, 0.3, 0.3, 0, 0.47)], start=flat), "human_dark", "body")
    m.add(lathe(4, [(0.2, 0.1, 0.06, 0, 0.42), (0.75, 0.2, 0.2, 0, 0.5), (0.95, 0.2, 0.22, 0, 0.5)]),
          "human_white", "body")
    # The spine: a conduit from the headrest over the waist to the engine.
    m.add(beam((0, 0.52, 0.5), (0, 0.6, -1.0), 0.2, 0.14), "human_grey", "body")
    m.add(box((0, 0.62, -0.25), (0.28, 0.14, 0.3)), "human_hazard", "body")
    # A whip aerial, off to the right as it was fitted.
    m.add(beam((-0.3, 0.45, 0.6), (-0.36, 1.0, 0.2), 0.04), "human_dark", "body")
    m.add(box((-0.3, 0.5, 0.6), (0.14, 0.1, 0.14)), "human_grey", "body")

    # The cheek intakes: open ducts with a dark throat, faired into the waist.
    duct = tube(4, 0.75, 1.45, (0.17, 0.25), (0.17, 0.25), (0.12, 0.2), (0.13, 0.21), (0.74, -0.1))
    m.pair(duct, "human_grey", "body")
    m.pair(box((0.74, -0.1, 0.95), (0.26, 0.42, 0.3)), "human_dark", "body")
    m.pair(lathe(4, [(-0.25, 0.06, 0.1, 0.36, -0.08), (0.77, 0.165, 0.245, 0.74, -0.1)]), "human_grey", "body")
    m.pair(box((0.74, 0.17, 1.2), (0.36, 0.05, 0.2)), "human_hazard", "body")

    # The waist: a thin dark neck with a feed pipe down each side.
    m.add(lathe(8, [(-0.45, 0.3, 0.3), (0.2, 0.3, 0.3)], start=flat), "human_dark", "body")
    m.pair(beam((0.3, 0.16, 0.25), (0.34, 0.2, -0.55), 0.09), "human_hazard", "body")

    # The engine: five overlapping bands, hazard and dark by turns, each standing proud of the next.
    def girth(z):
        knots = [(-0.35, 0.4), (-0.75, 0.6), (-1.25, 0.67), (-1.8, 0.58), (-2.3, 0.42)]
        for (z0, r0), (z1, r1) in zip(knots, knots[1:]):
            if z1 <= z <= z0:
                return r0 + (r1 - r0) * (z - z0) / (z1 - z0)
        return knots[-1][1]

    bands = [(-0.35, -0.75, "human_white"), (-0.75, -1.1, "human_hazard"), (-1.1, -1.45, "human_dark"),
             (-1.45, -1.8, "human_hazard"), (-1.8, -2.3, "human_dark")]
    for front, back, colour in bands:
        m.add(lathe(8, [(back - 0.04, girth(back) + 0.035, girth(back) * 0.94 + 0.035),
                        (front, girth(front), girth(front) * 0.94)], start=flat), colour, "body")
    # The nozzle: a bell open astern, the lit throat inside it and a spike in the middle.
    m.add(tube(8, -2.78, -2.3, 0.5, 0.4, 0.42, 0.3, start=flat), "human_grey", "body")
    m.add(lathe(8, [(-2.5, 0.4, 0.4), (-2.4, 0.36, 0.36)], start=flat), "human_lamp", "body")
    m.add(lathe(6, [(-2.86, 0, 0), (-2.6, 0.13, 0.13), (-2.42, 0.16, 0.16)]), "human_dark", "body")
    for k in range(4):
        m.add(roll(box((0, 0.47, -2.5), (0.12, 0.1, 0.44)), 45 + 90 * k), "human_dark", "body")
    # The fin, with a hazard cap, and a sting below the nozzle.
    m.add(plate([(-0.95, 0.52), (-1.95, 0.45), (-2.52, 1.24), (-2.12, 1.24)], 0.09, plane="zy"), "human_grey", "body")
    m.add(plate([(-1.8, 1.04), (-2.37, 1.04), (-2.52, 1.24), (-2.12, 1.24)], 0.13, plane="zy"), "human_hazard", "body")
    m.add(beam((0, -0.4, -1.9), (0, -0.52, -2.84), 0.06), "human_dark", "body")

    # Underneath: a belly tank across the waist, two guns under the chin, and the skids.
    m.add(lathe(6, [(-0.75, 0, 0, 0, -0.44), (-0.5, 0.2, 0.17, 0, -0.5), (0.7, 0.2, 0.17, 0, -0.52),
                    (1.0, 0, 0, 0, -0.5)]), "human_grey", "body")
    m.add(lathe(6, [(0.0, 0.215, 0.185, 0, -0.51), (0.15, 0.215, 0.185, 0, -0.515)]), "human_signal", "body")
    m.pair(lathe(6, [(1.3, 0.055, 0.055, 0.3, -0.45), (2.75, 0.055, 0.055, 0.3, -0.45)]), "human_dark", "body")
    m.pair(box((0.3, -0.42, 1.55), (0.17, 0.17, 0.6)), "human_grey", "body")
    m.pair(lathe(6, [(2.62, 0.08, 0.08, 0.3, -0.45), (2.72, 0.08, 0.08, 0.3, -0.45)]), "human_hazard", "body")
    m.pair(beam((0.46, -0.76, -0.55), (0.46, -0.76, 1.25), 0.09, 0.06), "human_dark", "body")
    m.pair(beam((0.46, -0.76, 1.25), (0.46, -0.64, 1.55), 0.09, 0.06), "human_dark", "body")
    m.pair(beam((0.36, -0.42, 0.9), (0.46, -0.76, 1.0), 0.06), "human_grey", "body")
    m.pair(beam((0.2, -0.22, -0.2), (0.46, -0.76, -0.3), 0.06), "human_grey", "body")

    # The fore wings: white, raised a little, with a dark leading edge, a hazard tip, a flap, a tip
    # rail with a lamp, and a store on a pylon beneath.
    def raised(shape):
        return roll(shape, 10, (0.45, 0.1))

    fore = plate([(0.45, 1.1), (1.2, 0.75), (3.05, -0.33), (3.18, -0.6), (3.18, -1.0), (1.4, -0.55), (0.45, -0.25)],
                 0.1, at=0.1)
    m.pair(raised(fore), "human_white", "wings")
    m.pair(raised(beam((0.45, 0.1, 1.08), (1.2, 0.1, 0.74), 0.13, 0.15)), "human_dark", "wings")
    m.pair(raised(beam((1.2, 0.1, 0.74), (3.05, 0.1, -0.34), 0.13, 0.15)), "human_dark", "wings")
    m.pair(raised(plate([(2.45, 0.0), (3.05, -0.34), (3.18, -0.6), (3.18, -1.0), (2.45, -0.8)], 0.13, at=0.1)),
           "human_hazard", "wings")
    m.pair(raised(plate([(1.5, -0.4), (2.35, -0.63), (2.35, -0.82), (1.5, -0.6)], 0.13, at=0.1)), "human_grey",
           "wings")
    m.pair(raised(beam((3.19, 0.1, -0.4), (3.19, 0.1, -1.2), 0.07, 0.1)), "human_dark", "wings")
    m.add(raised(gem((3.19, 0.1, -1.25), 0.07, 0.12)), "human_signal", "wings")
    m.add(mirror(raised(gem((3.19, 0.1, -1.25), 0.07, 0.12))), "human_lamp", "wings")
    m.pair(raised(box((1.95, -0.06, -0.1), (0.07, 0.22, 0.5))), "human_dark", "wings")
    m.pair(raised(lathe(6, [(-0.7, 0.07, 0.07, 1.95, -0.25), (-0.55, 0.12, 0.12, 1.95, -0.25),
                            (0.25, 0.12, 0.12, 1.95, -0.25)])), "human_grey", "wings")
    m.pair(raised(lathe(6, [(0.24, 0.115, 0.115, 1.95, -0.25), (0.6, 0, 0, 1.95, -0.25)])), "human_signal", "wings")
    # The wing roots: a blended shoulder on each side, and a brace from the belly to the wing.
    m.pair(lathe(4, [(-0.35, 0.3, 0.07, 0.5, 0.1), (0.4, 0.42, 0.1, 0.5, 0.1), (1.2, 0.2, 0.07, 0.5, 0.1)]),
           "human_grey", "wings")
    m.pair(raised(beam((0.5, -0.38, 0.3), (1.45, 0.06, 0.15), 0.06)), "human_dark", "wings")
    # What was patched: a plate over the left wing's root, and a panel seam across the right.
    m.add(raised(plate([(0.8, 0.6), (1.3, 0.38), (1.3, -0.3), (0.8, -0.18)], 0.13, at=0.1)), "human_grey", "wings")
    m.add(mirror(raised(beam((1.6, 0.1, 0.45), (1.6, 0.1, -0.55), 0.05, 0.13))), "human_dark", "wings")
    m.add(mirror(raised(beam((0.9, 0.1, 0.8), (0.9, 0.1, -0.35), 0.05, 0.13))), "human_dark", "wings")

    # The hind wings: grey, dropped and swept hard back from the engine, each with a tip fin.
    def dropped(shape):
        return roll(shape, -12, (0.45, 0.0))

    hind = plate([(0.45, -0.6), (1.0, -0.85), (2.45, -2.15), (2.55, -2.45), (2.5, -2.8), (1.2, -2.0), (0.45, -1.5)],
                 0.09, at=0.0)
    m.pair(dropped(hind), "human_grey", "wings")
    m.pair(dropped(beam((0.45, 0.0, -0.62), (1.0, 0.0, -0.87), 0.11, 0.13)), "human_dark", "wings")
    m.pair(dropped(beam((1.0, 0.0, -0.87), (2.45, 0.0, -2.17), 0.11, 0.13)), "human_dark", "wings")
    m.pair(dropped(plate([(1.3, -1.35), (1.9, -1.9), (1.9, -2.3), (1.3, -1.93)], 0.12, at=0.0)), "human_white",
           "wings")
    m.pair(dropped(plate([(-2.2, -0.04), (-2.8, -0.04), (-2.9, 0.36), (-2.6, 0.36)], 0.07, plane="zy", at=2.5)),
           "human_dark", "wings")
    m.pair(dropped(plate([(-2.5, 0.24), (-2.87, 0.24), (-2.9, 0.36), (-2.6, 0.36)], 0.1, plane="zy", at=2.5)),
           "human_hazard", "wings")
    return m


def maul():
    m = Model("maul", "The tug's ram: a blunt heavy head on a short body with four boosters")
    m.add(lathe(8, [(0.5, 1.1, 1.1), (0.9, 1.45, 1.45), (1.8, 1.45, 1.45), (2.3, 1.1, 1.1)], start=22.5),
          "human_dark", "head")
    m.add(lathe(8, [(2.25, 0.95, 0.95), (2.45, 0.8, 0.8)], start=22.5), "human_hazard", "head")
    m.add(lathe(8, [(1.15, 1.5, 1.5), (1.5, 1.5, 1.5)], start=22.5), "human_hazard", "head")
    m.add(lathe(8, [(-1.7, 0.75, 0.75), (0.6, 0.85, 0.85)], start=22.5), "human_white", "body")
    m.add(lathe(8, [(-0.9, 0.88, 0.88), (-0.5, 0.88, 0.88)], start=22.5), "human_signal", "body")
    for sx in (-1, 1):
        for sy in (-1, 1):
            x, y = 0.8 * sx, 0.8 * sy
            m.add(lathe(6, [(-2.5, 0.38, 0.38, x, y), (-1.0, 0.3, 0.3, x, y), (-0.5, 0, 0, x * 0.8, y * 0.8)]),
                  "human_grey", "body")
            m.add(lathe(6, [(-2.6, 0.28, 0.28, x, y), (-2.45, 0.28, 0.28, x, y)]), "human_lamp", "body")
            m.add(beam((x * 1.05, y * 1.05, -0.6), (x * 1.5, y * 1.5, 0.9), 0.16), "human_grey", "head")
    return m


def hail_buoy():
    m = Model("hail_buoy", "The tug's hail buoy: a white ball in a hazard ring on four struts, an open dish with a "
                           "lamp on its feed, a beacon, a pack with a handle, and three masts")
    flat = 22.5
    # The ball, with a dark seam round it, and the pack and handle on its back.
    m.add(ball((0, 0, 0), 0.6, sides=8, bands=6), "human_white", "body")
    m.add(lathe(8, [(-0.05, 0.615, 0.615), (0.05, 0.615, 0.615)]), "human_dark", "body")
    m.add(box((0, 0, -0.6), (0.5, 0.5, 0.3)), "human_grey", "body", bevel=0.06)
    m.add(box((0, 0, -0.77), (0.52, 0.14, 0.05)), "human_hazard", "body")
    for x in (-0.3, 0.3):
        m.add(beam((x, -0.3, -0.7), (x, -0.3, -0.98), 0.05), "human_dark", "body")
    m.add(beam((-0.33, -0.3, -0.98), (0.33, -0.3, -0.98), 0.05), "human_dark", "body")
    # The hazard ring, standing off the ball on four struts, with a thruster block at each quarter.
    m.add(tube(8, -0.17, -0.03, 0.98, 0.98, 0.84, 0.84, start=flat), "human_hazard", "body")
    for k in range(4):
        a = math.radians(45 + 90 * k)
        m.add(beam((0.5 * math.cos(a), 0.5 * math.sin(a), -0.1), (0.88 * math.cos(a), 0.88 * math.sin(a), -0.1), 0.07),
              "human_grey", "body")
    for x, y in ((-0.84, 0), (0.84, 0), (0, -0.84), (0, 0.84)):
        m.add(box((x, y, -0.1), (0.2, 0.2, 0.22)), "human_dark", "body")
    # The dish: an open cone, its feed on three stays, and the lamp at the feed's tip.
    m.add(tube(8, 0.45, 0.95, 0.2, 0.75, 0.14, 0.71, start=flat), "human_grey", "body")
    m.add(lathe(8, [(0.5, 0.2, 0.2), (0.62, 0.3, 0.3)], start=flat), "human_white", "body")
    m.add(beam((0, 0, 0.55), (0, 0, 1.3), 0.07), "human_dark", "body")
    m.add(gem((0, 0, 1.35), 0.12), "human_lamp", "body")
    for k in range(3):
        a = math.radians(90 + 120 * k)
        m.add(beam((0.66 * math.cos(a), 0.66 * math.sin(a), 0.93), (0, 0, 1.25), 0.035), "human_dark", "body")
    # A beacon on top.
    m.add(along_y(lathe(6, [(0.5, 0.12, 0.12, 0, 0.2), (0.7, 0.1, 0.1, 0, 0.2)])), "human_dark", "body")
    m.add(along_y(lathe(6, [(0.7, 0.09, 0.09, 0, 0.2), (0.82, 0.09, 0.09, 0, 0.2), (0.88, 0, 0, 0, 0.2)])),
          "human_lamp", "body")
    # The three masts, each with a spreader and a red tip.
    for tip in ((0.0, 1.3, -0.6), (1.1, -0.7, -0.6), (-1.1, -0.7, -0.6)):
        m.add(beam((tip[0] * 0.35, tip[1] * 0.35, -0.15), tip, 0.07), "human_dark", "body")
        m.add(gem(tip, 0.11), "human_signal", "body")
        m.add(box((tip[0] * 0.72, tip[1] * 0.72, -0.41), (0.18, 0.18, 0.05)), "human_grey", "body")
    return m


def bolt():
    m = Model("bolt", "A heavy shot: a bright six-sided splinter with three glowing blades")
    m.add(lathe(6, [(-2.0, 0, 0), (-1.0, 0.28, 0.28), (1.2, 0.32, 0.32), (2.0, 0, 0)]), "bolt_core", "body")
    blade = lathe(4, [(-2.5, 0, 0), (-0.2, 0.62, 0.05), (2.5, 0, 0)], start=0.0)
    for k in range(3):
        m.add(roll(blade, 60 * k), "bolt_edge", "body")
    return m


def tug():
    m = Model("tug", "The player's salvage tug: a rust-painted hull over two keels with a launch tunnel between "
                     "them, the engine room's five bays set out along its back as the room's panel shows them, "
                     "four bell mounts astern, a glazed cabin at the bow, and a bay for each craft it launches")
    paint, rust, steel, glass, burn, tank, core = ("tug_paint", "tug_rust", "tug_steel", "tug_cabin", "tug_burn",
                                                   "tug_tank", "tug_core")
    white, hazard, grey, dark, red, lamp = ("human_white", "human_hazard", "human_grey", "human_dark",
                                            "human_signal", "human_lamp")
    deck = 4.7  # the height of the hull's back, which the bays stand on

    def stood(rings, x, z, sides=6, start=None):
        """A turned piece standing on the deck at (x, z): a ring is (height above the deck, radius)."""
        return move(along_y(lathe(sides, [(h, r, r) for h, r in rings], start=start)), (x, deck, z))

    def about(centre, radius, count, first):
        """Places evenly about `centre` (x, z), the first `first` degrees round from the port side towards the
        bow: the room's panel has the stern at its left and the port side at its top."""
        return [(centre[0] + radius * math.cos(math.radians(first + 360.0 * k / count)),
                 centre[1] + radius * math.sin(math.radians(first + 360.0 * k / count))) for k in range(count)]

    # The hull: two decks from the stern bulkhead to a tapered bow, hooped by three frames, over a keel each side
    # that leaves a tunnel 9 m wide and 4.7 m high beneath it; an engine block closes the tunnel astern.
    m.add(lathe(4, [(-18.5, 7.6, 2.5, 0, 1.7), (-17.5, 8.5, 3.0, 0, 1.7), (17.0, 8.5, 3.0, 0, 1.7),
                    (21.5, 5.0, 2.2, 0, 2.3)]), paint, "hull", bevel=0.5)
    for z in (-4.2, 0.4, 16.6):
        m.add(lathe(4, [(z - 0.12, 8.56, 3.06, 0, 1.7), (z + 0.12, 8.56, 3.06, 0, 1.7)]), dark, "hull")
    keel = lathe(4, [(-16.5, 1.6, 1.9, 6.5, -3.2), (-14.5, 2.0, 2.35, 6.5, -3.65), (12.4, 2.0, 2.35, 6.5, -3.65),
                     (13.0, 1.8, 2.15, 6.5, -3.65)])
    m.pair(keel, paint, "keel_left", "keel_right", bevel=0.35)
    m.add(box((0, -3.4, -13.25), (9.2, 4.2, 8.5)), steel, "stern", bevel=0.4)

    # Astern: four mounts for thrust bells in a row. Three bells are fitted, each open with its lit throat; the
    # starboard outer mount is blanked off and crossed out.
    for x in (6.3, 2.1, -2.1):
        m.add(tube(6, -21.3, -18.3, 1.8, 1.15, 1.5, 0.85, (x, 1.7)), steel, "stern")
        m.add(lathe(6, [(-20.0, 1.15, 1.15, x, 1.7), (-18.6, 0, 0, x, 1.7)]), burn, "stern")
    m.add(lathe(6, [(-19.0, 1.25, 1.25, -6.3, 1.7), (-18.3, 1.4, 1.4, -6.3, 1.7)]), dark, "stern")
    m.add(beam((-7.2, 0.8, -19.05), (-5.4, 2.6, -19.05), 0.3, 0.12), hazard, "stern")

    # THE DRIVE (eight sockets): the coil ring's drum on the after deck, a hazard band round its foot, the
    # reactor's hub alight in the middle, and a cap for each socket: coils and bells by turns, two blanked.
    drive = (0.0, -10.6)
    m.add(stood([(0, 6.15), (0.3, 6.15)], *drive, sides=8, start=22.5), hazard, "hull")
    m.add(stood([(0.3, 6.0), (1.0, 6.0), (1.3, 5.3)], *drive, sides=8, start=22.5), dark, "hull")
    m.add(stood([(1.3, 2.7), (1.6, 2.5)], *drive, sides=8, start=22.5), hazard, "hull")
    m.add(stood([(1.6, 1.6), (2.2, 0)], *drive), core, "hull")
    for k, (x, z) in enumerate(about(drive, 4.3, 8, 22.5)):
        if k >= 6:
            m.add(box((x, deck + 1.36, z), (1.4, 0.12, 1.4)), hazard, "hull")
        else:
            m.add(stood([(1.3, 0.85), (1.95, 0)], x, z), steel if k % 2 else hazard, "hull")
    # The fans in the after corners and the two accumulators by the drum.
    m.pair(stood([(0, 1.3), (0.5, 0)], 6.7, -15.6), dark, "hull")
    for z in (-6.6, -4.8):
        m.add(stood([(0, 0.9), (1.5, 0)], 7.2, z), tank, "hull")

    # POWER (four sockets): the cell bank across the deck forward of the drum, three stacks in it and one blank.
    m.add(box((-0.1, deck + 0.35, -1.75), (8.8, 0.7, 2.5)), dark, "hull")
    for k, x in enumerate((2.83, 0.88, -1.07, -3.02)):
        if k < 3:
            m.add(box((x, deck + 0.95, -1.75), (1.5, 0.6, 1.9)), tank, "hull")
        else:
            m.add(box((x, deck + 0.76, -1.75), (1.5, 0.12, 1.9)), hazard, "hull")

    # THE LANCE (six sockets): its bench along the port shoulder towards the bow, three emitters and two lenses
    # in it and one blank, the barrel run out past the bow, and the hazard line the panel paints beside it.
    m.add(box((6.64, deck + 0.4, 8.2), (2.0, 0.8, 15.0)), grey, "hull")
    for k, z in enumerate((1.9, 4.42, 6.94, 9.46, 11.97, 14.5)):
        if k < 5:
            m.add(box((6.64, deck + 1.05, z), (1.5, 0.5, 1.7)), red if k < 3 else lamp, "hull")
        else:
            m.add(box((6.64, deck + 0.86, z), (1.5, 0.12, 1.7)), hazard, "hull")
    m.add(lathe(6, [(15.7, 0.7, 0.7, 6.64, deck + 0.6), (21.3, 0.42, 0.42, 6.64, deck + 0.6)]), steel, "hull")
    m.add(gem((6.64, deck + 0.6, 21.4), 0.34, 0.5), red, "hull")
    m.add(box((5.25, deck + 0.05, 8.2), (0.4, 0.1, 14.0)), hazard, "hull")

    # THE SCREENS (six sockets): the six-sided frame amidships about its projector, four screens in it, two blank.
    screens = (-1.72, 5.96)
    m.add(stood([(0, 4.5), (0.35, 4.3)], *screens, start=0.0), steel, "hull")
    m.add(stood([(0.35, 1.3), (1.25, 0)], *screens), burn, "hull")
    for k, (x, z) in enumerate(about(screens, 3.25, 6, 30.0)):
        if k < 4:
            m.add(stood([(0.35, 0.85), (1.0, 0)], x, z), lamp, "hull")
        else:
            m.add(box((x, deck + 0.41, z), (1.4, 0.12, 1.4)), hazard, "hull")

    # THE EYES (four sockets): the cross of their mount forward, a star compass or a range eye at each end.
    eyes = (-1.72, 14.28)
    m.add(box((eyes[0], deck + 0.15, eyes[1]), (5.6, 0.3, 0.6)), hazard, "hull")
    m.add(box((eyes[0], deck + 0.15, eyes[1]), (0.6, 0.3, 5.6)), hazard, "hull")
    m.add(gem((eyes[0], deck + 0.45, eyes[1]), 0.45), lamp, "hull")
    for k, (x, z) in enumerate(about(eyes, 2.03, 4, 0.0)):
        m.add(stood([(0.3, 0.85), (1.2, 0)], x, z), white if k % 2 else grey, "hull")

    # The three tanks of ballast ice, slung along the starboard shoulder as they lie along the room's lower wall.
    for z in (2.8, 5.85, 8.9):
        m.add(lathe(6, [(z - 1.4, 0, 0, -7.3, deck + 0.35), (z - 0.9, 1.15, 1.15, -7.3, deck + 0.35),
                        (z + 0.9, 1.15, 1.15, -7.3, deck + 0.35), (z + 1.4, 0, 0, -7.3, deck + 0.35)]),
              tank, "hull")
    m.add(box((-7.3, deck + 0.35, 5.85), (0.5, 0.5, 8.6)), steel, "hull")

    # The cabin at the bow: glass under a painted roof on two posts, a mast with its lamp, the lamp on the nose,
    # and the red and green lamps of the two sides.
    m.add(lathe(4, [(17.5, 4.6, 1.25, 0, deck + 1.15), (19.8, 4.4, 1.25, 0, deck + 1.15),
                    (21.4, 3.4, 0.6, 0, deck + 0.3)]), glass, "cabin")
    m.add(box((0, deck + 2.5, 18.5), (9.6, 0.3, 2.9)), paint, "cabin")
    m.pair(beam((1.5, deck + 2.4, 19.8), (1.5, deck + 0.6, 21.35), 0.3), dark, "cabin")
    m.add(beam((0, deck + 2.6, 18.3), (0, deck + 4.1, 17.9), 0.28), steel, "cabin")
    m.add(gem((0, deck + 4.3, 17.86), 0.35), core, "cabin")
    m.add(stood([(2.65, 0), (3.3, 1.0)], -3.0, 18.4), white, "cabin")
    m.add(lathe(6, [(21.3, 0.75, 0.75, 0, 1.2), (21.9, 0.6, 0.6, 0, 1.2), (22.0, 0, 0, 0, 1.2)]), lamp, "hull")
    m.add(gem((8.5, 3.6, 15.4), 0.32), red, "hull")
    m.add(gem((-8.5, 3.6, 15.4), 0.32), "tug_go", "hull")

    # Doors: the crew's lock in the port side under a hazard lintel, and the pod's round hatch to starboard.
    m.add(box((8.5, 1.3, 13.2), (0.16, 2.1, 1.3)), dark, "hull")
    m.add(box((8.5, 2.5, 13.2), (0.2, 0.3, 1.9)), hazard, "hull")
    m.add(move(along_x(lathe(6, [(-0.12, 1.25, 1.25), (0.12, 1.25, 1.25)])), (-8.5, 1.6, 13.2)), hazard, "hull")
    m.add(move(along_x(lathe(6, [(-0.1, 0.9, 0.9), (-0.32, 0, 0)])), (-8.5, 1.6, 13.2)), white, "hull")
    # A line of lit ports along the crew's deck each side, a seam down each flank, and the blocks of the
    # steering jets at the four corners.
    m.pair(box((8.5, 2.9, 8.0), (0.12, 0.6, 6.0)), lamp, "hull")
    m.pair(box((8.5, 0.2, -1.0), (0.1, 0.16, 30.0)), dark, "hull")
    for z in (-16.0, 15.2):
        m.pair(box((8.4, 4.3, z), (0.6, 0.8, 1.4)), dark, "hull")
    m.pair(gem((7.4, 4.0, -18.55), 0.3), red, "stern")

    # What has rusted through and what was patched: darker paint on the flanks and the keels, grey plate on the deck.
    m.add(box((8.5, 2.9, -9.0), (0.12, 2.2, 4.4)), rust, "hull")
    m.add(box((-8.5, 0.5, 7.0), (0.12, 1.8, 3.6)), rust, "hull")
    m.add(box((-8.5, 2.6, -13.0), (0.12, 2.6, 2.4)), grey, "hull")
    m.add(box((3.4, deck, 13.6), (2.6, 0.12, 2.2)), grey, "hull")
    m.add(box((-5.2, deck, -3.4), (2.2, 0.12, 1.8)), rust, "hull")
    m.add(box((8.5, -3.2, 2.0), (0.12, 2.4, 6.0)), rust, "keel_left")
    m.add(box((-8.5, -4.2, -8.0), (0.12, 1.6, 4.0)), grey, "keel_right")
    m.add(box((0, -5.5, -13.0), (5.0, 0.12, 3.0)), rust, "stern")

    # THE GNATS' MAGAZINE, on the nose of the port keel: six tubes, four with a seeker showing and two empty.
    m.add(box((6.5, -3.65, 13.3), (3.7, 4.2, 0.9)), white, "keel_left")
    for row, y in enumerate((-2.4, -3.65, -4.9)):
        for x in (5.65, 7.35):
            if row == 2:
                m.add(box((x, y, 13.72), (1.05, 1.05, 0.12)), dark, "keel_left")
            else:
                m.add(lathe(6, [(13.7, 0.5, 0.5, x, y), (14.25, 0, 0, x, y)]), red, "keel_left")
    m.add(box((6.5, -1.42, 13.5), (3.7, 0.25, 1.0)), hazard, "keel_left")
    # THE MAUL'S BAY, on the nose of the starboard keel: a short heavy tube, its hatch shut, between two jaws.
    m.add(box((-6.5, -3.65, 13.3), (3.7, 4.2, 0.9)), white, "keel_right")
    m.add(tube(6, 13.6, 15.2, 1.95, 1.95, 1.6, 1.6, (-6.5, -3.65)), dark, "keel_right")
    m.add(lathe(6, [(14.3, 1.6, 1.6, -6.5, -3.65), (14.7, 0, 0, -6.5, -3.65)]), grey, "keel_right")
    for y in (-1.75, -5.55):
        m.add(box((-6.5, y, 14.7), (1.7, 0.5, 1.5)), hazard, "keel_right")

    # THE HORNET'S CRADLE, in the tunnel, open below and ahead: it is built about the place the fight drops a
    # launched craft, straight under the centre of mass, so the craft is seen to leave from it. Two rails
    # under the tunnel's roof, an arm each side that holds the craft by its back, the launch rail running
    # forward to a hazard stop, hazard lips along the keels and a lamp at each corner.
    centre = centre_of(m)
    y0, z0 = centre[1] - LAUNCH_DROP, centre[2]
    top = y0 + 1.2 + 0.25  # the craft's back, with a hand of room
    if not (-8.0 < z0 - 3.5 and z0 + 4.0 < 12.0 and -1.6 > top and y0 - 0.9 > -6.0):
        raise ValueError("the cradle does not lie in the tunnel: %s" % ([y0, z0],))
    m.pair(beam((1.6, -1.45, z0 - 4.0), (1.6, -1.45, z0 + 4.6), 0.3), grey, "hull")
    m.pair(beam((1.6, -1.3, z0 - 0.3), (1.0, top, z0 - 0.3), 0.3), hazard, "hull")
    m.add(beam((-1.0, top, z0 - 0.3), (1.0, top, z0 - 0.3), 0.3, 0.2), grey, "hull")
    m.add(beam((0, -1.5, z0 + 3.0), (0, -1.5, 16.2), 0.5, 0.4), dark, "hull")
    m.add(box((0, -1.55, 16.5), (1.2, 0.5, 0.6)), hazard, "hull")
    m.pair(box((4.42, -5.7, z0 + 0.3), (0.16, 0.5, 9.0)), hazard, "keel_left", "keel_right")
    m.pair(gem((4.3, -1.6, z0 + 4.4), 0.3), lamp, "hull")
    m.pair(gem((4.3, -1.6, z0 - 3.8), 0.3), red, "hull")
    m.marks = {"cradle": (0.0, y0, z0), "homing_drop": (0.0, centre[1] - HOMING_DROP, z0),
               "gnat_magazine": (6.5, -3.65, 14.25), "maul_bay": (-6.5, -3.65, 15.2),
               "pod_hatch": (-8.82, 1.6, 13.2)}
    return m


# (The tug is last: the exporter's output for a model depends on what it exported before it, and the nine that
# were made before the tug keep their bytes.)
MODELS = [hammer, spark, skiff, kite, gnat, hornet, maul, hail_buoy, bolt, tug]


# ---------------------------------------------------------------- building


def solid(shape, bevel):
    """The shape as triangles, its faces turned outward and its sharp edges bevelled."""
    points, faces = shape
    bm = bmesh.new()
    made = [bm.verts.new(p) for p in points]
    for f in faces:
        bm.faces.new([made[i] for i in f])
    bm.normal_update()
    bmesh.ops.recalc_face_normals(bm, faces=bm.faces[:])
    if bevel > 0:
        sharp = [e for e in bm.edges if len(e.link_faces) == 2 and e.calc_face_angle(0.0) > math.radians(50)]
        bmesh.ops.bevel(bm, geom=sharp, offset=bevel, offset_type="OFFSET", segments=1, profile=0.5,
                        affect="EDGES", clamp_overlap=True)
    bmesh.ops.triangulate(bm, faces=bm.faces[:])
    bmesh.ops.recalc_face_normals(bm, faces=bm.faces[:])
    bm.verts.index_update()
    out_points = [tuple(v.co) for v in bm.verts]
    out_faces = [tuple(v.index for v in f.verts) for f in bm.faces]
    bm.free()
    return out_points, out_faces


def volume_and_centre(points, faces):
    volume = 0.0
    centre = [0.0, 0.0, 0.0]
    for a, b, c in faces:
        pa, pb, pc = points[a], points[b], points[c]
        v = (pa[0] * (pb[1] * pc[2] - pb[2] * pc[1]) - pa[1] * (pb[0] * pc[2] - pb[2] * pc[0])
             + pa[2] * (pb[0] * pc[1] - pb[1] * pc[0])) / 6.0
        volume += v
        for i in range(3):
            centre[i] += v * (pa[i] + pb[i] + pc[i]) / 4.0
    if abs(volume) < 1e-12:
        return 0.0, [0.0, 0.0, 0.0]
    return abs(volume), [c / volume for c in centre]


def centre_of(model):
    """The centre of mass of what a model holds so far: the centre of volume of its pieces, on the centre line."""
    mass, centre = 0.0, [0.0, 0.0, 0.0]
    for shape, _, _, bevel in model.parts:
        volume, c = volume_and_centre(*solid(shape, bevel))
        mass += volume
        for i in range(3):
            centre[i] += volume * c[i]
    return [0.0, centre[1] / mass, centre[2] / mass]


def load_colours():
    with open(os.path.join(HERE, "ships_colours.json"), encoding="utf-8") as f:
        colours = dict(json.load(f)["colours"])
    return {k: tuple(int(v[i:i + 2], 16) / 255.0 for i in (1, 3, 5)) for k, v in colours.items()}


def material(name, rgb):
    mat = bpy.data.materials.new(name)
    try:
        mat.use_nodes = True
    except Exception:
        pass
    shader = next(n for n in mat.node_tree.nodes if n.type == "BSDF_PRINCIPLED")
    shader.inputs["Base Color"].default_value = (rgb[0], rgb[1], rgb[2], 1.0)
    shader.inputs["Metallic"].default_value = 0.0
    shader.inputs["Roughness"].default_value = 1.0
    mat.diffuse_color = (rgb[0], rgb[1], rgb[2], 1.0)
    return mat


def settle(path):
    """Writes the exported file again with each primitive's points and triangles in one fixed
    order and its data laid out afresh: the exporter does not always write them in the same order,
    and the file must rebuild exactly."""
    with open(path, "rb") as f:
        data = f.read()
    size = struct.unpack_from("<I", data, 12)[0]
    doc = json.loads(data[20:20 + size])
    blob = data[20 + size + 8:]
    codes = {5121: "B", 5123: "H", 5125: "I", 5126: "f"}
    counts = {"SCALAR": 1, "VEC3": 3}

    def rows(index):
        a = doc["accessors"][index]
        view = doc["bufferViews"][a["bufferView"]]
        code, n = codes[a["componentType"]], counts[a["type"]]
        step = view.get("byteStride") or struct.calcsize(code) * n
        at = view.get("byteOffset", 0) + a.get("byteOffset", 0)
        return [struct.unpack_from("<%d%s" % (n, code), blob, at + i * step) for i in range(a["count"])]

    out = bytearray()
    accessors, views = [], []

    def put(packed, count, kind, component, target, extra=None):
        while len(out) % 4:
            out.append(0)
        views.append({"buffer": 0, "byteOffset": len(out), "byteLength": len(packed), "target": target})
        out.extend(packed)
        accessor = {"bufferView": len(views) - 1, "componentType": component, "count": count, "type": kind}
        accessor.update(extra or {})
        accessors.append(accessor)
        return len(accessors) - 1

    for mesh in doc["meshes"]:
        for primitive in mesh["primitives"]:
            if sorted(primitive["attributes"]) != ["NORMAL", "POSITION"] or primitive.get("mode", 4) != 4:
                raise ValueError("unexpected primitive in " + path)
            places = rows(primitive["attributes"]["POSITION"])
            normals = rows(primitive["attributes"]["NORMAL"])
            old = [r[0] for r in rows(primitive["indices"])]
            points = sorted(set(zip(places, normals)))
            index = {p: i for i, p in enumerate(points)}
            triangles = []
            for i in range(0, len(old), 3):
                t = [index[(places[v], normals[v])] for v in old[i:i + 3]]
                turn = t.index(min(t))
                triangles.append(tuple(t[turn:] + t[:turn]))
            triangles.sort()
            flat = [v for t in triangles for v in t]
            lo = [min(p[0][i] for p in points) for i in range(3)]
            hi = [max(p[0][i] for p in points) for i in range(3)]
            primitive["attributes"] = {
                "POSITION": put(b"".join(struct.pack("<3f", *p[0]) for p in points), len(points), "VEC3", 5126,
                                34962, {"min": lo, "max": hi}),
                "NORMAL": put(b"".join(struct.pack("<3f", *p[1]) for p in points), len(points), "VEC3", 5126,
                              34962),
            }
            primitive["indices"] = put(struct.pack("<%dH" % len(flat), *flat), len(flat), "SCALAR", 5123, 34963)
    while len(out) % 4:
        out.append(0)
    doc["accessors"], doc["bufferViews"], doc["buffers"] = accessors, views, [{"byteLength": len(out)}]
    text = json.dumps(doc, separators=(",", ":"), sort_keys=True).encode("utf-8")
    text += b" " * (-len(text) % 4)
    total = 12 + 8 + len(text) + 8 + len(out)
    with open(path, "wb") as f:
        f.write(struct.pack("<III", 0x46546C67, 2, total))
        f.write(struct.pack("<II", len(text), 0x4E4F534A) + text)
        f.write(struct.pack("<II", len(out), 0x004E4942) + bytes(out))


def r4(v):
    return [round(float(c) + 0.0, 4) + 0.0 for c in v]


def build(model, colours, folder):
    parts = []
    mass = 0.0
    centre = [0.0, 0.0, 0.0]
    for shape, colour, box_name, bevel in model.parts:
        points, faces = solid(shape, bevel)
        volume, c = volume_and_centre(points, faces)
        mass += volume
        for i in range(3):
            centre[i] += volume * c[i]
        parts.append((points, faces, colour, box_name))
    centre = [c / mass for c in centre]
    # Nothing is off the centre line by design; keep it exactly there.
    centre[0] = 0.0

    bpy.ops.wm.read_factory_settings(use_empty=True)
    names = []
    for _, _, colour, _ in parts:
        if colour not in names:
            names.append(colour)
    all_points, all_faces, face_colour = [], [], []
    boxes = {}
    for points, faces, colour, box_name in parts:
        base = len(all_points)
        for p in points:
            q = (p[0] - centre[0], p[1] - centre[1], p[2] - centre[2])
            lo, hi = boxes.setdefault(box_name, ([math.inf] * 3, [-math.inf] * 3))
            for i in range(3):
                lo[i] = min(lo[i], q[i])
                hi[i] = max(hi[i], q[i])
            # Blender is z up with -y forward; the exporter turns it back to y up, z forward.
            all_points.append((q[0], -q[2], q[1]))
        for f in faces:
            all_faces.append(tuple(base + i for i in f))
            face_colour.append(names.index(colour))

    mesh = bpy.data.meshes.new(model.name)
    mesh.from_pydata(all_points, [], all_faces)
    for name in names:
        mesh.materials.append(material(name, colours[name]))
    for polygon, index in zip(mesh.polygons, face_colour):
        polygon.material_index = index
        polygon.use_smooth = False
    mesh.update()
    obj = bpy.data.objects.new(model.name, mesh)
    scene = bpy.context.scene or bpy.data.scenes.new("scene")
    scene.collection.objects.link(obj)

    path = os.path.join(folder, model.name + ".glb")
    bpy.ops.export_scene.gltf(filepath=path, export_format="GLB", export_yup=True, export_apply=False,
                              export_normals=True, export_texcoords=False, export_materials="EXPORT",
                              export_animations=False, export_cameras=False, export_lights=False,
                              export_extras=False, export_copyright="CC0-1.0")
    settle(path)

    lo = [min(b[0][i] for b in boxes.values()) for i in range(3)]
    hi = [max(b[1][i] for b in boxes.values()) for i in range(3)]
    radius = max(math.sqrt(p[0] ** 2 + p[1] ** 2 + p[2] ** 2) for p in all_points)
    marks = {name: r4([p[i] - centre[i] for i in range(3)]) for name, p in model.marks.items()}
    return {
        "model": "models/" + model.name + ".glb",
        "about": model.about,
        "triangles": len(all_faces),
        "size": r4([hi[i] - lo[i] for i in range(3)]),
        "radius": round(radius, 4),
        "bounds": {"min": r4(lo), "max": r4(hi)},
        "boxes": [{"name": name, "min": r4(b[0]), "max": r4(b[1])} for name, b in boxes.items()],
        **({"marks": marks} if marks else {}),
    }


def main():
    args = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else []
    makers = {f.__name__: f for f in MODELS}
    wanted = args or list(makers)
    for name in wanted:
        if name not in makers:
            sys.exit("no such model: " + name)
    colours = load_colours()
    path = os.path.join(ROOT, "content", "ships.json")
    ships = {}
    if args and os.path.exists(path):
        with open(path, encoding="utf-8") as f:
            ships = json.load(f)["ships"]
    # Every model is built each time, in the same order, and those not asked for are thrown away:
    # the exporter's output for one model depends on what it exported before it.
    folder = os.path.join(ROOT, "models")
    os.makedirs(folder, exist_ok=True)
    with tempfile.TemporaryDirectory() as spare:
        for name in makers:
            entry = build(makers[name](), colours, folder if name in wanted else spare)
            if name in wanted:
                ships[name] = entry
                print("built", name, entry["triangles"], "triangles", "size", entry["size"])
    out = {
        "units": "metres",
        "axes": {"left": "+x", "up": "+y", "forward": "+z"},
        "origin": "centre of mass",
        "boxes": "each box is the two opposite corners, min and max, in the model's own frame",
        "ships": {f.__name__: ships[f.__name__] for f in MODELS if f.__name__ in ships},
    }
    os.makedirs(os.path.dirname(path), exist_ok=True)
    with open(path, "w", encoding="utf-8", newline="\n") as f:
        json.dump(out, f, indent=2)
        f.write("\n")


main()
