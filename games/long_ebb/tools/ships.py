"""Builds the ship and object models and their collision boxes.

Run inside Blender:

    blender --background --factory-startup --python tools/ships.py -- [name ...]

With no names every model is built. Writes models/<name>.glb and content/ships.json beside this
script's directory. Colours come from tools/palette.json when it has every colour asked for, and
from tools/ships_colours.json otherwise.

Conventions, the same for every model (see tools/models.md):
  1 unit is 1 metre; +Y is up; +Z is forward (the nose); +X is the left; the origin is the
  centre of mass.
"""

import json
import math
import os
import struct
import sys
import tempfile

import bmesh
import bpy

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(HERE)

# The player's tug is never drawn from outside, so it has no model: only its size and box.
TUG_SIZE = (12.0, 9.0, 22.0)  # across, up, along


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


# ---------------------------------------------------------------- a model


class Model:
    def __init__(self, name, about):
        self.name = name
        self.about = about
        self.parts = []  # (shape, colour, box name, bevel width)

    def add(self, shape, colour, box_name, bevel=0.0):
        self.parts.append((shape, colour, box_name, bevel))

    def pair(self, shape, colour, box_left, box_right=None, bevel=0.0):
        """The shape (made on the +x side, which is the left looking forward) and its mirror image."""
        self.add(shape, colour, box_left, bevel)
        self.add(mirror(shape), colour, box_right or box_left, bevel)


def hammer():
    m = Model("hammer", "Orrow capital ship: a long shaft with a broad head across the bow")
    # The head, across the bow.
    m.add(box((0, 0, 26), (30, 14, 16)), "orrow_iron", "head", bevel=1.2)
    m.pair(box((15.3, 0, 26), (0.9, 10, 12)), "orrow_ember", "head")
    m.add(box((0, 0, 34.3), (22, 8, 0.9)), "orrow_plate", "head", bevel=0.2)
    m.add(lathe(8, [(34.6, 2.2, 2.2), (38.5, 1.7, 1.7)]), "orrow_iron", "head")
    m.add(lathe(8, [(38.4, 1.2, 1.2), (38.7, 1.2, 1.2)]), "orrow_glow", "head")
    m.pair(box((9, 7.2, 26), (5, 0.8, 10)), "orrow_plate", "head", bevel=0.2)
    # The shaft.
    m.add(lathe(4, [(-30, 3, 3), (18.5, 4, 4)]), "orrow_plate", "shaft", bevel=0.6)
    for z in (8, -4, -16):
        m.add(box((0, 0, z), (9.6, 9.6, 2.2)), "orrow_iron", "shaft", bevel=0.3)
    m.add(box((0, 5.3, -10), (4, 3, 8)), "orrow_iron", "shaft", bevel=0.5)
    m.add(box((0, 5.9, -5.9), (3, 0.9, 0.4)), "orrow_glow", "shaft")
    # The forge and its bells.
    m.add(box((0, 0, -32), (16, 12, 9)), "orrow_iron", "stern", bevel=0.9)
    for x in (-5, 0, 5):
        m.add(lathe(8, [(-36.4, 1.8, 1.8, x, 0), (-40, 2.4, 2.4, x, 0)]), "orrow_plate", "stern")
        m.add(lathe(8, [(-39.9, 1.9, 1.9, x, 0), (-40.2, 1.9, 1.9, x, 0)]), "orrow_ember", "stern")
    m.pair(move(along_y(lathe(6, [(5.8, 1.5, 1.5), (11, 1.1, 1.1)])), (4.5, 0, -32)), "orrow_plate", "stern")
    m.pair(move(along_y(lathe(6, [(10.9, 0.8, 0.8), (11.2, 0.8, 0.8)])), (4.5, 0, -32)), "orrow_ember", "stern")
    m.pair(box((8.2, 0, -32), (0.6, 7, 5)), "orrow_ember", "stern")
    return m


def spark():
    m = Model("spark", "Orrow escort: an iron wedge with a small bar across its nose")
    m.add(lathe(4, [(-5, 2.6, 1.8), (5, 1.1, 0.7)]), "orrow_iron", "body", bevel=0.3)
    m.add(box((0, 0, 5.6), (7.4, 1.7, 2.2)), "orrow_plate", "bar", bevel=0.3)
    m.pair(box((3.9, 0, 5.6), (0.5, 1.2, 1.6)), "orrow_ember", "bar")
    m.add(lathe(8, [(-4.8, 1.3, 1.3), (-7, 1.8, 1.8)]), "orrow_plate", "body")
    m.add(lathe(8, [(-6.9, 1.4, 1.4), (-7.2, 1.4, 1.4)]), "orrow_ember", "body")
    m.pair(plate([(2.2, -1.0), (5.4, -4.2), (5.4, -6.6), (2.4, -5.0)], 0.4), "orrow_plate", "fins")
    m.add(box((0, 1.5, -0.5), (1.3, 0.7, 3.4)), "orrow_glow", "body", bevel=0.15)
    m.add(plate([(-4.8, 1.6), (-1.5, 1.4), (-4.2, 3.6), (-5.6, 3.6)], 0.4, plane="zy"), "orrow_plate", "body")
    return m


def skiff():
    m = Model("skiff", "Sesh raider: a slim hull with a tall raked sail and two outrigger floats")
    m.add(lathe(6, [(-7, 0.9, 0.7), (-4.5, 1.3, 1.0), (0, 1.6, 1.3), (5, 1.0, 0.8), (9, 0, 0)], start=90.0),
          "sesh_hull", "hull")
    m.add(lathe(6, [(-7.9, 0.5, 0.4), (-6.9, 0.8, 0.6)], start=90.0), "sesh_trim", "hull")
    m.add(gem((0, 0, 9.2), 0.35, 0.6), "sesh_trim", "hull")
    m.add(plate([(-4.0, 1.0), (2.5, 1.0), (-1.5, 8.0), (-6.5, 9.5)], 0.25, plane="zy"), "sesh_sail", "sail")
    m.add(beam((0, 1.0, 2.6), (0, 9.6, -6.6), 0.35), "sesh_trim", "sail")
    m.add(plate([(-2.0, -0.9), (3.0, -0.9), (-1.0, -4.0)], 0.25, plane="zy"), "sesh_dark", "sail")
    float_ = move(lathe(6, [(-6, 0, 0), (-3, 0.65, 0.55), (2, 0.65, 0.55), (5.5, 0, 0)], start=90.0), (5.4, -0.6, -1))
    m.pair(float_, "sesh_dark", "float_left", "float_right")
    m.pair(plate([(1.2, 1.8), (5.2, -0.8), (5.2, -2.6), (1.2, -0.6)], 0.3, at=-0.4), "sesh_sail",
           "float_left", "float_right")
    m.pair(move(gem((0, 0, 0), 0.3, 0.5), (5.4, -0.6, 4.7)), "sesh_trim", "float_left", "float_right")
    return m


def kite():
    m = Model("kite", "Vellid watcher: a broad flat kite of two pale wings with a long tail")
    m.add(lathe(6, [(-9, 0, 0), (-6, 0.9, 0.8), (2, 1.3, 1.1), (7, 0.8, 0.7), (10, 0, 0)], start=90.0),
          "vellid_body", "body")
    pivot = (1.0, 0.3)
    tilt = 12.0
    wing = plate([(1.0, 6.5), (15.0, 1.0), (4.5, -7.5), (1.0, -4.5)], 0.3, at=0.3)
    m.pair(roll(wing, tilt, pivot), "vellid_wing", "wing_left", "wing_right")
    for p0, p1 in (((1.0, 0.55, 6.4), (15.0, 0.55, 1.0)), ((1.0, 0.55, -1.0), (15.0, 0.55, 1.0)),
                   ((15.0, 0.55, 1.0), (4.5, 0.55, -7.5))):
        m.pair(roll(beam(p0, p1, 0.45, 0.3), tilt, pivot), "vellid_vein", "wing_left", "wing_right")
    spot = move(along_y(lathe(8, [(0.4, 1.7, 1.7), (0.62, 1.7, 1.7)])), (7.5, 0, 1.6))
    m.pair(roll(spot, tilt, pivot), "vellid_eye", "wing_left", "wing_right")
    pupil = move(along_y(lathe(8, [(0.5, 0.7, 0.7), (0.72, 0.7, 0.7)])), (7.5, 0, 1.6))
    m.pair(roll(pupil, tilt, pivot), "vellid_vein", "wing_left", "wing_right")
    m.pair(beam((0.5, 0.5, 9.0), (3.2, 2.2, 14.0), 0.3), "vellid_vein", "body")
    m.add(beam((0, 0, -8.5), (0, -1.5, -21.0), 0.35), "vellid_vein", "tail")
    for z, y, r in ((-12.5, -0.48, 0.9), (-16.5, -0.96, 0.75), (-20.5, -1.44, 0.6)):
        m.add(gem((0, y, z), r, r * 1.6), "vellid_eye", "tail")
    return m


def gnat():
    m = Model("gnat", "The tug's homing craft: a thin dart with a red seeker and crossed fins")
    m.add(lathe(8, [(-1.4, 0.25, 0.25), (0.8, 0.25, 0.25)]), "human_white", "body")
    m.add(lathe(8, [(0.3, 0.28, 0.28), (0.6, 0.28, 0.28)]), "human_hazard", "body")
    m.add(lathe(8, [(0.8, 0.25, 0.25), (1.2, 0.17, 0.17), (1.6, 0, 0)]), "human_signal", "body")
    m.add(lathe(8, [(-1.65, 0.16, 0.16), (-1.4, 0.22, 0.22)]), "human_dark", "body")
    fin = plate([(0.22, -0.5), (0.85, -1.2), (0.85, -1.55), (0.22, -1.4)], 0.06)
    canard = plate([(0.22, 0.2), (0.5, -0.05), (0.5, -0.2), (0.22, -0.2)], 0.05)
    for k in range(4):
        m.add(roll(fin, 45 + 90 * k), "human_grey", "body")
        m.add(roll(canard, 90 * k), "human_grey", "body")
    return m


def hornet():
    m = Model("hornet", "The tug's flown craft: a one-seat scout with two pairs of narrow wings")
    m.add(lathe(6, [(-2.5, 0.5, 0.45), (-1.0, 0.72, 0.62), (1.0, 0.6, 0.5), (3.0, 0, 0)], start=90.0),
          "human_white", "body")
    m.add(lathe(6, [(0.1, 0, 0, 0, 0.45), (0.6, 0.36, 0.3, 0, 0.5), (1.3, 0.3, 0.24, 0, 0.45),
                    (1.9, 0, 0, 0, 0.3)], start=90.0), "human_lamp", "body")
    m.add(lathe(6, [(-2.0, 0.66, 0.57), (-1.6, 0.74, 0.64)], start=90.0), "human_hazard", "body")
    m.add(lathe(6, [(-1.25, 0.76, 0.66), (-0.9, 0.76, 0.66)], start=90.0), "human_dark", "body")
    m.add(lathe(6, [(-3.1, 0.42, 0.42), (-2.45, 0.3, 0.3)], start=90.0), "human_dark", "body")
    m.add(lathe(6, [(-3.2, 0.3, 0.3), (-3.05, 0.3, 0.3)], start=90.0), "human_lamp", "body")
    fore = plate([(0.5, 0.9), (3.3, -0.5), (3.3, -1.1), (0.5, -0.1)], 0.1, at=0.1)
    hind = plate([(0.5, -0.7), (2.5, -2.3), (2.5, -2.8), (0.5, -1.7)], 0.1, at=0.0)
    m.pair(roll(fore, 10, (0.5, 0.1)), "human_hazard", "wings")
    m.pair(roll(hind, -12, (0.5, 0.0)), "human_grey", "wings")
    m.pair(beam((0.35, -0.4, 0.6), (0.35, -0.4, 2.3), 0.14), "human_dark", "body")
    m.add(plate([(-2.4, 0.4), (-1.2, 0.5), (-2.3, 1.4), (-2.9, 1.4)], 0.1, plane="zy"), "human_grey", "body")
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
    m = Model("hail_buoy", "The tug's hail buoy: a white ball with a hazard ring, a dish and three masts")
    m.add(ball((0, 0, 0), 0.6), "human_white", "body")
    m.add(along_y(lathe(8, [(-0.07, 0.95, 0.95), (0.07, 0.95, 0.95)], start=22.5)), "human_hazard", "body")
    m.add(lathe(8, [(0.45, 0.16, 0.16), (0.9, 0.7, 0.7)], start=22.5), "human_grey", "body")
    m.add(beam((0, 0, 0.85), (0, 0, 1.3), 0.07), "human_dark", "body")
    m.add(gem((0, 0, 1.35), 0.12), "human_lamp", "body")
    for tip in ((0.0, 1.3, -0.6), (1.1, -0.7, -0.6), (-1.1, -0.7, -0.6)):
        m.add(beam((tip[0] * 0.35, tip[1] * 0.35, -0.15), tip, 0.07), "human_dark", "body")
        m.add(gem(tip, 0.11), "human_signal", "body")
    return m


def bolt():
    m = Model("bolt", "A heavy shot: a bright six-sided splinter with three glowing blades")
    m.add(lathe(6, [(-2.0, 0, 0), (-1.0, 0.28, 0.28), (1.2, 0.32, 0.32), (2.0, 0, 0)]), "bolt_core", "body")
    blade = lathe(4, [(-2.5, 0, 0), (-0.2, 0.62, 0.05), (2.5, 0, 0)], start=0.0)
    for k in range(3):
        m.add(roll(blade, 60 * k), "bolt_edge", "body")
    return m


MODELS = [hammer, spark, skiff, kite, gnat, hornet, maul, hail_buoy, bolt]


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


def load_colours():
    with open(os.path.join(HERE, "ships_colours.json"), encoding="utf-8") as f:
        colours = dict(json.load(f)["colours"])
    palette = os.path.join(HERE, "palette.json")
    if os.path.exists(palette):
        with open(palette, encoding="utf-8") as f:
            named = json.load(f)
        named = named.get("colours", named) if isinstance(named, dict) else {}
        for key in colours:
            if isinstance(named.get(key), str):
                colours[key] = named[key]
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
    return {
        "model": "models/" + model.name + ".glb",
        "about": model.about,
        "triangles": len(all_faces),
        "size": r4([hi[i] - lo[i] for i in range(3)]),
        "radius": round(radius, 4),
        "bounds": {"min": r4(lo), "max": r4(hi)},
        "boxes": [{"name": name, "min": r4(b[0]), "max": r4(b[1])} for name, b in boxes.items()],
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
    half = [c / 2 for c in TUG_SIZE]
    out = {
        "units": "metres",
        "axes": {"left": "+x", "up": "+y", "forward": "+z"},
        "origin": "centre of mass",
        "boxes": "each box is the two opposite corners, min and max, in the model's own frame",
        "tug": {
            "about": "the player's tug, which has no model: its size and box",
            "size": r4(TUG_SIZE),
            "radius": round(math.sqrt(sum(c * c for c in half)), 4),
            "boxes": [{"name": "hull", "min": r4([-c for c in half]), "max": r4(half)}],
        },
        "ships": {f.__name__: ships[f.__name__] for f in MODELS if f.__name__ in ships},
    }
    os.makedirs(os.path.dirname(path), exist_ok=True)
    with open(path, "w", encoding="utf-8", newline="\n") as f:
        json.dump(out, f, indent=2)
        f.write("\n")


main()
