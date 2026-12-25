"""The Vellid's conversation: the stacks of the archive at Lectern, and the archivist who speaks there.

rooms.py runs lectern() through views.py: frame None renders the terrain (`lectern`), a number
renders that frame of the speaker alone (`vellid.<frame>`), cut to the speaker's place and clear
wherever the terrain shows. pictures.py reads FRAMES, LOOP and TICKS from here without Blender.

The speaker is a whole body, not an emblem: a keeper of the archive standing at its reading desk,
seen from the waist up. It is a moth grown to a person's height and set upright: a furred head with
two great faceted eyes and combed antennae, a ruff of pale fur over the shoulders, palps that part
over a coiled tongue when it speaks, and four thin arms of dark chitin. The lower pair work (one
hand holds the ledger's page, the other a stylus); the upper pair talk, and one of them carries a
reading glass on a chain. The wings hang from the back like a mantle and are barred and eyed; they
rise a little with each breath and stand wide open when it is affronted. It wears a keeper's
tabard, a brass gorget with a lens set in it, a stole whose studs count the clauses it speaks in,
and sealed slips hung from the gorget. The desk's lamp lights it from below at one side and the
far window's cold light comes through the wings from behind.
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
# `pitch` and `roll` are degrees (forward, to the viewer's right, down, to its shoulder); `jaw`
# (the palps apart and the tongue let down), `breath`, `wings` (0 hung, 1 wide open) and `ant` (the
# antennae: -1 laid back, 1 pricked up) run between the numbers given; `talk` and `glass` name the
# poses of the two upper hands in TALK and GLASS, and `write` moves the stylus along the page.
FRAMES = [
    ("idle", dict()),
    ("breath", dict(breath=1.0, wings=0.1, ant=0.35, pitch=-2.0)),
    ("speak", dict(jaw=0.55, talk="one", yaw=-5.0, pitch=-2.0, ant=0.3, breath=0.5)),
    ("speak_wide", dict(jaw=1.0, talk="two", yaw=6.0, roll=-5.0, pitch=-3.0, ant=0.6, breath=0.8, wings=0.06)),
    ("read", dict(pitch=17.0, yaw=9.0, lean=5.0, glass="eye", talk="page", ant=-0.25, write=1.0, jaw=0.25)),
    ("bow", dict(lean=15.0, pitch=20.0, talk="breast", glass="breast", ant=-0.7, wings=0.16)),
    ("offer", dict(jaw=0.5, talk="open", glass="open", pitch=-5.0, roll=6.0, ant=0.5, breath=0.6, wings=0.1)),
    ("affront", dict(lean=-7.0, pitch=-9.0, talk="ward", glass="ward", ant=-1.0, wings=1.0, jaw=0.8, breath=1.0)),
    ("listen", dict(roll=13.0, yaw=-12.0, pitch=2.0, ant=0.9, talk="chin", breath=0.3, wings=0.03)),
]
# The order the frames are shown in, each for TICKS steps of the talk's scene: it breathes, speaks its
# clauses on one finger and two, reads from the ledger through its glass, offers its terms, listens
# and bows. speaker_sprites.py cuts it in two: the frames with the jaw open play while the keeper
# speaks, the others while it is silent. The frame `affront` (the wings wide) is in the sheet and not
# in the loop.
LOOP = [0, 1, 0, 2, 3, 2, 1, 0, 1, 4, 4, 4, 2, 3, 2, 0, 1, 6, 6, 3, 6, 0, 1, 8, 8, 8, 1, 0, 2, 3, 0, 5, 5, 5, 0, 1]
TICKS = 20

TERRAIN = (1920, 820)
FIGURE = (640, 20, 640, 640)  # the speaker's place over the terrain (places.TALK["figure"], doubled)

FIGURE_Y = -3.55  # where the keeper stands; the desk is before it, towards the eye
FIGURE_SIZE = 1.22  # the keeper is made a little under its size and set in the hall larger
FIGURE_SINK = 0.43  # and lower, so that its head and antennae are inside its place
BODY_TURN = -7.0  # degrees the body is turned to the viewer's left; the head looks back at the eye
DESK_Y = -4.5
DESK_TOP = 0.8  # the height of the middle of the desk's top
DESK_TILT = 11.0  # degrees the top slopes down towards the eye
NECK = Vector((0, -0.02, 1.86)) if bpy else None
SEAT = (0.0, -0.05, 0.2)  # the middle of the skull, from the top of the neck


# ---------------------------------------------------------------------------------------------
# Solids and stuffs


def spike(c, a, b, ra, rb, sides=5):
    """A straight tapering bar from a to b in the lump c."""
    a, b = Vector(a), Vector(b)
    d = b - a
    m = Vector((0, 0, 1)).rotation_difference(d.normalized()).to_matrix().to_4x4()
    m.translation = (a + b) / 2
    bmesh.ops.create_cone(c.bm, cap_ends=True, segments=sides, radius1=ra, radius2=rb, depth=d.length, matrix=m)


def bone(c, a, b, ra, rb, sides=12):
    """A tapering bar from a to b with a round end at each: a thin limb's joint."""
    spike(c, a, b, ra, rb, sides)
    c.ball(a, ra, segs=sides)
    c.ball(b, rb, segs=sides)


class Heap:
    """Many small solids of one material gathered as plain lists and made one mesh at the end (a
    lump that is added to piece by piece grows slower with every piece)."""

    def __init__(self):
        self.points, self.faces = [], []

    def slab(self, centre, ax, ay, az):
        """A box about `centre` with the three half edges given as vectors."""
        n = len(self.points)
        for sx, sy, sz in ((-1, -1, -1), (1, -1, -1), (1, 1, -1), (-1, 1, -1), (-1, -1, 1), (1, -1, 1), (1, 1, 1), (-1, 1, 1)):
            self.points.append(centre + ax * sx + ay * sy + az * sz)
        self.faces += [(n, n + 3, n + 2, n + 1), (n + 4, n + 5, n + 6, n + 7), (n, n + 1, n + 5, n + 4),
                       (n + 1, n + 2, n + 6, n + 5), (n + 2, n + 3, n + 7, n + 6), (n + 3, n, n + 4, n + 7)]

    def coin(self, centre, axis, r, thick, sides=12):
        """A disc of `sides` sides about `centre`, facing along `axis`."""
        axis = Vector(axis).normalized()
        u = axis.cross(Vector((0, 0, 1))).normalized()
        v = axis.cross(u)
        n = len(self.points)
        for end in (-0.5, 0.5):
            for i in range(sides):
                a = 2 * math.pi * i / sides
                self.points.append(centre + axis * (end * thick) + (u * math.cos(a) + v * math.sin(a)) * r)
        self.faces.append(tuple(range(n + sides - 1, n - 1, -1)))
        self.faces.append(tuple(range(n + sides, n + 2 * sides)))
        for i in range(sides):
            j = (i + 1) % sides
            self.faces.append((n + i, n + j, n + sides + j, n + sides + i))

    def make(self, name, m):
        """Ends the heap as an object with material m."""
        me = bpy.data.meshes.new(name)
        me.from_pydata([tuple(p) for p in self.points], [], self.faces)
        me.update()
        o = bpy.data.objects.new(name, me)
        bpy.context.scene.collection.objects.link(o)
        me.materials.append(m)
        return o


def tuft(c, at, way, length, thick, droop=0.35):
    """A lock of fur in the lump c: from `at` along `way`, bending down as it goes, to a point."""
    at, d = Vector(at), Vector(way).normalized()
    r = thick
    for k in range(3):
        b = at + d * (length / 3)
        spike(c, at, b, r, r * (0.62 if k < 2 else 0.05), 6)
        at, r = b, r * 0.62
        d = (d + Vector((0, 0, -droop))).normalized()


def fur(o, m, count, length, seed, droop=0.0, children=24, thick=0.003, clump=0.35):
    """Grows hair of material m on an object: `count` guide hairs of `length`, each with children
    about it; `droop` is how much of the world's weight bends them down."""
    o.data.materials.append(m)
    ps = o.modifiers.new("fur", "PARTICLE_SYSTEM").particle_system
    ps.seed = seed
    s = ps.settings
    s.type = "HAIR"
    s.count = count
    s.hair_length = length
    s.length_random = 0.35
    s.material = len(o.data.materials)
    s.effector_weights.gravity = droop
    s.child_type = "INTERPOLATED"
    s.rendered_child_count = children
    s.clump_factor = clump
    s.roughness_2 = 0.02
    s.radius_scale = thick
    s.root_radius = 1.0
    s.tip_radius = 0.1
    return o


def eye_mat():
    """A compound eye: near black, glossy, its facets a fine bump, with a deep violet light in it."""
    m = bpy.data.materials.new("eye")
    nt = B._nodes(m)
    new = nt.nodes.new
    out, b, co = new("ShaderNodeOutputMaterial"), new("ShaderNodeBsdfPrincipled"), new("ShaderNodeTexCoord")
    nt.links.new(b.outputs[0], out.inputs[0])
    cell = new("ShaderNodeTexVoronoi")
    cell.feature = "DISTANCE_TO_EDGE"
    cell.inputs["Scale"].default_value = 150.0
    nt.links.new(co.outputs["Object"], cell.inputs["Vector"])
    edge = new("ShaderNodeValToRGB")
    edge.color_ramp.elements[0].position = 0.0
    edge.color_ramp.elements[1].position = 0.12
    nt.links.new(cell.outputs["Distance"], edge.inputs[0])
    tone = new("ShaderNodeMix")
    tone.data_type = "RGBA"
    tone.inputs[6].default_value = B.lin((6, 4, 12))
    tone.inputs[7].default_value = B.lin((44, 30, 74))
    nt.links.new(edge.outputs[0], tone.inputs[0])
    nt.links.new(tone.outputs[2], b.inputs["Base Color"])
    b.inputs["Roughness"].default_value = 0.16
    bump = new("ShaderNodeBump")
    bump.inputs["Strength"].default_value = 0.5
    bump.inputs["Distance"].default_value = 0.004
    nt.links.new(edge.outputs[0], bump.inputs["Height"])
    nt.links.new(bump.outputs[0], b.inputs["Normal"])
    face = new("ShaderNodeLayerWeight")  # the light is seen where the eye is looked into, not at its rim
    face.inputs["Blend"].default_value = 0.35
    deep = new("ShaderNodeMath")
    deep.operation = "MULTIPLY"
    deep.inputs[1].default_value = 0.5
    nt.links.new(face.outputs["Facing"], deep.inputs[0])
    lit = new("ShaderNodeMath")
    lit.operation = "SUBTRACT"
    lit.inputs[0].default_value = 0.5
    nt.links.new(deep.outputs[0], lit.inputs[1])
    b.inputs["Emission Color"].default_value = B.lin(pal("dust", 9))
    nt.links.new(lit.outputs[0], b.inputs["Emission Strength"])
    return m


def wing_mat():
    """The wings' stuff: the colours painted on the mesh's points (`pattern`), mottled, dull, and
    letting some of the light behind it through."""
    m = bpy.data.materials.new("wing")
    nt = B._nodes(m)
    new = nt.nodes.new
    out, b, co = new("ShaderNodeOutputMaterial"), new("ShaderNodeBsdfPrincipled"), new("ShaderNodeTexCoord")
    paint = new("ShaderNodeAttribute")
    paint.attribute_name = "pattern"
    grain = new("ShaderNodeTexNoise")
    grain.inputs["Scale"].default_value = 60.0
    grain.inputs["Detail"].default_value = 4.0
    nt.links.new(co.outputs["Object"], grain.inputs["Vector"])
    worn = new("ShaderNodeMix")
    worn.data_type = "RGBA"
    worn.blend_type = "MULTIPLY"
    worn.inputs[0].default_value = 0.35
    nt.links.new(paint.outputs["Color"], worn.inputs[6])
    nt.links.new(grain.outputs[0], worn.inputs[7])
    nt.links.new(worn.outputs[2], b.inputs["Base Color"])
    b.inputs["Roughness"].default_value = 0.78
    through = new("ShaderNodeBsdfTranslucent")
    nt.links.new(worn.outputs[2], through.inputs["Color"])
    both = new("ShaderNodeMixShader")
    both.inputs[0].default_value = 0.3
    nt.links.new(b.outputs[0], both.inputs[1])
    nt.links.new(through.outputs[0], both.inputs[2])
    nt.links.new(both.outputs[0], out.inputs[0])
    return m


def figure_mats():
    """What the keeper is made of and wears."""
    return {
        "fur": B.mat("fur", (228, 216, 196), 0.85, grain=0.25, bscale=30),
        "fur_dark": B.mat("fur_dark", (168, 150, 168), 0.85),
        "skin": B.mat("skin", (206, 192, 186), 0.8, bump=0.3, bscale=60),
        "chitin": B.mat("chitin", (84, 62, 88), 0.42, bump=0.3, bscale=70, wear=(128, 104, 130), wscale=9.0, wamount=0.55,
                        grain=0.3),
        "claw": B.mat("claw", (196, 180, 170), 0.35),
        "eye": eye_mat(),
        "feather": B.mat("feather", (246, 226, 170), 0.6),
        "quill": B.mat("quill", (150, 110, 60), 0.5),
        "mouth": B.mat("mouth", (10, 6, 14), 0.9),
        "tongue": B.mat("tongue", (126, 60, 74), 0.4, bump=0.3, bscale=160),
        "wing": wing_mat(),
        "vein": B.mat("vein", (96, 80, 112), 0.7),
        "cloth": B.mat("tabard", pal("vellid", 4), 0.85, bump=0.5, bscale=90, wear=pal("vellid", 6), wscale=3.0,
                       wamount=0.56, grain=0.45),
        "stole": B.mat("stole", pal("dust", 5), 0.8, bump=0.6, bscale=140, wear=pal("dust", 7), wscale=5.0,
                       wamount=0.6, grain=0.4),
        "brass": B.mat("brass", pal("glow", 20), 0.36, 0.85, wear=pal("paint", 5), wscale=12.0, wamount=0.62,
                       grain=0.3),
        "gold": B.mat("gold", pal("glow", 23), 0.3, 0.9, grain=0.2),
        "glass": B.mat("glass", pal("ice", 9), 0.05, 0.0, alpha=0.3, emit=0.25, ecol=pal("ice", 11)),
        "lens": B.mat("lens", pal("ice", 8), 0.05, 0.3, emit=0.5, ecol=pal("ice", 10)),
        "slip": B.mat("slip", (232, 220, 190), 0.8, grain=0.3, bscale=50),
        "wax": B.mat("wax", (150, 34, 20), 0.4),
        "ink": B.mat("ink", (26, 18, 40), 0.6),
    }


# ---------------------------------------------------------------------------------------------
# The body


# The trunk's girth by height: (height, middle's y, half width, half depth). The front is -y: a
# narrow waist, a deep chest and sloping shoulders.
GIRTH = [(0.70, 0.03, 0.25, 0.21), (1.00, 0.03, 0.22, 0.19), (1.25, 0.01, 0.26, 0.22), (1.50, -0.02, 0.31, 0.26),
         (1.68, -0.01, 0.30, 0.25), (1.80, 0.0, 0.20, 0.18), (1.90, 0.0, 0.11, 0.11)]


def girth(z, breath=0.0):
    """The trunk's middle and half sizes at height z; `breath` swells the chest."""
    rows = GIRTH
    z = max(rows[0][0], min(rows[-1][0], z))
    for lo, hi in zip(rows, rows[1:]):
        if z <= hi[0]:
            t = (z - lo[0]) / (hi[0] - lo[0])
            t = t * t * (3 - 2 * t)
            cy, rx, ry = (lo[k] + (hi[k] - lo[k]) * t for k in (1, 2, 3))
            swell = 1.0 + 0.045 * breath * max(0.0, 1 - abs(z - 1.5) / 0.4)
            return cy, rx * swell, ry * swell
    return rows[-1][1:]


def trunk_at(theta, z, off=0.0, breath=0.0):
    """A place on the trunk: `theta` degrees round from the front towards the viewer's right, at
    height z, `off` out from the cloth."""
    cy, rx, ry = girth(z, breath)
    return Vector((math.sin(R(theta)) * (rx + off), cy - math.cos(R(theta)) * (ry + off), z))


def hand(skin, claw, wrist, fwd, palm, curls, thumb_side, spread=0.0, thumb=30.0, size=1.0):
    """A thin hand of three long fingers and a thumb, each ending in a pale claw. `fwd` points
    from the wrist to the knuckles, `palm` out of the palm; `curls` are the fingers' bends in
    degrees from the thumb's side outwards; `thumb_side` is +1 or -1 along fwd x palm."""
    f = Vector(fwd).normalized()
    n = Vector(palm)
    n = (n - f * n.dot(f)).normalized()
    s = f.cross(n) * thumb_side
    k = size
    skin.blob(wrist + f * 0.055 * k, f * 0.07 * k, s * 0.05 * k, n * 0.022 * k)
    skin.ball(wrist, 0.034 * k, segs=12)
    for i, curl in zip((1, 0, -1), curls):
        at = wrist + f * 0.11 * k + s * (i * 0.034 * k)
        d0 = (f + s * (i * (0.12 + spread * 0.3))).normalized()
        angle, r = 0.0, 0.019 * k
        for length, part in ((0.085 - 0.012 * abs(i), 0.8), (0.07, 1.0), (0.055, 0.75)):
            angle += R(curl * part)
            d = d0 * math.cos(angle) + n * math.sin(angle)
            bone(skin, at, at + d * length * k, r, r * 0.85, 10)
            skin.ball(at, r * 1.15, segs=10)
            at, r = at + d * length * k, r * 0.85
        spike(claw, at - d * 0.006, at + d * 0.03 * k, r * 0.95, 0.002, 8)
    at = wrist + f * 0.035 * k + s * 0.045 * k
    d0 = (s * 0.8 + f * 0.55).normalized()
    angle, r = 0.0, 0.02 * k
    for length in (0.07, 0.055):
        angle += R(thumb)
        d = d0 * math.cos(angle) + n * math.sin(angle)
        bone(skin, at, at + d * length * k, r, r * 0.85, 10)
        at, r = at + d * length * k, r * 0.85
    spike(claw, at - d * 0.006, at + d * 0.026 * k, r * 0.95, 0.002, 8)


def arm(skin, shoulder, wrist, pole, upper, fore, thick=1.0):
    """A thin arm of two long joints with a knob at the elbow and spurs along the forearm;
    returns the elbow and the wrist it reached."""
    el, wr = elbow(shoulder, wrist, upper, fore, pole)
    skin.ball(shoulder, 0.07 * thick, segs=14)
    bone(skin, shoulder, el, 0.052 * thick, 0.04 * thick, 10)
    skin.ball(el, 0.052 * thick, segs=14)
    bone(skin, el, wr, 0.044 * thick, 0.03 * thick, 10)
    along = (wr - el).normalized()
    out = Vector(pole)
    out = (out - along * out.dot(along)).normalized()
    for k in range(3):
        at = el + (wr - el) * (0.2 + 0.2 * k)
        spike(skin, at, at + (out * 0.8 + along * 0.6).normalized() * 0.07 * thick, 0.018 * thick, 0.002, 6)
    return el, wr


# The talking hand's poses (the upper arm at the viewer's left): where the wrist goes in the
# body's own space, which way the fingers and the palm point, how far each finger bends, the
# spread of the fingers and the thumb's bend.
TALK = {
    "rest": dict(wrist=(-0.2, -0.36, 1.36), fwd=(0.75, -0.2, 0.45), palm=(0.15, 1.0, 0.1), curls=(22, 28, 34)),
    "one": dict(wrist=(-0.5, -0.46, 1.6), fwd=(0.08, -0.2, 1.0), palm=(0.35, -1.0, 0.0), curls=(0, 100, 105),
                thumb=60),
    "two": dict(wrist=(-0.52, -0.5, 1.66), fwd=(-0.05, -0.2, 1.0), palm=(0.35, -1.0, 0.0), curls=(0, 2, 105),
                spread=0.7, thumb=60),
    "page": dict(wrist=(-0.3, -0.5, 1.3), fwd=(0.3, -0.75, -0.55), palm=(0.0, 0.5, -1.0), curls=(4, 60, 70), thumb=40),
    "breast": dict(wrist=(-0.1, -0.36, 1.46), fwd=(0.9, -0.1, 0.35), palm=(0.1, 1.0, 0.0), curls=(12, 16, 20),
                   spread=0.3),
    "open": dict(wrist=(-0.4, -0.62, 1.4), fwd=(-0.05, -0.95, 0.2), palm=(0.2, 0.1, 1.0), curls=(6, 12, 20),
                 spread=0.8, thumb=5),
    "ward": dict(wrist=(-0.55, -0.5, 1.8), fwd=(-0.15, -0.25, 1.0), palm=(0.15, -1.0, -0.1), curls=(0, 0, 4),
                 spread=1.2, thumb=0),
    "chin": dict(wrist=(-0.24, -0.4, 1.66), fwd=(0.5, -0.1, 0.85), palm=(0.3, 1.0, -0.2), curls=(10, 70, 80),
                 thumb=20),
}
# The other upper hand (at the viewer's right), which keeps the reading glass. In `eye` the wrist
# is found from where the head has put its eye; in the open poses the glass hangs on its chain.
GLASS = {
    "rest": dict(wrist=(0.34, -0.42, 1.2), fwd=(-0.5, -0.4, 0.75), palm=(-0.3, 0.9, 0.2), curls=(80, 84, 88), holds=True),
    "eye": dict(fwd=(-0.35, -0.2, 0.9), palm=(-0.3, 0.9, 0.2), curls=(80, 84, 88), holds=True),
    "breast": dict(wrist=(0.02, -0.38, 1.36), fwd=(-0.9, -0.1, 0.4), palm=(-0.1, 1.0, 0.0), curls=(12, 16, 20),
                   spread=0.3),
    "open": dict(wrist=(0.42, -0.58, 1.36), fwd=(0.1, -0.95, 0.15), palm=(-0.2, 0.1, 1.0), curls=(6, 12, 20),
                 spread=0.8, thumb=5),
    "ward": dict(wrist=(0.54, -0.48, 1.76), fwd=(0.15, -0.25, 1.0), palm=(-0.15, -1.0, -0.1), curls=(0, 0, 4),
                 spread=1.2, thumb=0),
}


def antenna(feather, quill, side, raise_, fwd):
    """A combed antenna from its socket on the skull: a quill that arcs up and out and droops at
    its end, with a row of barbs down each side of it, longest in the middle."""
    at = Vector((side * 0.085, -0.08, 0.165))
    length, n = 0.5, 27
    start = 47.0 + 10.0 * raise_
    pts = [at.copy()]
    for i in range(n):
        t = i / (n - 1)
        e = R(start - (50.0 - 12.0 * raise_) * t ** 1.3)
        d = Vector((side * math.cos(e), -0.16 - 0.3 * fwd * (0.4 + t), math.sin(e))).normalized()
        comb = d.cross(Vector((0, -1, 0))).normalized()
        reach = 0.016 + 0.082 * math.sin(math.pi * min(1.0, t * 1.08)) ** 0.6
        for way in (-1, 1):
            spike(feather, at, at + (comb * way + d * 0.45).normalized() * reach, 0.0056, 0.002, 4)
        at = at + d * (length / n)
        pts.append(at.copy())
    for a, b, k in zip(pts, pts[1:], range(n)):
        spike(quill, a, b, 0.011 - 0.007 * k / n, 0.011 - 0.007 * (k + 1) / n, 6)


def head(M, mh, pose, rnd):
    """The head, made about the middle of its skull and placed by `mh`: a furred skull between two
    great eyes, a pale tuft on the brow, the antennae, and under the face two furred palps that
    hang over a dark mouth and its coiled tongue; when it speaks the palps part and the tongue
    comes down."""
    jaw = pose.get("jaw", 0.0)
    skull = Clay()
    skull.ball((0, 0, 0), 1.0, (0.165, 0.175, 0.17))
    skull.ball((0, -0.1, -0.06), 1.0, (0.1, 0.1, 0.11))  # the face, between the eyes
    skull.ball((0, -0.1, -0.16), 1.0, (0.075, 0.07, 0.06))
    skull.limb((0, 0.04, -0.1), (0, 0.05, -0.26), 0.1, 0.09)
    o = skull.make("skull", M["skin"], mh, voxel=0.008, smooth=4)
    fur(o, M["fur"], 5000, 0.03, 11, children=20, clump=0.2)
    locks = Clay()  # a crest between the antennae and a fringe of locks under each eye and round the jaw
    for i in range(11):
        for k in range(4):
            a = R(-40 + 8 * i + 4 * (k % 2))
            tuft(locks, (0.1 * math.sin(a), -0.1 + 0.06 * k, 0.14 + 0.025 * math.cos(a)),
                 (math.sin(a) * 0.7 + rnd.uniform(-0.2, 0.2), -0.35 + 0.4 * k, 1.0), 0.05 + 0.035 * rnd.random(), 0.011, -0.2)
    locks.make("crest", M["fur_dark"], mh)
    locks = Clay()
    for side in (-1, 1):
        for i in range(12):
            a = R(14 + 13 * i)
            for k in range(3):
                tuft(locks, (side * (0.04 + 0.125 * math.sin(a)), -0.12 + 0.13 * (i / 11) + 0.025 * k,
                             -0.1 - 0.05 * math.cos(a) - 0.025 * k),
                     (side * math.sin(a) + rnd.uniform(-0.2, 0.2), -0.5 + 0.5 * (i / 11), -1.0),
                     0.05 + 0.03 * rnd.random(), 0.012, 0.25)
    locks.make("locks", M["fur"], mh)
    for side in (-1, 1):
        place(B.ball((side * 0.142, -0.085, 0.012), 0.118, M["eye"], scale=(0.86, 0.92, 1.14), segs=40,
                         rot=(0, R(side * 10), R(side * 16))), mh)
    feather, quill = Clay(), Clay()
    for side in (-1, 1):
        antenna(feather, quill, side, pose.get("ant", 0.0) * (1.0 if side < 0 or "roll" not in pose else 0.55),
                pose.get("ant", 0.0))
    feather.make("barbs", M["feather"], mh)
    quill.make("quills", M["quill"], mh)
    # the mouth: a dark hollow under the face, the tongue coiled in it, a palp at each side
    dark = Clay()
    dark.ball((0, -0.165, -0.17 - 0.014 * jaw), 1.0, (0.024 + 0.02 * jaw, 0.02, 0.022 + 0.034 * jaw), segs=16)
    dark.make("mouth", M["mouth"], mh)
    turns = 2.2 - 1.5 * jaw  # the tongue: a coil that comes undone downwards
    pts = []
    for i in range(40):
        t = i / 39
        a = t * turns * 2 * math.pi
        r = 0.03 * (1 - 0.75 * t) + 0.004
        hang = 0.11 * jaw * (1 - t)
        pts.append((0.0 + 0.004 * math.sin(a * 0.5), -0.185 - r * math.sin(a) * 0.5 - 0.02 * jaw * (1 - t),
                    -0.2 - 0.03 * jaw - hang + r * math.cos(a) * (1 - 0.6 * jaw)))
    pts.reverse()
    place(B.tube(pts, 0.0085, M["tongue"]), mh)
    palps = Clay()
    for side in (-1, 1):
        out = side * (0.03 + 0.04 * jaw)
        palps.limb((out, -0.15, -0.13), (out * 1.3, -0.2, -0.17 - 0.01 * jaw), 0.034, 0.03, segs=12)
        palps.limb((out * 1.3, -0.2, -0.17 - 0.01 * jaw), (out * 1.2 + side * 0.025 * jaw, -0.21, -0.215), 0.03, 0.022,
                   segs=12)
    o = palps.make("palps", M["fur_dark"], mh, voxel=0.006, smooth=3)
    fur(o, M["fur_dark"], 900, 0.02, 13, children=16, clump=0.2)


def wing_colour(kind, f, s, r, arc):
    """The colour painted at a place of a wing: `f` 0 to 1 round from its leading edge, `s` 0 to 1
    out from its root, `r` the wing's reach along that ray and `arc` the angle it spans (radians)."""
    cream, pale, mauve, dusk, dark = (240, 230, 206), (206, 194, 194), (150, 134, 164), (104, 84, 132), (50, 40, 70)
    wob = 0.022 * math.sin(f * 37.0) + 0.012 * math.sin(f * 91.0 + 1.0)
    if kind == "fore":
        col = cream if s < 0.5 else pale
        if s < 0.2 + 0.03 * math.sin(f * 20):
            col = mauve
        if abs(s - 0.4 - wob) < 0.012:
            col = mauve
        if 0.63 < s + wob < 0.7:
            col = dark
        if 0.7 <= s + wob < 0.725:
            col = (247, 190, 96)
        if abs(s + wob * 0.6 - 0.82) < 0.014:
            col = dusk
        if s > 0.9:
            col = dusk if math.cos(f * math.pi * 17) < 0.35 or s < 0.925 else cream
        if f < 0.07:
            col = dusk if s < 0.9 else dark
        eye, sizes = (0.47, 0.5), (0.034, 0.066, 0.086, 0.102)
        rings = ((16, 10, 30), (247, 176, 64), dark, (250, 244, 224))
    else:
        col = pale if s < 0.55 else mauve
        if s < 0.24:
            col = mauve
        if 0.58 < s + wob < 0.64:
            col = dark
        if s > 0.86:
            col = dusk if math.cos(f * math.pi * 13) < 0.4 or s < 0.9 else cream
        eye, sizes = (0.5, 0.52), (0.022, 0.05, 0.066, 0.078)
        rings = ((16, 10, 30), (125, 170, 203), dark, (250, 244, 224))
    d = math.hypot((s - eye[1]) * r, (f - eye[0]) * arc * s * r)
    for size, ring_col in zip(sizes, rings):
        if d < size:
            return ring_col
    return col


def wing(M, mt, side, kind, raised, sweep):
    """A wing from its root on the back: a fan of rays about the root, the leading edge first,
    scalloped at its margin, bowed a little, painted point by point and veined. `raised` is how far
    the leading edge stands above level (degrees; below level when hung), `sweep` how far it is
    drawn back."""
    if kind == "fore":
        a0, a1, reach, root = -4.0, 80.0, 0.98, Vector((side * 0.13, 0.2, 1.7))
    else:
        a0, a1, reach, root = 62.0, 158.0, 0.7, Vector((side * 0.12, 0.215, 1.5))
    q = Matrix.Rotation(R(side * sweep), 3, "Z") @ Matrix.Rotation(R(-side * raised), 3, "Y")
    span, down, back = q @ Vector((side, 0, 0)), q @ Vector((0, 0, -1)), q @ Vector((0, 1, 0))
    nf, ns = 150, 72
    arc = R(a1 - a0)

    def far(f):
        """How far the wing reaches along the ray at f."""
        if kind == "fore":
            r = reach * (1.0 - 0.5 * f ** 1.5) * (0.9 + 0.1 * math.sin(math.pi * min(1.0, 0.08 + f * 2.2)) ** 0.5)
            return r * (1.0 + 0.016 * math.cos(f * math.pi * 17))
        r = reach * (0.82 + 0.18 * math.sin(math.pi * f) ** 0.7 + 0.2 * math.exp(-((f - 0.62) / 0.07) ** 2))
        return r * (1.0 + 0.02 * math.cos(f * math.pi * 13))

    def at(f, s):
        """The place of the wing's point at f round and s out."""
        a = R(a0) + arc * f
        d = far(f) * s
        bow = 0.16 * d * d + 0.012 * math.sin(f * math.pi * 17) * s
        return root + span * (d * math.cos(a)) + down * (d * math.sin(a)) + back * bow

    c = Clay()
    grid, colours = [], []
    for i in range(nf + 1):
        f = i / nf
        grid.append([at(f, 0.03 + 0.97 * j / ns) for j in range(ns + 1)])
        colours += [wing_colour(kind, f, 0.03 + 0.97 * j / ns, far(f), arc) for j in range(ns + 1)]
    c.sheet(grid)
    o = c.make(kind + "wing", M["wing"], mt, solid=0.008)
    paint = o.data.color_attributes.new("pattern", "FLOAT_COLOR", "POINT")
    for k, col in enumerate(colours):
        paint.data[k].color = B.lin(col)
    veins = Clay()
    for k in range(9 if kind == "fore" else 7):
        f = 0.04 + 0.92 * k / (8 if kind == "fore" else 6)
        pts = [at(f, 0.04 + 0.92 * j / 10) - back * 0.007 for j in range(11)]
        for a, b, j in zip(pts, pts[1:], range(10)):
            spike(veins, a, b, 0.0065 - 0.0004 * j, 0.0065 - 0.0004 * (j + 1), 5)
            spike(veins, a + back * 0.02, b + back * 0.02, 0.0065 - 0.0004 * j, 0.0065 - 0.0004 * (j + 1), 5)
    veins.make(kind + "veins", M["vein"], mt)


def trunk(M, mt, pose, rnd):
    """The trunk and what is worn on it: the tabard, the ruff of fur, the gorget with its lens and
    sealed slips, and the stole with a row of studs for each clause. Returns the shoulders' places
    in the trunk's own space: the upper pair and the lower."""
    breath = pose.get("breath", 0.0)
    rise = 0.014 * breath
    cloth = Clay()
    zs = [0.70 + i * 0.03 for i in range(41)]
    cloth.loft([[trunk_at(a, z, 0.0, breath) for a in range(0, 360, 10)] for z in zs])
    upper = {side: Vector((side * 0.34, -0.02, 1.7 + rise)) for side in (-1, 1)}
    lower = {side: Vector((side * 0.29, -0.1, 1.33)) for side in (-1, 1)}
    for side in (-1, 1):
        cloth.ball(upper[side], 0.105, (1.15, 1.0, 0.9))  # a short sleeve over each upper shoulder
        cloth.ball(lower[side], 0.085)
    cloth.make("tabard", M["cloth"], mt, voxel=0.012, smooth=4)
    # the ruff: fur thick about the neck and over the shoulders, a bib of it down the chest
    ruff = Clay()
    for a in range(0, 360, 20):
        c, sn = math.cos(R(a)), math.sin(R(a))
        ruff.ball((0.17 * sn, -0.02 - 0.15 * c, 1.78 + rise), 0.1, segs=12)
        ruff.ball((0.24 * sn, -0.01 - 0.2 * c, 1.7 + rise), 0.075, segs=12)
    ruff.ball((0, 0.0, 1.84 + rise), 0.16, segs=12)
    ruff.make("ruff", M["fur"], mt, voxel=0.014, smooth=4)
    for row in range(10):  # its locks, row over row like a thatch, the longest on the chest
        locks = Clay()
        z = 1.9 - 0.026 * row + rise
        out = 0.19 + 0.013 * row
        count = 26 + 3 * row
        for i in range(count):
            a = R(360.0 * (i + 0.5 * (row % 2)) / count + rnd.uniform(-5, 5))
            c, sn = math.cos(a), math.sin(a)
            front = max(0.0, c) * row / 10
            at = Vector((out * 1.12 * sn, -0.02 - out * c, z - 0.04 * front))
            tuft(locks, at, (0.7 * sn + rnd.uniform(-0.25, 0.25), -0.7 * c, -0.8 - 0.05 * row),
                 0.07 + 0.05 * front + 0.035 * rnd.random(), 0.014 + 0.001 * row, 0.3)
        locks.make("ruff_locks", M["fur"], mt)
    # the gorget: a brass crescent on the chest under the ruff, a lens in its middle
    gorget = Clay()
    grid = []
    for i in range(13):
        row = []
        for j in range(31):
            theta = -50 + 100 * j / 30
            dip = 0.11 * math.cos(R(theta * 1.8)) ** 2
            z = 1.5 - dip + (0.06 + dip) * i / 12
            row.append(trunk_at(theta, z + rise * 0.6, 0.03, breath))
        grid.append(row)
    gorget.sheet(grid)
    gorget.make("gorget", M["brass"], mt, solid=0.014, bevel=0.004)
    at = trunk_at(0, 1.45 + rise * 0.6, 0.05, breath)
    place(ring(at, (0, -1, 0.1), 0.043, 0.011, M["gold"]), mt)
    lens = Clay()
    lens.ball(at + Vector((0, 0.004, 0)), 1.0, (0.04, 0.016, 0.04), segs=20)
    lens.make("lens", M["lens"], mt)
    studs = Clay()
    for theta in (-42, -28, -14, 14, 28, 42):
        studs.ball(trunk_at(theta, 1.525 + rise * 0.6 - 0.05 * math.cos(R(theta * 1.8)) ** 2, 0.047, breath), 0.011, segs=10)
    # sealed slips hung from the gorget: a strip of written paper under a disc of wax
    slips, wax, ink = Clay(), Clay(), Clay()
    for theta, long in ((-34, 0.2), (-22, 0.15), (24, 0.17), (37, 0.22)):
        z = 1.47 - 0.085 * math.cos(R(theta * 1.8)) ** 2 + rise * 0.6
        top = trunk_at(theta, z, 0.05, breath)
        foot = trunk_at(theta + rnd.uniform(-3, 3), z - long, 0.045, breath)
        across = Vector((math.cos(R(theta)), math.sin(R(theta)), 0))
        out = Vector((math.sin(R(theta)), -math.cos(R(theta)), 0))
        mid = (top + foot) / 2
        slips.slab(mid, across * 0.026, out * 0.003, (foot - top) / 2)
        wax.coin(top - Vector((0, 0, 0.012)) + out * 0.006, out, 0.024, 0.01, 10)
        for k in range(int(long / 0.022) - 2):
            p = top + (foot - top) * ((k + 2.2) * 0.022 / long) + out * 0.004
            ink.slab(p, across * rnd.uniform(0.01, 0.02), out * 0.0015, Vector((0, 0, 0.003)))
    slips.make("slips", M["slip"], mt)
    wax.make("wax", M["wax"], mt, bevel=0.003, flat=True)
    ink.make("writing", M["ink"], mt)
    # the stole: a band down each side of the chest from under the ruff, edged in gold, with a row
    # of studs for each clause (one, two, three and four on one band; five to eight on the other)
    band, edge = Clay(), []
    for side in (-1, 1):
        grid = []
        for i in range(40):
            z = 1.6 - i * 0.022
            mid = side * (30.0 - 8.0 * i / 39)
            grid.append([trunk_at(mid + w, z + rise * (1 - i / 39), 0.02 + 0.006 * math.sin(i * 0.5), breath)
                         for w in (-9, -6, -3, 0, 3, 6, 9)])
        band.sheet(grid)
        for col in (0, -1):
            edge.append([row[col] + Vector((0, -0.006, 0)) for row in grid])
        for n in range(4):
            count = n + 1 + (4 if side > 0 else 0)
            z = 1.3 - 0.085 * n
            mid = side * (30.0 - 8.0 * (1.6 - z) / 0.86)
            for k in range(count):
                row, colm = divmod(k, 4)
                wide = min(count - row * 4, 4)
                studs.ball(trunk_at(mid + (colm - (wide - 1) / 2) * 3.6, z - row * 0.026 + rise * 0.5, 0.036, breath),
                           0.0095, segs=8)
    band.make("stole", M["stole"], mt, solid=0.012)
    for pts in edge:
        place(B.tube(pts[::3] + [pts[-1]], 0.008, M["gold"]), mt)
    studs.make("studs", M["gold"], mt)
    # the belt: a cord wound twice, a case for styluses hung from it
    for z in (1.0, 1.035):
        place(B.tube([trunk_at(a, z, 0.016, breath) for a in range(0, 360, 12)], 0.015, M["gold"], cyclic=True), mt)
    return upper, lower


def sleeve(M, root, shoulder, el, far, r0, r1):
    """A sleeve of the tabard's cloth from a shoulder down the upper arm, `far` of the way to the
    elbow (past it when more than 1), widening to a hem bound in gold."""
    end = shoulder + (el - shoulder) * far
    place(rod(shoulder, end, r0, M["cloth"], 20, r2=r1), root)
    place(ring(end, el - shoulder, r1, 0.009, M["gold"]), root)
    place(B.ball(end - (el - shoulder).normalized() * 0.004, r1 * 0.97, M["ink"], scale=(1, 1, 1), segs=16), root)


def glass(M, root, grip, up, held):
    """The reading glass: a lens in a brass ring on a turned handle, which lies along `up` from
    the hand's grip at `grip`. Returns where its chain is made fast."""
    up = Vector(up).normalized()
    centre = grip + up * 0.2
    face = Vector((0.1, -1, 0.05)) if held else Vector((0.0, -1, 0.25))
    face = (face - up * face.dot(up)).normalized()
    place(ring(centre, face, 0.082, 0.012, M["brass"]), root)
    q = Vector((0, 0, 1)).rotation_difference(face).to_matrix().to_4x4()
    q.translation = centre
    pane = Clay()
    bmesh.ops.create_cone(pane.bm, cap_ends=True, segments=28, radius1=0.08, radius2=0.08, depth=0.006, matrix=q)
    pane.make("pane", M["glass"], root)
    place(rod(grip - up * 0.07, centre - up * 0.085, 0.014, M["brass"], 12, r2=0.011), root)
    place(B.ball(grip - up * 0.075, 0.019, M["gold"], segs=12), root)
    return grip - up * 0.085


def chain(M, root, a, b, sag):
    """A fine chain hanging between two places."""
    pts = [a + (b - a) * (i / 8) - Vector((0, 0, sag * math.sin(math.pi * i / 8))) for i in range(9)]
    place(B.tube(pts, 0.0045, M["gold"]), root)


def keeper(frame):
    """Builds the speaker in the pose of its frame."""
    pose = FRAMES[frame][1]
    rnd = random.Random(47)
    M = figure_mats()
    root = Matrix.Translation((0, FIGURE_Y, -FIGURE_SINK)) @ Matrix.Rotation(R(BODY_TURN), 4, "Z") \
        @ Matrix.Scale(FIGURE_SIZE, 4)
    back = root.inverted()  # from the hall's space to the body's
    pivot = Vector((0, 0.05, 0.95))
    lean = Matrix.Translation(pivot) @ Matrix.Rotation(R(pose.get("lean", 0.0)), 4, "X") @ Matrix.Translation(-pivot)
    mt = root @ lean
    breath = pose.get("breath", 0.0)
    upper, lower = trunk(M, mt, pose, rnd)
    neck = Matrix.Translation(NECK + Vector((0, 0, 0.014 * breath))) \
        @ Matrix.Rotation(R(pose.get("yaw", 0.0) - BODY_TURN), 4, "Z") \
        @ Matrix.Rotation(R(pose.get("pitch", 0.0) + 4.0), 4, "X") \
        @ Matrix.Rotation(R(pose.get("roll", 0.0)), 4, "Y") @ Matrix.Translation(SEAT)
    head(M, mt @ neck, pose, rnd)
    # the wings: hung like a mantle at rest, raised a little by a breath, wide open when affronted
    wide = pose.get("wings", 0.0)
    for side in (-1, 1):
        wing(M, mt, side, "hind", -50.0 + 52.0 * wide, 12.0 - 6.0 * wide)
        wing(M, mt, side, "fore", -32.0 + 78.0 * wide, 14.0 - 8.0 * wide)
    skin, claw = Clay(), Clay()
    # the lower pair, at work on the desk: one hand flat on the ledger's page, the other with a stylus
    slope = math.tan(R(DESK_TILT))
    for side in (-1, 1):
        x = side * 0.3 + (-0.13 * pose.get("write", 0.0) if side > 0 else 0.0)
        y = DESK_Y + 0.17
        on_desk = back @ Vector((x, y, DESK_TOP + (y - DESK_Y) * slope + (0.055 if side < 0 else 0.11)))
        el, wr = arm(skin, lean @ lower[side], on_desk, (side * 1.0, 0.5, 0.2), 0.36, 0.36, 0.85)
        sleeve(M, root, lean @ lower[side], el, 0.6, 0.07, 0.066)
        if side < 0:
            hand(skin, claw, wr, (0.25, -1.0, -0.22), (0.0, -0.2, -1.0), (6, 8, 12), -1, spread=0.6, thumb=5)
        else:
            f, n = Vector((-0.3, -0.75, -0.6)), Vector((-0.8, 0.3, -0.1))
            hand(skin, claw, wr, f, n, (55, 60, 80), 1, thumb=45)
            nib = wr + f.normalized() * 0.19 + Vector((-0.02, 0, -0.02))
            place(rod(nib, wr + Vector((0.03, 0.06, 0.2)), 0.004, M["brass"], 8, r2=0.008), root)
    # the talking hand
    h = TALK[pose.get("talk", "rest")]
    el, wr = arm(skin, lean @ upper[-1], lean @ Vector(h["wrist"]), (-1.0, 0.45, -0.5), 0.4, 0.38)
    sleeve(M, root, lean @ upper[-1], el, 0.82, 0.082, 0.078)
    hand(skin, claw, wr, h["fwd"], h["palm"], h["curls"], 1, h.get("spread", 0.0), h.get("thumb", 30.0), 1.18)
    along = (wr - el).normalized()
    place(ring(wr - along * 0.04, along, 0.038, 0.011, M["brass"]), root)
    # the hand that keeps the glass
    h = GLASS[pose.get("glass", "rest")]
    up = Vector((-0.15, -0.1, 1.0)) if "wrist" in h else Vector((-0.5, 0.1, 0.85))
    if "wrist" in h:
        target = lean @ Vector(h["wrist"])
    else:  # the glass before the eye at the viewer's right, wherever the head has put it
        eye = back @ (mt @ neck @ Vector((0.142, -0.26, 0.012)))
        target = eye - up.normalized() * 0.2 - Vector(h["palm"]).normalized() * 0.03 - Vector(h["fwd"]).normalized() * 0.09
    el, wr = arm(skin, lean @ upper[1], target, (1.0, 0.45, -0.5), 0.4, 0.38)
    sleeve(M, root, lean @ upper[1], el, 0.82, 0.082, 0.078)
    hand(skin, claw, wr, h["fwd"], h["palm"], h["curls"], -1, h.get("spread", 0.0), h.get("thumb", 30.0), 1.18)
    along = (wr - el).normalized()
    place(ring(wr - along * 0.04, along, 0.038, 0.011, M["brass"]), root)
    fast = lean @ trunk_at(8, 1.42, 0.05, breath)
    if h.get("holds"):
        grip = wr + Vector(h["fwd"]).normalized() * 0.09 + Vector(h["palm"]).normalized() * 0.03
        end = glass(M, root, grip, up, True)
        chain(M, root, fast, end, 0.12)
    else:
        end = glass(M, root, fast + Vector((0.0, -0.035, -0.13)), (0, 0, -1), False)
        chain(M, root, fast, end, 0.0)
    skin.make("arms", M["chitin"], root, voxel=0.006, smooth=3)
    claw.make("claws", M["claw"], root)
    return M


# ---------------------------------------------------------------------------------------------
# The archive


def terrain_mats():
    """What the hall is made of."""
    return {
        "wood": B.mat("wood", (58, 36, 40), 0.6, bump=0.4, bscale=26, wear=(34, 22, 30), wscale=2.4, wamount=0.5,
                      grain=0.55),
        "wood_dark": B.mat("wood_dark", (34, 22, 30), 0.65, bump=0.4, bscale=30, grain=0.5),
        "wood_light": B.mat("wood_light", (96, 60, 48), 0.5, bump=0.3, bscale=30, wear=(58, 36, 40), wscale=3.0,
                            wamount=0.55, grain=0.5),
        "stone": B.mat("stone", pal("vellid", 5), 0.6, bump=0.3, bscale=8, wear=pal("vellid", 3), wscale=1.1,
                       wamount=0.52, grain=0.45),
        "stone_dark": B.mat("stone_dark", pal("vellid", 2), 0.8, bump=0.4, bscale=7, grain=0.5),
        "carpet": B.mat("carpet", pal("dust", 4), 0.95, bump=0.6, bscale=120, wear=pal("dust", 6), wscale=2.0,
                        wamount=0.55, grain=0.4),
        "paper": B.mat("paper", (232, 220, 192), 0.8, grain=0.3, bscale=40),
        "paper_old": B.mat("paper_old", (196, 176, 140), 0.8, grain=0.4, bscale=40),
        "core": B.mat("core", (70, 46, 40), 0.7),
        "brass": B.mat("brass", pal("glow", 19), 0.38, 0.85, wear=pal("paint", 4), wscale=10.0, wamount=0.6, grain=0.3),
        "iron": B.mat("iron", pal("grey", 3), 0.5, 0.8, grain=0.3),
        "ink": B.mat("ink", (30, 20, 44), 0.6),
        "ink_blue": B.mat("ink_blue", pal("ice", 6), 0.6),
        "wax": B.mat("wax", (150, 34, 20), 0.4),
        "glass": B.mat("pot", (20, 16, 40), 0.08, 0.2),
        "black": B.mat("black", (8, 5, 12), 0.9),
        "book": [B.mat("book%d" % i, c, 0.7, bump=0.3, bscale=50, grain=0.35)
                 for i, c in enumerate((pal("vellid", 4), pal("vellid", 6), pal("dust", 5), pal("dust", 7), pal("paint", 4),
                                        pal("paint", 6), pal("ice", 4), pal("vellid", 8), (96, 40, 40), (60, 76, 70)))],
        "lantern": B.glow("lantern", pal("shimmer_warm", 2), 2.2),
        "flame": B.glow("flame", pal("glow", 24), 12.0),
        "window": B.glow("window", pal("ice", 7), 1.5),
        "mote": B.glow("mote", pal("ice", 13), 5.0),
        "shade": B.mat("shade", (236, 200, 130), 0.7, emit=1.6, ecol=pal("glow", 20)),
    }


def lantern(M, x, y, z, top, power=110.0, size=1.0):
    """A paper lantern on its cord: three lit bulbs one on another, ribbed and capped."""
    for k, (dz, r) in enumerate(((0.0, 0.2), (0.25, 0.15), (-0.24, 0.14))):
        o = B.ball((x, y, z + dz * size), r * size, M["lantern"], scale=(1, 1, 0.82), segs=24)
        B.shimmer(o, "warm", 2, 2.2 / size, 0.4)
        for a in range(0, 180, 45):
            B.torus((x, y, z + dz * size), r * size * 1.01, 0.008 * size, M["wood_dark"], rot=(R(90), 0, R(a)))
    for dz in (0.38, -0.37):
        B.cyl((x, y, z + dz * size), 0.07 * size, 0.05 * size, M["brass"], verts=12)
    B.cyl((x, y, (z + 0.4 * size + top) / 2), 0.008, top - z - 0.4 * size, M["wood_dark"], verts=6)
    B.cyl((x, y, z - 0.5 * size), 0.012, 0.22 * size, M["wax"], verts=6)
    B.lamp((x, y, z - 0.45 * size), power, pal("glow", 21), radius=0.2)


def stack(M, lumps, rnd, side, y, x0=3.3, x1=8.4, tall=8.6):
    """A case of the stacks, standing across the hall with its end to the aisle: shelves on the
    face towards the eye, filled cell by cell with scrolls (seen end on), books and boxes; a
    carved end with a brass plate, and a lamp on a bracket."""
    lo, hi = (x0, x1) if side > 0 else (-x1, -x0)
    mid = (lo + hi) / 2
    B.box((mid, y + 0.55, tall / 2), (x1 - x0, 0.9, tall), M["wood_dark"])
    B.box((mid, y + 0.02, tall + 0.1), (x1 - x0 + 0.3, 1.2, 0.3), M["wood"], 0.04)
    B.box((mid, y + 0.02, 0.12), (x1 - x0 + 0.2, 1.1, 0.24), M["wood"], 0.03)
    wide, high = 0.82, 0.52
    cols = int((x1 - x0 - 0.25) / wide)
    rows = int((tall - 0.4) / high)
    near = side * x0
    for c in range(cols + 1):
        B.box((near + side * (0.22 + c * wide), y - 0.2, tall / 2), (0.07, 0.6, tall), M["wood"], 0.01)
    for r in range(rows + 1):
        B.box((mid, y - 0.2, 0.3 + r * high), (x1 - x0, 0.62, 0.05), M["wood"], 0.008)
    for c in range(cols):
        for r in range(rows):
            cx, cz = near + side * (0.22 + (c + 0.5) * wide), 0.325 + r * high
            kind = rnd.random()
            if kind < 0.46:  # scrolls, laid in rows
                rad = rnd.uniform(0.045, 0.07)
                per = int((wide - 0.1) / (2 * rad))
                for layer in range(rnd.randint(2, 4)):
                    for i in range(per - layer % 2):
                        if rnd.random() < 0.12:
                            continue
                        at = Vector((cx - (per - 1 - layer % 2) * rad + i * 2 * rad, y - 0.3 - rnd.uniform(0.0, 0.14),
                                     cz + rad + layer * rad * 1.74))
                        if at.z + rad > cz + high - 0.06:
                            continue
                        lumps["paper" if rnd.random() < 0.6 else "paper_old"].coin(at, (0, 1, 0), rad, 0.42, 12)
                        lumps["core"].coin(at - Vector((0, 0.212, 0)), (0, 1, 0), rad * 0.3, 0.012, 8)
            elif kind < 0.86:  # books, standing, some leaning
                x = cx - wide / 2 + 0.07
                while x < cx + wide / 2 - 0.1:
                    w = rnd.uniform(0.035, 0.085)
                    tallness = rnd.uniform(0.3, 0.44)
                    if rnd.random() < 0.08:
                        x += w * 2
                        continue
                    tilt = R(rnd.uniform(-9, 9)) if rnd.random() < 0.2 else 0.0
                    up = Vector((math.sin(tilt), 0, math.cos(tilt)))
                    lumps["book%d" % rnd.randrange(10)].slab(
                        Vector((x + w / 2, y - 0.22 - rnd.uniform(0, 0.05), cz + tallness / 2)),
                        Vector((math.cos(tilt), 0, -math.sin(tilt))) * (w / 2), Vector((0, 0.17, 0)), up * (tallness / 2))
                    if rnd.random() < 0.5:
                        lumps["brass"].slab(Vector((x + w / 2, y - 0.395 - 0.0, cz + tallness * rnd.uniform(0.55, 0.8))),
                                            Vector((w * 0.36, 0, 0)), Vector((0, 0.004, 0)), Vector((0, 0, 0.012)))
                    x += w + 0.004
            elif kind < 0.94:  # a box of slips and a pile lying flat
                lumps["book%d" % rnd.randrange(10)].slab(Vector((cx - 0.15, y - 0.25, cz + 0.13)), Vector((0.2, 0, 0)),
                                                         Vector((0, 0.17, 0)), Vector((0, 0, 0.13)))
                for i in range(rnd.randint(2, 5)):
                    lumps["paper" if i % 2 else "paper_old"].slab(
                        Vector((cx + 0.22, y - 0.25, cz + 0.02 + i * 0.04)), Vector((0.14, 0, 0)), Vector((0, 0.17, 0)),
                        Vector((0, 0, 0.018)))
    # the end towards the aisle
    B.box((near - side * 0.03, y + 0.02, tall / 2), (0.12, 1.14, tall), M["wood"], 0.02)
    for z in (1.2, 3.3, 5.6):
        B.box((near - side * 0.1, y + 0.02, z), (0.05, 0.8, 1.5), M["wood_light"], 0.02)
    B.box((near - side * 0.135, y + 0.02, 1.75), (0.02, 0.36, 0.2), M["brass"], 0.005)
    B.box((near - side * 0.3, y + 0.02, 2.95), (0.45, 0.05, 0.05), M["iron"], 0.005)
    o = B.ball((near - side * 0.5, y + 0.02, 2.72), 0.13, M["lantern"], scale=(1, 1, 1.25), segs=20)
    B.shimmer(o, "warm", 2, 3.0, 0.4)
    B.lamp((near - side * 0.62, y - 0.1, 2.7), 55, pal("glow", 21), radius=0.14)


def ladder(M, foot, top):
    """A ladder leaning from the floor to a shelf."""
    foot, top = Vector(foot), Vector(top)
    across = Vector((0, 0, 1)).cross(top - foot)
    across = Vector((1, 0, 0)) if across.length < 1e-6 else across.normalized()
    for s in (-1, 1):
        rod(foot + across * s * 0.27, top + across * s * 0.27, 0.03, M["wood_light"], 8)
    n = int((top - foot).length / 0.34)
    for i in range(1, n):
        p = foot + (top - foot) * (i / n)
        rod(p - across * 0.28, p + across * 0.28, 0.018, M["wood_light"], 8)


def armillary(M, at, size):
    """An instrument on a stand: rings within rings about a small ball, of brass."""
    x, y, z = at
    B.cyl((x, y, 0.5 * z - 0.3 * size), 0.07 * size, z - 0.6 * size, M["wood"], verts=12)
    B.cyl((x, y, 0.05), 0.45 * size, 0.1, M["wood"], verts=24, bevel=0.02)
    for k, (r, rot) in enumerate(((1.0, (R(90), 0, R(20))), (0.9, (R(66), 0, R(-40))), (0.78, (R(20), R(30), 0)),
                                  (0.62, (R(80), R(60), 0)))):
        B.torus((x, y, z), r * size, 0.035 * size, M["brass"], rot=rot)
    B.ball((x, y, z), 0.17 * size, M["brass"], segs=20)
    rod((x, y, z - 1.05 * size), (x, y, z + 1.05 * size), 0.02 * size, M["brass"], 8)


def desk(M, rnd):
    """The reading desk the keeper stands at: a sloped top on two carved ends, and on it the open
    ledger, a tide chart half unrolled with dividers on it, the ink and the seal, books, an
    hourglass and a shaded lamp."""
    y, top = DESK_Y, DESK_TOP
    for sx in (-1, 1):
        B.box((sx * 1.15, y + 0.05, top / 2 - 0.05), (0.26, 0.74, top - 0.1), M["wood"], 0.03)
        B.box((sx * 1.15, y + 0.05, 0.06), (0.4, 0.9, 0.12), M["wood_dark"], 0.02)
        B.box((sx * 1.15, y - 0.33, top / 2 - 0.02), (0.16, 0.03, top - 0.45), M["wood_light"], 0.01)
    B.box((0, y + 0.1, top - 0.36), (2.1, 0.06, 0.5), M["wood_dark"], 0.01)
    B.box((0, y - 0.3, top - 0.36), (2.06, 0.04, 0.44), M["wood"], 0.01)
    for sx in (-0.62, 0.0, 0.62):  # panels on the front, a brass boss in each
        B.box((sx, y - 0.325, top - 0.36), (0.5, 0.02, 0.32), M["wood_light"], 0.02)
        B.cyl((sx, y - 0.34, top - 0.36), 0.05, 0.02, M["brass"], rot=(R(90), 0, 0), verts=8)
    dm = Matrix.Translation((0, y, top)) @ Matrix.Rotation(R(DESK_TILT), 4, "X")

    def put(o):
        """Sets a thing made in the top's own space onto the sloped top."""
        return place(o, dm)

    put(B.box((0, 0, -0.035), (2.7, 0.92, 0.07), M["wood"], 0.015))
    put(B.box((0, -0.47, 0.0), (2.7, 0.03, 0.05), M["wood_light"], 0.008))  # the lip that stops a book sliding
    for sx in (-1.3, 1.3):
        put(B.box((sx, 0, -0.03), (0.06, 0.94, 0.09), M["brass"], 0.01))
    # the ledger, open: a cover, two blocks of leaves that rise to the spine, lines of writing
    put(B.box((-0.12, -0.02, 0.012), (0.92, 0.64, 0.024), M["book"][8], 0.008))
    ink, gold = Clay(), Clay()
    for sx in (-1, 1):
        put(B.box((-0.12 + sx * 0.222, -0.02, 0.045), (0.43, 0.6, 0.05), M["paper"], 0.012,
                  rot=(0, R(sx * 3.5), 0)))
        for k in range(13):
            wide = rnd.uniform(0.09, 0.17) if k % 4 != 3 else rnd.uniform(0.03, 0.08)
            row = Vector((-0.12 + sx * 0.225 - (0.17 - wide), 0.22 - k * 0.038, 0.074))
            ink.slab(row, Vector((wide, 0, 0)), Vector((0, 0.008, 0)), Vector((0, 0, 0.002)))
            if k % 4 == 0:
                gold.slab(row - Vector((wide + 0.022, 0, 0)), Vector((0.01, 0, 0)), Vector((0, 0.012, 0)), Vector((0, 0, 0.003)))
    put(B.box((-0.12, -0.02, 0.055), (0.02, 0.6, 0.04), M["paper_old"], 0.006))
    put(B.box((-0.1, -0.36, 0.06), (0.03, 0.2, 0.006), M["wax"], rot=(0, 0, R(8))))  # the marker's ribbon
    # the tide chart: a sheet with its far end still rolled, the tides drawn across it, dividers lying on it
    put(B.box((0.78, -0.06, 0.006), (0.72, 0.56, 0.008), M["paper_old"]))
    put(B.cyl((0.78, 0.24, 0.04), 0.04, 0.76, M["paper_old"], rot=(0, R(90), 0), verts=16))
    put(B.cyl((0.78, 0.24, 0.04), 0.012, 0.86, M["wood_light"], rot=(0, R(90), 0), verts=8))
    for k in range(5):
        pts = [(0.46 + 0.64 * i / 24, -0.28 + 0.1 * k + 0.035 * math.sin(i * 0.5 + k * 1.3) * (1 + 0.3 * k), 0.013)
               for i in range(25)]
        put(B.tube(pts, 0.005, M["ink_blue"] if k % 2 else M["ink"]))
    for i in range(7):
        ink.slab(Vector((0.48 + i * 0.1, -0.31, 0.012)), Vector((0.003, 0, 0)), Vector((0, 0.02, 0)), Vector((0, 0, 0.002)))
    ink.make("writing", M["ink"], dm)
    gold.make("capitals", M["brass"], dm)
    for way in (-1, 1):
        put(rod((0.97, 0.02, 0.03), (0.86 + way * 0.07, -0.2, 0.018), 0.008, M["brass"], 8, r2=0.002))
    put(B.ball((0.97, 0.02, 0.032), 0.017, M["brass"], segs=10))
    # the ink, a rest of styluses, the seal and its wax
    put(B.cyl((0.36, 0.3, 0.05), 0.05, 0.1, M["glass"], verts=16))
    put(B.cyl((0.36, 0.3, 0.105), 0.03, 0.015, M["brass"], verts=12))
    put(B.box((0.5, 0.33, 0.012), (0.2, 0.06, 0.024), M["wood_light"], 0.006))
    for k in range(2):
        put(rod((0.42, 0.33 + 0.012 * k, 0.03 + 0.008 * k), (0.63, 0.31 + 0.03 * k, 0.034), 0.006, M["brass"], 8, r2=0.003))
    put(B.cyl((-0.74, 0.2, 0.05), 0.035, 0.1, M["wood_light"], verts=12))
    put(B.cyl((-0.74, 0.2, 0.012), 0.045, 0.024, M["brass"], verts=12))
    put(B.cyl((-0.86, 0.14, 0.008), 0.05, 0.016, M["wax"], verts=10))
    # books at the viewer's left, with slips marking places in them; an hourglass at the right
    for k, (wide, deep, thick) in enumerate(((0.36, 0.26, 0.07), (0.32, 0.24, 0.055), (0.3, 0.22, 0.06))):
        z = sum(t for _, _, t in ((0.36, 0.26, 0.07), (0.32, 0.24, 0.055), (0.3, 0.22, 0.06))[:k]) + thick / 2
        put(B.box((-1.02, -0.12, z), (wide, deep, thick), M["book"][(k * 3 + 1) % 10], 0.008, rot=(0, 0, R(-8 + 9 * k))))
        put(B.box((-1.02, -0.13, z), (wide - 0.03, deep + 0.004, thick - 0.02), M["paper"], rot=(0, 0, R(-8 + 9 * k))))
        put(B.box((-0.98 + 0.05 * k, -0.27, z), (0.025, 0.07, 0.003), M["wax"] if k % 2 else M["paper"]))
    for z in (0.012, 0.25):
        put(B.cyl((1.13, 0.12, z), 0.062, 0.02, M["brass"], verts=16))
    for sx, sy in ((-0.045, -0.03), (0.045, -0.03), (0, 0.05)):
        put(B.cyl((1.13 + sx, 0.12 + sy, 0.13), 0.006, 0.23, M["brass"], verts=6))
    put(B.cyl((1.13, 0.12, 0.075), 0.045, 0.1, M["glass"], verts=16, r2=0.008))
    put(B.cyl((1.13, 0.12, 0.185), 0.008, 0.1, M["glass"], verts=16, r2=0.045))
    put(B.cyl((1.13, 0.12, 0.05), 0.036, 0.05, M["paper_old"], verts=16, r2=0.01))
    # the lamp, on a stalk at the viewer's left: it is the keeper's light from below
    lx, ly = -1.2, y + 0.3
    lz = top + 0.3 * math.tan(R(DESK_TILT))
    B.cyl((lx, ly, lz + 0.02), 0.09, 0.04, M["brass"], verts=16)
    B.tube([(lx, ly, lz), (lx, ly, lz + 0.3), (lx + 0.06, ly, lz + 0.5), (lx + 0.2, ly, lz + 0.56)], 0.014, M["brass"])
    B.cyl((lx + 0.22, ly, lz + 0.44), 0.16, 0.2, M["shade"], verts=10, r2=0.08, smooth=False)
    o = B.ball((lx + 0.22, ly, lz + 0.4), 0.05, M["flame"], segs=12)
    B.shimmer(o, "warm", 2, 6.0, 0.5)
    B.lamp((lx + 0.22, ly, lz + 0.36), 28, pal("glow", 22), radius=0.06)


def hall(M, rnd):
    """The hall of the stacks: the cases down both sides with a gallery along them, ribs over the
    aisle, lanterns on cords, a runner down the floor, and at the far end the tall slit of a window
    with the dust's cold light in it."""
    B.box((0, 6, -0.2), (26, 34, 0.4), M["stone"])
    for y in (-7.0, -4.6, -2.2, 0.2, 2.6, 5.0, 7.4, 9.8, 12.2, 14.6, 17.0):  # the flags' seams
        B.box((0, y, 0.004), (26, 0.04, 0.012), M["black"])
    for i in range(-10, 11):
        B.box((i * 1.2 + 0.6, 6, 0.004), (0.04, 34, 0.012), M["black"])
    B.box((0, 5.6, 0.012), (2.5, 24.8, 0.024), M["carpet"])
    for sx in (-1, 1):
        B.box((sx * 1.12, 5.6, 0.016), (0.09, 24.8, 0.026), M["brass"])
        B.box((sx * 0.94, 5.6, 0.016), (0.03, 24.8, 0.026), M["paper_old"])
    lumps = {name: Heap() for name in ("paper", "paper_old", "core", "brass")}
    lumps.update({"book%d" % i: Heap() for i in range(10)})
    rows = (-2.5, 1.0, 4.5, 8.0, 11.5, 15.0)
    for side in (-1, 1):
        for y in rows:
            stack(M, lumps, rnd, side, y)
    for name, c in lumps.items():
        m = M["book"][int(name[4:])] if name.startswith("book") else M[name]
        c.make("shelved_" + name, m)
    # the gallery: a walk along the ends of the cases, half way up, with a rail
    for side in (-1, 1):
        B.box((side * 2.95, 6.3, 4.5), (0.9, 21.6, 0.12), M["wood"], 0.02)
        B.box((side * 2.55, 6.3, 4.4), (0.08, 21.6, 0.2), M["wood_light"], 0.02)
        B.box((side * 2.55, 6.3, 5.5), (0.08, 21.6, 0.07), M["wood_light"], 0.02)
        y = -4.4
        while y < 17:
            B.cyl((side * 2.55, y, 5.0), 0.03, 1.0, M["brass"], verts=8)
            y += 0.55
        for y in rows:
            B.box((side * 2.9, y + 0.02, 4.2), (0.7, 0.12, 0.5), M["wood_light"], 0.03, rot=(0, R(side * 30), 0))
    ladder(M, (-2.3, 2.2, 0.0), (-3.25, 4.1, 4.3))
    ladder(M, (2.2, 9.0, 0.0), (3.25, 11.2, 4.3))
    # the ribs over the aisle and the roof above them
    B.box((0, 6, 10.2), (26, 34, 0.4), M["stone_dark"])
    for y in (-0.8, 2.7, 6.2, 9.7, 13.2, 16.7):
        for side in (-1, 1):
            pts = [(side * 3.25 * math.cos(R(a)) ** 0.8, y, 5.6 + 4.2 * math.sin(R(a))) for a in range(0, 91, 10)]
            B.tube(pts, 0.14, M["stone"])
        B.ball((0, y, 9.8), 0.22, M["brass"], segs=12)
    # lanterns on cords down the aisle, lower as they come nearer
    for x, y, z, size in ((-2.05, 0.4, 3.35, 0.8), (2.1, 2.4, 3.6, 0.85), (-2.2, 5.6, 4.0, 0.95), (2.2, 8.4, 4.3, 1.0)):
        lantern(M, x, y, z, 10.0, 120.0, size)
    # the far wall and its window: a slit of the dust's light behind bars of tracery
    B.box((0, 18.2, 5.0), (26, 0.3, 11), M["stone_dark"])
    o = B.box((0, 18.0, 5.6), (2.3, 0.1, 9.6), M["window"])
    B.shimmer(o, "cool", 2, 0.3, 0.7)
    for sx in (-1.3, 1.3):
        B.box((sx, 17.85, 5.2), (0.4, 0.5, 10.4), M["stone"], 0.05)
    for z in (1.6, 3.2, 4.8, 6.4, 8.0):
        B.box((0, 17.9, z), (2.3, 0.14, 0.12), M["stone_dark"])
    B.box((0, 17.9, 5.6), (0.1, 0.14, 9.6), M["stone_dark"])
    B.cyl((0, 17.88, 9.0), 0.75, 0.1, M["stone_dark"], rot=(R(90), 0, 0), verts=24)
    B.lamp((0, 16.6, 6.5), 4200, pal("ice", 11), kind="AREA", size=3.0, rot=(R(-80), 0, 0))
    for i in range(54):  # dust in the window's light
        o = B.ball((rnd.uniform(-2.6, 2.6), rnd.uniform(3.0, 16.0), rnd.uniform(2.6, 8.0)), rnd.uniform(0.012, 0.03),
                   M["mote"], segs=6)
        B.shimmer(o, "cool", 2, rnd.uniform(3.0, 8.0), 2.0)
    # what stands about: instruments, a cart of scrolls, piles of books, a reading table
    armillary(M, (-2.7, 1.9, 1.5), 0.6)
    cart = Clay()
    B.box((2.5, 0.9, 0.55), (0.75, 1.3, 0.06), M["wood_light"], 0.01)
    B.box((2.5, 0.9, 0.22), (0.75, 1.3, 0.05), M["wood_light"], 0.01)
    for sx in (-0.34, 0.34):
        for sy in (-0.6, 0.6):
            B.box((2.5 + sx, 0.9 + sy, 0.42), (0.05, 0.05, 0.84), M["wood"], 0.005)
            B.torus((2.5 + sx, 0.9 + sy, 0.1), 0.09, 0.02, M["iron"], rot=(0, R(90), 0))
    for i in range(16):
        at = Vector((2.5 + rnd.uniform(-0.25, 0.25), 0.9 + rnd.uniform(-0.1, 0.1), 0.64 + 0.1 * (i // 6)))
        cart.coin(at, (rnd.uniform(-0.15, 0.15), 1, 0), rnd.uniform(0.045, 0.06), rnd.uniform(0.9, 1.15), 10)
    cart.make("cart_scrolls", M["paper"])
    for x, y, n in ((-2.25, -0.9, 7), (-1.75, -1.2, 4), (1.75, 5.2, 6), (-2.1, 7.6, 8), (2.3, 3.6, 3), (-1.6, 10.5, 5)):
        z = 0.0
        for k in range(n):
            thick = rnd.uniform(0.06, 0.11)
            B.box((x + rnd.uniform(-0.04, 0.04), y, z + thick / 2), (rnd.uniform(0.34, 0.44), rnd.uniform(0.26, 0.32), thick),
                  M["book"][rnd.randrange(10)], 0.01, rot=(0, 0, R(rnd.uniform(-25, 25))))
            z += thick
    for i in range(9):  # leaves that have fallen
        B.box((rnd.uniform(-2.4, 2.4), rnd.uniform(-2.5, 6.0), 0.03), (0.3, 0.22, 0.004), M["paper"],
              rot=(R(rnd.uniform(-4, 4)), 0, R(rnd.uniform(0, 180))))


def archive():
    """Builds the terrain, its lights and the eye that looks at it."""
    rnd = random.Random(23)
    M = terrain_mats()
    hall(M, rnd)
    desk(M, rnd)
    B.world(pal("vellid", 1), 0.5)
    # the desk lamp's glow on the keeper from below at the viewer's left, the window's cold light
    # from behind, a lantern's from over the other shoulder, and a low fill from before it so that
    # the face is read
    aim = Vector((0, FIGURE_Y, 1.65))
    for at, power, col, size in (((-1.9, -5.3, 1.9), 190, pal("glow", 22), 1.0), ((1.0, 2.6, 4.4), 2100, pal("ice", 11), 2.0),
                                 ((-2.6, -1.4, 3.6), 520, pal("glow", 20), 1.4),
                                 ((1.9, -7.8, 2.9), 170, pal("vellid", 13), 3.5),
                                 ((0.2, -5.6, 0.7), 16, pal("glow", 23), 1.5)):
        rot = (aim - Vector(at)).to_track_quat("-Z", "Y").to_euler()
        B.lamp(at, power, col, kind="AREA", size=size, rot=rot)
    B.camera((0, -9.2, 1.6), look=(0, 0, 1.6), lens=28.0)
    B.lengthen(TERRAIN[1] - 680)  # the floor below, down to the replies of a talk


def lectern(frame=None, samples=72):
    """The Vellid's scene: frame None gives the terrain, lit and shadowed by the keeper standing in
    it but without it (and its shimmer picture); a number gives that frame of the keeper alone,
    cut to its place, clear wherever the hall shows or stands before it."""
    archive()
    terrain = set(bpy.data.objects)
    keeper(frame or 0)
    figure = [o for o in bpy.data.objects if o not in terrain]
    if frame is None:
        for o in figure:
            o.visible_camera = False
        return dict(width=TERRAIN[0], height=TERRAIN[1], samples=samples, shimmer=True)
    for o in terrain:
        if o.type in ("MESH", "CURVE"):
            o.is_holdout = True
    return dict(width=TERRAIN[0], height=TERRAIN[1], samples=samples, clear=True, border=FIGURE)
