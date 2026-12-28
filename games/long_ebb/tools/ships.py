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
# The maul is the larger craft: its boxes reach 34 units above its centre, so it starts 102 under the centre of
# mass, where its top just meets the underside of the hull's box (68 under it) and no more of it lies inside the tug.
MAUL_DROP = 102 / 24
# The tug's centre of mass (up, forward) in the frame its parts are written in, which has the deck 4.7 up and the
# bow 22 forward. Its ballast is placed to keep it here, so the boxes the fights are tuned on stay where they are.
TUG_CENTRE = (0.6138, -0.2347)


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


def inlay(centre, size, way, depth):
    """A thin plate let into what it lies on: the side of box(centre, size) that looks `way` ("+x", "-x", "+y") as it
    is, and behind it, out of sight, one point `depth` metres in, for half the triangles of a box."""
    axis, sign = "xyz".index(way[1]), 1.0 if way[0] == "+" else -1.0
    points, _ = box(centre, size)
    front = centre[axis] + sign * size[axis] / 2
    keep = [p for p in points if (p[axis] - centre[axis]) * sign > 0]
    across = [i for i in range(3) if i != axis]
    keep.sort(key=lambda p: math.atan2(p[across[1]] - centre[across[1]], p[across[0]] - centre[across[0]]))
    tip = list(centre)
    tip[axis] = front - sign * depth
    return keep + [tuple(tip)], [(0, 1, 2, 3)] + [(k, (k + 1) % 4, 4) for k in range(4)]


def round_lamp(centre, radius, glass, facing, sides=12):
    """A round lamp: a collar of `radius` whose rim slopes in to a low dome of glass of radius `glass`, set in below
    the rim. `centre` is the middle of the collar's front and `facing` the way it looks, in degrees round from the
    bow towards the port side. The collar runs back to one point deep in the hull, so what stands out of the hull is all but straight-sided.
    Returns the shape and which of its faces are glass (its colours are given to a face each)."""
    deep, inset = 8.0, 0.24 * radius
    rings = [(-deep, 0.0), (0.0, radius), (-inset, glass), (-inset + 0.3 * glass, 0.0)]
    points, faces, lens = [(0.0, 0.0, rings[0][0])], [], []
    for z, r_ in rings[1:3]:
        for k in range(sides):
            a = 2 * math.pi * (k + 0.5) / sides
            points.append((r_ * math.cos(a), r_ * math.sin(a), z))
    points.append((0.0, 0.0, rings[3][0]))
    for k in range(sides):
        n = (k + 1) % sides
        faces += [(0, 1 + n, 1 + k), (1 + k, 1 + n, 1 + sides + n, 1 + sides + k),
                  (1 + sides + k, 1 + sides + n, 1 + 2 * sides)]
        lens += [False, False, True]
    c, s = math.cos(math.radians(facing)), math.sin(math.radians(facing))
    return move(([(x * c + z * s, y, z * c - x * s) for x, y, z in points], faces), centre), lens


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


def loft(sections):
    """A solid through sections along z: each is (z, [(x, y), ...]), all with as many points."""
    count = len(sections[0][1])
    points, faces = [], []
    for z, ring in sections:
        points += [(x, y, z) for x, y in ring]
    for i in range(len(sections) - 1):
        a, b = i * count, (i + 1) * count
        for k in range(count):
            n = (k + 1) % count
            faces.append((a + k, a + n, b + n, b + k))
    faces.append(tuple(reversed(range(count))))
    faces.append(tuple(range((len(sections) - 1) * count, len(sections) * count)))
    return points, faces


def chamfered(half, low, high, top, bottom):
    """A section for `loft`: a rectangle `half` wide each side of the centre line from `low` to `high`, its two
    top edges cut off by `top` and its two bottom edges by `bottom`."""
    return [(half - top, high), (half, high - top), (half, low + bottom), (half - bottom, low),
            (bottom - half, low), (-half, low + bottom), (-half, high - top), (top - half, high)]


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
        self.slices = {}  # box name -> cells along x, y, z: a box that would hold too much air is cut into cells
        self.weightless = set()  # the parts (by their place in `parts`) that are light and not stuff

    def add(self, shape, colour, box_name, bevel=0.0):
        """`colour` is a name, or a list with a name for each face of the shape."""
        self.parts.append((shape, colour, box_name, bevel))

    def lamp(self, centre, radius, glass, facing, collar, colour, box_name):
        shape, lens = round_lamp(centre, radius, glass, facing)
        self.add(shape, [colour if lit else collar for lit in lens], box_name)

    def light(self, shape, colour, box_name):
        """A part that is light and not stuff (a field's rib): it is drawn and lies in its box, and weighs nothing,
        so the centre of mass, and with it every box, is where it was without it."""
        self.weightless.add(len(self.parts))
        self.add(shape, colour, box_name)

    def slice(self, box_name, nx=1, ny=1, nz=1, least=0.8):
        """Writes the box of that name as a grid of boxes, one for each cell of its bounds that holds some of its
        parts, each as tight as the part's own triangles inside the cell (cut where they cross it) and at least
        `least` metres thick (a thinner box lets a fast ship through it: the world steps by the thinnest side)."""
        self.slices[box_name] = ((nx, ny, nz), least)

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
    m.slice("head", 1, 6, 1, least=0.55)
    m.slice("shaft", 1, 1, 3, least=0.55)
    m.slice("stern", 1, 1, 4, least=0.55)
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
    m.slice("body", 1, 1, 6, least=0.55)
    m.slice("bar", 1, 6, 1, least=0.55)
    m.slice("fins", 2, 1, 1, least=0.55)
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
    # The field that holds the riders' air. There is no cabin and no wall: the canoe is open, and the field is a
    # dome over the riders' place on the deck and no further, from gunwale to gunwale across the keel, between the
    # harpoon and the ice. It is drawn as its ribs of light: three hoops across the keel and a ridge along it.
    deck = 1.3
    hoops = ((-1.9, 0.8, 2.1), (0.0, 0.9, 2.25), (1.9, 0.75, 2.05))
    for z, half, top in hoops:
        arc = [(half * math.cos(math.radians(30 * k)), deck + (top - deck) * math.sin(math.radians(30 * k)), z)
               for k in range(7)]
        for p, q in zip(arc, arc[1:]):
            m.light(beam(p, q, 0.1), "sesh_sail", "hull")
    ridge = [(0, deck, -2.7), (0, 1.85, -2.4)] + [(0, top, z) for z, _, top in hoops] + [(0, 1.8, 2.5), (0, deck, 2.85)]
    for p, q in zip(ridge, ridge[1:]):
        m.light(beam(p, q, 0.1), "sesh_sail", "hull")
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
    m.slice("hull", 1, 3, 1, least=0.55)
    m.slice("sail", 1, 3, 1, least=0.55)
    m.slice("float_left", 3, 1, 1, least=0.55)
    m.slice("float_right", 3, 1, 1, least=0.55)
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
    m.slice("body", 1, 1, 3, least=0.55)
    m.slice("wing_left", 1, 2, 2, least=0.55)
    m.slice("wing_right", 1, 2, 2, least=0.55)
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
    m.slice("body", 1, 1, 3)
    return m


def hornet():
    m = Model("hornet", "The tug's flown drone: a one-seat skiff of ark salvage refitted to fly remotely, a banded "
                        "engine behind a narrow waist, with two pairs of wings")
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
    m.slice("body", 1, 5, 2)
    m.slice("wings", 1, 2, 1)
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
    m.slice("head", 1, 1, 4)
    m.slice("body", 1, 1, 2)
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
    m = Model("tug", "The player's salvage tug: a rust-painted hull on two keels with a launch tunnel between them; "
                     "an engine house aft with the drive's drum on its back and three bells in a heat shield astern; "
                     "a spine forward of it with the power casing and its radiators, the screens' projector and the "
                     "eyes' mast on its back, the lance along its port shoulder and the ice tanks and the winch "
                     "along its starboard one; a glazed wheelhouse over a fendered bow; and a bay for each craft")
    paint, rust, steel, glass, burn, tank, core = ("tug_paint", "tug_rust", "tug_steel", "tug_cabin", "tug_burn",
                                                   "tug_tank", "tug_core")
    white, hazard, grey, dark, red, lamp = ("human_white", "human_hazard", "human_grey", "human_dark",
                                            "human_signal", "human_lamp")
    deck = 4.7  # the back of the engine house and of the spine, which the bays stand on
    ledge = 2.6  # the forecastle's shoulder deck each side of the spine
    well = 0.4  # the floor of the well each side of the spine amidships
    flat = 22.5  # eight sides with a flat top

    def stood(rings, x, z, sides=6, start=None, base=deck):
        """A turned piece standing at (x, z): a ring is (height above `base`, radius)."""
        return move(along_y(lathe(sides, [(h, r, r) for h, r in rings], start=start)), (x, base, z))

    def about(centre, radius, count, first):
        """Places evenly about `centre` (x, z) with the angle of each, the first `first` degrees round from the
        port side towards the bow: the room's panel has the stern at its left and the port side at its top."""
        return [(centre[0] + radius * math.cos(math.radians(first + 360.0 * k / count)),
                 centre[1] + radius * math.sin(math.radians(first + 360.0 * k / count)),
                 first + 360.0 * k / count) for k in range(count)]

    def hatch(x, z, angle, size, colour, base=deck):
        """A bolted access plate lying at (x, z), its length turned to `angle`."""
        middle = (x, base + size[1] / 2, z)
        plate_ = box(middle, size) if size[1] > 0.2 else inlay(middle, size, "+y", 5.0)
        m.add(yaw(plate_, -angle, (x, z)), colour, "hull")

    def flange(x, z, base=deck):
        """An empty socket: a capped flange."""
        m.add(stood([(0, 0.66), (0.16, 0.58)], x, z, base=base), grey, "hull")

    # THE HULL. Aft, an engine house the full width and height, its upper edges cut well back and its tail drawn
    # in. Forward of it a spine two decks high runs to the bow; amidships the hull each side of the spine is cut
    # down to a well, and forward of the wells it rises again to a forecastle with a shoulder deck each side,
    # drawn in to a blunt bow with a raked forefoot. Beneath, a keel each side of a tunnel 9 m wide and 4.7 m high.
    low = chamfered(8.5, -1.3, well, 0.3, 0.5)
    high = chamfered(8.5, -1.3, ledge, 0.35, 0.5)
    m.add(loft([(-18.5, chamfered(7.6, -0.8, 4.1, 1.2, 0.4)), (-17.0, chamfered(8.5, -1.3, deck, 1.5, 0.5)),
                (-4.8, chamfered(8.5, -1.3, deck, 1.5, 0.5)), (-3.3, low), (10.3, low), (11.5, high), (15.0, high), (17.5, chamfered(8.0, -1.3, ledge, 0.35, 0.5)),
                (19.8, chamfered(7.0, -0.9, ledge, 0.35, 0.5)), (21.5, chamfered(5.3, 0.1, ledge, 0.35, 0.4))]),
          paint, "hull")

    def spine(half):
        return [(half - 0.45, deck), (half, deck - 0.45), (half, 0.0), (-half, 0.0), (-half, deck - 0.45),
                (0.45 - half, deck)]

    m.add(loft([(-5.2, spine(5.7)), (16.0, spine(5.7)), (21.5, spine(4.9))]), paint, "hull")
    full = [(4.5, -1.295), (8.5, -1.295), (8.5, -4.6), (7.4, -6.0), (5.0, -6.0), (4.5, -5.5)]
    tail = [(4.7, -1.295), (8.1, -1.295), (8.1, -3.6), (7.4, -4.4), (5.1, -4.4), (4.7, -4.0)]
    nose = [(4.6, -1.295), (8.4, -1.295), (8.4, -4.6), (7.4, -5.9), (5.0, -5.9), (4.6, -5.4)]
    m.pair(loft([(-16.5, tail), (-13.4, full), (12.4, full), (13.0, nose)]), rust, "keel_left", "keel_right")
    # The engine block that closes the tunnel astern, raked forward underneath.
    m.add(plate([(-17.5, -1.2), (-9.0, -1.2), (-9.0, -3.4), (-10.6, -5.56), (-16.6, -5.56), (-17.5, -4.6)], 9.2,
                plane="zy"), steel, "stern")
    # Two frames round the engine house, in darker paint.
    for z in (-14.6, -6.6):
        m.add(loft([(z - 0.18, chamfered(8.56, -1.25, deck + 0.06, 1.52, 0.5)),
                    (z + 0.18, chamfered(8.56, -1.25, deck + 0.06, 1.52, 0.5))]), rust, "hull")

    # ASTERN: a heat shield across the transom in a flared skirt, and four mounts for thrust bells in a row.
    # Three bells are fitted, open, each with its lit throat; the starboard outer mount is capped and barred.
    m.add(box((0.14, 1.7, -18.6), (15.0, 4.2, 0.4)), dark, "stern")
    m.add(tube(4, -19.5, -18.6, (7.96, 2.72), (7.7, 2.45), (7.82, 2.58), (7.56, 2.31), (0.14, 1.7)), steel, "stern")
    for x in (6.3, 2.1, -2.1):
        m.add(tube(8, -21.3, -18.7, 1.8, 1.05, 1.56, 0.8, (x, 1.7), start=flat), steel, "stern")
        m.add(lathe(8, [(-20.1, 1.14, 1.14, x, 1.7), (-19.0, 0, 0, x, 1.7)], start=flat), burn, "stern")
    m.add(lathe(8, [(-19.3, 1.05, 1.05, -6.3, 1.7), (-18.7, 1.3, 1.3, -6.3, 1.7)], start=flat), grey, "stern")
    m.add(beam((-7.1, 0.9, -19.35), (-5.5, 2.5, -19.35), 0.3, 0.12), hazard, "stern")
    # A towing hook under the bells, on the engine block.
    m.add(box((0, -2.6, -17.75), (1.6, 1.0, 0.7)), grey, "stern")
    m.add(beam((0, -2.6, -18.0), (0, -3.3, -18.9), 0.4), dark, "stern")

    # THE DRIVE (eight sockets): the coil ring's drum on the engine house, a hazard band round its foot, eight
    # access plates in a ring on its back (coils and bells by turns, two sockets capped), and the reactor's hub
    # alight under its cap in the middle.
    drive = (0.0, -10.6)
    m.add(stood([(0, 6.15), (0.22, 6.15)], *drive, sides=8, start=flat), hazard, "hull")
    m.add(stood([(0.2, 6.0), (1.0, 6.0), (1.35, 5.3)], *drive, sides=8, start=flat), dark, "hull")
    for k, (x, z, angle) in enumerate(about(drive, 4.05, 8, 22.5)):
        if k >= 6:
            flange(x, z, deck + 1.35)
        else:
            hatch(x, z, angle, (1.5, 0.14, 1.7), steel if k % 2 else grey, deck + 1.35)
    m.add(stood([(1.35, 2.3), (1.85, 2.1)], *drive, sides=8, start=flat), core, "hull")
    m.add(stood([(1.85, 1.6), (2.2, 1.2)], *drive, sides=8, start=flat), dark, "hull")
    # The fans in the after corners and the two accumulators by the drum.
    m.pair(stood([(0, 1.1), (0.45, 0.95)], 5.6, -16.0), steel, "hull")
    for z in (-7.2, -5.7):
        m.add(stood([(0, 0.7), (1.5, 0.6)], 6.1, z), tank, "hull")

    # POWER (four sockets): the cells' casing across the spine forward of the drum, a plate over each cell (one
    # socket capped), a radiator standing out from each end of it, and the cable trunks from the drum and on
    # to the screens and the eyes.
    m.add(plate([(-3.1, deck), (-0.4, deck), (-0.7, deck + 0.6), (-2.8, deck + 0.6)], 8.6, plane="zy", at=-0.1),
          dark, "hull")
    for k, x in enumerate((2.83, 0.88, -1.07, -3.02)):
        if k < 3:
            hatch(x, -1.75, 0, (1.5, 0.12, 1.7), steel, deck + 0.6)
        else:
            flange(x, -1.75, deck + 0.6)
    m.pair(roll(box((5.2, deck + 1.07, -1.5), (0.2, 2.15, 4.2)), -28, (5.2, deck)), tank, "hull")
    m.pair(roll(box((5.2, deck + 2.2, -1.5), (0.4, 0.22, 4.5)), -28, (5.2, deck)), steel, "hull")
    m.add(box((0, deck + 0.2, -4.0), (1.2, 0.4, 1.9)), steel, "hull")
    m.add(box((-1.72, deck + 0.2, 0.9), (0.6, 0.4, 2.8)), steel, "hull")
    m.add(box((-1.72, deck + 0.2, 10.9), (0.6, 0.4, 3.0)), steel, "hull")

    # THE LANCE (six sockets), a gun along the port shoulder: its breech housing aft, the body in two saddles
    # with a jacket for each emitter and a ring for each lens (one socket a bare flange), the barrel run out past
    # the bow to a muzzle, and the hazard line the panel paints beside it.
    gun = (7.2, ledge + 1.15)
    m.add(lathe(4, [(-1.6, 0.8, 0.8, *gun), (-1.2, 1.0, 1.0, *gun), (0.9, 1.0, 1.0, *gun)]), grey, "hull")
    m.add(lathe(8, [(0.8, 0.72, 0.72, *gun), (15.7, 0.72, 0.72, *gun)], start=flat), grey, "hull")
    for z in (3.2, 8.2):
        m.add(box((6.6, gun[1] - 0.75, z), (2.0, 0.5, 0.8)), steel, "hull")
    m.add(box((gun[0], ledge + 0.3, 13.2), (1.7, 0.6, 0.7)), steel, "hull")
    for k, z in enumerate((1.9, 4.42, 6.94, 9.46, 11.97, 14.5)):
        if k < 3:
            m.add(lathe(6, [(z - 0.6, 1.05, 1.05, *gun), (z + 0.6, 1.05, 1.05, *gun)]), dark, "hull")
        elif k < 5:
            m.add(lathe(6, [(z - 0.22, 0.98, 0.98, *gun), (z + 0.22, 0.98, 0.98, *gun)]), lamp, "hull")
        else:
            m.add(lathe(6, [(z - 0.1, 0.95, 0.95, *gun), (z + 0.1, 0.95, 0.95, *gun)]), grey, "hull")
    m.add(lathe(8, [(15.7, 0.52, 0.52, *gun), (21.2, 0.42, 0.42, *gun)], start=flat), steel, "hull")
    m.add(lathe(8, [(20.8, 0.64, 0.64, *gun), (21.7, 0.64, 0.64, *gun)], start=flat), dark, "hull")
    m.add(lathe(6, [(21.7, 0.36, 0.36, *gun), (22.0, 0, 0, *gun)]), red, "hull")
    m.add(box((6.0, well + 0.05, 3.5), (0.3, 0.1, 12.6)), hazard, "hull")

    # THE SCREENS (six sockets): a six-sided bed amidships, the projector on its pedestal in the middle, and a
    # housing for each screen round it (two sockets capped).
    screens = (-1.72, 5.96)
    m.add(stood([(0, 3.5), (0.3, 3.3)], *screens, start=0.0), steel, "hull")
    m.add(stood([(0.3, 1.3), (1.1, 1.0), (1.5, 0)], *screens), burn, "hull")
    for k, (x, z, angle) in enumerate(about(screens, 2.5, 6, 30.0)):
        if k < 4:
            hatch(x, z, angle, (0.9, 0.5, 1.2), grey, deck + 0.3)
        else:
            flange(x, z, deck + 0.3)

    # THE EYES (four sockets): a mast forward on its bed with a dome at its head, and a cross-tree with a star
    # compass (a dome) at each end across and a range eye (a box that looks ahead) at each end along.
    eyes = (-1.72, 14.28)
    m.add(stood([(0, 1.1), (0.35, 0.9)], *eyes), steel, "hull")
    m.add(stood([(0.35, 0.42), (1.5, 0.3)], *eyes), grey, "hull")
    m.add(stood([(1.45, 0.55), (1.85, 0.55), (2.15, 0)], *eyes), white, "hull")
    m.add(box((eyes[0], deck + 0.9, eyes[1]), (4.2, 0.25, 0.3)), steel, "hull")
    m.add(box((eyes[0], deck + 0.9, eyes[1]), (0.3, 0.25, 4.2)), steel, "hull")
    for k, (x, z, _) in enumerate(about(eyes, 2.03, 4, 0.0)):
        if k % 2 == 0:
            m.add(stood([(0.75, 0.5), (1.15, 0.5), (1.4, 0)], x, z), white, "hull")
        else:
            m.add(lathe(4, [(z - 0.5, 0.3, 0.25, x, deck + 1.05), (z + 0.5, 0.45, 0.35, x, deck + 1.05)]), lamp,
                  "hull")

    # The three tanks of ballast ice, strapped in a cradle along the starboard shoulder as they lie along the
    # room's lower wall, and forward of them the towing winch, its cable led to the bitts at the bow.
    ice = (-7.1, well + 1.5)
    for z in (2.8, 5.85, 8.9):
        m.add(lathe(6, [(z - 1.4, 0.6, 0.6, *ice), (z - 1.05, 1.25, 1.25, *ice), (z + 1.05, 1.25, 1.25, *ice),
                        (z + 1.4, 0.6, 0.6, *ice)]), tank, "hull")
        m.add(lathe(6, [(z - 0.16, 1.32, 1.32, *ice), (z + 0.16, 1.32, 1.32, *ice)]), dark, "hull")
    m.add(box((ice[0], well + 0.12, 5.85), (1.4, 0.24, 8.6)), steel, "hull")
    winch = (-7.0, ledge + 1.05, 12.7)
    m.add(move(along_x(lathe(6, [(-0.85, 0.7, 0.7), (0.85, 0.7, 0.7)])), winch), dark, "hull")
    for x in (-0.95, 0.95):
        m.add(move(along_x(lathe(6, [(x - 0.1, 1.0, 1.0), (x + 0.1, 1.0, 1.0)])), winch), grey, "hull")
    m.add(box((winch[0], ledge + 0.15, winch[2]), (2.5, 0.3, 1.5)), steel, "hull")
    m.add(beam((-7.0, ledge + 1.65, 13.1), (-6.5, ledge + 0.75, 18.3), 0.14), dark, "hull")
    for x in (-7.0, -6.0):
        m.add(box((x, ledge + 0.45, 18.4), (0.4, 0.9, 0.4)), grey, "hull")

    # THE WHEELHOUSE at the bow: glass on a coaming under a painted roof, its posts, and on the roof a mast with
    # a yard, two whips and a lamp at its head, a scanner's dome and two searchlights.
    m.add(lathe(4, [(17.05, 4.8, 0.45, 0, deck + 0.15), (21.2, 4.5, 0.45, 0, deck + 0.15)]), paint, "cabin")
    m.add(lathe(4, [(17.3, 4.5, 0.85, 0, deck + 1.4), (20.3, 4.3, 0.85, 0, deck + 1.4),
                    (21.46, 3.4, 0.5, 0, deck + 1.05)]), glass, "cabin")
    m.add(box((0, deck + 2.42, 19.05), (9.6, 0.36, 4.0)), paint, "cabin", bevel=0.12)
    m.pair(beam((1.9, deck + 2.25, 20.3), (1.6, deck + 0.7, 21.3), 0.24), dark, "cabin")
    m.add(beam((0, deck + 2.5, 18.1), (0, deck + 4.5, 17.6), 0.28), steel, "cabin")
    m.add(box((0, deck + 3.8, 17.78), (3.4, 0.16, 0.16)), steel, "cabin")
    m.add(box((0, deck + 4.63, 17.57), (0.33, 0.33, 0.33)), core, "cabin")
    m.add(stood([(2.6, 0.75), (3.0, 0.75), (3.3, 0)], -3.0, 18.4), white, "cabin")
    m.pair(box((3.3, deck + 2.8, 20.6), (0.6, 0.45, 0.5)), lamp, "cabin")

    # FENDERS, for it pushes as well as tows: a strake along each side where the hull meets its keel, a belt
    # round the bow at the shoulder, two push knees on the bow's face, and a lamp between them.
    m.pair(beam((8.7, -1.3, -17.0), (8.7, -1.3, 13.0), 0.5), dark, "hull")
    belt = ledge - 0.3
    m.pair(beam((8.5, belt, 14.6), (8.1, belt, 17.5), 0.45), dark, "hull")
    m.pair(beam((8.1, belt, 17.4), (7.1, belt, 19.85), 0.45), dark, "hull")
    m.pair(beam((7.1, belt, 19.7), (5.35, belt, 21.55), 0.45), dark, "hull")
    m.add(box((0, belt, 21.55), (10.9, 0.45, 0.45)), dark, "hull")
    m.pair(lathe(4, [(21.4, 0.8, 1.7, 2.6, 0.9), (22.0, 0.6, 1.4, 2.6, 0.9)]), dark, "hull")
    m.lamp((0, 0.95, 21.86), 0.58, 0.43, 0, grey, "tug_lamp_white", "hull")

    # Doors: the crew's lock in the port side under a hazard lintel with a step, and the pod's round hatch to
    # starboard.
    m.add(inlay((8.5, 1.3, 13.2), (0.16, 2.1, 1.3), "+x", 10.0), dark, "hull")
    m.add(box((8.55, 2.45, 13.2), (0.3, 0.3, 1.9)), hazard, "hull")
    m.add(box((8.725, 0.19, 13.2), (0.45, 0.12, 1.7)), grey, "hull")
    m.add(move(along_x(lathe(8, [(-0.12, 0.98, 0.98), (0.12, 0.98, 0.98)], start=flat)), (-8.5, 1.6, 13.2)), hazard,
          "hull")
    m.add(move(along_x(lathe(8, [(-0.1, 0.72, 0.72), (-0.32, 0, 0)], start=flat)), (-8.5, 1.6, 13.2)), white, "hull")
    # Lit ports along the crew's deck each side and in the engine house, a seam down each flank, the blocks of
    # the steering jets at the four corners.
    m.add(inlay((5.7, 1.5, 6.0), (0.12, 0.5, 5.0), "+x", 10.0), lamp, "hull")
    m.add(inlay((-5.7, 3.8, 6.0), (0.12, 0.5, 5.0), "-x", 10.0), lamp, "hull")
    # (The engine house's ports stand a centimetre proud of the rust patch on the port flank, whose face would
    # otherwise lie in the same plane as theirs.)
    m.pair(inlay((8.51, 2.3, -9.4), (0.12, 0.5, 2.6), "+x", 8.0), lamp, "hull")
    m.pair(box((8.4, 2.6, -16.0), (0.6, 0.8, 1.4)), dark, "hull")
    m.pair(box((8.2, ledge + 0.3, 15.2), (0.6, 0.7, 1.3)), dark, "hull")
    # The lamps a ship is known by, each a round glass set into a raised collar: red to port and green to starboard
    # in the middle of the first panel of the flank that turns in to the bow (from 15.0 to 17.5 along, and from its
    # lower chamfer, 0.8 under the middle, to the underside of the fender's belt), square to the panel, and a white one
    # astern on the heat shield, between the bells and inside the skirt. (The bow's is between the push knees, above.) content/model_looks.json
    # puts the light each of them casts just off its glass.
    turned = math.degrees(math.atan2(8.5 - 8.0, 17.5 - 15.0))  # how far the panel is turned in to the bow
    proud = 0.3
    side = [(8.5 + 8.0) / 2 + proud * math.cos(math.radians(turned)), (-0.8 + belt - 0.225) / 2,
            (15.0 + 17.5) / 2 + proud * math.sin(math.radians(turned))]
    m.lamp(side, 0.4, 0.3, 90 - turned, grey, "tug_lamp_red", "hull")
    m.lamp([-side[0]] + side[1:], 0.4, 0.3, turned - 90, grey, "tug_lamp_green", "hull")
    m.lamp((0, 3.25, -19.15), 0.42, 0.31, 180, grey, "tug_lamp_white", "stern")

    # What has rusted through and what was patched: darker paint on the flanks, bright paint and grey plate
    # bolted on the keels and the decks.
    m.add(inlay((8.5, 1.5, -11.0), (0.12, 2.2, 3.4), "+x", 10.0), rust, "hull")
    m.add(inlay((-8.5, -0.45, 6.6), (0.12, 1.0, 3.6), "-x", 10.0), rust, "hull")
    m.add(inlay((3.4, deck, 12.6), (2.2, 0.12, 1.8), "+y", 4.0), grey, "hull")
    m.add(box((8.5, -3.0, 2.0), (0.12, 2.4, 6.0)), paint, "keel_left")
    m.add(box((-8.5, -3.2, -8.0), (0.12, 1.6, 4.0)), grey, "keel_right")

    # THE GNATS' MAGAZINE, on the nose of the port keel: six tubes in a dark face, four with a seeker showing.
    m.add(box((6.5, -3.65, 13.3), (3.7, 4.2, 0.9)), white, "keel_left")
    m.add(box((6.5, -3.65, 13.72), (2.9, 3.8, 0.1)), dark, "keel_left")
    for y in (-2.4, -3.65):
        for x in (5.65, 7.35):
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
    y0, z0 = TUG_CENTRE[0] - LAUNCH_DROP, TUG_CENTRE[1]
    top = y0 + 1.2 + 0.25  # the craft's back, with a hand of room
    if not (-8.0 < z0 - 3.5 and z0 + 4.0 < 12.0 and -1.6 > top and y0 - 0.9 > -6.0):
        raise ValueError("the cradle does not lie in the tunnel: %s" % ([y0, z0],))
    m.pair(beam((1.6, -1.45, z0 - 4.0), (1.6, -1.45, z0 + 4.6), 0.3), grey, "hull")
    m.pair(beam((1.6, -1.3, z0 - 0.3), (1.0, top, z0 - 0.3), 0.3), hazard, "hull")
    # (The bar between the arms is a centimetre narrower than they are each side, so that its faces and theirs
    # do not lie in the same planes where they meet.)
    m.add(beam((-1.0, top, z0 - 0.3), (1.0, top, z0 - 0.3), 0.28, 0.2), grey, "hull")
    m.add(beam((0, -1.5, z0 + 3.0), (0, -1.5, 16.2), 0.5, 0.4), dark, "hull")
    m.add(box((0, -1.55, 16.5), (1.2, 0.5, 0.6)), hazard, "hull")
    m.pair(box((4.42, -5.7, z0 + 0.3), (0.16, 0.5, 9.0)), hazard, "keel_left", "keel_right")
    m.pair(box((4.3, -1.45, z0 + 4.4), (0.3, 0.3, 0.3)), lamp, "hull")
    m.marks = {"cradle": (0.0, y0, z0), "homing_drop": (0.0, TUG_CENTRE[0] - HOMING_DROP, z0),
               "gnat_magazine": (6.5, -3.65, 16.4), "maul_bay": (0.0, TUG_CENTRE[0] - MAUL_DROP, z0),
               "pod_hatch": (-8.82, 1.6, 13.2)}

    # Ballast inside the hull, unseen, trims the centre of mass to where the cradle was built about.
    trim(m, TUG_CENTRE, (11.0, 2.6, 22.0), paint, "hull", ((-5.6, 5.6), (-1.2, 4.2), (-17.0, 15.0)))
    return m


# (The tug is last: the exporter's output for a model depends on what it exported before it, and the nine that
# were made before the tug keep their bytes.)
MODELS = [hammer, spark, skiff, kite, gnat, hornet, maul, hail_buoy, bolt, tug]


# ---------------------------------------------------------------- building


# The colours that shine by themselves: a material of one of these is a lamp to the game, which shows it in its own
# colour however the light falls and lays a soft glow about it (docs: an emissive factor).
LAMPS = ("tug_lamp_white", "tug_lamp_red", "tug_lamp_green")


def solid(shape, bevel):
    """The shape as triangles, its faces turned outward and its sharp edges bevelled; and for each triangle the face
    of the shape it was cut from (of a bevelled shape, which has one colour, that says nothing)."""
    points, faces = shape
    bm = bmesh.new()
    made = [bm.verts.new(p) for p in points]
    for at, f in enumerate(faces):
        bm.faces.new([made[i] for i in f]).material_index = at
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
    cut_from = [f.material_index for f in bm.faces]
    bm.free()
    return out_points, out_faces, cut_from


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


def mass_and_centre(model):
    """The volume of what a model holds so far and its centre: the centre of volume of its pieces, each counted
    whole, on the centre line."""
    mass, centre = 0.0, [0.0, 0.0, 0.0]
    for at, (shape, _, _, bevel) in enumerate(model.parts):
        if at in model.weightless:
            continue
        volume, c = volume_and_centre(*solid(shape, bevel)[:2])
        mass += volume
        for i in range(3):
            centre[i] += volume * c[i]
    return mass, [0.0, centre[1] / mass, centre[2] / mass]


def trim(model, centre, size, colour, box_name, room):
    """Adds a block of ballast `size` across, up and along, placed so that the model's centre of mass comes to
    `centre` (up, forward). `room` is the space it must lie in: ((x0, x1), (y0, y1), (z0, z1))."""
    mass, now = mass_and_centre(model)
    volume = size[0] * size[1] * size[2]
    at = [0.0] + [centre[i] + mass * (centre[i] - now[i + 1]) / volume for i in range(2)]
    print("centre", [round(c, 4) for c in now], "mass", round(mass, 1), "ballast at", [round(c, 3) for c in at])
    for i in range(3):
        if at[i] - size[i] / 2 < room[i][0] or at[i] + size[i] / 2 > room[i][1]:
            raise ValueError("the ballast does not lie in the hull: %s" % (at,))
    model.add(box(tuple(at), size), colour, box_name)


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
    if name in LAMPS:
        shader.inputs["Emission Color"].default_value = (rgb[0], rgb[1], rgb[2], 1.0)
        shader.inputs["Emission Strength"].default_value = 1.0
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


def clip_to_cell(triangle, lo, hi):
    """The corners of a triangle cut to the cell between `lo` and `hi` (none if it lies outside)."""
    poly = list(triangle)
    for axis in range(3):
        for keep_high, edge in ((False, lo[axis]), (True, hi[axis])):
            out = []
            for i, a in enumerate(poly):
                b = poly[(i + 1) % len(poly)]
                da = (edge - a[axis]) if not keep_high else (a[axis] - edge)
                db = (edge - b[axis]) if not keep_high else (b[axis] - edge)
                if da <= 0:
                    out.append(a)
                if (da < 0 < db) or (db < 0 < da):
                    t = da / (da - db)
                    out.append(tuple(a[i] + t * (b[i] - a[i]) for i in range(3)))
            poly = out
            if not poly:
                return []
    return poly


def cell_boxes(triangles, cells, least=0.8):
    """The boxes of a grid of `cells` cells over the bounds of the triangles: for each cell holding some of them,
    the bounds of what is inside it, at least `least` thick (made so within the bounds of the triangles)."""
    lo = [min(p[i] for t in triangles for p in t) for i in range(3)]
    hi = [max(p[i] for t in triangles for p in t) for i in range(3)]
    out = []
    for ix in range(cells[0]):
        for iy in range(cells[1]):
            for iz in range(cells[2]):
                k = (ix, iy, iz)
                cl = [lo[i] + (hi[i] - lo[i]) * k[i] / cells[i] for i in range(3)]
                ch = [lo[i] + (hi[i] - lo[i]) * (k[i] + 1) / cells[i] for i in range(3)]
                blo, bhi = [math.inf] * 3, [-math.inf] * 3
                for t in triangles:
                    for p in clip_to_cell(t, cl, ch):
                        for i in range(3):
                            blo[i] = min(blo[i], p[i])
                            bhi[i] = max(bhi[i], p[i])
                if blo[0] == math.inf:
                    continue
                for i in range(3):
                    if bhi[i] - blo[i] < least:
                        mid = (bhi[i] + blo[i]) / 2
                        blo[i], bhi[i] = mid - least / 2, mid + least / 2
                        if blo[i] < lo[i]:
                            blo[i], bhi[i] = lo[i], min(hi[i], lo[i] + least)
                        elif bhi[i] > hi[i]:
                            blo[i], bhi[i] = max(lo[i], hi[i] - least), hi[i]
                out.append((blo, bhi))
    return out


def r4(v):
    return [round(float(c) + 0.0, 4) + 0.0 for c in v]


def build(model, colours, folder):
    parts = []
    mass = 0.0
    centre = [0.0, 0.0, 0.0]
    for at, (shape, colour, box_name, bevel) in enumerate(model.parts):
        points, faces, cut_from = solid(shape, bevel)
        shades = [colour] * len(faces) if isinstance(colour, str) else [colour[k] for k in cut_from]
        parts.append((points, faces, shades, box_name))
        if at in model.weightless:
            continue
        volume, c = volume_and_centre(points, faces)
        mass += volume
        for i in range(3):
            centre[i] += volume * c[i]
    centre = [c / mass for c in centre]
    # Nothing is off the centre line by design; keep it exactly there.
    centre[0] = 0.0

    bpy.ops.wm.read_factory_settings(use_empty=True)
    names = []
    for _, _, shades, _ in parts:
        names += [c for c in dict.fromkeys(shades) if c not in names]
    all_points, all_faces, face_colour = [], [], []
    boxes = {}
    cut = {}  # for the names that are sliced: their triangles
    for points, faces, shades, box_name in parts:
        base = len(all_points)
        for p in points:
            q = (p[0] - centre[0], p[1] - centre[1], p[2] - centre[2])
            lo, hi = boxes.setdefault(box_name, ([math.inf] * 3, [-math.inf] * 3))
            for i in range(3):
                lo[i] = min(lo[i], q[i])
                hi[i] = max(hi[i], q[i])
            # Blender is z up with -y forward; the exporter turns it back to y up, z forward.
            all_points.append((q[0], -q[2], q[1]))
        for f, colour in zip(faces, shades):
            all_faces.append(tuple(base + i for i in f))
            face_colour.append(names.index(colour))
            if box_name in model.slices:
                cut.setdefault(box_name, []).append(
                    [tuple(points[i][k] - centre[k] for k in range(3)) for i in f])
    if cut:
        # A sliced name is written as its cells (box_name_0, box_name_1, ...), in the place of the one box.
        named = {}
        for name, b in boxes.items():
            if name in cut:
                for n, (blo, bhi) in enumerate(cell_boxes(cut[name], *model.slices[name])):
                    named["%s_%d" % (name, n)] = (blo, bhi)
            else:
                named[name] = b
        boxes = named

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
