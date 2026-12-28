"""Renders the small things the sheets are packed from, in Blender, all in code: the 21 items and the two minds, the
plain module that stands for a part or goods with no picture of their own (`unpictured`, in four outlines), the moving frames of the five parts that move on the engine room's board, seven stars and twelve
planets.

    blender --background --factory-startup --python tools/icons.py -- <out dir> [--only name,name]

Writes <out dir>/icons/<name>.png (192 x 192, clear around the thing; parts that move also as
<name>.still, .f0, .f1, .f2) and <out dir>/bodies/star<n>.png, planet<n>.png (320 x 320).
tools/sheets.py reduces and packs them.
"""
import math
import os
import sys

sys.dont_write_bytecode = True

import bpy

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import blend as B  # noqa: E402
from blend import pal  # noqa: E402

R = math.radians
MOVING = ("spin_coil", "thrust_bell", "lance_emitter", "lance_lens", "cell_stack")
STATES = ("still", "f0", "f1", "f2")


def mats():
    return {
        "steel": B.mat("steel", pal("steel", 9), 0.35, 0.85, grain=0.2),
        "dark": B.mat("dark", pal("steel", 4), 0.5, 0.7),
        "brass": B.mat("brass", pal("glow", 19), 0.3, 0.9, grain=0.15),
        "paint": B.mat("paint", pal("paint", 9), 0.55, wear=pal("steel", 6), wscale=5, wamount=0.58),
        "black": B.mat("black", pal("grey", 1), 0.8),
        "rubber": B.mat("rubber", pal("grey", 3), 0.9),
    }


def lit(k, state, col, dim=0.15, full=5.0):
    """A glow for the k-th of three moving elements: dark when still, bright on its own frame."""
    if state == "still":
        return B.glow("off", col, 0.0) if dim == 0 else B.mat("off", tuple(int(c * 0.25) for c in col), 0.6)
    on = state is None or state == "f%d" % k
    return B.glow("lit", col, full if on else full * dim)


def spin_coil(M, st):
    B.cyl((0, 0, 0), 0.22, 1.9, M["dark"])
    for k in range(3):
        B.torus((0, 0, -0.55 + k * 0.55), 0.5, 0.17, M["brass"])
        B.cyl((0, 0, -0.55 + k * 0.55), 0.3, 0.2, lit(k, st, pal("signal", 12)))
    for z in (-0.95, 0.95):
        B.cyl((0, 0, z), 0.42, 0.14, M["steel"], bevel=0.03)


def thrust_bell(M, st):
    B.cyl((0, 0, 0.1), 0.85, 1.2, M["steel"], r2=0.3, verts=40)
    B.cyl((0, 0, 0.82), 0.34, 0.3, M["dark"], bevel=0.04)
    B.torus((0, 0, -0.5), 0.86, 0.07, M["brass"])
    k = {"still": 0, "f0": 1, "f1": 2, "f2": 3, None: 2}[st]
    if k:
        B.cyl((0, 0, -0.5 - 0.08 * k), 0.7, 0.16 * k, B.glow("burn", pal("signal", 9 + k * 2), 4.0), r2=0.25, rot=(R(180), 0, 0))
    else:
        B.cyl((0, 0, -0.48), 0.7, 0.04, M["black"])


def lance_emitter(M, st):
    rot = (0, R(90), 0)
    B.cyl((-0.1, 0, 0), 0.26, 1.7, M["dark"], rot=rot, r2=0.15)
    B.box((-0.7, 0, 0), (0.6, 0.7, 0.7), M["paint"], 0.08)
    for k in range(3):
        B.torus((0.0 + k * 0.32, 0, 0), 0.27 - k * 0.03, 0.06, lit(k, st, pal("stop", 6), 0.2), rot=rot)
    B.ball((0.86, 0, 0), 0.17, lit(2, st, pal("glow", 22), 0.5))


def lance_lens(M, st):
    B.torus((0, 0, 0), 0.72, 0.15, M["brass"], rot=(R(90), 0, 0))
    glass = B.mat("glass", pal("ice", 9), 0.08, 0.3)
    B.ball((0, 0, 0), 0.66, glass, scale=(1, 0.32, 1))
    k = {"still": None, "f0": 0, "f1": 1, "f2": 2, None: 1}[st]
    if k is not None:
        B.ball((-0.25 + k * 0.25, -0.26, 0.25 - k * 0.25), 0.11, B.glow("glint", pal("ice", 15), 6.0), scale=(1, 0.3, 1))
    B.box((0, 0, -0.92), (0.5, 0.3, 0.25), M["dark"], 0.05)


def screen(M, fore):
    col = pal("signal", 10) if fore else pal("dust", 9)
    field = B.mat("field", col, 0.25, 0.2, emit=0.6, ecol=col)
    s = 1 if fore else -1
    for k in range(3):
        pts, faces = [], []
        r0, r1 = 0.45 + k * 0.24, 0.62 + k * 0.24
        for i in range(13):
            a = R(30 + i * 10)
            for r in (r0, r1):
                pts.append((r * math.cos(a), 0.12 * k, s * (r * math.sin(a) - 0.45)))
            if i:
                faces.append((2 * i - 2, 2 * i - 1, 2 * i + 1, 2 * i))
        B.poly(pts, faces, field, solid=0.08)
    B.box((0, 0, -s * 0.55), (1.3, 0.4, 0.3), M["dark"], 0.06)
    B.cyl((0, -0.1, -s * 0.55), 0.14, 0.5, M["brass"], rot=(R(90), 0, 0))


def cell_stack(M, st):
    for k in range(3):
        z = -0.62 + k * 0.62
        B.cyl((0, 0, z), 0.55, 0.5, M["steel"], bevel=0.05)
        B.cyl((0, 0, z), 0.57, 0.16, lit(k, st, pal("go", 6), 0.25))
    B.cyl((0, 0, 0.98), 0.2, 0.14, M["brass"])


def star_compass(M, st):
    B.torus((0, 0, 0), 0.8, 0.1, M["brass"], rot=(R(90), 0, 0))
    B.cyl((0, 0.05, 0), 0.74, 0.06, B.mat("face", pal("warden", 3), 0.4), rot=(R(90), 0, 0), verts=40)
    pts = [(0, -0.05, 0)]
    for i in range(8):
        r = 0.66 if i % 2 == 0 else 0.17
        pts.append((r * math.sin(i * math.pi / 4), -0.05, r * math.cos(i * math.pi / 4)))
    B.poly(pts, [(0, i + 1, (i + 1) % 8 + 1) for i in range(8)], B.glow("needle", pal("glow", 25), 1.6), solid=0.05)


def range_eye(M, st):
    B.cyl((0, 0.2, 0), 0.75, 0.8, M["dark"], rot=(R(90), 0, 0), bevel=0.06)
    B.torus((0, -0.2, 0), 0.6, 0.1, M["steel"], rot=(R(90), 0, 0))
    B.ball((0, -0.12, 0), 0.52, B.mat("iris", pal("warden", 9), 0.15, 0.4), scale=(1, 0.5, 1))
    B.ball((0, -0.36, 0), 0.2, B.glow("pupil", pal("stop", 5), 1.5), scale=(1, 0.4, 1))
    B.box((0, 0.2, -0.85), (0.4, 0.4, 0.3), M["steel"], 0.05)


def gun_mind(M, st):
    """The gunner: a gunsight. A dark drum with a steel rim round a deep green glass, and on the glass the
    crosshairs, lit: four hairs that run out past the rim, a ring about the middle and the dot in it."""
    rot = (R(90), 0, 0)
    B.cyl((0, 0.2, 0), 0.74, 0.62, M["dark"], rot=rot, bevel=0.06)
    B.cyl((0, -0.1, 0), 0.68, 0.06, B.mat("sight", pal("sesh", 1), 0.12, 0.3), rot=rot, verts=40)
    B.torus((0, -0.12, 0), 0.7, 0.1, M["steel"], rot=rot)
    hair = B.glow("hair", pal("go", 6), 2.2)
    for a in range(4):
        dx, dz = ((0, 1), (1, 0), (0, -1), (-1, 0))[a]
        B.box((0.57 * dx, -0.18, 0.57 * dz), (0.84 if dx else 0.085, 0.05, 0.84 if dz else 0.085), hair)
    B.torus((0, -0.18, 0), 0.3, 0.035, hair, rot=rot)
    B.ball((0, -0.2, 0), 0.085, B.glow("dot", pal("stop", 5), 3.0), scale=(1, 0.5, 1))
    B.box((0, 0.2, -0.85), (0.4, 0.4, 0.3), M["steel"], 0.05)


def wing_mind(M, st):
    """The wingman: the hornet's own shape, seen from over it with its nose up, lit on a dark slate in a painted
    case. The shape is the model's (models/hornet.glb), laid flat."""
    import glb_read
    B.box((0, 0.2, 0), (1.56, 0.5, 1.56), M["paint"], 0.16)
    B.box((0, -0.04, 0), (1.3, 0.06, 1.3), B.mat("slate", pal("warden", 1), 0.25, 0.3), 0.05)
    for x in (-0.68, 0.68):
        for z in (-0.68, 0.68):
            B.cyl((x, -0.06, z), 0.05, 0.06, M["brass"], rot=(R(90), 0, 0), verts=12)
    parts = glb_read.read(os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "models", "hornet.glb"))
    points = [p for part in parts for p in part["points"]]
    span = max(abs(p[0]) for p in points)
    fore, aft = max(p[2] for p in points), min(p[2] for p in points)
    size = 0.6 / span
    shape = B.glow("hornet", pal("glow", 25), 1.5)
    for part in parts:
        # (across is the model's x, up the icon its nose, and its height a low relief towards the eye)
        laid = [(p[0] * size, -0.1 - (p[1] + 1.0) * size * 0.12, (p[2] - (fore + aft) / 2) * size) for p in part["points"]]
        B.poly(laid, part["triangles"], shape)


# The outlines of the module that stands for whatever has no picture yet: the corners of each (one of many is round), how
# far it is turned about its middle, and how far its corners are from there. Each is as large as goes in the round well
# of a socket (rules/ship.json's bays have round, square and six-sided ones) with room left round it.
OUTLINES = {"round": (64, 0.0, 1.08), "square": (4, 45.0, 1.2), "octagon": (8, 22.5, 1.12), "hexagon": (6, 0.0, 1.14)}


def unpictured(M, st, outline="square"):
    """What stands for anything added to the game that has no picture yet: a sealed module that says nothing of what
    it does, seen nearly from the front, in one of OUTLINES. A pale steel housing between two darker plates, on its face a
    blank label held by four pins with a brass plug over it and one under it."""
    corners, turn, far = OUTLINES[outline]
    shell = B.mat("shell", pal("steel", 13), 0.45, 0.5, grain=0.15)
    rim = B.mat("rim", pal("steel", 8), 0.5, 0.4, grain=0.15)

    def slab(y, reach, deep, m, bevel=0.03):
        B.cyl((0, y, 0), reach * far, deep, m, rot=(R(90), R(turn), 0), verts=corners, bevel=bevel, smooth=corners > 8)

    slab(0.34, 1.0, 0.16, rim)
    slab(0.0, 0.9, 0.6, shell)
    slab(-0.34, 1.0, 0.16, rim)
    slab(-0.46, 0.84, 0.12, shell, 0.04)
    B.box((0, -0.54, 0), (1.0, 0.05, 0.56), B.mat("label", pal("grey", 14), 0.8), 0.02)
    for x in (-0.41, 0.41):
        for z in (-0.19, 0.19):
            B.cyl((x, -0.58, z), 0.045, 0.05, M["dark"], rot=(R(90), 0, 0), verts=12)
    for z in (-0.52, 0.52):
        B.cyl((0, -0.56, z), 0.11, 0.12, M["brass"], rot=(R(90), 0, 0), bevel=0.03)


def gnat(M, st):
    rot = (0, R(90), R(30))
    c, s = math.cos(R(30)), math.sin(R(30))
    B.cyl((0, 0, 0), 0.2, 1.2, M["steel"], rot=rot)
    B.cyl((0.8 * c, 0.8 * s, 0), 0.2, 0.4, B.mat("nose", pal("stop", 4), 0.4), rot=rot, r2=0.02)
    for a in range(4):
        B.box((-0.5 * c, -0.5 * s, 0), (0.4, 0.03, 0.8), M["paint"], rot=(a * math.pi / 2 + 0.6, 0, R(30)))
    B.cyl((-0.64 * c, -0.64 * s, 0), 0.13, 0.08, B.glow("jet", pal("signal", 13), 4.0), rot=rot)


def hornet(M, st):
    B.box((0, 0, 0), (1.3, 0.5, 0.36), M["paint"], 0.12)
    B.box((0.35, 0, 0.16), (0.5, 0.36, 0.22), B.mat("glass", pal("ice", 7), 0.1, 0.8), 0.08)
    for side in (-1, 1):
        B.poly([(0.2, side * 0.25, 0), (-0.55, side * 0.25, 0), (-0.75, side * 1.0, 0.12), (-0.35, side * 1.0, 0.12)],
               [(0, 1, 2, 3)], M["steel"], solid=0.06)
        B.cyl((0.72, side * 0.14, -0.02), 0.045, 0.5, M["dark"], rot=(0, R(90), 0))
    for x in (-0.25, -0.05):
        B.box((x, 0, 0.0), (0.09, 0.52, 0.38), B.mat("stripe", pal("mark", 0), 0.5))
    B.cyl((-0.68, 0, 0), 0.14, 0.08, B.glow("jet", pal("signal", 13), 4.0), rot=(0, R(90), 0))


def maul(M, st):
    B.box((-0.35, 0, 0), (0.9, 0.7, 0.7), M["dark"], 0.08)
    B.cyl((0.45, 0, 0), 0.5, 0.9, M["steel"], rot=(0, R(90), 0), r2=0.12, verts=4, smooth=False)
    B.torus((0.02, 0, 0), 0.52, 0.07, B.mat("band", pal("orrow", 9), 0.5), rot=(0, R(90), 0))
    B.cyl((-0.85, 0, 0), 0.22, 0.12, B.glow("jet", pal("glow", 20), 4.0), rot=(0, R(90), 0))


def scoop_pod(M, st):
    bowl = B.ball((0, 0, 0.1), 0.75, M["paint"])
    B.cut(bowl, (0, -0.7, 0.3), (2, 1.1, 2), rot=(R(-25), 0, 0))
    B.ball((0, 0, 0.1), 0.68, M["black"])
    for dx in (-0.4, 0, 0.4):
        B.cyl((dx, -0.45, -0.5), 0.09, 0.5, M["steel"], rot=(R(60), 0, 0), r2=0.01)
    B.box((0, 0.35, -0.7), (0.5, 0.4, 0.3), M["dark"], 0.05)


def hail_buoy(M, st):
    B.ball((0, 0, -0.15), 0.52, M["steel"])
    B.torus((0, 0, -0.15), 0.6, 0.08, B.mat("band", pal("signal", 8), 0.5))
    B.cyl((0, 0, 0.6), 0.03, 0.9, M["brass"])
    B.ball((0, 0, 1.05), 0.11, B.glow("blink", pal("signal", 14), 5.0))
    for a in range(3):
        B.cyl((0.5 * math.cos(a * 2.1), 0.5 * math.sin(a * 2.1), -0.75), 0.03, 0.6, M["dark"],
              rot=(0.5 * math.sin(a * 2.1), -0.5 * math.cos(a * 2.1), 0))


def plating(M, st):
    for k in range(3):
        B.box((0.12 * k - 0.12, -0.1 * k, -0.4 + k * 0.32), (1.5, 1.1, 0.16), M["steel"] if k != 1 else M["dark"], 0.03,
              rot=(0, 0, R(6 * k - 6)))
    for x, y in ((-0.5, -0.5), (0.7, -0.5), (-0.5, 0.25), (0.7, 0.25)):
        B.cyl((x + 0.1, y - 0.1, 0.34), 0.06, 0.06, M["brass"])


def seed_case(M, st):
    """A sealed, durable chest: a rounded body and lid with a gasket between them, two steel straps with their
    catches, a carrying handle, and a little round window with the green of the seed behind it."""
    body = B.mat("casing", pal("paint", 8), 0.55, wear=pal("steel", 6), wscale=5, wamount=0.62)
    B.box((0, 0, -0.2), (1.5, 1.0, 0.7), body, 0.14)
    B.box((0, 0, 0.36), (1.5, 1.0, 0.3), body, 0.12)
    B.box((0, 0, 0.18), (1.46, 0.96, 0.1), M["rubber"], 0.02)
    for x in (-0.5, 0.5):
        B.box((x, 0, 0.0), (0.16, 1.07, 1.1), M["steel"], 0.03)
        B.box((x, -0.56, 0.18), (0.24, 0.08, 0.26), M["brass"], 0.02)
    B.torus((0, 0, 0.55), 0.26, 0.055, M["dark"], rot=(R(90), 0, 0))
    B.cyl((0, -0.51, -0.18), 0.25, 0.08, M["brass"], rot=(R(90), 0, 0), bevel=0.02)
    B.cyl((0, -0.55, -0.18), 0.18, 0.05, B.glow("seed", pal("sesh", 12), 1.6), rot=(R(90), 0, 0))


def fuel(M, st):
    B.cyl((0, 0, 0), 0.6, 1.5, M["paint"], bevel=0.08)
    for z in (-0.45, 0.45):
        B.torus((0, 0, z), 0.61, 0.05, M["steel"])
    B.cyl((0, 0, 0), 0.62, 0.3, B.glow("level", pal("signal", 11), 1.5))
    B.cyl((0.25, 0, 0.82), 0.14, 0.16, M["dark"])


def tide_chart(M, st):
    paper = B.mat("paper", pal("vellid", 14), 0.7, grain=0.2)
    ink = B.glow("ink", pal("dust", 6), 0.6)
    for k in range(4):
        x0, x1 = -0.9 + k * 0.45, -0.45 + k * 0.45
        z0, z1 = (0.14, -0.14) if k % 2 else (-0.14, 0.14)
        B.poly([(x0, -0.7, z0), (x1, -0.7, z1), (x1, 0.7, z1), (x0, 0.7, z0)], [(0, 1, 2, 3)], paper, solid=0.03)
    for j in range(3):
        pts = [(-0.85 + i * 0.1, -0.4 + j * 0.4 + 0.12 * math.sin(i * 0.9 + j), 0.2) for i in range(18)]
        B.tube(pts, 0.03, ink)
    B.ball((0.5, 0.2, 0.22), 0.09, B.glow("sun", pal("glow", 22), 3.0))


def keel_weld(M, st):
    iron = B.mat("iron", pal("orrow", 5), 0.45, 0.8, grain=0.3)
    for side in (-1, 1):
        for z in (-0.4, 0.4):
            B.box((side * 0.52, 0, z), (0.95, 0.9, 0.14), iron, 0.02)
        B.box((side * 0.52, 0, 0), (0.95, 0.16, 0.8), iron, 0.02)
    B.box((0, 0, 0), (0.12, 0.95, 1.0), B.glow("seam", pal("glow", 20), 4.0), 0.03)


def wake_line(M, st):
    line = B.mat("line", pal("sesh", 11), 0.5, emit=0.5, ecol=pal("sesh", 12))
    pts = []
    for i in range(120):
        a = i * 0.32
        r = 0.72 - 0.1 * math.sin(i * 0.11)
        pts.append((r * math.cos(a), r * math.sin(a), -0.5 + i * 0.008 + 0.06 * math.sin(a * 3)))
    B.tube(pts, 0.07, line)
    B.tube([pts[-1], (0.9, 0.3, 0.6), (0.5, -0.2, 0.95), (0.9, -0.5, 1.1)], 0.07, line)
    B.ball((0.9, -0.5, 1.1), 0.13, B.glow("end", pal("sesh", 15), 4.0))


def ballast_ice(M, st):
    ice = B.mat("ice", pal("ice", 11), 0.15, 0.1, emit=0.25, ecol=pal("ice", 9))
    bpy.ops.mesh.primitive_ico_sphere_add(subdivisions=1, radius=0.8, location=(0, 0, 0))
    o = bpy.context.active_object
    for i, v in enumerate(o.data.vertices):
        f = 0.75 + 0.5 * ((i * 37 % 11) / 10.0)
        v.co = (v.co.x * f * 1.15, v.co.y * f, v.co.z * f * 0.9)
    o.data.materials.append(ice)
    bpy.ops.mesh.primitive_ico_sphere_add(subdivisions=1, radius=0.35, location=(0.75, -0.3, -0.5))
    bpy.context.active_object.data.materials.append(ice)


ITEMS = [("spin_coil", spin_coil), ("thrust_bell", thrust_bell), ("lance_emitter", lance_emitter),
         ("lance_lens", lance_lens), ("fore_screen", lambda M, st: screen(M, True)),
         ("aft_screen", lambda M, st: screen(M, False)), ("cell_stack", cell_stack), ("star_compass", star_compass),
         ("range_eye", range_eye), ("gnat", gnat), ("hornet", hornet), ("maul", maul), ("scoop_pod", scoop_pod),
         ("hail_buoy", hail_buoy), ("plating", plating), ("seed_case", seed_case), ("fuel", fuel),
         ("tide_chart", tide_chart), ("keel_weld", keel_weld), ("wake_line", wake_line), ("ballast_ice", ballast_ice),
         ("gun_mind", gun_mind), ("wing_mind", wing_mind)] + [
             ("unpictured." + o, lambda M, st, o=o: unpictured(M, st, o)) for o in OUTLINES]

# The seven suns of the Shoal, in the cluster's order: two colours of its face, how busy it is.
STARS = [("glow", 20, 28, 5.0), ("vellid", 11, 15, 8.0), ("vellid", 9, 15, 3.0), ("orrow", 8, 14, 6.0),
         ("orrow", 6, 12, 10.0), ("sesh", 9, 15, 4.0), ("ice", 8, 14, 7.0)]
# Twelve planets: two ramps and steps, banded (stretch) or mottled, the noise's scale.
PLANETS = [("paint", 5, "paint", 12, 9.0, 2.5), ("ice", 6, "ice", 15, 1.0, 3.0), ("orrow", 4, "glow", 16, 1.0, 5.0),
           ("sesh", 4, "sesh", 12, 7.0, 2.0), ("dust", 4, "dust", 12, 12.0, 1.6), ("steel", 4, "steel", 12, 1.0, 6.0),
           ("vellid", 5, "vellid", 14, 6.0, 3.0), ("warden", 4, "ice", 13, 1.0, 2.2), ("grey", 4, "grey", 11, 1.0, 9.0),
           ("orrow", 3, "paint", 10, 14.0, 1.4), ("sesh", 3, "warden", 11, 1.0, 3.6), ("dust", 3, "ice", 10, 8.0, 2.4)]


def body_mat(c0, c1, stretch, scale, emit, seed):
    m = bpy.data.materials.new("body")
    m.use_nodes = True
    nt = m.node_tree
    nt.nodes.clear()
    out = nt.nodes.new("ShaderNodeOutputMaterial")
    co = nt.nodes.new("ShaderNodeTexCoord")
    mp = nt.nodes.new("ShaderNodeMapping")
    mp.inputs["Scale"].default_value = (1, 1, stretch)
    mp.inputs["Location"].default_value = (seed * 3.1, seed * 1.7, seed * 0.9)
    mp.inputs["Rotation"].default_value = (0.3, 0.2, 0)
    nt.links.new(co.outputs["Object"], mp.inputs[0])
    n = nt.nodes.new("ShaderNodeTexNoise")
    n.inputs["Scale"].default_value = scale
    n.inputs["Detail"].default_value = 8.0
    n.inputs["Roughness"].default_value = 0.6
    nt.links.new(mp.outputs[0], n.inputs["Vector"])
    r = nt.nodes.new("ShaderNodeValToRGB")
    r.color_ramp.elements[0].position, r.color_ramp.elements[0].color = 0.32, B.lin(c0)
    r.color_ramp.elements[1].position, r.color_ramp.elements[1].color = 0.68, B.lin(c1)
    nt.links.new(n.outputs[0], r.inputs[0])
    if emit:
        e = nt.nodes.new("ShaderNodeEmission")
        e.inputs[1].default_value = emit
        nt.links.new(r.outputs[0], e.inputs[0])
        nt.links.new(e.outputs[0], out.inputs[0])
    else:
        b = nt.nodes.new("ShaderNodeBsdfPrincipled")
        b.inputs["Roughness"].default_value = 0.75
        nt.links.new(r.outputs[0], b.inputs["Base Color"])
        nt.links.new(b.outputs[0], out.inputs[0])
    return m


# Where the plain modules are seen from, so that their outline is what is seen of them.
FRONT = (1.1, -5.4, 1.5)


def main():
    args = sys.argv[sys.argv.index("--") + 1:]
    out = os.path.abspath(args[0])
    only = args[args.index("--only") + 1].split(",") if "--only" in args else None
    jobs = []
    for name, fn in ITEMS:
        jobs.append((name, fn, None))
        if name in MOVING:
            jobs += [("%s.%s" % (name, st), fn, st) for st in STATES]
    for name, fn, st in jobs:
        if only and name.split(".")[0] not in only:
            continue
        B.reset(seed=1)
        fn(mats(), st)
        if name.startswith("unpictured."):
            B.camera(FRONT, look=(0, 0, 0), ortho=2.7)
        else:
            B.camera((3.0, -4.2, 2.8), look=(0, 0, 0), ortho=2.7)
        B.sun((R(50), 0, R(40)), 3.5, (255, 248, 235), angle=0.2)
        B.sun((R(70), 0, R(-130)), 1.0, pal("ice", 10))
        B.world((70, 76, 90), 0.5)
        B.render(os.path.join(out, "icons", name + ".png"), 192, 192, 32, clear=True)
    for i, (ramp, a, b, scale) in enumerate(STARS):
        if only and "stars" not in only:
            break
        B.reset(seed=2)
        B.ball((0, 0, 0), 1.0, body_mat(pal(ramp, a), pal(ramp, b), 1.0, scale, 1.25, i + 1), segs=96)
        B.camera((0, -10, 0), ortho=3.0, rot=(R(90), 0, 0))
        B.world((0, 0, 0), 0.0)
        B.render(os.path.join(out, "bodies", "star%d.png" % i), 320, 320, 16, clear=True)
    for i, (r0, a, r1, b, stretch, scale) in enumerate(PLANETS):
        if only and "planets" not in only:
            break
        B.reset(seed=3)
        size = 0.62 + 0.38 * ((i * 5) % 7) / 6.0
        B.ball((0, 0, 0), size, body_mat(pal(r0, a), pal(r1, b), stretch, scale, 0.0, i + 1), rot=(R(12), R(18), 0), segs=96)
        if i in (4, 9):
            ring = B.cyl((0, 0, 0), size * 1.75, 0.01, B.mat("ring", pal(r1, b), 0.8, grain=0.5, bscale=3), verts=96,
                         rot=(R(12), R(18), 0))
            B.cut(ring, (0, 0, 0), (1, 1, 1), round_radius=size * 1.25).rotation_euler = (R(12), R(18), 0)
        B.camera((0, -10, 0), ortho=3.0, rot=(R(90), 0, 0))
        B.sun((R(60), 0, R(55)), 4.0, (255, 250, 240), angle=0.02)
        B.world((20, 24, 40), 0.35)
        B.render(os.path.join(out, "bodies", "planet%d.png" % i), 320, 320, 32, clear=True)


if __name__ == "__main__":
    main()
