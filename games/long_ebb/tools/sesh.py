"""The Sesh's conversation: a comet herders' tent, and the rider who takes the toll there.

rooms.py runs shepherd() through views.py: frame None renders the terrain (`shepherd`), a number
renders that frame of the speaker alone (`sesh.<frame>`), cut to the speaker's place and clear
wherever the terrain shows. pictures.py reads FRAMES, LOOP and TICKS from here without Blender.

The speaker is a whole body, not an emblem: a tide rider sitting behind a gaming drum, seen from
the waist up. Its build is a swimmer's: a long neck carried in a curve, a flat wedge of a head
with a wide mouth that grins, gold eyes with slit pupils set wide on the muzzle, two barbels at the
lip, a fan of spines across the skull that it raises when it is pleased and lays back when it is
not, a frill at each cheek, and a mane of kelp fronds from the skull, the neck and the shoulders.
The skin is sea-green, mottled, pale down the throat and the belly's plates, with lights along the
neck. The arms are long and the hands have three webbed fingers and a thumb. It wears a rider's
harness with a strand of winnings (tokens, beads of ice, parts taken from ships), a sash, and a
short cape of patched sailcloth; one hand holds a herder's crook with a lantern on its hook, the
other does the talking and throws the knucklebones.
"""
import math
import random

try:
    import bmesh
    import bpy
    from mathutils import Matrix, Vector

    import blend as B
    from blend import pal
    from orrow import Clay, elbow, place, ring, rod
except ImportError:  # read by pictures.py, outside Blender, for the frames' names and their loop
    bpy = None

R = math.radians

# The frames of the speaker's sheet, in order: a name and what the body does in it. `lean`, `yaw`,
# `pitch` and `roll` are degrees (forward, to the viewer's right, down, to its own left shoulder);
# `jaw`, `crest`, `frill`, `lid`, `wink`, `breath` run 0 to 1; `reach` and `rise` move the head
# forward and up; `hand` names a pose of the free hand in HANDS; `dice` is how high the
# knucklebones are in the air (None: they lie on the drum).
FRAMES = [
    ("idle", dict()),
    ("breath", dict(breath=1.0, crest=0.5, pitch=-3.0, sway=0.7, frill=0.35)),
    ("speak", dict(jaw=0.5, hand="offer", crest=0.55, yaw=6.0, pitch=-2.0, breath=0.5, sway=-0.5)),
    ("grin", dict(jaw=1.0, hand="open", crest=0.9, frill=0.7, roll=9.0, yaw=-8.0, pitch=-4.0, breath=0.8, sway=0.8,
                  lid=0.25)),
    ("toss", dict(jaw=0.2, hand="toss", dice=0.34, crest=0.8, frill=0.5, pitch=-9.0, yaw=-14.0, roll=-5.0,
                  breath=0.6, sway=-0.8, lid=0.0)),
    ("toll", dict(lean=9.0, reach=0.07, jaw=0.35, hand="toll", crest=0.35, frill=0.2, roll=-12.0, yaw=5.0, pitch=4.0,
                  lid=0.45, sway=0.4)),
    ("laugh", dict(lean=-6.0, jaw=1.0, hand="wide", crest=1.0, frill=1.0, pitch=-24.0, roll=7.0, yaw=10.0, rise=-0.05,
                   lid=0.85, breath=1.0, sway=1.0)),
    ("sly", dict(lean=13.0, reach=0.1, rise=-0.1, jaw=0.15, hand="point", crest=0.15, frill=0.1, yaw=-20.0,
                 pitch=9.0, roll=14.0, lid=0.35, wink=0.95, sway=-1.0)),
    ("sulk", dict(lean=-3.0, hand="wave_off", crest=0.0, frill=0.0, yaw=30.0, pitch=10.0, roll=-8.0, rise=-0.08,
                  lid=0.6, brow=1.0, sway=-0.6)),
]
# The order the frames are shown in, each for TICKS steps of the talk's scene: it breathes, talks,
# grins, throws the bones, holds out a hand for the toll, laughs and leans in. speaker_sprites.py cuts
# it in two: the frames with the jaw open play while the rider speaks, the others while it is
# silent. The last frame (sulk: it has lost) is in the sheet and not in the loop.
LOOP = [0, 1, 0, 2, 3, 2, 1, 0, 1, 4, 4, 0, 2, 3, 3, 1, 0, 5, 5, 2, 5, 1, 0, 1, 2, 6, 6, 3, 6, 1, 0, 7, 7, 7, 2, 1]
TICKS = 18

TERRAIN = (1920, 820)
FIGURE = (640, 20, 640, 640)  # the speaker's place over the terrain (places.TALK["figure"], doubled)

FIGURE_Y = -3.3  # where the rider sits; the drum is before it, towards the eye
BODY_TURN = -8.0  # degrees the body is turned to the viewer's right (so: a little to the left)
SIZE = 1.1  # the rider is made in its own measure and set in the hall this much larger
DRUM_Y = -4.35
DRUM_TOP = 0.8
DRUM_R = 0.62
RAD = 6.2  # the tent's ribs are half hoops of this radius
RIBS = (-5.0, -2.0, 1.0, 4.0, 7.0, 10.0, 13.0)
SPANS = (0.0, 25.0, 60.0, 90.0, 120.0, 155.0, 180.0)  # the purlins' angles round a rib, from the viewer's right


# ---------------------------------------------------------------------------------------------
# Solids


def halve(clay, co, no):
    """Cuts away what of a lump lies behind a plane (at `co`, facing `no`) and closes the cut."""
    bm = clay.bm
    cut = bmesh.ops.bisect_plane(bm, geom=bm.verts[:] + bm.edges[:] + bm.faces[:], dist=1e-5, plane_co=Vector(co),
                                 plane_no=Vector(no), clear_inner=True)
    bmesh.ops.edgeloop_fill(bm, edges=[e for e in cut["geom_cut"] if isinstance(e, bmesh.types.BMEdge)])


def fan(skin, rays, roots, tips, sub=4, start=0.08, dip=0.22, thick=0.011):
    """A fin: a spine from each root to its tip and a membrane between them, scalloped between the
    spines."""
    cols = []
    for j in range(len(tips) - 1):
        for k in range(sub):
            f = k / sub
            r, t = roots[j].lerp(roots[j + 1], f), tips[j].lerp(tips[j + 1], f)
            cols.append((r, r + (t - r) * (1 - dip * math.sin(math.pi * f))))
    cols.append((roots[-1], tips[-1]))
    skin.sheet([[r + (t - r) * (start + (1 - start) * i / 6) for r, t in cols] for i in range(7)])
    for r, t in zip(roots, tips):
        n = 14
        for i in range(n + 1):
            rays.ball(r + (t - r) * (i / n), thick * (1 - 0.6 * i / n), segs=8)


def frond(leaf, beads, root, out, length, width, wave, sway, rnd):
    """A frond of the mane: a ribbon that leaves the body along `out`, hangs, waves and twists,
    with a bead of light here and there."""
    out = Vector(out)
    out.z = 0.0
    out = out.normalized() if out.length > 1e-4 else Vector((1, 0, 0))
    side = Vector((0, 0, 1)).cross(out)
    grid, steps = [], 20
    for i in range(steps + 1):
        t = i / steps
        c = Vector(root) + out * (0.3 * length * math.sin(t * 1.5) + 0.035 * math.sin(t * 8 + wave)) \
            + Vector((0, 0, -length * t * (0.7 + 0.3 * t))) \
            + side * (0.045 * math.sin(t * 6 + wave * 1.7) + 0.1 * sway * t * t)
        turn = 0.9 * math.sin(t * 4 + wave)
        w = width * (0.3 + 0.7 * max(0.0, math.sin(math.pi * min(1.0, t * 1.1 + 0.05))) ** 0.6)
        a = side * math.cos(turn) + out * math.sin(turn)
        grid.append([c - a * w, c + out.cross(a) * (0.25 * w), c + a * w])
        if i in (6, 11, 16) and rnd.random() < 0.55:
            beads.ball(c + out * 0.014, 0.02, segs=8)
    leaf.sheet(grid)


def crook(base, top, staff, horn, band, hook=1.0, lamp=None, cord=None, power=22.0):
    """A herder's crook from `base` to `top` with its hook turned to the viewer's left (hook 1) or
    right (-1); `lamp` hangs a lantern of that material from the hook's end."""
    base, top = Vector(base), Vector(top)
    rod(base, top, 0.03, staff, 12, r2=0.024)
    axis = (top - base).normalized()
    side = Vector((-hook, 0, 0))
    pts = [top + axis * a + side * b for a, b in ((-0.03, 0), (0.12, 0.0), (0.27, 0.04), (0.36, 0.16), (0.33, 0.3),
                                                  (0.21, 0.36), (0.1, 0.3), (0.08, 0.22))]
    B.tube(pts, 0.027, horn)
    for t in (0.02, 0.12, 0.55):
        ring(top - axis * (top - base).length * t, axis, 0.031, 0.011, band)
    if lamp is not None:
        end = pts[-1]
        at = end + Vector((0, 0, -0.2))
        rod(end, at + Vector((0, 0, 0.07)), 0.005, cord, 6)
        B.ball(at, 0.062, lamp, scale=(1, 1, 1.25), segs=16)
        B.cyl(at + Vector((0, 0, 0.085)), 0.05, 0.03, band, verts=10, r2=0.015)
        B.cyl(at - Vector((0, 0, 0.08)), 0.03, 0.02, band, verts=10)
        for k in range(4):
            a = k * math.pi / 2
            d = Vector((math.cos(a), math.sin(a), 0)) * 0.066
            rod(at + d + Vector((0, 0, 0.07)), at + d - Vector((0, 0, 0.07)), 0.004, band, 6)
        B.lamp(at, power, pal("glow", 20), radius=0.06)
    return pts


def bone(clay, at, turn, size=0.034):
    """A knucklebone for throwing: a short block pinched in the middle."""
    q = Matrix.Rotation(turn[0], 3, "X") @ Matrix.Rotation(turn[1], 3, "Y") @ Matrix.Rotation(turn[2], 3, "Z")
    for dx in (-0.6, 0.6):
        clay.blob(Vector(at) + q @ Vector((dx * size, 0, 0)), q @ Vector((size * 0.75, 0, 0)), q @ Vector((0, size, 0)),
                  q @ Vector((0, 0, size * 0.8)), segs=10)


# ---------------------------------------------------------------------------------------------
# Materials


def skin_mat(name, dark, light, pale, spots=40.0, shine=0.46):
    """The rider's skin: mottled between two greens, freckled, wet, and pale wherever it faces
    forward and down (the throat, the belly, the undersides of the arms)."""
    m = bpy.data.materials.new(name)
    nt = B._nodes(m)
    new = nt.nodes.new
    out, b, co = new("ShaderNodeOutputMaterial"), new("ShaderNodeBsdfPrincipled"), new("ShaderNodeTexCoord")
    nt.links.new(b.outputs[0], out.inputs[0])
    big = new("ShaderNodeTexWave")  # bands across the body, broken up
    big.bands_direction = "Z"
    big.inputs["Scale"].default_value = 3.4
    big.inputs["Distortion"].default_value = 5.0
    big.inputs["Detail"].default_value = 3.0
    big.inputs["Detail Scale"].default_value = 1.6
    cell = new("ShaderNodeTexVoronoi")
    cell.inputs["Scale"].default_value = spots
    for n in (big, cell):
        nt.links.new(co.outputs["Object"], n.inputs["Vector"])
    patch = new("ShaderNodeValToRGB")
    patch.color_ramp.elements[0].position, patch.color_ramp.elements[0].color = 0.3, B.lin(dark)
    patch.color_ramp.elements[1].position, patch.color_ramp.elements[1].color = 0.6, B.lin(light)
    nt.links.new(big.outputs[0], patch.inputs[0])
    freckle = new("ShaderNodeValToRGB")
    freckle.color_ramp.elements[0].position, freckle.color_ramp.elements[0].color = 0.08, (0.35, 0.35, 0.35, 1)
    freckle.color_ramp.elements[1].position, freckle.color_ramp.elements[1].color = 0.2, (1, 1, 1, 1)
    nt.links.new(cell.outputs["Distance"], freckle.inputs[0])
    both = new("ShaderNodeMix")
    both.data_type = "RGBA"
    both.blend_type = "MULTIPLY"
    both.inputs[0].default_value = 0.8
    nt.links.new(patch.outputs[0], both.inputs[6])
    nt.links.new(freckle.outputs[0], both.inputs[7])
    geo = new("ShaderNodeNewGeometry")
    dot = new("ShaderNodeVectorMath")
    dot.operation = "DOT_PRODUCT"
    dot.inputs[1].default_value = (0.0, -0.72, -0.69)
    nt.links.new(geo.outputs["Normal"], dot.inputs[0])
    under = new("ShaderNodeMapRange")
    under.inputs["From Min"].default_value = 0.25
    under.inputs["From Max"].default_value = 0.9
    nt.links.new(dot.outputs["Value"], under.inputs["Value"])
    shade = new("ShaderNodeMix")
    shade.data_type = "RGBA"
    shade.inputs[7].default_value = B.lin(pale)
    nt.links.new(under.outputs["Result"], shade.inputs[0])
    nt.links.new(both.outputs[2], shade.inputs[6])
    nt.links.new(shade.outputs[2], b.inputs["Base Color"])
    b.inputs["Roughness"].default_value = shine
    bump = new("ShaderNodeBump")
    bump.inputs["Strength"].default_value = 0.25
    bump.inputs["Distance"].default_value = 0.01
    nt.links.new(cell.outputs["Distance"], bump.inputs["Height"])
    nt.links.new(bump.outputs[0], b.inputs["Normal"])
    return m


def figure_mats():
    """What the rider is made of, wears and holds."""
    return {
        "skin": skin_mat("skin", pal("sesh", 5), pal("sesh", 10), pal("sesh", 14)),
        "skin_head": skin_mat("skin_head", pal("sesh", 6), pal("sesh", 11), pal("sesh", 15), 52.0),
        "skin_arm": skin_mat("skin_arm", pal("sesh", 5), pal("sesh", 10), pal("sesh", 13), 46.0),
        "belly": B.mat("belly", pal("sesh", 14), 0.4, bump=0.2, bscale=30, wear=pal("sesh", 12), wscale=6.0,
                       wamount=0.55, grain=0.25),
        "fin": B.mat("fin", pal("sesh", 12), 0.4, emit=0.25, ecol=pal("sesh", 11), bump=0.3, bscale=70,
                     wear=pal("sesh", 9), wscale=9.0, wamount=0.55, grain=0.3),
        "ray": B.mat("ray", pal("sesh", 5), 0.4),
        "leaf": B.mat("leaf", pal("sesh", 6), 0.42, bump=0.3, bscale=40, wear=pal("sesh", 9), wscale=5.0,
                      wamount=0.5, grain=0.35),
        "leaf_dark": B.mat("leaf_dark", pal("sesh", 4), 0.42, bump=0.3, bscale=40, wear=pal("sesh", 7), wscale=5.0,
                           wamount=0.5, grain=0.35),
        "bead": B.glow("bead", pal("sesh", 15), 2.2),
        "spot": B.glow("spot", pal("ice", 14), 2.6),
        "mouth": B.mat("mouth", (86, 22, 20), 0.5),
        "tongue": B.mat("tongue", (150, 62, 44), 0.35),
        "tooth": B.mat("tooth", (236, 232, 208), 0.3),
        "dark": B.mat("dark", (6, 8, 8), 0.8),
        "eye": B.mat("eye", (10, 10, 8), 0.05),
        "iris": B.glow("iris", pal("glow", 21), 1.3),
        "pupil": B.mat("pupil", (3, 3, 3), 0.1),
        "glint": B.glow("glint", (255, 255, 255), 3.0),
        "sail": B.mat("sail", pal("paint", 7), 0.8, bump=0.5, bscale=60, wear=pal("paint", 4), wscale=3.0,
                      wamount=0.55, grain=0.5),
        "sail_patch": B.mat("sail_patch", pal("paint", 11), 0.8, bump=0.5, bscale=60, grain=0.5),
        "trim": B.mat("trim", pal("ice", 12), 0.7, bump=0.3, bscale=80, grain=0.3),
        "strap": B.mat("strap", pal("paint", 3), 0.7, bump=0.4, bscale=60, wear=pal("paint", 6), wscale=8.0,
                       wamount=0.6, grain=0.4),
        "sash": B.mat("sash", pal("glow", 9), 0.8, bump=0.5, bscale=70, wear=pal("glow", 6), wscale=4.0,
                      wamount=0.55, grain=0.4),
        "cord": B.mat("cord", pal("paint", 10), 0.85, bump=0.4, bscale=120),
        "brass": B.mat("brass", pal("glow", 19), 0.36, 0.85, wear=pal("paint", 4), wscale=14.0, wamount=0.62,
                       grain=0.3),
        "copper": B.mat("copper", pal("paint", 9), 0.38, 0.85, wear=pal("sesh", 6), wscale=12.0, wamount=0.62,
                        grain=0.3),
        "steel": B.mat("steel", pal("steel", 11), 0.3, 0.9, bump=0.15, bscale=70, grain=0.25),
        "ice": B.mat("ice_bead", pal("ice", 13), 0.12, emit=0.7, ecol=pal("ice", 11)),
        "staff": B.mat("staff", pal("paint", 8), 0.55, bump=0.3, bscale=30, wear=pal("paint", 4), wscale=3.0,
                       wamount=0.5, grain=0.5),
        "horn": B.mat("crook_horn", (214, 206, 180), 0.35, bump=0.2, bscale=40, wear=(120, 104, 80), wscale=7.0,
                      wamount=0.6, grain=0.3),
        "lamp": B.glow("crook_lamp", pal("glow", 21), 2.6),
        "bone": B.mat("bone", (232, 224, 196), 0.4, wear=(150, 130, 100), wscale=20.0, wamount=0.62),
    }


# ---------------------------------------------------------------------------------------------
# The body


# The trunk's girth by height: (height, middle's y, half width, half depth). The front is -y. A
# narrow waist, a deep chest, sloping shoulders that run up into the neck.
GIRTH = [(0.15, 0.05, 0.34, 0.29), (0.42, 0.04, 0.3, 0.26), (0.68, 0.0, 0.25, 0.22), (0.92, -0.03, 0.3, 0.27),
         (1.1, -0.02, 0.32, 0.26), (1.22, 0.0, 0.24, 0.21), (1.32, 0.0, 0.15, 0.15)]
SHOULDER = (0.36, 0.0, 1.14)
HEAD = (0.0, -0.2, 1.9)  # the middle of the skull at rest, in the trunk's space
MOUTH_SLOPE = 0.045  # the plane the jaws meet in falls this much for each unit towards the muzzle's tip
MOUTH_Z = -0.075  # and is this far under the skull's middle at the hinge
# The jaw's outline seen from above: (y, half width), from its hinge to the tip of the muzzle.
JAW = [(0.02, 0.19), (-0.12, 0.2), (-0.3, 0.165), (-0.45, 0.125), (-0.53, 0.08), (-0.57, 0.02)]


def girth(z, breath=0.0):
    """The trunk's middle and half sizes at height z; `breath` swells the chest."""
    rows = GIRTH
    z = max(rows[0][0], min(rows[-1][0], z))
    for lo, hi in zip(rows, rows[1:]):
        if z <= hi[0]:
            t = (z - lo[0]) / (hi[0] - lo[0])
            t = t * t * (3 - 2 * t)
            cy, rx, ry = (lo[k] + (hi[k] - lo[k]) * t for k in (1, 2, 3))
            swell = 1.0 + 0.04 * breath * max(0.0, 1 - abs(z - 0.95) / 0.45)
            return cy, rx * swell, ry * swell
    return rows[-1][1:]


def trunk_at(theta, z, off=0.0, breath=0.0):
    """A place on the trunk: `theta` degrees round from the front towards the viewer's right, at
    height z, `off` out from the skin."""
    cy, rx, ry = girth(z, breath)
    c, s = math.cos(R(theta)), math.sin(R(theta))
    e = 2 / 2.3
    return Vector((math.copysign(abs(s) ** e, s) * (rx + off), cy - math.copysign(abs(c) ** e, c) * (ry + off), z))


def jaw_wide(y):
    """The jaw's half width at y along the muzzle."""
    for (y0, w0), (y1, w1) in zip(JAW, JAW[1:]):
        if y >= y1:
            return w0 + (w1 - w0) * (y0 - y) / (y0 - y1)
    return JAW[-1][1]


def mouth_up():
    """The way the plane the jaws meet in faces."""
    return Vector((0.0, -MOUTH_SLOPE, 1.0)).normalized()


def mouth_at(x, y, drop=0.0):
    """A place on the plane the jaws meet in, `drop` below it."""
    return Vector((x, y, MOUTH_Z + MOUTH_SLOPE * y)) - mouth_up() * drop


def hand(skin, web, wrist, fwd, palm, curls, thumb_side, spread=0.0, thumb=35.0):
    """A hand of three long fingers and a thumb, webbed between them. `fwd` points from the wrist to
    the knuckles, `palm` out of the palm; `curls` are the fingers' bends in degrees from the thumb's
    side outwards; `thumb_side` is +1 or -1 along fwd x palm."""
    f = Vector(fwd).normalized()
    n = Vector(palm)
    n = (n - f * n.dot(f)).normalized()
    s = f.cross(n) * thumb_side
    skin.blob(wrist + f * 0.09, f * 0.105, s * 0.085, n * 0.04)
    skin.ball(wrist, 0.062, segs=14)
    joints = []
    for i, curl in zip((1, 0, -1), curls):
        at = wrist + f * 0.17 + s * (i * 0.058) - n * 0.008
        d0 = (f + s * (i * (0.12 + spread * 0.3))).normalized()
        angle, r, own = 0.0, 0.031, [at]
        for length, part in ((0.13, 0.85), (0.1, 1.0), (0.075, 0.7)):
            angle += R(curl * part)
            d = d0 * math.cos(angle) + n * math.sin(angle)
            skin.limb(at, at + d * length, r, r * 0.86, segs=10)
            at, r = at + d * length, r * 0.86
            own.append(at)
        skin.ball(at, r * 1.25, segs=10)  # the pad at the finger's end
        joints.append(own)
    # the thumb
    at = wrist + f * 0.06 + s * 0.075
    d0 = (s * 0.8 + f * 0.6).normalized()
    angle, r, own = 0.0, 0.033, [at]
    for length in (0.1, 0.075):
        angle += R(thumb)
        d = d0 * math.cos(angle) + n * math.sin(angle)
        skin.limb(at, at + d * length, r, r * 0.85, segs=10)
        at, r = at + d * length, r * 0.85
        own.append(at)
    skin.ball(at, r * 1.2, segs=10)
    # the webs: between each finger and the next as far as the second joint, and from the first
    # finger to the thumb
    for a, b in ((joints[0], joints[1]), (joints[1], joints[2])):
        grid = []
        for k in range(3):
            row = []
            for j in range(5):
                u = j / 4
                p = a[k].lerp(b[k], u)
                row.append(p + (a[0].lerp(b[0], u) - p) * (0.45 * math.sin(math.pi * u) * k / 2))
            grid.append(row)
        web.sheet(grid)
    a, b = [own[0], own[1], own[2]], [joints[0][0], joints[0][1], joints[0][1].lerp(joints[0][2], 0.5)]
    grid = []
    for k in range(3):
        row = []
        for j in range(5):
            u = j / 4
            p = a[k].lerp(b[k], u)
            row.append(p + (a[0].lerp(b[0], u) - p) * (0.5 * math.sin(math.pi * u) * k / 2))
        grid.append(row)
    web.sheet(grid)


def arm(skin, web, rays, spots, shoulder, wrist, pole):
    """A long arm with a fin along the outside of the forearm and a row of lights down the upper
    arm; returns the elbow and the wrist it reached."""
    el, wr = elbow(shoulder, wrist, 0.54, 0.52, pole)
    skin.ball(shoulder, 0.12)
    skin.limb(shoulder, el, 0.092, 0.078)
    skin.ball(el, 0.085)
    skin.limb(el, wr, 0.088, 0.056)
    skin.ball(el + (wr - el) * 0.25, 0.097, segs=16)
    along = (wr - el).normalized()
    out = Vector(pole)
    out = (out - along * out.dot(along)).normalized()
    roots = [el + (wr - el) * t + out * 0.06 for t in (0.02, 0.2, 0.4, 0.6, 0.8)]
    tips = [r + out * h - along * 0.07 for r, h in zip(roots, (0.11, 0.17, 0.16, 0.12, 0.05))]
    fan(web, rays, roots, tips, sub=3)
    up = (el - shoulder).normalized()
    front = up.cross(out).normalized()
    for k in range(4):
        t = 0.2 + 0.2 * k
        spots.ball(shoulder + (el - shoulder) * t + (out * 0.55 - front * 0.83).normalized() * (0.1 - 0.02 * t), 0.014,
                   segs=8)
    return el, wr


# The free hand's poses: where the wrist goes (in the body's own space), which way the fingers and
# the palm point, how far each finger bends, the spread of the fingers and the thumb's bend.
HANDS = {
    # (at rest the hand lies on the drum's skin: `at` is a place in the hall, not on the body)
    "rest": dict(at=(-0.4, DRUM_Y + 0.36, DRUM_TOP + 0.075), fwd=(0.35, -0.9, -0.12), palm=(0.0, -0.15, -1.0),
                 curls=(22, 28, 34), spread=0.5, thumb=15),
    "offer": dict(wrist=(-0.45, -0.6, 1.02), fwd=(0.3, -0.9, 0.2), palm=(0.1, 0.1, 1.0), curls=(22, 30, 40),
                  spread=0.6, thumb=10),
    "open": dict(wrist=(-0.66, -0.52, 1.2), fwd=(-0.25, -0.75, 0.6), palm=(0.5, -0.5, 0.7), curls=(6, 10, 16),
                 spread=1.1, thumb=5),
    "toss": dict(wrist=(-0.52, -0.56, 1.3), fwd=(0.1, -0.75, 0.6), palm=(0.15, 0.5, 1.0), curls=(10, 16, 24),
                 spread=1.0, thumb=6),
    "toll": dict(wrist=(-0.26, -0.84, 0.98), fwd=(0.2, -0.95, 0.12), palm=(0.0, 0.1, 1.0), curls=(30, 38, 46),
                 spread=0.5, thumb=8),
    "wide": dict(wrist=(-0.56, -0.36, 1.4), fwd=(-0.35, -0.3, 0.88), palm=(0.25, -1.0, 0.1), curls=(4, 8, 12),
                 spread=1.3, thumb=4),
    "point": dict(wrist=(-0.3, -0.78, 1.14), fwd=(0.3, -0.9, 0.25), palm=(0.9, 0.2, -0.4), curls=(3, 84, 88),
                  thumb=48),
    "wave_off": dict(wrist=(-0.58, -0.52, 1.0), fwd=(-0.5, -0.8, -0.05), palm=(0.1, 0.1, -1.0), curls=(14, 22, 32),
                     spread=0.8, thumb=10),
}


def head(M, mh, pose, rnd):
    """The head, made about the middle of its skull and placed by `mh`: a flat wedge with a wide
    mouth. The upper jaw is one with the skull and the lower hangs from a hinge under the eyes, so
    the mouth opens along the whole muzzle; teeth stand in both, and the corners turn up. The eyes
    sit wide on the muzzle under lids that close from above; a barbel hangs from each lip; a fan of
    spines crosses the skull and a frill stands at each cheek, both raised and laid back by mood."""
    jaw, crest, frill = pose.get("jaw", 0.0), pose.get("crest", 0.2), pose.get("frill", 0.15)
    sway = pose.get("sway", 0.0)
    skin = Clay()
    skin.ball((0, 0.02, 0), 1.0, (0.24, 0.26, 0.19))
    skin.ball((0, -0.25, -0.03), 1.0, (0.195, 0.2, 0.115))
    skin.ball((0, -0.42, -0.055), 1.0, (0.152, 0.16, 0.085))
    skin.ball((0, -0.52, -0.065), 1.0, (0.1, 0.085, 0.06))
    for side in (-1, 1):
        skin.ball((side * 0.15, -0.19, 0.045), 0.074, segs=16)  # the eye's socket stands out of the muzzle
        skin.ball((side * 0.165, -0.165, 0.125 - 0.02 * pose.get("brow", 0.0)), 1.0, (0.1, 0.085, 0.032),
                  rot=(10, side * (14 - 20 * pose.get("brow", 0.0)), side * -24))
        skin.ball((side * 0.17, -0.03, -0.03), 1.0, (0.1, 0.15, 0.09))  # the cheek
        skin.ball((side * 0.04, -0.555, -0.035), 0.03, segs=10)  # the nostril's rim
    halve(skin, (0, 0, MOUTH_Z), mouth_up())
    skin.make("head", M["skin_head"], mh, voxel=0.009, smooth=4)
    # the lower jaw and the throat under it
    hinge = Vector((0, 0.03, -0.08))
    mj = mh @ Matrix.Translation(hinge) @ Matrix.Rotation(R(27 * jaw), 4, "X") @ Matrix.Translation(-hinge)
    low = Clay()
    low.ball((0, -0.24, -0.1), 1.0, (0.175, 0.2, 0.075))
    low.ball((0, -0.41, -0.105), 1.0, (0.135, 0.15, 0.06))
    low.ball((0, -0.5, -0.105), 1.0, (0.09, 0.085, 0.048))
    low.ball((0, -0.08, -0.13), 1.0, (0.185, 0.17, 0.1))
    halve(low, Vector((0, 0, MOUTH_Z)) - mouth_up() * 0.013, -mouth_up())
    low.make("jaw", M["skin_head"], mj, voxel=0.009, smooth=4)
    throat = Clay()  # the soft throat, which stretches as the jaw drops
    throat.ball((0, -0.05, -0.17 - 0.03 * jaw), 1.0, (0.16, 0.17, 0.1 + 0.04 * jaw))
    throat.make("throat", M["skin_head"], mh)
    # the mouth's roof and floor, the tongue, and the teeth
    for name, m4, scale, drop, mat in (("roof", mh, 0.87, 0.004, "mouth"), ("floor", mj, 0.84, 0.009, "mouth")):
        c = Clay()
        ys = [0.0, -0.1, -0.2, -0.3, -0.4, -0.47, -0.52, -0.55]
        rim = [(-jaw_wide(y) * scale, y) for y in ys] + [(jaw_wide(y) * scale, y) for y in reversed(ys)]
        c.loft([[mouth_at(x, y * 0.98, drop + k * 0.006) for x, y in rim] for k in (0, 1)])
        c.make(name, M[mat], m4)
    tongue = Clay()
    tongue.ball(mouth_at(0, -0.25, 0.012), 1.0, (0.085, 0.2, 0.022))
    tongue.ball(mouth_at(0, -0.4, 0.008), 1.0, (0.06, 0.08, 0.02))
    tongue.make("tongue", M["tongue"], mj)
    for m4, scale, down, name in ((mh, 0.8, 1.0, "teeth_upper"), (mj, 0.71, -1.0, "teeth_lower")):
        c = Clay()
        for k in range(9):
            y = -0.14 - 0.045 * k
            for side in (-1, 1):
                c.blob(mouth_at(side * jaw_wide(y) * scale, y, 0.0065 + down * 0.016), Vector((0.011, 0, 0)),
                       Vector((0, 0.012, 0)), mouth_up() * 0.021, segs=8)
        for x in (-0.03, 0.03):
            c.blob(mouth_at(x, -0.54 + (0.02 if down < 0 else 0.0), 0.0065 + down * 0.016), Vector((0.011, 0, 0)),
                   Vector((0, 0.011, 0)), mouth_up() * 0.021, segs=8)
        c.make(name, M["tooth"], m4)
    dark = Clay()
    for side in (-1, 1):
        dark.ball((side * 0.04, -0.578, -0.03), 1.0, (0.011, 0.012, 0.016), segs=8)  # the nostril
        # the corner of the mouth, turned up: this is a face that is always about to laugh
        pts = [mouth_at(side * 0.195, -0.1, 0.006), Vector((side * 0.224, -0.03, -0.05)),
               Vector((side * 0.236, 0.03, -0.012 + 0.012 * jaw))]
        place(B.tube(pts, 0.008, M["dark"]), mh)
    dark.make("nostrils", M["dark"], mh)
    lids, glints = Clay(), Clay()
    for side in (-1, 1):
        at, r = Vector((side * 0.16, -0.2, 0.052)), 0.064
        look = Vector((side * 0.42, -1.0, 0.06)).normalized()
        place(B.ball(at, r, M["eye"], segs=24), mh)
        k = Clay()
        k.coin(at + look * r * 0.79, look, r * 0.64, 0.004, 20)
        k.make("iris", M["iris"], mh)
        across = look.cross(Vector((0, 0, 1))).normalized()
        k = Clay()
        k.slab(at + look * r * 0.84, across * 0.0075, look * 0.003, Vector((0, 0, 0.034)))
        k.make("pupil", M["pupil"], mh)
        glints.ball(at + look * r * 0.9 + Vector((0, 0, 0.022)) + across * 0.018, 0.0075, segs=8)
        # the lids: the upper comes down as the eye narrows (and one eye alone, in a wink)
        shut = pose.get("lid", 0.28)
        if side < 0:
            shut = max(shut, pose.get("wink", 0.0))
        socket = Matrix.Translation(at) @ Matrix.Rotation(math.atan2(look.x, -look.y), 4, "Z")
        lids.patch(socket, (r + 0.007,) * 3, (-100, 100), (40 - 70 * shut, 89), 0.0, 12)
        lids.patch(socket, (r + 0.007,) * 3, (-100, 100), (-89, -32 + 6 * shut), 0.0, 12)
    lids.make("lids", M["skin_head"], mh, solid=0.009)
    glints.make("glints", M["glint"], mh)
    # the barbels at the lip
    beads = Clay()
    for side in (-1, 1):
        root = Vector((side * 0.115, -0.45, -0.068))
        pts = [root, root + Vector((side * 0.07, -0.03, -0.035)), root + Vector((side * 0.12, -0.02, -0.14)),
               root + Vector((side * 0.1 + 0.03 * sway, 0.0, -0.25 - 0.03 * jaw))]
        place(B.tube(pts, 0.0075, M["ray"]), mh)
        beads.ball(pts[-1], 0.016, segs=8)
    beads.make("barbel_beads", M["bead"], mh)
    # the crest: spines across the skull from cheek to cheek; raised they stand in a fan, laid back
    # they lie along the head
    web, rays = Clay(), Clay()
    roots, tips = [], []
    back = R(74 * (1 - crest) + 6)
    for j in range(9):
        a = R(-66 + j * 16.5)
        root = Vector((0.232 * math.sin(a), 0.05, 0.184 * math.cos(a)))
        up = Vector((math.sin(a * 1.2), 0, math.cos(a * 1.2)))
        d = (up * math.cos(back) + Vector((0, 1, 0)) * math.sin(back)).normalized()
        length = (0.18 + 0.17 * math.cos(a * 1.25)) * (0.8 + 0.2 * crest)
        roots.append(root)
        tips.append(root + d * length)
    fan(web, rays, roots, tips)
    # the frills: a fan at each cheek, folded back along the neck or flared
    for side in (-1, 1):
        roots, tips = [], []
        for j in range(5):
            root = Vector((side * 0.225, 0.06 + 0.012 * j, 0.02 - 0.035 * j))
            a = R(18 - 34 * j)  # up from level, the first spine highest
            flare = R(72 - 60 * frill)  # how far the fan is folded back
            d = Vector((side * math.cos(a) * math.cos(flare), math.cos(a) * math.sin(flare), math.sin(a)))
            roots.append(root)
            tips.append(root + d.normalized() * (0.2 + 0.035 * math.sin(j * 1.1) + 0.05 * frill))
        fan(web, rays, roots, tips, sub=3)
    web.make("fins", M["fin"], mh, solid=0.006)
    rays.make("spines", M["ray"], mh)


def winnings(M, mt, breath, rnd):
    """The strand of what the rider has won, across the chest from strap to strap: a cord with
    tokens, beads of ice and parts taken from ships hanging from it."""
    brass, copper, steel, ice, knots = Clay(), Clay(), Clay(), Clay(), Clay()
    top, sag, span, count = 1.1, 0.2, 58.0, 11
    place(B.tube([trunk_at(-span + 2 * span * i / 40, top - sag * math.sin(math.pi * i / 40) ** 0.8, 0.045, breath)
                  for i in range(41)], 0.009, M["cord"]), mt)
    for j in range(count):
        t = (j + 1) / (count + 1)
        theta = -span + 2 * span * t
        z = top - sag * math.sin(math.pi * t) ** 0.8
        at = trunk_at(theta, z, 0.05, breath)
        knots.ball(at, 0.014, segs=8)
        drop = rnd.uniform(0.04, 0.07)
        q = Matrix.Rotation(R(theta), 4, "Z") @ Matrix.Rotation(R(rnd.uniform(-14, 14)), 4, "Y")
        c = trunk_at(theta, z - drop - 0.025, 0.055, breath)
        out, across, down = (q.to_3x3() @ Vector(v) for v in ((0, -1, 0), (1, 0, 0), (0, 0, 1)))
        kind = ("coin", "ice", "coil", "coin", "ice", "gear", "bar", "ice", "coin", "ring", "ice")[j]
        if kind == "coin":
            brass.coin(c, out, rnd.uniform(0.028, 0.038), 0.009, rnd.choice((6, 16)))
        elif kind == "ice":
            ice.blob(c, across * 0.02, out * 0.02, down * 0.036, segs=6)
        elif kind == "gear":
            steel.coin(c, out, 0.04, 0.012, 8)
            brass.coin(c + out * 0.008, out, 0.014, 0.012, 12)
        elif kind == "bar":
            steel.slab(c - down * 0.01, across * 0.013, out * 0.006, down * 0.045)
        elif kind == "coil":
            for i in range(4):
                place(B.torus(c + down * (0.03 - 0.02 * i), 0.024, 0.008, M["copper"],
                              rot=(q @ Matrix.Rotation(R(8), 4, "X")).to_euler()), mt)
        else:
            place(B.torus(c, 0.026, 0.008, M["copper"], rot=(q @ Matrix.Rotation(R(90), 4, "X")).to_euler()), mt)
        knots.limb(at, c + down * 0.02, 0.0045, 0.0045, segs=6)
    for name, clay in (("brass", brass), ("copper", copper), ("steel", steel)):
        clay.make("won_" + name, M[name], mt, bevel=0.002, flat=True)
    ice.make("won_ice", M["ice"], mt, flat=True)
    knots.make("won_knots", M["cord"], mt)


def trunk(M, mt, pose, rnd):
    """The trunk and what is worn on it: skin, the belly's plates, the harness and its ring, the
    sash, the cape and its collar, the strand of winnings and the fronds that grow from the
    shoulders. Returns the shoulders' places in the trunk's own space."""
    breath, sway = pose.get("breath", 0.0), pose.get("sway", 0.0)
    skin = Clay()
    zs = [0.15 + i * 0.03 for i in range(40)]
    skin.loft([[trunk_at(a, z, 0.0, breath) for a in range(0, 360, 10)] for z in zs])
    rise = 0.015 * breath
    shoulders = {side: Vector((side * SHOULDER[0], SHOULDER[1], SHOULDER[2] + rise)) for side in (-1, 1)}
    for side in (-1, 1):
        skin.ball(shoulders[side], 0.125)
        skin.ball((side * 0.2, 0.04, 1.2 + rise), 0.13, (1.3, 1, 0.8))
    skin.make("trunk", M["skin"], mt, voxel=0.014, smooth=6)
    # the belly's plates, each lapping the one below
    plates = Clay()
    for k in range(7):
        z0 = 0.46 + 0.094 * k
        wide = 30.0 + 7.0 * math.sin(math.pi * k / 6)
        plates.sheet([[trunk_at(-wide + 2 * wide * j / 14, z0 + 0.106 * i / 4, 0.006 + 0.012 * (1 - i / 4), breath)
                       for j in range(15)] for i in range(5)])
    plates.make("belly", M["belly"], mt, solid=0.012)
    # the cape: patched sailcloth down the back from the shoulders, flaring to a ragged hem
    cape, patch, trim = Clay(), Clay(), Clay()
    grid = []
    for i in range(30):
        t = i / 29
        row = []
        for j in range(49):
            theta = 97.0 + 166.0 * j / 48
            low = 0.42 + 0.05 * math.sin(theta * 0.13) + 0.03 * math.sin(theta * 0.31)
            z = low + (1.25 - low) * t
            fold = 0.035 * (1 - t) * math.sin(R(theta * 7.0)) + 0.02 * sway * (1 - t) * math.sin(R(theta * 2.0))
            shoulder = 0.19 * math.exp(-((abs(theta - 180) - 86) / 26) ** 2) * math.exp(-((z - 1.15) / 0.13) ** 2)
            row.append(trunk_at(theta, z, 0.03 + 0.33 * (1 - t) ** 1.25 + fold + shoulder, breath))
        grid.append(row)
    cape.sheet(grid)
    cape.make("cape", M["sail"], mt, solid=0.014)
    trim.sheet([[p + Vector((0, 0, 0.0)) + (p - Vector((0, 0.02, p.z))).normalized() * 0.008 for p in row]
                for row in grid[2:5]])
    trim.make("cape_trim", M["trim"], mt, solid=0.006)
    for j0, i0 in ((4, 9), (37, 13), (41, 5), (9, 17)):
        patch.sheet([[grid[i0 + i][j0 + j] + (grid[i0 + i][j0 + j] - Vector((0, 0.02, grid[i0 + i][j0 + j].z))).normalized()
                      * 0.01 for j in range(5)] for i in range(6)])
    patch.make("cape_patch", M["sail_patch"], mt, solid=0.006)
    place(B.tube([trunk_at(a, 1.27, 0.035, breath) for a in range(0, 360, 12)], 0.036, M["sail"], cyclic=True), mt)
    # the harness: two straps crossed on the chest through a ring, and the sash at the waist
    straps = Clay()
    for side in (-1, 1):
        rows = []
        for i in range(25):
            t = i / 24
            theta, z = side * (-62 + 122 * t), 1.25 - 0.57 * t
            rows.append([trunk_at(theta, z + dz, 0.026, breath) for dz in (-0.03, 0.03)])
        straps.sheet(rows)
    straps.make("harness", M["strap"], mt, solid=0.014)
    mid = trunk_at(0, 0.965, 0.05, breath)
    place(B.torus(mid, 0.06, 0.016, M["brass"], rot=(R(90), 0, 0)), mt)
    studs = Clay()
    for side in (-1, 1):
        for t in (0.12, 0.26, 0.74, 0.88):
            studs.ball(trunk_at(side * (-62 + 122 * t), 1.25 - 0.57 * t, 0.044, breath), 0.013, segs=8)
    studs.make("studs", M["brass"], mt)
    sash = Clay()
    sash.sheet([[trunk_at(a, 0.62 + 0.19 * i / 4 + 0.012 * math.sin(R(a * 3)), 0.03 + 0.012 * math.sin(i * 1.6), breath)
                 for a in range(0, 361, 8)] for i in range(5)])
    for k in range(2):  # the sash's ends hang from its knot, at the viewer's left
        sash.sheet([[trunk_at(-58 + 5 * k + 5 * j, 0.66 - 0.075 * i, 0.06 + 0.012 * k, breath) for j in range(3)]
                    for i in range(7)])
    sash.ball(trunk_at(-54, 0.72, 0.07, breath), 0.05, segs=12)
    sash.make("sash", M["sash"], mt, solid=0.012)
    winnings(M, mt, breath, rnd)
    # fronds from the shoulders, down over the cape
    leaf, leaf2, beads = Clay(), Clay(), Clay()
    for side in (-1, 1):
        for k in range(4):
            root = Vector((side * (0.2 + 0.07 * k), 0.1 + 0.02 * k, 1.25 - 0.035 * k + rise))
            frond(leaf if k % 2 else leaf2, beads, root, (side, 0.5 - 0.1 * k, 0), 0.5 + 0.1 * ((k * 3) % 4), 0.045,
                  1.3 * k + side, sway, rnd)
    leaf.make("fronds", M["leaf"], mt, solid=0.01)
    leaf2.make("fronds_dark", M["leaf_dark"], mt, solid=0.01)
    beads.make("frond_beads", M["bead"], mt)
    return shoulders


def neck(M, mt, mn, pose, rnd):
    """The neck, in a curve from the shoulders up and back and forward again to the skull, with a
    row of lights down each side and the mane's fronds from the skull and the nape."""
    sway = pose.get("sway", 0.0)
    p0, p2 = Vector((0, 0.02, 1.27)), mn @ Vector((0, 0.1, -0.06))
    p1 = Vector((p0.x * 0.5 + p2.x * 0.5, 0.24 + 0.25 * (p2.y + 0.3), (p0.z + p2.z) / 2))
    skin, spots = Clay(), Clay()
    line = []
    for i in range(15):
        t = i / 14
        c = p0 * (1 - t) ** 2 + p1 * (2 * t * (1 - t)) + p2 * t ** 2
        r = 0.152 - 0.05 * t
        skin.ball(c, r, segs=18)
        line.append((c, r))
        if 2 <= i <= 11 and i % 2 == 0:
            for side in (-1, 1):
                spots.ball(c + Vector((side * 0.8, -0.58, 0)).normalized() * (r - 0.004), 0.015, segs=8)
    skin.make("neck", M["skin"], mt, voxel=0.012, smooth=5)
    spots.make("neck_spots", M["spot"], mt)
    leaf, leaf2, beads = Clay(), Clay(), Clay()
    q = mn.to_3x3()
    for side in (-1, 1):
        for k in range(3):  # from the back of the skull, behind the frills
            root = mn @ Vector((side * (0.1 + 0.055 * k), 0.2 - 0.03 * k, -0.02 - 0.03 * k))
            frond(leaf if k % 2 else leaf2, beads, root, q @ Vector((side, 0.7 - 0.25 * k, 0)), 0.5 + 0.13 * k, 0.05,
                  0.9 * k + 2 * side, sway, rnd)
        for k in (4, 8):  # from the nape
            c, r = line[k]
            frond(leaf2 if k == 4 else leaf, beads, c + Vector((side * r * 0.75, r * 0.6, 0)), (side, 0.6, 0),
                  0.42 + 0.02 * k, 0.042, 0.5 * k + side, sway, rnd)
    leaf.make("mane", M["leaf"], mt, solid=0.01)
    leaf2.make("mane_dark", M["leaf_dark"], mt, solid=0.01)
    beads.make("mane_beads", M["bead"], mt)


def rider(frame):
    """Builds the speaker in the pose of its frame."""
    pose = FRAMES[frame][1]
    rnd = random.Random(53)
    M = figure_mats()
    root = Matrix.Translation((0, FIGURE_Y, 0)) @ Matrix.Rotation(R(BODY_TURN), 4, "Z") @ Matrix.Scale(SIZE, 4)
    back = root.inverted()  # from the hall's space to the body's
    pivot = Vector((0, 0.05, 0.6))
    lean = Matrix.Translation(pivot) @ Matrix.Rotation(R(pose.get("lean", 0.0)), 4, "X") @ Matrix.Translation(-pivot)
    mt = root @ lean
    shoulders = trunk(M, mt, pose, rnd)
    yaw = pose.get("yaw", 0.0)
    mn = Matrix.Translation((HEAD[0] + 0.003 * yaw, HEAD[1] - pose.get("reach", 0.0), HEAD[2] + pose.get("rise", 0.0))) \
        @ Matrix.Rotation(R(yaw - BODY_TURN), 4, "Z") @ Matrix.Rotation(R(pose.get("pitch", 0.0) + 5.0), 4, "X") \
        @ Matrix.Rotation(R(pose.get("roll", 0.0)), 4, "Y")
    neck(M, mt, mn, pose, rnd)
    head(M, mt @ mn @ Matrix.Diagonal((1.0, 1.25, 1.09, 1.0)), pose, rnd)
    # the crook, standing on the floor at the viewer's right, and the hand that holds it
    base, top = Vector((1.0, FIGURE_Y - 0.32, 0.0)), Vector((0.95, FIGURE_Y - 0.26, 2.22))
    hook = crook(base, top, M["staff"], M["horn"], M["brass"], 1.0, M["lamp"], M["cord"])
    axis = (back.to_3x3() @ (top - base)).normalized()
    for k, t in enumerate((0.72, 0.76, 0.8)):  # a rider's ribbons, tied under the hook
        at = base + (top - base) * t
        B.poly([at, at + Vector((0.035, 0, -0.01)), at + Vector((0.06 + 0.02 * k, -0.02, -0.2 - 0.05 * k)),
                at + Vector((0.01 + 0.02 * k, -0.02, -0.22 - 0.05 * k))], [(0, 1, 2, 3)], M["sash"] if k % 2 else M["trim"],
               solid=0.004)
    skin, web, rays, spots = Clay(), Clay(), Clay(), Clay()
    grip = back @ (base + (top - base) * 0.6)
    palm = back.to_3x3() @ Vector((1.0, 0.25, 0.0))
    palm = (palm - axis * palm.dot(axis)).normalized()
    fwd = palm.cross(axis)
    wrist = grip - palm * 0.062 - fwd * 0.16
    el, wr = arm(skin, web, rays, spots, lean @ shoulders[1], wrist, (1.0, 0.7, -0.6))
    hand(skin, web, wr, fwd, palm, (78, 82, 86), 1, thumb=46)
    along = (wr - el).normalized()
    for k in range(2):
        place(ring(wr - along * (0.05 + 0.035 * k), along, 0.064 + 0.005 * k, 0.012, M["brass"] if k else M["copper"]),
              root)
    # the free hand, with its bracelets of cord and ice
    h = HANDS[pose.get("hand", "rest")]
    target = back @ Vector(h["at"]) if "at" in h else Vector(h["wrist"])
    el, wr = arm(skin, web, rays, spots, lean @ shoulders[-1], target, (-1.0, 0.6, -0.6))
    hand(skin, web, wr, h["fwd"], h["palm"], h["curls"], 1, h.get("spread", 0.0), h.get("thumb", 40.0))
    along = (wr - el).normalized()
    for k in range(3):
        place(ring(wr - along * (0.045 + 0.028 * k), along, 0.064 + 0.005 * k, 0.01,
                   (M["cord"], M["ice"], M["brass"])[k]), root)
    skin.make("arms", M["skin_arm"], root, voxel=0.008, smooth=4)
    web.make("webs", M["fin"], root, solid=0.005)
    rays.make("arm_spines", M["ray"], root)
    spots.make("arm_spots", M["spot"], root)
    # the knucklebones: in the air over the open hand when they are thrown
    if pose.get("dice") is not None:
        bones = Clay()
        f = Vector(h["fwd"]).normalized()
        for k, (dx, dz, turn) in enumerate(((-0.07, 0.0, (0.5, 0.2, 0.3)), (0.03, 0.12, (1.2, 0.7, 0.1)),
                                            (0.1, -0.05, (0.2, 1.4, 0.9)))):
            bone(bones, wr + f * 0.17 + Vector((dx, -0.03 * k, pose["dice"] + dz)), turn)
        bones.make("bones", M["bone"], root)
    return hook


# ---------------------------------------------------------------------------------------------
# The tent


def on_rib(a, y, off=0.0):
    """A place on the tent's skin: `a` degrees round a rib from the viewer's right, at y along the
    tent, `off` inside the cloth."""
    return Vector(((RAD - off) * math.cos(R(a)), y, (RAD - off) * math.sin(R(a))))


def lantern(at, top, M, k, power=150.0, r=0.2):
    """A herders' lantern on its cord: a lit paper bulb in three hoops under a cap, with a tassel."""
    x, y, z = at
    o = B.ball(at, r, M["lantern"], scale=(1, 1, 1.35))
    B.shimmer(o, "warm", 2, 2.0 + 0.3 * k)
    for dz in (-0.6, 0.0, 0.6):
        B.torus((x, y, z + dz * r * 1.35), r * math.sqrt(1 - 0.36 * abs(dz) / 0.6) * 1.02, 0.014, M["dark"])
    B.cyl((x, y, z + r * 1.4), r * 0.6, r * 0.5, M["dark"], verts=12, r2=r * 0.15)
    B.cyl((x, y, z - r * 1.42), r * 0.35, r * 0.2, M["dark"], verts=12)
    B.cyl((x, y, z - r * 1.9), 0.02, r * 0.8, M["tassel"], verts=6, r2=0.035)
    B.cyl((x, y, (z + r * 1.6 + top) / 2), 0.008, top - z - r * 1.6, M["dark"], verts=6)
    B.lamp((x, y, z - 0.05), power, pal("glow", 20), radius=r * 1.2)


def ice_net(at, top, M, rnd, r=0.5):
    """Free ice in a net, hung from the frame: the herd's small change."""
    x, y, z = at
    for i in range(11):
        a, b = rnd.uniform(0, 6.28), rnd.uniform(-1.0, 1.0)
        d = Vector((math.cos(a) * math.cos(b), math.sin(a) * math.cos(b), math.sin(b) * 0.9)) * (r * rnd.uniform(0.2, 0.62))
        o = B.ball(Vector(at) + d, r * rnd.uniform(0.3, 0.46), M["ice"], scale=(1, rnd.uniform(0.7, 1.0), rnd.uniform(0.7, 1.1)),
                   rot=(a, b, 0), segs=7)
        for p in o.data.polygons:
            p.use_smooth = False
        B.shimmer(o, "cool", 2, 1.4, 0.8)
    for k in range(8):
        a = k * math.pi / 4
        pts = [(x, y, z + r * 1.5)]
        for j in range(1, 8):
            b = math.pi * (j / 8) * 1.0
            pts.append((x + math.cos(a) * r * 1.04 * math.sin(b), y + math.sin(a) * r * 1.04 * math.sin(b),
                        z + r * 1.04 * math.cos(b)))
        pts.append((x, y, z - r * 1.12))
        B.tube(pts, 0.012, M["rope"])
    for dz in (-0.5, 0.1, 0.62):
        B.torus((x, y, z + dz * r), r * 1.04 * math.sqrt(1 - dz * dz), 0.011, M["rope"])
    B.cyl((x, y, (z + r * 1.5 + top) / 2), 0.016, top - z - r * 1.5, M["rope"], verts=6)
    B.lamp((x, y, z), 60, pal("ice", 11), radius=r)


def crate(at, size, turn, M, rnd, load=None):
    """A crate of what the riders have taken in toll, banded and roped, with a drive part on it."""
    x, y, z = at
    w, d, h = size
    rot = (0, 0, R(turn))
    B.box((x, y, z + h / 2), (w, d, h), M["crate"], 0.02, rot=rot)
    for dz in (0.12, h - 0.12):
        B.box((x, y, z + dz), (w + 0.04, d + 0.04, 0.07), M["iron"], 0.008, rot=rot)
    q = Matrix.Rotation(R(turn), 3, "Z")
    for sx in (-1, 1):
        for sy in (-1, 1):
            p = Vector((x, y, z + h / 2)) + q @ Vector((sx * (w / 2 + 0.012), sy * (d / 2 + 0.012), 0))
            B.box(p, (0.07, 0.07, h), M["iron"], 0.008, rot=rot)
    top = z + h
    if load == "coil":  # a spin coil: a stack of copper turns on a core
        B.cyl((x, y, top + 0.2), 0.11, 0.4, M["steel"], verts=16)
        for i in range(6):
            B.torus((x, y, top + 0.06 + i * 0.055), 0.19, 0.03, M["copper"])
    elif load == "bell":  # a thrust bell, on its side
        p = Vector((x, y, top + 0.23))
        B.cyl(p, 0.24, 0.5, M["steel"], rot=(0, R(90), R(turn + 30)), verts=24, r2=0.11)
        B.torus(p + q @ Vector((-0.2, -0.12, 0)), 0.235, 0.022, M["iron"], rot=(0, R(90), R(turn + 30)))
    elif load == "plate":  # a screen's housing, leant on the crate
        B.box((x, y - d / 2 - 0.12, z + 0.45), (0.7, 0.06, 0.9), M["steel"], 0.02, rot=(R(-14), 0, R(turn)))
        B.box((x, y - d / 2 - 0.16, z + 0.5), (0.5, 0.02, 0.6), M["glass"], 0.01, rot=(R(-14), 0, R(turn)))
    elif load == "jars":
        for i in range(3):
            p = Vector((x, y, top)) + q @ Vector((-0.22 + 0.22 * i, 0.03 * (i % 2), 0))
            B.ball(p + Vector((0, 0, 0.14)), 0.1, M["jar"], scale=(1, 1, 1.3), segs=16)
            B.cyl(p + Vector((0, 0, 0.29)), 0.045, 0.08, M["jar"], verts=12)
            B.cyl(p + Vector((0, 0, 0.34)), 0.055, 0.03, M["cork"], verts=12)


def cushion(at, r, turn, m, M):
    """A floor cushion: a flattened round with a button and a cord about its edge."""
    x, y, z = at
    B.ball((x, y, z + r * 0.36), r, m, scale=(1, 0.86, 0.36), rot=(0, 0, R(turn)), segs=24)
    B.ball((x, y, z + r * 0.7), r * 0.09, M["brass"], scale=(1, 1, 0.5), segs=10)
    B.torus((x, y, z + r * 0.36), r * 0.93, 0.022, M["rope"], rot=(0, 0, R(turn)))


def frame_and_cloth(M, rnd):
    """The tent itself: half hoops of comet-bone, purlins lashed along them, cloth panels sagging
    between (some rolled back, so the dust shows), and the door's two flaps tied open at the end."""
    for k, y in enumerate(RIBS):
        B.torus((0, y, 0), RAD, 0.12, M["rib"], rot=(R(90), 0, 0))
    lash = Clay()
    for a in SPANS[1:-1]:
        rod(on_rib(a, RIBS[0] - 0.3, 0.1), on_rib(a, RIBS[-1] + 0.3, 0.1), 0.06, M["rib"], 10)
        for y in RIBS:
            lash.ball(on_rib(a, y, 0.08), 0.15, (1, 0.7, 1), segs=10)
    lash.make("lashings", M["rope"])
    cloths = {"a": Clay(), "b": Clay(), "c": Clay(), "w": Clay()}
    opened = {(5, 4), (4, 3), (3, 4), (2, 1), (4, 1), (1, 4), (5, 2), (3, 2)}
    kinds = "abacbwabcabwbacab"
    for k in range(len(RIBS) - 1):
        for j in range(len(SPANS) - 1):
            a0, a1 = SPANS[j] + 0.6, SPANS[j + 1] - 0.6
            y0, y1 = RIBS[k], RIBS[k + 1]
            if (k, j) in opened:
                # rolled back to the purlin above it and tied
                top = a1 if j < 3 else a0
                rod(on_rib(top, y0 + 0.2, 0.22), on_rib(top, y1 - 0.2, 0.22), 0.17, M["cloth_b"], 10)
                for t in (0.25, 0.75):
                    B.torus(on_rib(top, y0 + (y1 - y0) * t, 0.22), 0.18, 0.02, M["rope"], rot=(R(90), 0, 0))
                continue
            sag = 0.16 + 0.1 * rnd.random()
            grid = []
            for i in range(9):
                v = i / 8
                grid.append([on_rib(a0 + (a1 - a0) * u / 8, y0 + (y1 - y0) * v,
                                    -0.07 + sag * math.sin(math.pi * u / 8) * math.sin(math.pi * v)) for u in range(9)])
            kind = kinds[(k * 5 + j * 3) % len(kinds)]
            cloths[kind].sheet(grid)
            if (k + j) % 3 == 0:  # a patch sewn on
                u0, v0 = rnd.randint(1, 4), rnd.randint(1, 4)
                inner = Vector((0, 0, 0))
                cloths["c" if kind != "c" else "w"].sheet(
                    [[grid[v0 + i][u0 + u] + (inner - Vector((grid[v0 + i][u0 + u].x, 0, grid[v0 + i][u0 + u].z))).normalized()
                      * 0.03 for u in range(4)] for i in range(4)])
    for kind, clay in cloths.items():
        clay.make("cloth_" + kind, M["cloth_" + kind], solid=0.03)
    # the door's flaps at the far end, tied back to the frame
    flaps = Clay()
    y = RIBS[-1] + 0.12
    for side, reach, slope in ((-1, 5.7, 0.3), (1, 5.5, 0.26)):
        grid = []
        for i in range(27):
            z = 0.2 * i
            outer, inner = math.sqrt(max(0.0, RAD * RAD - z * z)), reach - slope * z
            if inner > outer:
                break
            grid.append([Vector((side * (inner + (outer - inner) * u / 10), y + 0.1 * math.sin(u * 1.3 + z * 0.8) * (1 - u / 10),
                                 z)) for u in range(11)])
        flaps.sheet(grid)
        B.torus((side * (reach - slope * 2.2 + 0.1), y, 2.2), 0.2, 0.03, M["rope"], rot=(0, R(90), 0))
    flaps.make("flaps", M["cloth_w"], solid=0.03)


def floor(M, rnd):
    """The deck the tent stands on, its rugs, and the rail beyond the door."""
    B.box((0, 6, -0.1), (16, 32, 0.2), M["deck"])
    for i in range(-9, 10):
        B.box((i * 0.8 + 0.1, 6, 0.003), (0.03, 32, 0.01), M["black"])
    # the runner down the middle, and rugs laid over each other at the sides
    B.box((0, 3.5, 0.012), (4.6, 19, 0.02), M["rug"])
    for sx in (-1, 1):
        B.box((sx * 2.05, 3.5, 0.02), (0.14, 19, 0.02), M["rug_pale"])
        B.box((sx * 1.8, 3.5, 0.02), (0.05, 19, 0.02), M["rug_dark"])
    for i in range(9):
        y = -5.0 + i * 2.2
        B.box((0, y, 0.02), (3.3, 0.1, 0.02), M["rug_pale"])
        for sx in (-1, 0, 1):
            B.box((sx * 1.0, y + 1.1, 0.02), (0.42, 0.42, 0.02), M["rug_dark"] if (i + sx) % 2 else M["rug_pale"],
                  rot=(0, 0, R(45)))
    for (x, y), (w, d), turn, m in (((-3.9, -1.6), (2.8, 3.6), 11, "rug_b"), ((3.9, 0.6), (2.6, 3.8), -7, "rug_c"),
                                    ((-4.2, 4.2), (2.6, 4.4), -5, "rug_c"), ((4.1, 6.2), (3.0, 3.6), 9, "rug_b"),
                                    ((3.4, -3.4), (2.2, 2.6), 16, "rug_b")):
        B.box((x, y, 0.03), (w, d, 0.03), M[m], rot=(0, 0, R(turn)))
        B.box((x, y, 0.036), (w - 0.4, d - 0.4, 0.03), M["rug_dark"], rot=(0, 0, R(turn)))
        B.box((x, y, 0.042), (w - 0.6, d - 0.6, 0.03), M[m], rot=(0, 0, R(turn)))
        B.box((x, y, 0.048), (0.7, 0.7, 0.03), M["rug_pale"], rot=(0, 0, R(turn + 45)))
    # the rail at the deck's edge, beyond the door
    for i in range(-6, 7):
        B.cyl((i * 1.3, 19.5, 0.6), 0.06, 1.2, M["rib"], verts=8)
    for z in (0.7, 1.15):
        B.tube([(-8, 19.5, z), (-4, 19.5, z - 0.06), (0, 19.5, z), (4, 19.5, z - 0.06), (8, 19.5, z)], 0.03, M["rope"])


def poles(M, rnd):
    """Two rows of masts under the frame, each with a lantern on an arm; a guy rope and a peg to
    each; and the things that hang from them: coiled wake lines, strings of pennants."""
    for k, y in enumerate((-1.0, 5.0, 11.0)):
        for side in (-1, 1):
            x = side * 3.7
            tall = math.sqrt(RAD * RAD - x * x) - 0.1
            B.cyl((x, y, tall / 2), 0.09, tall, M["pole"], verts=12, r2=0.07)
            B.cyl((x, y, 0.1), 0.16, 0.2, M["iron"], verts=12)
            for z in (1.1, 2.2, 3.4):
                B.torus((x, y, z), 0.095, 0.022, M["rope"])
            # the arm and its lantern, on the side towards the middle of the tent
            rod((x, y, 3.3), (x - side * 0.75, y, 3.42), 0.035, M["pole"], 8)
            rod((x, y, 2.9), (x - side * 0.5, y, 3.38), 0.02, M["iron"], 6)
            lantern((x - side * 0.7, y, 2.72), 3.42, M, k + (side > 0), 170.0)
            # a guy to a peg by the wall
            rod((x, y, tall - 0.5), (x + side * 1.7, y + 0.9, 0.05), 0.016, M["rope"], 6)
            B.cyl((x + side * 1.7, y + 0.9, 0.12), 0.04, 0.3, M["iron"], rot=(R(20), 0, 0), verts=8)
        if k:
            # a string of pennants from mast to mast: each a wager somebody lost
            z0 = math.sqrt(RAD * RAD - 3.7 * 3.7) - 0.7
            pts = [Vector((-3.7 + 7.4 * i / 24, y - 0.1, z0 - 0.75 * math.sin(math.pi * i / 24))) for i in range(25)]
            B.tube(pts, 0.012, M["rope"])
            for i in range(1, 24):
                p = pts[i]
                B.poly([p + Vector((-0.11, 0, 0)), p + Vector((0.11, 0, 0)), p + Vector((0.02 * math.sin(i), 0, -0.34))],
                       [(0, 1, 2)], M[("cloth_w", "rug_pale", "cloth_c", "rug_c")[i % 4]], solid=0.008)
    # wake lines, coiled and hung on the near masts
    for x, y, side in ((3.7, -1.0, -1), (-3.7, 5.0, 1), (3.7, 5.0, -1)):
        B.box((x + side * 0.12, y - 0.02, 1.95), (0.2, 0.05, 0.05), M["iron"], 0.01)
        for i in range(7):
            o = B.torus((x + side * (0.14 + 0.012 * (i % 3)), y - 0.07 - 0.028 * i, 1.6 - 0.01 * i), 0.34 - 0.006 * i, 0.03,
                        M["line"], rot=(R(90), 0, R(4 * (i % 3 - 1))))
        B.torus((x + side * 0.14, y - 0.16, 1.93), 0.06, 0.03, M["line"], rot=(0, R(90), 0))


def dressing(M, rnd):
    """What stands and hangs about the tent: a rack of crooks, crates of taken parts, cushions,
    nets of ice, bead curtains, jars and a basin."""
    # the rack of crooks, at the viewer's left
    rx, ry = -4.5, 3.6
    for dx in (-1.0, 1.0):
        B.cyl((rx + dx, ry, 1.2), 0.06, 2.4, M["pole"], verts=8)
    for z in (0.9, 2.2):
        B.box((rx, ry, z), (2.2, 0.08, 0.1), M["pole"], 0.01)
    for i in range(4):
        x = rx - 0.72 + i * 0.48
        crook((x, ry - 0.55, 0.0), (x + 0.03, ry - 0.08, 2.75 + 0.12 * (i % 2)), M["staff"], M["horn"], M["brass"],
              1.0 if i % 2 else -1.0)
    # crates of what has been taken in toll, at the viewer's left near the eye
    crate((-3.2, 0.2, 0.0), (1.0, 0.9, 0.8), 14, M, rnd, "coil")
    crate((-4.25, 0.9, 0.0), (1.1, 1.0, 0.9), -6, M, rnd)
    crate((-4.2, 0.9, 0.9), (0.85, 0.8, 0.7), 20, M, rnd, "bell")
    crate((-2.95, 1.7, 0.0), (0.9, 0.8, 0.6), -18, M, rnd, "plate")
    crate((3.1, 2.6, 0.0), (1.2, 0.9, 0.7), 8, M, rnd, "jars")
    crate((4.5, 2.3, 0.0), (0.9, 0.9, 1.0), -12, M, rnd, "coil")
    # cushions, in heaps where the riders sit to play
    for (x, y, z), r, turn, m in (((-2.5, -2.3, 0.03), 0.55, 20, "cush_a"), ((-3.3, -2.9, 0.03), 0.5, -30, "cush_b"),
                                  ((-2.9, -2.55, 0.34), 0.45, 60, "cush_c"), ((2.6, -2.2, 0.03), 0.55, -15, "cush_b"),
                                  ((3.3, -1.5, 0.03), 0.5, 40, "cush_a"), ((2.2, 4.6, 0.03), 0.5, 10, "cush_c"),
                                  ((-2.0, 6.5, 0.03), 0.55, 0, "cush_a"), ((0.0, FIGURE_Y + 0.15, 0.03), 0.6, 0, "cush_c")):
        cushion((x, y, z), r, turn, M[m], M)
    # nets of ice hung from the frame
    ice_net((-4.3, 8.2, 3.2), math.sqrt(RAD * RAD - 4.3 * 4.3), M, rnd, 0.5)
    ice_net((4.6, 0.2, 2.9), math.sqrt(RAD * RAD - 4.6 * 4.6), M, rnd, 0.42)
    ice_net((2.9, 9.0, 3.9), math.sqrt(RAD * RAD - 2.9 * 2.9), M, rnd, 0.5)
    # bead curtains along the walls
    beads = {"bead_ice": Clay(), "brass": Clay(), "bead_red": Clay()}
    for x, y0, n in ((5.15, 1.4, 11), (-5.2, 6.8, 12), (-5.25, -1.6, 8)):
        rod((x, y0 - 0.2, 3.3), (x, y0 + 0.24 * n, 3.3), 0.03, M["pole"], 8)
        for i in range(n):
            y = y0 + 0.24 * i
            low = 0.5 + 0.5 * abs(math.sin(i * 0.9))
            B.cyl((x, y, (3.3 + low) / 2), 0.005, 3.3 - low, M["rope"], verts=5)
            z, j = 3.2, 0
            while z > low:
                beads[("bead_ice", "brass", "bead_ice", "bead_red")[(i + j) % 4]].ball((x, y, z), 0.042, segs=8)
                z -= 0.15 + 0.03 * ((i + j) % 3)
                j += 1
    for name, clay in beads.items():
        clay.make(name, M[name])
    # a basin of melt on a stand, at the viewer's right
    B.cyl((2.5, 0.2, 0.3), 0.06, 0.6, M["iron"], verts=8)
    B.cyl((2.5, 0.2, 0.03), 0.28, 0.06, M["iron"], verts=16)
    B.cyl((2.5, 0.2, 0.68), 0.25, 0.2, M["copper"], verts=24, r2=0.46)
    B.cyl((2.5, 0.2, 0.775), 0.44, 0.01, M["water"], verts=24)
    # big lanterns from the ridge
    lantern((2.7, 4.0, 4.0), math.sqrt(RAD * RAD - 2.7 * 2.7), M, 5, 260.0, 0.3)
    lantern((-2.9, 1.5, 3.7), math.sqrt(RAD * RAD - 2.9 * 2.9), M, 7, 260.0, 0.3)
    lantern((2.2, 10.0, 4.6), math.sqrt(RAD * RAD - 2.2 * 2.2), M, 3, 220.0, 0.26)


def drum(M, rnd):
    """The gaming drum the rider sits behind: a laced drum with a skin for a table, and on it the
    cup, the knucklebones, stacks of tokens, a shard of ice and a taken part: the stakes."""
    y, top = DRUM_Y, DRUM_TOP
    B.cyl((0, y, top / 2), DRUM_R, top, M["drum"], verts=48)
    B.cyl((0, y, top - 0.004), DRUM_R - 0.02, 0.02, M["drumskin"], verts=48)
    for z in (0.08, top - 0.06):
        B.torus((0, y, z), DRUM_R + 0.005, 0.035, M["pole"])
    for i in range(16):  # the lacing
        a0, a1 = i * math.pi / 8, (i + 0.5) * math.pi / 8
        for b0, b1, z0, z1 in ((a0, a1, top - 0.08, 0.1), (a1, a0 + math.pi / 8, 0.1, top - 0.08)):
            rod((math.cos(b0) * (DRUM_R + 0.012), y + math.sin(b0) * (DRUM_R + 0.012), z0),
                (math.cos(b1) * (DRUM_R + 0.012), y + math.sin(b1) * (DRUM_R + 0.012), z1), 0.012, M["rope"], 6)
    B.torus((0, y, top * 0.52), DRUM_R + 0.012, 0.016, M["rug_pale"])
    # the cup, on its side with the bones spilt from it
    B.cyl((-0.26, y - 0.3, top + 0.075), 0.075, 0.17, M["cup"], rot=(R(90), 0, R(64)), verts=20, r2=0.055)
    B.torus((-0.335, y - 0.336, top + 0.075), 0.075, 0.012, M["brass"], rot=(R(90), 0, R(64)))
    bones = Clay()
    for at, turn in (((-0.06, y - 0.36, top + 0.03), (0.0, 0.0, 0.6)), ((0.02, y - 0.22, top + 0.03), (0.0, 0.0, 2.0)),
                     ((-0.13, y - 0.16, top + 0.036), (1.57, 0.0, 1.0)), ((-0.12, y - 0.48, top + 0.03), (0.0, 0.0, 2.9))):
        bone(bones, at, turn, 0.036)
    bones.make("bones", M["bone"])
    coins = Clay()
    for x, dy, n in ((0.36, 0.12, 5), (0.46, 0.0, 3), (0.31, -0.02, 2), (0.12, -0.08, 4)):
        for i in range(n):
            coins.coin(Vector((x + 0.006 * math.sin(i * 2.1), y + dy + 0.006 * math.cos(i * 1.7), top + 0.012 + 0.02 * i)),
                       (0, 0, 1), 0.05, 0.016, 8 if x > 0.45 else 16)
    coins.coin(Vector((0.22, y - 0.14, top + 0.012)), (0, 0, 1), 0.05, 0.016, 16)
    coins.make("tokens", M["brass"], bevel=0.003, flat=True)
    # one ice, one part
    o = B.poly([(0.2, y - 0.3, top), (0.38, y - 0.38, top), (0.32, y - 0.18, top), (0.29, y - 0.3, top + 0.24),
                (0.37, y - 0.26, top + 0.12)], [(0, 1, 3), (1, 2, 3), (2, 0, 3), (0, 2, 1), (1, 4, 2)], M["ice"])
    B.shimmer(o, "cool", 2, 3.0, 0.5)
    B.lamp((0.3, y - 0.36, top + 0.2), 5, pal("ice", 12), radius=0.08)
    B.cyl((0.08, y - 0.48, top + 0.05), 0.045, 0.1, M["steel"], verts=12)
    for i in range(4):
        B.torus((0.08, y - 0.48, top + 0.02 + 0.022 * i), 0.065, 0.011, M["copper"])


def sky(M, rnd):
    """Beyond the door: the comet the tent rides behind, its tail, and the rest of the herd."""
    at = Vector((-12.2, 61.0, 8.6))
    o = B.ball(at, 2.2, M["comet"])
    B.shimmer(o, "cool", 0, 0.2)
    B.ball(at + Vector((0, 2, 0)), 3.1, M["coma"])
    for d, length, r, m in (((0.95, 0.0, 0.3), 36.0, 2.0, "tail"), ((0.9, 0.2, 0.42), 26.0, 1.1, "tail2")):
        d = Vector(d).normalized()
        rot = Vector((0, 0, 1)).rotation_difference(d).to_euler()
        o = B.cyl(at + d * (length / 2 + 0.6), r, length, M[m], rot=rot, r2=0.08)
        B.shimmer(o, "cool", 2, 0.11, 0.5)
    for (x, z, r) in ((6.5, 4.3, 0.5), (11.5, 7.5, 0.7), (-3.0, 2.9, 0.35), (2.0, 6.4, 0.4)):
        p = Vector((x * 4, 120.0, z * 4))
        o = B.ball(p, r * 4, M["comet"])
        B.shimmer(o, "cool", 0, 0.1)
        d = Vector((-0.75, 0.0, 0.45)).normalized()
        o = B.cyl(p + d * (r * 26), r * 3.6, r * 52, M["tail2"], rot=Vector((0, 0, 1)).rotation_difference(d).to_euler(),
                  r2=0.05)
        B.shimmer(o, "cool", 2, 0.05, 0.4)
    B.lamp((-1.5, 17.0, 4.5), 4200, pal("ice", 12), kind="AREA", size=7.0, rot=(R(-98), 0, R(-6)))


def field_mat(scale=1.0, rings=False, veil=0.025):
    """The field that holds the Sesh's air where they have no wall: next to nothing where it is
    looked through (`veil`: how much of what is behind it it takes), a faint cold sheen in lines
    across it (`scale` of them to a unit of the thing's own measure; round its y axis if `rings`),
    and a little more where it turns from the eye."""
    m = bpy.data.materials.new("field")
    m.use_nodes = True
    nt = m.node_tree
    nt.nodes.clear()

    def calc(op, a, b):
        n = nt.nodes.new("ShaderNodeMath")
        n.operation = op
        for at, v in enumerate((a, b)):
            if isinstance(v, (int, float)):
                n.inputs[at].default_value = v
            else:
                nt.links.new(v, n.inputs[at])
        return n.outputs[0]

    out = nt.nodes.new("ShaderNodeOutputMaterial")
    wave = nt.nodes.new("ShaderNodeTexWave")
    wave.wave_type = "RINGS" if rings else "BANDS"
    wave.rings_direction = wave.bands_direction = "Y"
    wave.inputs["Scale"].default_value = scale
    wave.inputs["Distortion"].default_value = 1.2
    wave.inputs["Detail"].default_value = 2.0
    nt.links.new(nt.nodes.new("ShaderNodeTexCoord").outputs["Object"], wave.inputs["Vector"])
    facing = nt.nodes.new("ShaderNodeLayerWeight")
    facing.inputs["Blend"].default_value = 0.5
    lines = calc("MULTIPLY", calc("POWER", wave.outputs["Fac"], 14.0), 0.07)
    turned = calc("MULTIPLY", calc("POWER", facing.outputs["Facing"], 3.0), 0.25)
    alpha = calc("ADD", calc("ADD", lines, turned), veil)
    mix = nt.nodes.new("ShaderNodeMixShader")
    nt.links.new(alpha, mix.inputs[0])
    light = nt.nodes.new("ShaderNodeEmission")
    light.inputs[0].default_value = B.lin(pal("ice", 12))
    light.inputs[1].default_value = 1.0
    nt.links.new(nt.nodes.new("ShaderNodeBsdfTransparent").outputs[0], mix.inputs[1])
    nt.links.new(light.outputs[0], mix.inputs[2])
    nt.links.new(mix.outputs[0], out.inputs[0])
    return m


def of_field(o, rib=False):
    """Marks a thing as part of the field: it throws no shadow and cuts nothing out of the speaker's
    frames; its film is left out of the shimmer picture (what is behind it keeps its own colours),
    and a `rib` of it, a line of its light, is written in the cool cycled colours."""
    o.visible_shadow = False
    o["field"] = True
    return B.shimmer(o, "cool", 0, 0.6, 0.6) if rib else B.shimmer(o, "clear")


def tent_field(M):
    """The tent is open to the dust, not to the void: the field lies over its hoops, seen only where
    the cloth is rolled back, and across the open door, where a line of its light runs round the last
    hoop."""
    y0, y1 = RIBS[0] - 0.3, RIBS[-1] + 0.3
    points, faces = [], []
    for i, a in enumerate(range(0, 181, 6)):
        points += [tuple(on_rib(a, y0, -0.16)), tuple(on_rib(a, y1, -0.16))]
        if i:
            faces.append((2 * i - 2, 2 * i - 1, 2 * i + 1, 2 * i))
    of_field(B.poly(points, faces, field_mat(0.16, False, 0.006), name="field", smooth=True))
    # (the door's part of it lies just inside the last hoop, before the flaps tied back there)
    door = RIBS[-1] - 0.3
    cap = [(0.0, door, 0.0)] + [tuple(on_rib(a, door, -0.16)) for a in range(0, 181, 6)]
    of_field(B.poly(cap, [(0, i, i + 1) for i in range(1, len(cap) - 1)], field_mat(0.2, True, 0.006), name="field_door"))
    of_field(B.tube([tuple(on_rib(a, door, 0.3)) for a in range(0, 181, 4)], 0.03, M["field_rib"]), True)


def terrain_mats():
    """What the tent and its furniture are made of."""
    return {
        "cloth_a": B.mat("cloth_a", pal("sesh", 5), 0.85, bump=0.5, bscale=30, wear=pal("sesh", 3), wscale=1.4,
                         wamount=0.52, grain=0.45),
        "cloth_b": B.mat("cloth_b", pal("sesh", 7), 0.85, bump=0.5, bscale=30, wear=pal("sesh", 4), wscale=1.8,
                         wamount=0.5, grain=0.45),
        "cloth_c": B.mat("cloth_c", pal("dust", 6), 0.85, bump=0.5, bscale=30, wear=pal("dust", 3), wscale=1.6,
                         wamount=0.5, grain=0.45),
        "cloth_w": B.mat("cloth_w", pal("paint", 6), 0.85, bump=0.5, bscale=30, wear=pal("paint", 3), wscale=1.5,
                         wamount=0.5, grain=0.45),
        "rib": B.mat("rib", (196, 192, 170), 0.5, bump=0.3, bscale=14, wear=(120, 112, 96), wscale=2.5, wamount=0.55,
                     grain=0.35),
        "pole": B.mat("pole", pal("paint", 8), 0.6, bump=0.3, bscale=24, wear=pal("paint", 4), wscale=2.5,
                      wamount=0.52, grain=0.5),
        "staff": B.mat("rack_staff", pal("paint", 7), 0.55, bump=0.3, bscale=30, grain=0.5),
        "horn": B.mat("rack_horn", (190, 182, 158), 0.4, grain=0.3),
        "rope": B.mat("rope", pal("paint", 10), 0.85, bump=0.5, bscale=90, grain=0.3),
        "line": B.mat("line", pal("ice", 12), 0.4, emit=0.5, ecol=pal("ice", 9), bump=0.4, bscale=90),
        "deck": B.mat("deck", pal("paint", 3), 0.7, bump=0.5, bscale=14, wear=pal("paint", 1), wscale=1.2,
                      wamount=0.5, grain=0.55),
        "black": B.mat("black", (5, 6, 7), 0.9),
        "rug": B.mat("rug", pal("glow", 8), 0.92, bump=0.5, bscale=60, wear=pal("glow", 5), wscale=2.0, wamount=0.5,
                     grain=0.5),
        "rug_b": B.mat("rug_b", pal("dust", 7), 0.92, bump=0.5, bscale=60, wear=pal("dust", 4), wscale=2.0,
                       wamount=0.5, grain=0.5),
        "rug_c": B.mat("rug_c", pal("sesh", 6), 0.92, bump=0.5, bscale=60, wear=pal("sesh", 3), wscale=2.0,
                       wamount=0.5, grain=0.5),
        "rug_pale": B.mat("rug_pale", pal("paint", 12), 0.92, bump=0.5, bscale=60, grain=0.5),
        "rug_dark": B.mat("rug_dark", pal("dust", 2), 0.92, bump=0.5, bscale=60, grain=0.4),
        "cush_a": B.mat("cush_a", pal("glow", 10), 0.85, bump=0.5, bscale=50, wear=pal("glow", 7), wscale=4.0,
                        wamount=0.55, grain=0.4),
        "cush_b": B.mat("cush_b", pal("dust", 8), 0.85, bump=0.5, bscale=50, wear=pal("dust", 5), wscale=4.0,
                        wamount=0.55, grain=0.4),
        "cush_c": B.mat("cush_c", pal("sesh", 8), 0.85, bump=0.5, bscale=50, wear=pal("sesh", 5), wscale=4.0,
                        wamount=0.55, grain=0.4),
        "crate": B.mat("crate", pal("paint", 6), 0.7, bump=0.5, bscale=16, wear=pal("paint", 3), wscale=3.0,
                       wamount=0.5, grain=0.55),
        "iron": B.mat("iron", pal("grey", 4), 0.5, 0.8, bump=0.3, bscale=30, grain=0.4),
        "dark": B.mat("lantern_dark", pal("grey", 2), 0.6, 0.6),
        "steel": B.mat("steel", pal("steel", 10), 0.35, 0.85, bump=0.2, bscale=40, wear=pal("steel", 6), wscale=4.0,
                       wamount=0.58, grain=0.3),
        "glass": B.mat("glass", pal("steel", 2), 0.08, 0.4, emit=0.5, ecol=pal("signal", 6)),
        "copper": B.mat("copper", pal("paint", 9), 0.38, 0.85, wear=pal("sesh", 6), wscale=10.0, wamount=0.6,
                        grain=0.3),
        "brass": B.mat("brass", pal("glow", 19), 0.38, 0.85, grain=0.3),
        "jar": B.mat("jar", pal("ice", 7), 0.25, wear=pal("ice", 4), wscale=5.0, wamount=0.55),
        "cork": B.mat("cork", pal("paint", 9), 0.8),
        "water": B.mat("water", (8, 20, 24), 0.04, 0.3),
        "tassel": B.mat("tassel", pal("glow", 10), 0.9),
        "drum": B.mat("drum", pal("glow", 7), 0.6, bump=0.4, bscale=20, wear=pal("paint", 3), wscale=2.5, wamount=0.5,
                      grain=0.5),
        "drumskin": B.mat("drumskin", pal("paint", 13), 0.6, bump=0.3, bscale=30, wear=pal("paint", 10), wscale=3.0,
                          wamount=0.5, grain=0.35),
        "cup": B.mat("cup", pal("paint", 4), 0.5, bump=0.3, bscale=40, grain=0.4),
        "bone": B.mat("bone", (232, 224, 196), 0.4, wear=(150, 130, 100), wscale=20.0, wamount=0.62),
        "bead_ice": B.mat("bead_ice", pal("ice", 12), 0.15, emit=0.5, ecol=pal("ice", 10)),
        "bead_red": B.mat("bead_red", pal("glow", 10), 0.4),
        "ice": B.mat("ice", pal("ice", 13), 0.1, emit=0.9, ecol=pal("ice", 10)),
        "lantern": B.glow("lantern", pal("shimmer_warm", 2), 3.0),
        "comet": B.glow("comet", pal("ice", 14), 1.5),
        "coma": B.glow("coma", pal("ice", 9), 0.5),
        "tail": B.glow("tail", pal("shimmer_cool", 3), 1.1),
        "tail2": B.glow("tail2", pal("shimmer_cool", 1), 0.8),
        "field_rib": B.glow("field_rib", pal("shimmer_cool", 3), 1.2),
    }


def tent():
    """Builds the terrain, its lights and the eye that looks at it."""
    rnd = random.Random(29)
    M = terrain_mats()
    floor(M, rnd)
    frame_and_cloth(M, rnd)
    poles(M, rnd)
    dressing(M, rnd)
    drum(M, rnd)
    sky(M, rnd)
    tent_field(M)
    B.world(pal("dust", 1), 0.55, dust=pal("dust", 5), dust2=pal("dust", 8), scale=1.6, stars=5.0, seed=4.0)
    # a lantern's warm light on the rider from before it at the viewer's right, the comet's cold
    # light from behind at the left, a glow from over the head, and low fills from the front so
    # that the face is read
    aim = Vector((0, FIGURE_Y, 1.6))
    for at, power, col, size in (((3.4, -6.6, 3.3), 800, pal("glow", 21), 1.6), ((-3.6, 0.6, 3.4), 1500, pal("ice", 11), 1.5),
                                 ((-2.2, -8.4, 2.4), 110, pal("ice", 13), 4.0),
                                 ((0.6, 0.6, 5.2), 260, pal("ice", 12), 1.5),
                                 ((1.5, -7.8, 0.8), 45, pal("paint", 13), 3.0)):
        rot = (aim - Vector(at)).to_track_quat("-Z", "Y").to_euler()
        B.lamp(at, power, col, kind="AREA", size=size, rot=rot)
    B.camera((0, -9.2, 1.6), look=(0, 0, 1.6), lens=28.0)
    B.lengthen(TERRAIN[1] - 680)  # the floor below, down to the replies of a talk


def shepherd(frame=None, samples=72):
    """The Sesh's scene: frame None gives the terrain, lit and shadowed by the rider sitting in it
    but without it (and its shimmer picture); a number gives that frame of the rider alone, cut to
    its place, clear wherever the tent shows or stands before it."""
    tent()
    terrain = set(bpy.data.objects)
    rider(frame or 0)
    figure = [o for o in bpy.data.objects if o not in terrain]
    if frame is None:
        for o in figure:
            o.visible_camera = False
        return dict(width=TERRAIN[0], height=TERRAIN[1], samples=samples, shimmer=True)
    for o in terrain:
        if o.get("field"):  # (the field is all round the rider and hides none of it)
            o.hide_render = True
        elif o.type in ("MESH", "CURVE"):
            o.is_holdout = True
    return dict(width=TERRAIN[0], height=TERRAIN[1], samples=samples, clear=True, border=FIGURE)
