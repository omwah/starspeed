"""The Orrow's conversation: a smithy in a hollowed moon, and the smith-captain who speaks there.

rooms.py runs anvil() through views.py: frame None renders the terrain (`anvil`), a number renders
that frame of the speaker alone (`orrow.<frame>`), cut to the speaker's place and clear wherever the
terrain shows. pictures.py reads FRAMES, LOOP and TICKS from here without Blender.

The speaker is a whole body, not a mask: an elder of a forge clan standing at its anvil, seen from
the hips up. Its build is not a human's: the head hangs low and forward under a banded hump, the
brow is three overlapping plates over deep-set eyes, the lower face is two mandible plates with
short ringed tusks (one broken and capped), the forearms are heavier than the upper arms and the
hands have three fingers and a thumb. It wears a singed leather apron, riveted iron pauldrons and
two strands of debt tokens across the chest; one hand rests on a hammer on the anvil, the other
holds a knotted tally cord and does the talking. The furnace lights it from behind on one side and
the tunnel's cold lamp from the other, as they light the hall.
"""
import math
import random

try:
    import bmesh
    import bpy
    from mathutils import Euler, Matrix, Vector, noise

    import blend as B
    from blend import pal
except ImportError:  # read by pictures.py, outside Blender, for the frames' names and their loop
    bpy = None

R = math.radians

# The frames of the speaker's sheet, in order: a name and what the body does in it. `lean`, `yaw`
# and `pitch` are degrees (forward, to the viewer's right, down); `jaw`, `brow`, `breath` and `heat`
# run 0 to 1; `hand` names a pose of the free hand in HANDS.
FRAMES = [
    ("idle", dict()),
    ("breath", dict(breath=1.0, pitch=-2.0, sway=0.6)),
    ("speak", dict(jaw=0.55, hand="offer", pitch=-2.0, breath=0.5, sway=-0.5)),
    ("speak_wide", dict(jaw=1.0, hand="open", yaw=-7.0, pitch=-3.0, breath=0.8, sway=0.8)),
    ("scorn", dict(yaw=26.0, pitch=-7.0, brow=0.7, jaw=0.2, hand="wave_off", breath=1.0, sway=-1.0)),
    ("nod", dict(pitch=15.0, brow=0.45, hand="oath", lean=3.0)),
    ("count", dict(yaw=-16.0, pitch=7.0, jaw=0.3, brow=0.2, hand="count", sway=1.0)),
    ("wronged", dict(lean=11.0, pitch=6.0, brow=1.0, jaw=0.85, hand="fist", heat=1.0, breath=1.0)),
]
# The order the frames are shown in, each for TICKS steps of the talk's scene: it breathes, speaks,
# counts a debt on its cord, nods and looks away. speaker_sprites.py cuts it in two: the frames with
# the jaw open play while the smith speaks, the others while it is silent. The last frame (wronged)
# is in the sheet and not in the loop.
LOOP = [0, 1, 0, 2, 3, 2, 1, 0, 1, 6, 6, 2, 3, 0, 1, 0, 5, 5, 0, 1, 2, 3, 2, 0, 1, 4, 4, 4, 1, 0, 1]
TICKS = 20

TERRAIN = (1920, 820)
FIGURE = (640, 20, 640, 640)  # the speaker's place over the terrain (places.TALK["figure"], doubled)

FIGURE_Y = -3.3  # where the smith stands; the anvil is before it, towards the eye
BODY_TURN = 12.0  # degrees the body is turned to the viewer's right; the head looks back at the eye
ANVIL_Y = -4.5
ANVIL_TOP = 0.78


# ---------------------------------------------------------------------------------------------
# Solids


class Clay:
    """A lump of mesh built up from balls, limbs and lofts, then made one object: fused into a
    single skin when it is given a voxel size, left as its parts when not."""

    def __init__(self):
        self.bm = bmesh.new()

    def blob(self, centre, ax, ay, az, segs=20):
        """An ellipsoid about `centre` with the three half axes given as vectors."""
        m = Matrix((ax, ay, az)).transposed().to_4x4()
        m.translation = centre
        bmesh.ops.create_uvsphere(self.bm, u_segments=segs, v_segments=segs // 2, radius=1.0, matrix=m)

    def ball(self, centre, r, scale=(1, 1, 1), rot=(0, 0, 0), segs=20):
        """An ellipsoid of radius r scaled along its own axes, turned by `rot` (degrees)."""
        q = Euler((R(rot[0]), R(rot[1]), R(rot[2]))).to_matrix()
        self.blob(Vector(centre), q @ Vector((r * scale[0], 0, 0)), q @ Vector((0, r * scale[1], 0)),
                  q @ Vector((0, 0, r * scale[2])), segs)

    def limb(self, a, b, ra, rb, segs=16):
        """A tapering sausage from a to b."""
        a, b = Vector(a), Vector(b)
        n = max(2, int((b - a).length / (0.45 * min(ra, rb))) + 1)
        for i in range(n + 1):
            t = i / n
            r = ra + (rb - ra) * t
            self.ball(a + (b - a) * t, r, segs=segs)

    def loft(self, rings):
        """A closed skin through rings of points (all of one length), capped at both ends."""
        bm = self.bm
        rows = [[bm.verts.new(p) for p in ring] for ring in rings]
        n = len(rows[0])
        for lo, hi in zip(rows, rows[1:]):
            for i in range(n):
                bm.faces.new((lo[i], lo[(i + 1) % n], hi[(i + 1) % n], hi[i]))
        bm.faces.new(list(reversed(rows[0])))
        bm.faces.new(rows[-1])

    def sheet(self, grid):
        """An open skin through a grid of points (rows of one length)."""
        bm = self.bm
        rows = [[bm.verts.new(p) for p in row] for row in grid]
        for lo, hi in zip(rows, rows[1:]):
            for i in range(len(lo) - 1):
                bm.faces.new((lo[i], lo[i + 1], hi[i + 1], hi[i]))

    def patch(self, matrix, radii, lon, lat, taper=0.0, n=14):
        """Part of an ellipsoid's skin, for a curved plate: between two longitudes (degrees round from
        the front towards +x) and two latitudes, the span of longitude narrowed by `taper` at the
        lower latitude; `matrix` places the ellipsoid."""
        grid = []
        for j in range(n + 1):
            v = j / n
            la = R(lat[0] + (lat[1] - lat[0]) * v)
            far = lon[0] + (lon[1] - lon[0]) * (1 - taper * (1 - v))
            row = []
            for i in range(n + 1):
                lo = R(lon[0] + (far - lon[0]) * i / n)
                row.append(matrix @ Vector((radii[0] * math.cos(la) * math.sin(lo), -radii[1] * math.cos(la) * math.cos(lo),
                                            radii[2] * math.sin(la))))
            grid.append(row)
        self.sheet(grid)

    def slab(self, centre, ax, ay, az):
        """A box about `centre` with the three half edges given as vectors."""
        m = Matrix((ax, ay, az)).transposed().to_4x4()
        m.translation = centre
        bmesh.ops.create_cube(self.bm, size=2.0, matrix=m)

    def coin(self, centre, axis, r, thick, sides=16):
        """A disc of `sides` sides about `centre`, facing along `axis`."""
        m = Vector((0, 0, 1)).rotation_difference(Vector(axis).normalized()).to_matrix().to_4x4()
        m.translation = centre
        bmesh.ops.create_cone(self.bm, cap_ends=True, segments=sides, radius1=r, radius2=r, depth=thick, matrix=m)

    def make(self, name, m, matrix=None, voxel=0.0, smooth=0, solid=0.0, bevel=0.0, flat=False):
        """Ends the lump as an object with material m, placed by `matrix`."""
        me = bpy.data.meshes.new(name)
        bmesh.ops.recalc_face_normals(self.bm, faces=self.bm.faces[:])
        self.bm.to_mesh(me)
        self.bm.free()
        o = bpy.data.objects.new(name, me)
        bpy.context.scene.collection.objects.link(o)
        me.materials.append(m)
        if not flat:
            for p in me.polygons:
                p.use_smooth = True
        if voxel:
            md = o.modifiers.new("fuse", "REMESH")
            md.mode = "VOXEL"
            md.voxel_size = voxel
            md.use_smooth_shade = True
            if smooth:
                sm = o.modifiers.new("smooth", "SMOOTH")
                sm.factor = 0.6
                sm.iterations = smooth
        if solid:
            sd = o.modifiers.new("solid", "SOLIDIFY")
            sd.thickness = solid
            sd.offset = 1.0
        if bevel:
            bv = o.modifiers.new("bevel", "BEVEL")
            bv.width = bevel
            bv.segments = 2
            bv.limit_method = "ANGLE"
        if matrix is not None:
            o.matrix_world = matrix
        return o


def place(o, matrix):
    """Puts an object made about the origin of a part into the world by the part's matrix."""
    o.matrix_world = matrix @ o.matrix_basis
    return o


def rod(a, b, r, m, verts=16, r2=None):
    """A round bar from a to b (tapering to r2)."""
    a, b = Vector(a), Vector(b)
    d = b - a
    rot = Vector((0, 0, 1)).rotation_difference(d.normalized()).to_euler()
    return B.cyl((a + b) / 2, r, d.length, m, rot=rot, verts=verts, r2=r2)


def ring(at, axis, major, minor, m):
    """A hoop about `at` whose hole looks along `axis`."""
    rot = Vector((0, 0, 1)).rotation_difference(Vector(axis).normalized()).to_euler()
    return B.torus(Vector(at), major, minor, m, rot=rot)


def shell(centre, radii, rot, cut, m, thick=0.022, rim=None, studs=None, stud_m=None, every=30):
    """A dished plate: the part of an ellipsoid above `cut` (in its own unit sphere), given a
    thickness, with a rolled rim and a row of rivets above it. Returns its objects."""
    q = Euler((R(rot[0]), R(rot[1]), R(rot[2]))).to_matrix().to_4x4()
    m4 = Matrix.Translation(centre) @ q @ Matrix.Diagonal((radii[0], radii[1], radii[2], 1.0))
    bm = bmesh.new()
    bmesh.ops.create_uvsphere(bm, u_segments=40, v_segments=20, radius=1.0)
    bmesh.ops.delete(bm, geom=[v for v in bm.verts if v.co.z < cut - 1e-4], context="VERTS")
    bmesh.ops.transform(bm, matrix=m4, verts=bm.verts[:])
    c = Clay()
    c.bm.free()
    c.bm = bm
    made = [c.make("plate", m, solid=thick)]
    wide = math.sqrt(max(0.0, 1 - cut * cut))
    if rim is not None:
        pts = [m4 @ Vector((wide * math.cos(R(a)), wide * math.sin(R(a)), cut)) for a in range(0, 360, 12)]
        made.append(B.tube(pts, 0.016, rim, cyclic=True))
    if studs:
        up = min(0.95, cut + 0.16)
        w2 = math.sqrt(1 - up * up) * 1.02
        k = Clay()
        for a in range(0, 360, every):
            k.ball(m4 @ Vector((w2 * math.cos(R(a + 15)), w2 * math.sin(R(a + 15)), up * 1.02)), studs, segs=10)
        made.append(k.make("rivets", stud_m))
    return made


# ---------------------------------------------------------------------------------------------
# Materials


def hide_mat(name, dark, light, heat, scale=44.0):
    """The Orrow's hide: slag-grey scales, each a little domed and of its own tone, sooty in the
    seams between them, and in patches the seams glow with the body's heat (`heat`, 0 for none)."""
    m = bpy.data.materials.new(name)
    nt = B._nodes(m)
    new = nt.nodes.new
    out, b, co = new("ShaderNodeOutputMaterial"), new("ShaderNodeBsdfPrincipled"), new("ShaderNodeTexCoord")
    nt.links.new(b.outputs[0], out.inputs[0])
    cell = new("ShaderNodeTexVoronoi")
    cell.inputs["Scale"].default_value = scale
    edge = new("ShaderNodeTexVoronoi")
    edge.feature = "DISTANCE_TO_EDGE"
    edge.inputs["Scale"].default_value = scale
    big = new("ShaderNodeTexNoise")
    big.inputs["Scale"].default_value = 2.4
    big.inputs["Detail"].default_value = 3.0
    fine = new("ShaderNodeTexNoise")
    fine.inputs["Scale"].default_value = 90.0
    for n in (cell, edge, big, fine):
        nt.links.new(co.outputs["Object"], n.inputs["Vector"])
    # each scale's own tone, between the dark and the light of the hide
    tone = new("ShaderNodeMix")
    tone.data_type = "RGBA"
    tone.inputs[6].default_value = B.lin(dark)
    tone.inputs[7].default_value = B.lin(light)
    slabs = new("ShaderNodeTexVoronoi")  # larger slabs of darker and lighter hide under the scales
    slabs.inputs["Scale"].default_value = scale * 0.16
    nt.links.new(co.outputs["Object"], slabs.inputs["Vector"])
    both = new("ShaderNodeMix")
    both.data_type = "RGBA"
    both.inputs[0].default_value = 0.5
    nt.links.new(cell.outputs["Color"], both.inputs[6])
    nt.links.new(slabs.outputs["Color"], both.inputs[7])
    nt.links.new(both.outputs[2], tone.inputs[0])
    worn = new("ShaderNodeMix")
    worn.data_type = "RGBA"
    worn.blend_type = "MULTIPLY"
    worn.inputs[0].default_value = 0.55
    nt.links.new(tone.outputs[2], worn.inputs[6])
    nt.links.new(fine.outputs[0], worn.inputs[7])
    # the seams: 1 in them, 0 on the scales
    seam = new("ShaderNodeValToRGB")
    seam.color_ramp.elements[0].position, seam.color_ramp.elements[0].color = 0.0, (1, 1, 1, 1)
    seam.color_ramp.elements[1].position, seam.color_ramp.elements[1].color = 0.045, (0, 0, 0, 1)
    nt.links.new(edge.outputs["Distance"], seam.inputs[0])
    soot = new("ShaderNodeMix")
    soot.data_type = "RGBA"
    soot.inputs[7].default_value = B.lin((24, 19, 18))
    nt.links.new(seam.outputs[0], soot.inputs[0])
    nt.links.new(worn.outputs[2], soot.inputs[6])
    nt.links.new(soot.outputs[2], b.inputs["Base Color"])
    b.inputs["Roughness"].default_value = 0.62
    bump = new("ShaderNodeBump")
    bump.inputs["Strength"].default_value = 0.55
    bump.inputs["Distance"].default_value = 0.02
    dome = new("ShaderNodeValToRGB")
    dome.color_ramp.elements[0].position = 0.0
    dome.color_ramp.elements[1].position = 0.22
    nt.links.new(edge.outputs["Distance"], dome.inputs[0])
    nt.links.new(dome.outputs[0], bump.inputs["Height"])
    nt.links.new(bump.outputs[0], b.inputs["Normal"])
    if heat:
        patch = new("ShaderNodeValToRGB")
        patch.color_ramp.elements[0].position = 0.6
        patch.color_ramp.elements[1].position = 0.74
        nt.links.new(big.outputs[0], patch.inputs[0])
        glow = new("ShaderNodeMath")
        glow.operation = "MULTIPLY"
        nt.links.new(seam.outputs[0], glow.inputs[0])
        nt.links.new(patch.outputs[0], glow.inputs[1])
        strength = new("ShaderNodeMath")
        strength.operation = "MULTIPLY"
        strength.inputs[1].default_value = heat
        nt.links.new(glow.outputs[0], strength.inputs[0])
        b.inputs["Emission Color"].default_value = B.lin(pal("glow", 14))
        nt.links.new(strength.outputs[0], b.inputs["Emission Strength"])
    return m


def figure_mats(heat):
    """What the smith is made of and wears."""
    return {
        "hide": hide_mat("hide", (76, 68, 66), (134, 122, 114), 1.0 + 4.0 * heat),
        "hide_arm": hide_mat("hide_arm", (72, 64, 62), (128, 114, 106), 2.0 + 6.0 * heat, 50.0),
        "hide_head": hide_mat("hide_head", (82, 72, 70), (142, 128, 118), 0.4 + 3.0 * heat, 56.0),
        "horn": B.mat("horn", (112, 98, 82), 0.38, bump=0.3, bscale=30, wear=(150, 132, 104), wscale=7.0,
                      wamount=0.6, grain=0.35),
        "plate": B.mat("mandible", (112, 98, 82), 0.42, bump=0.25, bscale=40, wear=(70, 58, 50), wscale=5.0,
                       wamount=0.58, grain=0.4),
        "tusk": B.mat("tusk", (190, 168, 128), 0.35, bump=0.15, bscale=50, wear=(96, 72, 50), wscale=9.0,
                      wamount=0.6, grain=0.3),
        "scar": B.mat("scar", (176, 150, 132), 0.7),
        "dark": B.mat("mouth", (8, 5, 5), 0.9),
        "eye": B.mat("eye", (12, 9, 8), 0.06),
        "iris": B.glow("iris", pal("glow", 16), 0.9 + 2.4 * heat),
        "pupil": B.mat("pupil", (4, 3, 3), 0.1),
        "leather": B.mat("leather", pal("paint", 5), 0.78, bump=0.5, bscale=38, wear=pal("paint", 2), wscale=2.6,
                         wamount=0.54, grain=0.55),
        "strap": B.mat("strap", pal("paint", 3), 0.7, bump=0.4, bscale=60, wear=pal("paint", 6), wscale=8.0,
                       wamount=0.62, grain=0.4),
        "iron": B.mat("plate_iron", pal("grey", 7), 0.5, 0.8, bump=0.35, bscale=45, wear=pal("orrow", 4), wscale=5.0,
                      wamount=0.63, grain=0.4),
        "iron_dark": B.mat("iron_dark", pal("grey", 3), 0.5, 0.8, bump=0.3, bscale=50, grain=0.4),
        "steel": B.mat("worn_steel", pal("grey", 9), 0.3, 0.9, bump=0.15, bscale=70, grain=0.25),
        "brass": B.mat("token_brass", pal("glow", 19), 0.38, 0.85, wear=pal("paint", 4), wscale=14.0, wamount=0.6,
                       grain=0.3),
        "copper": B.mat("token_copper", pal("paint", 9), 0.4, 0.85, wear=pal("sesh", 5), wscale=12.0, wamount=0.64,
                        grain=0.3),
        "cord": B.mat("cord", pal("paint", 9), 0.85, bump=0.4, bscale=120),
        "wood": B.mat("haft", pal("paint", 6), 0.6, bump=0.3, bscale=30, wear=pal("paint", 3), wscale=3.0,
                      wamount=0.5, grain=0.5),
    }


# ---------------------------------------------------------------------------------------------
# The body


# The trunk's girth by height: (height, middle's y, half width, half depth). The front is -y. It
# widens to the shoulders and then narrows into the hump, which leans back over the head.
GIRTH = [(0.10, 0.05, 0.45, 0.38), (0.70, 0.02, 0.49, 0.44), (1.00, 0.00, 0.51, 0.46), (1.40, -0.04, 0.58, 0.50),
         (1.72, -0.02, 0.64, 0.52), (2.0, 0.08, 0.56, 0.5), (2.3, 0.2, 0.44, 0.42), (2.5, 0.27, 0.26, 0.24)]


def girth(z, breath=0.0):
    """The trunk's middle and half sizes at height z; `breath` swells the chest."""
    rows = GIRTH
    z = max(rows[0][0], min(rows[-1][0], z))
    for lo, hi in zip(rows, rows[1:]):
        if z <= hi[0]:
            t = (z - lo[0]) / (hi[0] - lo[0])
            t = t * t * (3 - 2 * t)
            cy, rx, ry = (lo[k] + (hi[k] - lo[k]) * t for k in (1, 2, 3))
            swell = 1.0 + 0.03 * breath * max(0.0, 1 - abs(z - 1.5) / 0.6)
            return cy, rx * swell, ry * swell
    return rows[-1][1:]


def trunk_at(theta, z, off=0.0, breath=0.0):
    """A place on the trunk: `theta` degrees round from the front towards the viewer's right, at
    height z, `off` out from the hide."""
    cy, rx, ry = girth(z, breath)
    c, s = math.cos(R(theta)), math.sin(R(theta))
    e = 2 / 2.6
    return Vector((math.copysign(abs(s) ** e, s) * (rx + off), cy - math.copysign(abs(c) ** e, c) * (ry + off), z))


def facing(theta):
    """The turn that makes a thing made facing the front face out from the trunk at `theta`."""
    return Matrix.Rotation(R(theta), 4, "Z")


def elbow(shoulder, wrist, upper, fore, pole):
    """Where the elbow is, and where the wrist ends up if the arm cannot reach it."""
    d = wrist - shoulder
    reach = min(d.length, (upper + fore) * 0.995)
    dn = d.normalized()
    a = (upper * upper - fore * fore + reach * reach) / (2 * reach)
    h = math.sqrt(max(0.0, upper * upper - a * a))
    p = Vector(pole)
    p = (p - dn * p.dot(dn)).normalized()
    return shoulder + dn * a + p * h, shoulder + dn * reach


def hand(skin, horn, wrist, fwd, palm, curls, thumb_side, spread=0.0, thumb=35.0):
    """A hand of three fingers and a thumb. `fwd` points from the wrist to the knuckles, `palm` out
    of the palm; `curls` are the fingers' bends in degrees from the thumb's side outwards;
    `thumb_side` is +1 or -1 along fwd x palm. Nails go to `horn`."""
    f = Vector(fwd).normalized()
    n = Vector(palm)
    n = (n - f * n.dot(f)).normalized()
    s = f.cross(n) * thumb_side
    skin.blob(wrist + f * 0.11, f * 0.135, s * 0.12, n * 0.062)
    skin.ball(wrist, 0.10, segs=14)
    for i, curl in zip((1, 0, -1), curls):
        at = wrist + f * 0.21 + s * (i * 0.08) - n * 0.012
        d0 = (f + s * (i * spread * 0.3)).normalized()
        angle, r = 0.0, 0.052
        for k, (length, part) in enumerate(((0.12, 0.85), (0.09, 1.0), (0.07, 0.7))):
            angle += R(curl * part)
            d = d0 * math.cos(angle) + n * math.sin(angle)
            skin.limb(at, at + d * length, r, r * 0.88, segs=12)
            at, r = at + d * length, r * 0.88
        back = n * math.cos(angle) - d0 * math.sin(angle)
        horn.blob(at - back * 0.022 - d * 0.012, d * 0.04, s * 0.03, back * 0.018, segs=12)
    # the thumb
    at = wrist + f * 0.07 + s * 0.105
    d0 = (s * 0.75 + f * 0.6).normalized()
    angle, r = 0.0, 0.055
    for length in (0.11, 0.08):
        angle += R(thumb)
        d = d0 * math.cos(angle) + n * math.sin(angle)
        skin.limb(at, at + d * length, r, r * 0.85, segs=12)
        at, r = at + d * length, r * 0.85
    back = n * math.cos(angle) - d0 * math.sin(angle)
    horn.blob(at - back * 0.024 - d * 0.012, d * 0.04, f.cross(d).normalized() * 0.03, back * 0.018, segs=12)


def arm(skin, horn, shoulder, wrist, pole):
    """An upper arm and a heavier forearm with a row of scutes along its outside; returns the elbow
    and the wrist it reached."""
    el, wr = elbow(shoulder, wrist, 0.6, 0.6, pole)
    skin.ball(shoulder, 0.27)
    skin.limb(shoulder, el, 0.205, 0.17)
    skin.ball(el, 0.175)
    skin.limb(el, wr, 0.185, 0.12)
    skin.ball(el + (wr - el) * 0.3, 0.205, segs=16)
    along = (wr - el).normalized()
    out = Vector(pole)
    out = (out - along * out.dot(along)).normalized()
    across = along.cross(out)
    for k in range(5):
        t = 0.08 + 0.15 * k
        r = 0.2 - 0.075 * t
        horn.blob(el + (wr - el) * t + out * (r - 0.02), along * 0.085, across * (0.1 - 0.012 * k), out * 0.03, segs=16)
    horn.blob(el - along * 0.02 + out * 0.15, along * 0.1, across * 0.1, out * 0.06, segs=16)
    return el, wr


# The free hand's poses: where the wrist goes (in the body's own space), which way the fingers and
# the palm point, how far each finger bends, the spread of the fingers and the thumb's bend.
HANDS = {
    "hold": dict(wrist=(-0.36, -0.64, 1.16), fwd=(0.55, -0.6, 0.15), palm=(0.4, 0.3, 0.7), curls=(84, 86, 88)),
    "offer": dict(wrist=(-0.46, -0.82, 1.22), fwd=(0.3, -0.9, 0.12), palm=(0.1, 0.0, 1.0), curls=(30, 38, 46),
                  spread=0.4, thumb=12),
    "open": dict(wrist=(-0.56, -0.9, 1.3), fwd=(0.05, -0.95, 0.25), palm=(0.25, 0.1, 1.0), curls=(8, 14, 22),
                 spread=1.0, thumb=5),
    "wave_off": dict(wrist=(-0.7, -0.66, 1.02), fwd=(-0.55, -0.8, -0.1), palm=(0.1, 0.1, -1.0), curls=(14, 22, 34),
                     spread=0.7, thumb=10),
    "oath": dict(wrist=(-0.26, -0.6, 1.36), fwd=(0.95, -0.05, 0.3), palm=(0.0, 1.0, 0.0), curls=(86, 88, 90)),
    "count": dict(wrist=(-0.5, -0.78, 1.42), fwd=(0.2, -0.15, 0.95), palm=(0.55, 0.6, 0.0), curls=(6, 84, 88),
                  thumb=8),
    # (the fist comes down on the anvil: `at` is a place in the hall, not on the body)
    "fist": dict(at=(-0.42, ANVIL_Y + 0.1, ANVIL_TOP + 0.235), fwd=(0.05, -0.1, -1.0), palm=(0.2, 1.0, 0.0),
                 curls=(86, 88, 90)),
}


def head(M, mh, pose, rnd):
    """The head, made about the middle of its skull and placed by `mh`: a long face hung from a
    domed skull. Three brow plates lap over the deep-set eyes, whose pupils are bars; a short nasal
    plate lies between them; and the lower face is two mandible shields of three lames each, which
    part as it speaks, with a short tusk at the foot of each (the one at the viewer's right broken
    and capped). A beard of tally cords hangs under the jaw."""
    jaw, brow = pose.get("jaw", 0.0), pose.get("brow", 0.0)
    skin = Clay()
    skin.ball((0, 0, 0), 1.0, (0.265, 0.30, 0.24))
    skin.ball((0, -0.12, -0.25), 1.0, (0.185, 0.17, 0.3))
    skin.ball((0, -0.1, -0.47 - 0.035 * jaw), 1.0, (0.15, 0.15, 0.11))
    skin.limb((0, 0.08, -0.06), (0, 0.52, -0.1), 0.27, 0.33)
    for side in (-1, 1):  # the lids over and under each eye, and the cheek's ridge
        skin.ball((side * 0.15, -0.25, -0.125), 1.0, (0.08, 0.06, 0.03), rot=(0, side * -6, 0))
        skin.ball((side * 0.2, -0.17, -0.16), 1.0, (0.07, 0.12, 0.05), rot=(0, side * 14, side * -22))
        skin.ball((side * 0.165, -0.03, -0.12), 1.0, (0.115, 0.2, 0.15))  # the jowl, as wide as the brow
    skin.make("head", M["hide_head"], mh, voxel=0.01, smooth=4)
    # the brow: rows of scutes round the front of the skull, each row lapped by the one below and
    # set off from it like bricks, the lowest heavy over the eyes; a frown brings it down
    lames = Clay()
    for k, (lat, off, count) in enumerate((((-3, 27), 0.04, 5), ((22, 50), 0.027, 4), ((45, 72), 0.015, 3),
                                           ((67, 89), 0.006, 1))):
        drop = Matrix.Translation((0, 0, -0.02 * brow if k == 0 else -0.006 * brow))
        span = 228.0 / count if count > 1 else 360.0
        for j in range(count):
            lo = -114 + j * span if count > 1 else -180
            lames.patch(drop, (0.265 + off, 0.3 + off, 0.24 + off), (lo + 1.6, lo + span - 1.6), lat, 0.0, 10)
    lames.make("brow", M["horn"], mh, solid=0.028, bevel=0.007)
    horn = Clay()
    for side in (-1, 1):  # the ridge over each eye, its outer end the lower
        horn.ball((side * 0.15, -0.285, 0.0 - 0.02 * brow), 1.0, (0.115, 0.06, 0.034), rot=(8, side * 9, side * -14),
                  segs=24)
    for i in range(3):  # the plates carry on down the nape
        horn.ball((0, 0.2 + 0.09 * i, 0.13 - 0.06 * i), 1.0, (0.21 + 0.025 * i, 0.13, 0.055), rot=(-30 - 12 * i, 0, 0),
                  segs=32)
    horn.ball((0, -0.3, -0.085), 1.0, (0.04, 0.045, 0.085), rot=(-6, 0, 0), segs=24)  # the nasal plate
    horn.make("ridges", M["horn"], mh)
    plates, tusks, dark, cords, lids = Clay(), Clay(), Clay(), Clay(), Clay()
    for side in (-1, 1):
        # a mandible shield of three lames, the upper lapping the lower, narrowing to the chin: hinged
        # at the back of the jaw, it swings out and down as the mouth opens
        hinge = Matrix.Translation((side * 0.2, 0.0, -0.03 * jaw)) @ Matrix.Rotation(R(side * 12 * jaw), 4, "Z") \
            @ Matrix.Translation((side * -0.2, 0.0, 0.0))
        shield = hinge @ Matrix.Translation((0, -0.07, -0.3)) @ Matrix.Diagonal((side, 1, 1, 1))
        for k, (lat, far, swell) in enumerate((((-4, 26), 82, 1.12), ((-35, -1), 74, 1.06), ((-68, -31), 60, 1.0))):
            plates.patch(shield, (0.2 * swell, 0.24 * swell, 0.33 * swell), (4.5, far), lat, 0.12 if k < 2 else 0.4)
        if side > 0:  # debts it has scored into its own shield: fours struck through
            for j in range(10):
                lo, la = R(24 + 5.5 * (j % 5) + (4 if j % 5 == 4 else 0)), R(17 - 12 * (j // 5))
                p = shield @ Vector((0.228 * math.cos(la) * math.sin(lo), -0.273 * math.cos(la) * math.cos(lo),
                                     0.375 * math.sin(la)))
                out = (hinge.to_3x3() @ Vector((math.sin(lo), -math.cos(lo), 0.1))).normalized()
                up = Vector((0.5 if j % 5 == 4 else 0.0, 0, 1)).normalized()
                dark.slab(p, out.cross(up).normalized() * 0.0035, out * 0.004, up * (0.036 if j % 5 == 4 else 0.024))
        # its tusk, short, down and out from the shield's foot; the right one is broken and capped
        root = hinge @ Vector((side * 0.1, -0.2, -0.53))
        mid = hinge @ Vector((side * 0.135, -0.245, -0.615))
        tip = hinge @ Vector((side * 0.175, -0.285, -0.68))
        tusks.limb(root, mid, 0.046, 0.038, segs=14)
        if side < 0:
            tusks.limb(mid, tip, 0.038, 0.018, segs=14)
        else:
            tip = mid + (tip - mid) * 0.3
            tusks.limb(mid, tip, 0.038, 0.034, segs=14)
            place(rod(tip - (tip - mid).normalized() * 0.03, tip + (tip - mid).normalized() * 0.012, 0.041,
                      M["iron"]), mh)
        along = (mid - root).normalized()
        place(ring(root + along * 0.05, along, 0.048, 0.013, M["brass"]), mh)
        # the eye between its lids, deep under the brow, and a nostril's slit beside the nasal plate
        dark.ball((side * 0.048, -0.318, -0.14), 1.0, (0.011, 0.02, 0.03), rot=(0, side * -14, 0), segs=10)
        at, r = Vector((side * 0.15, -0.258, -0.072)), 0.047
        place(B.ball(at, r, M["eye"], segs=20), mh)
        socket = Matrix.Translation(at)  # the lids: an upper that a frown lowers, and a lower
        lids.patch(socket, (r + 0.008,) * 3, (-95, 95), (21 - 20 * brow, 89), 0.0, 12)
        lids.patch(socket, (r + 0.008,) * 3, (-95, 95), (-89, -27 + 6 * brow), 0.0, 12)
        look = Vector((side * 0.1, -1.0, -0.06)).normalized()
        k = Clay()
        k.coin(at + look * r * 0.78, look, r * 0.66, 0.004, 16)
        k.make("iris", M["iris"], mh)
        k = Clay()
        k.slab(at + look * r * 0.83, Vector((0.021, 0, 0)), look * 0.003, Vector((0, 0, 0.0065)))
        k.make("pupil", M["pupil"], mh)
    dark.ball((0, -0.17, -0.4 - 0.02 * jaw), 1.0, (0.07, 0.12, 0.2), segs=16)
    plates.make("mandibles", M["plate"], mh, solid=0.03, bevel=0.008)
    lids.make("lids", M["hide_head"], mh, solid=0.01)
    tusks.make("tusks", M["tusk"], mh)
    dark.make("dark", M["dark"], mh)
    scar = Clay()  # an old cut across the brow and down the cheek, at the viewer's left
    scar.ball((-0.175, -0.285, 0.1), 1.0, (0.011, 0.02, 0.11), rot=(14, 0, -24), segs=10)
    scar.ball((-0.225, -0.2, -0.16), 1.0, (0.009, 0.02, 0.05), rot=(0, 0, -20), segs=10)
    scar.make("scar", M["scar"], mh)
    # the beard: tally cords from under the jaw, a knot for a debt and a ring at each end
    sway = pose.get("sway", 0.0)
    for k, x in enumerate((-0.09, -0.045, 0.0, 0.045, 0.09)):
        top = Vector((x, -0.13 - 0.03 * (2 - abs(k - 2)), -0.57 - 0.035 * jaw))
        length = (0.15, 0.24, 0.19, 0.26, 0.14)[k]
        end = top + Vector((0.012 * sway, 0.0, -length))
        cords.limb(top, end, 0.009, 0.009, segs=6)
        for j in range(int(length / 0.05)):
            if rnd.random() < 0.75:
                cords.ball(top + (end - top) * ((j + 1) * 0.05 / length), 0.016, segs=8)
        place(B.torus(end - Vector((0, 0, 0.022)), 0.022, 0.007, M["brass"] if k % 2 else M["iron"],
                      rot=(R(90), 0, R(20 * k))), mh)
    cords.make("beard", M["cord"], mh)


def tokens(M, mt, breath, rnd):
    """Two strands of debt tokens across the chest, pauldron to pauldron: a cord with a knot at
    every token and the tokens hanging from it, each a coin, a bar or a pierced square of its own
    metal, lying on the apron."""
    metals = {"brass": Clay(), "iron": Clay(), "copper": Clay(), "steel": Clay()}
    knots = Clay()
    for top, sag, span, count in ((1.6, 0.42, 62.0, 15), (1.56, 0.2, 54.0, 9)):
        pts = []
        for i in range(41):
            t = i / 40
            theta = -span + 2 * span * t
            pts.append(trunk_at(theta, top - sag * math.sin(math.pi * t) ** 0.8, 0.062, breath))
        place(B.tube(pts, 0.013, M["cord"]), mt)
        for j in range(count):
            t = (j + 1) / (count + 1)
            theta = -span + 2 * span * t
            z = top - sag * math.sin(math.pi * t) ** 0.8
            at = trunk_at(theta, z, 0.066, breath)
            knots.ball(at, 0.021, segs=10)
            drop = rnd.uniform(0.045, 0.075)
            q = facing(theta) @ Matrix.Rotation(R(rnd.uniform(-14, 14)), 4, "Y")
            c = trunk_at(theta, z - drop - 0.03, 0.07, breath)
            kind = rnd.choice(("coin", "coin", "bar", "square", "ring"))
            clay = metals[rnd.choice(("brass", "brass", "iron", "copper", "steel"))]
            out, across, down = (q.to_3x3() @ Vector(v) for v in ((0, -1, 0), (1, 0, 0), (0, 0, 1)))
            if kind == "coin":
                clay.coin(c, out, rnd.uniform(0.032, 0.046), 0.012, rnd.choice((6, 8, 18)))
            elif kind == "bar":
                clay.slab(c - down * 0.02, across * 0.017, out * 0.007, down * rnd.uniform(0.045, 0.065))
            elif kind == "square":
                clay.slab(c, across * 0.034, out * 0.007, down * 0.034)
            else:
                place(B.torus(c, 0.03, 0.01, M["brass"], rot=(q @ Matrix.Rotation(R(90), 4, "X")).to_euler()), mt)
            knots.limb(at, c + down * 0.02, 0.006, 0.006, segs=6)
    for name, clay in metals.items():
        clay.make("tokens_" + name, M[name], mt, bevel=0.003, flat=True)
    knots.make("knots", M["cord"], mt)


def trunk(M, mt, pose, rnd):
    """The trunk and what is worn on it: hide, the hump's plates, the apron with its straps and
    belt, the pauldrons and the tokens. Returns the shoulders' places in the trunk's own space."""
    breath = pose.get("breath", 0.0)
    skin = Clay()
    zs = [0.10 + i * 0.045 for i in range(50)]
    skin.loft([[trunk_at(a, z, 0.0, breath) for a in range(0, 360, 10)] for z in zs])
    rise = 0.018 * breath
    shoulders = {side: Vector((side * 0.69, -0.03, 1.78 + rise)) for side in (-1, 1)}
    for side in (-1, 1):
        skin.ball(shoulders[side], 0.28)
        skin.ball((side * 0.42, 0.1, 1.98 + rise), 0.3, (1.2, 1, 0.8))
        skin.limb((side * 0.27, 0.0, 0.5), (side * 0.33, -0.04, -0.2), 0.28, 0.25)
    skin.limb((0, -0.2, 1.84), (0, -0.44, 1.94), 0.32, 0.28)
    skin.make("trunk", M["hide"], mt, voxel=0.018, smooth=6)
    horn = Clay()  # the hump's plates: arches over the back, one behind another, each lapping the next
    for i, (y, top, half) in enumerate(((-0.03, 2.33, 0.6), (0.13, 2.49, 0.635), (0.29, 2.6, 0.63), (0.46, 2.55, 0.57))):
        horn.ball((0.01 * (i % 2), y, 1.72), 1.0, (half, 0.125, top - 1.72), rot=(-7 + 2 * i, 0, 0.8 * (i % 3 - 1)),
                  segs=48)
    horn.make("hump", M["horn"], mt)
    # the apron: a bib that narrows to the collar, then a skirt, singed and patched
    apron = Clay()
    grid = []
    for i in range(60):
        z = 0.12 + i * (1.52 - 0.12) / 59
        wide = 84.0 if z < 1.02 else 84.0 - (84.0 - 54.0) * min(1.0, (z - 1.02) / 0.38) ** 0.8
        grid.append([trunk_at(-wide + 2 * wide * j / 36, z, 0.03, breath) for j in range(37)])
    apron.sheet(grid)
    apron.make("apron", M["leather"], mt, solid=0.022)
    edge = [row[0] for row in grid[14:]] + list(grid[-1]) + [row[-1] for row in reversed(grid[14:])]
    place(B.tube([p + (p - Vector((0, 0.02, p.z))).normalized() * 0.012 for p in edge], 0.016, M["strap"]), mt)
    patch = Clay()
    patch.sheet([[trunk_at(22 + 2.0 * j, 1.0 + 0.02 * i, 0.058, breath) for j in range(11)] for i in range(10)])
    patch.make("patch", M["strap"], mt, solid=0.008)
    studs = Clay()
    for a, z in ((20, 0.985), (44, 0.985), (20, 1.195), (44, 1.195), (-52, 1.48), (52, 1.48)):
        studs.ball(trunk_at(a, z, 0.068, breath), 0.016, segs=10)
    for side in (-1, 1):  # the bib's straps over the shoulders
        pts = [trunk_at(side * (50 + 2.0 * i), 1.49 + 0.075 * i, 0.05, breath) for i in range(9)]
        place(B.tube(pts, 0.03, M["strap"]), mt)
    # the belt, its buckle plate, and tongs hung from it at the viewer's right
    place(B.tube([trunk_at(a, 0.96, 0.066, breath) for a in range(0, 360, 10)], 0.04, M["strap"], cyclic=True), mt)
    buckle = Clay()
    q = facing(-6)
    buckle.slab(trunk_at(-6, 0.96, 0.11, breath), q.to_3x3() @ Vector((0.085, 0, 0)), q.to_3x3() @ Vector((0, 0.012, 0)),
                Vector((0, 0, 0.065)))
    buckle.make("buckle", M["iron"], mt, bevel=0.006, flat=True)
    for a, z in ((-13, 0.99), (1, 0.99), (-13, 0.93), (1, 0.93)):
        studs.ball(trunk_at(a, z, 0.126, breath), 0.013, segs=10)
    studs.make("apron_studs", M["brass"], mt)
    # the pauldrons: three lames of riveted iron on each shoulder, each lapping the one below
    for side in (-1, 1):
        for k, (dx, dz, radii, tilt, cut) in enumerate(((0.19, -0.27, (0.25, 0.29, 0.2), 62, 0.0),
                                                        (0.11, -0.13, (0.29, 0.32, 0.24), 42, -0.05),
                                                        (0.02, 0.03, (0.32, 0.34, 0.27), 20, -0.1))):
            for o in shell(shoulders[side] + Vector((side * dx, 0.0, dz)), radii, (0, side * tilt, 0), cut, M["iron"],
                           rim=M["iron_dark"], studs=0.017 if k else 0.02, stud_m=M["brass"], every=36 if k < 2 else 30):
                place(o, mt)
    tokens(M, mt, breath, rnd)
    return shoulders


def hammer(M, root, head_at, axis):
    """A smith's hammer standing on the anvil: a block head with a worn face and a wooden haft
    along `axis`."""
    q = Vector((0, 0, 1)).rotation_difference(axis).to_matrix().to_4x4()
    m = root @ Matrix.Translation(head_at) @ q
    block = Clay()
    block.slab(Vector((0, 0, 0)), Vector((0.2, 0, 0)), Vector((0, 0.095, 0)), Vector((0, 0, 0.095)))
    block.make("hammer", M["iron_dark"], m, bevel=0.018, flat=True)
    face = Clay()
    for side in (-1, 1):
        face.slab(Vector((side * 0.205, 0, 0)), Vector((0.012, 0, 0)), Vector((0, 0.088, 0)), Vector((0, 0, 0.088)))
    face.make("hammer_face", M["steel"], m, bevel=0.008, flat=True)
    place(B.cyl((0, 0, 0.36), 0.036, 0.9, M["wood"], verts=16, r2=0.03), m)
    place(B.cyl((0, 0, 0.1), 0.044, 0.03, M["iron"], verts=16), m)
    place(B.cyl((0, 0, 0.81), 0.04, 0.03, M["brass"], verts=16), m)


def smith(frame):
    """Builds the speaker in the pose of its frame."""
    pose = FRAMES[frame][1]
    rnd = random.Random(31)
    M = figure_mats(pose.get("heat", 0.0))
    root = Matrix.Translation((0, FIGURE_Y, 0)) @ Matrix.Rotation(R(BODY_TURN), 4, "Z")
    back = root.inverted()  # from the hall's space to the body's
    pivot = Vector((0, 0.05, 0.85))
    lean = Matrix.Translation(pivot) @ Matrix.Rotation(R(pose.get("lean", 0.0)), 4, "X") @ Matrix.Translation(-pivot)
    mt = root @ lean
    shoulders = trunk(M, mt, pose, rnd)
    neck = Matrix.Translation((0, -0.2, 1.86)) @ Matrix.Rotation(R(pose.get("yaw", 0.0) - BODY_TURN), 4, "Z") \
        @ Matrix.Rotation(R(pose.get("pitch", 0.0) + 7.0), 4, "X") @ Matrix.Translation((0, -0.33, 0.13))
    head(M, mt @ neck, pose, rnd)
    # the hammer on the anvil and the hand that rests on it, at the viewer's right
    axis = (back.to_3x3() @ Vector((0.2, 0.34, 0.92))).normalized()
    head_at = back @ Vector((0.4, ANVIL_Y + 0.02, ANVIL_TOP + 0.11))
    hammer(M, root, head_at, axis)
    skin, horn = Clay(), Clay()
    palm = back.to_3x3() @ Vector((-1.0, 0.1, 0.0))
    palm = (palm - axis * palm.dot(axis)).normalized()
    fwd = axis.cross(palm)
    grip = head_at + axis * 0.7
    wrist = grip - palm * 0.105 - fwd * 0.1
    el, wr = arm(skin, horn, lean @ shoulders[1], wrist, (1.0, 0.7, -0.5))
    hand(skin, horn, wr, fwd, palm, (82, 86, 88), -1, thumb=50)
    for t in (0.66, 0.88):  # a bracer: two iron bands and the leather between them
        place(ring(el + (wr - el) * t, wr - el, 0.172 - 0.05 * t, 0.026, M["iron"]), root)
    place(rod(el + (wr - el) * 0.66, el + (wr - el) * 0.88, 0.152, M["strap"], r2=0.132), root)
    # the free hand, with the tally cord wound on its wrist
    h = HANDS[pose.get("hand", "hold")]
    target = back @ Vector(h["at"]) if "at" in h else Vector(h["wrist"])
    el, wr = arm(skin, horn, lean @ shoulders[-1], target, (-1.0, 0.6, -0.6))
    hand(skin, horn, wr, h["fwd"], h["palm"], h["curls"], 1, h.get("spread", 0.0), h.get("thumb", 40.0))
    along = (wr - el).normalized()
    for k in range(3):
        place(ring(wr - along * (0.05 + 0.03 * k), along, 0.116 + 0.006 * k, 0.014, M["cord"]), root)
    skin.make("arms", M["hide_arm"], root, voxel=0.011, smooth=5)
    horn.make("scutes", M["horn"], root)
    tally(M, root, wr - along * 0.06 - Vector((0, 0, 0.115)), pose.get("sway", 0.0), rnd)
    return M


def tally(M, root, top, sway, rnd):
    """The tally cord hanging from the wrist: three strands of knots, a token at the end of each;
    it stops at the anvil if the hand is low."""
    knots, coins = Clay(), Clay()
    floor = ANVIL_TOP + 0.03 if (root @ top).y < ANVIL_Y + 0.4 else 0.3
    for k, length in enumerate((0.5, 0.38, 0.44)):
        length = max(0.06, min(length, top.z - floor))
        dx, dy = (k - 1) * 0.035, (k % 2) * 0.03 - 0.02
        pts = [top + Vector((dx * t + sway * 0.05 * t * t, dy * t, -length * t)) for t in (0, 0.25, 0.5, 0.75, 1.0)]
        place(B.tube(pts, 0.009, M["cord"]), root)
        for j in range(int(length / 0.055)):
            t = (j + 1) * 0.055 / length
            if rnd.random() < 0.72:
                knots.ball(top + Vector((dx * t + sway * 0.05 * t * t, dy * t, -length * t)), 0.017, segs=8)
        coins.coin(pts[-1] - Vector((0, 0, 0.03)), (0.3 * (k - 1), -1, 0), 0.036, 0.011, (6, 18, 8)[k])
    knots.make("tally_knots", M["cord"], root)
    coins.make("tally_tokens", M["brass"], root, bevel=0.003, flat=True)


# ---------------------------------------------------------------------------------------------
# The smithy


def rock_face(origin, u, v, nu, nv, depth, m, seed, freq=0.35):
    """A hewn rock face: a grid from `origin` along u and v, pushed out and in by noise."""
    origin, u, v = Vector(origin), Vector(u), Vector(v)
    n = u.cross(v).normalized()
    grid = []
    for j in range(nv + 1):
        row = []
        for i in range(nu + 1):
            p = origin + u * (i / nu) + v * (j / nv)
            q = p * freq + Vector((seed, seed * 0.7, seed * 1.3))
            h = noise.noise(q) + 0.5 * noise.noise(q * 2.1) + 0.25 * noise.noise(q * 4.3)
            row.append(p + n * depth * h)
        grid.append(row)
    c = Clay()
    c.sheet(grid)
    return c.make("rock", m)


def chain(x, y, bottom, top, m, hook=True):
    """A chain hanging from the vault, with a hook at its end."""
    z, k = bottom + 0.3, 0
    while z < top:
        B.torus((x, y, z), 0.105, 0.03, m, rot=(R(90), 0, R(90) if k % 2 else R(8)))
        z += 0.165
        k += 1
    if hook:
        B.cyl((x, y, bottom + 0.14), 0.035, 0.3, m, verts=10)
        B.tube([(x, y, bottom), (x + 0.02, y, bottom - 0.16), (x + 0.16, y, bottom - 0.26), (x + 0.3, y, bottom - 0.14),
                (x + 0.3, y, bottom - 0.02)], 0.035, m)


def anvil_block(M):
    """The anvil the smith stands at: a horned iron block on a banded stone, its face worn bright,
    with a hot billet and the tongs lying on it."""
    y, top = ANVIL_Y, ANVIL_TOP
    B.box((0, y, 0.17), (1.4, 0.9, 0.34), M["stone"], 0.05)
    for z in (0.08, 0.27):
        B.box((0, y, z), (1.45, 0.95, 0.05), M["iron"], 0.01)
    B.box((0, y, 0.4), (1.05, 0.62, 0.12), M["iron_worn"], 0.03)
    B.box((0, y, 0.52), (0.62, 0.42, 0.18), M["iron_worn"], 0.04)
    B.box((0.05, y, top - 0.085), (1.34, 0.56, 0.17), M["iron_worn"], 0.03)
    B.box((0.05, y, top - 0.004), (1.3, 0.52, 0.008), M["face"], 0.003)
    B.cyl((-0.9, y, top - 0.08), 0.08, 0.6, M["iron_worn"], rot=(0, R(-90), 0), r2=0.012, verts=24)
    B.box((0.6, y + 0.12, top - 0.002), (0.06, 0.06, 0.01), M["black"])
    # the billet and the tongs that hold it, at the viewer's left
    o = B.box((-0.3, y - 0.06, top + 0.026), (0.3, 0.06, 0.05), M["billet"], 0.01, rot=(0, 0, R(-14)))
    B.shimmer(o, "warm", 0, 3.0, 0.6)
    B.lamp((-0.3, y - 0.08, top + 0.2), 9, pal("glow", 15), radius=0.1)
    for side in (-1, 1):
        rod((-0.42, y - 0.03 + side * 0.03, top + 0.03), (-0.5, y - 0.01 + side * 0.012, top + 0.04), 0.016,
            M["iron_dark"], 8)
        rod((-0.5, y - 0.01 + side * 0.012, top + 0.04), (-0.98, y - 0.2 + side * 0.07, top + 0.025), 0.013,
            M["iron_dark"], 8)
    B.cyl((-0.5, y - 0.01, top + 0.04), 0.024, 0.045, M["brass"], verts=10)


def furnace(M, rnd):
    """The furnace at the back, to the viewer's left: a banded drum under a hood, its mouth open
    towards the anvil, a crucible hung before it and the sparks it throws."""
    fx, fy = -4.6, 11.6
    B.cyl((fx, fy, 2.7), 2.5, 5.4, M["brick"], verts=40)
    for z in (0.5, 2.3, 4.1, 5.3):
        B.torus((fx, fy, z), 2.52, 0.11, M["iron"])
    B.cyl((fx, fy, 6.5), 2.75, 2.4, M["iron"], verts=40, r2=0.95)
    B.cyl((fx, fy, 9.2), 0.95, 3.4, M["iron"], verts=24)
    turn = R(-17)
    d = Vector((math.sin(-turn), -math.cos(turn), 0))
    at = Vector((fx, fy, 0)) + d * 2.3
    portal = B.box((at.x, at.y, 1.7), (2.7, 0.9, 3.2), M["iron"], 0.06, rot=(0, 0, turn))
    B.cut(portal, (at.x + d.x * 0.3, at.y + d.y * 0.3, 1.75), (1.8, 1.4, 2.1), rot=(0, 0, turn))
    fire = B.box((at.x - d.x * 0.25, at.y - d.y * 0.25, 1.75), (1.9, 0.1, 2.2), M["fire"], rot=(0, 0, turn))
    B.shimmer(fire, "warm", 2, 0.45, 0.9)
    side = Vector((d.y, -d.x, 0))
    for i in range(5):  # the fire bars across the foot of the mouth
        p = at + d * 0.42 + side * (-0.7 + i * 0.35)
        B.cyl((p.x, p.y, 1.0), 0.05, 0.75, M["iron_dark"], verts=8)
    for i in range(-4, 5):
        for z in (0.35, 3.05):
            p = at + d * 0.46 + side * (i * 0.3)
            B.ball((p.x, p.y, z), 0.05, M["iron_light"], segs=10)
    p = at + d * 0.8
    B.box((p.x, p.y, 0.3), (3.0, 1.4, 0.6), M["brick"], 0.05, rot=(0, 0, turn))
    p = at + d * 1.6
    B.lamp((p.x, p.y, 1.9), 7500, pal("glow", 15), radius=0.9)
    # the crucible on its chain
    cx, cy = -2.5, 8.6
    B.cyl((cx, cy, 2.0), 0.5, 0.9, M["iron_dark"], verts=24, r2=0.62)
    o = B.cyl((cx, cy, 2.44), 0.56, 0.03, M["fire"], verts=24)
    B.shimmer(o, "warm", 0, 1.2, 1.0)
    B.torus((cx, cy, 2.62), 0.6, 0.035, M["iron"], rot=(R(90), 0, 0))
    chain(cx, cy, 3.2, 9.0, M["iron"], hook=False)
    B.lamp((cx, cy, 2.9), 160, pal("glow", 17), radius=0.3)
    # sparks: they rise from the mouth and from the crucible
    for i in range(46):
        src = at + d * rnd.uniform(0.4, 3.4) if i % 3 else Vector((cx, cy, 2.0))
        p = src + Vector((rnd.uniform(-1.3, 1.3), rnd.uniform(-0.6, 0.6), rnd.uniform(0.6, 4.6)))
        o = B.ball(p, rnd.uniform(0.022, 0.05), M["spark"], segs=8)
        B.shimmer(o, "warm", 2, rnd.uniform(4.0, 9.0), 3.0)


def gun_heap(M, rnd, at):
    """The guns brought to be melted: a heap of barrels and stocks beside the furnace."""
    for i in range(22):
        a = R(rnd.uniform(0, 180))
        tilt = R(rnd.uniform(-22, 22))
        p = Vector((at[0] + rnd.uniform(-0.9, 0.9), at[1] + rnd.uniform(-0.7, 0.7), 0.12 + 0.11 * (i % 5)))
        d = Vector((math.cos(a) * math.cos(tilt), math.sin(a) * math.cos(tilt), math.sin(tilt)))
        length = rnd.uniform(1.3, 2.0)
        rod(p - d * length * 0.5, p + d * length * 0.5, 0.05, M["iron_light"] if i % 3 else M["iron_dark"], 10)
        rot = Vector((1, 0, 0)).rotation_difference(d).to_euler()
        q = p - d * length * 0.45
        B.box(q, (0.55, 0.11, 0.17), M["stock"], 0.02, rot=rot)
        q = p - d * length * 0.12
        B.box(q, (0.36, 0.09, 0.12), M["iron_dark"], 0.015, rot=rot)


def hall(M, rnd):
    """The hall hewn out of the moon: its rock, the iron ribs that hold it, the piers with their
    caged embers, the runnel of slag down the floor and the cold tunnel at the back."""
    B.box((0, 4, -0.2), (22, 30, 0.4), M["floor"])
    for y in (-6.5, -3.4, -0.6, 2.6, 6.0, 9.6, 13.4):  # the flags' seams
        B.box((0, y, 0.004), (22, 0.05, 0.012), M["black"])
    for i, x in enumerate((-7.2, -5.1, -1.8, 1.4, 3.6, 6.4)):
        for j, y0 in enumerate((-6.5, -3.4, -0.6, 2.6, 6.0, 9.6)):
            B.box((x + 0.5 * ((i + j) % 2), y0 + 1.6, 0.004), (0.05, 3.4, 0.012), M["black"])
    rock_face((-11, 16.2, -0.5), (22, 0, 0), (0, 0, 11), 44, 22, 0.7, M["rock"], 3.0)
    rock_face((-8.9, -10, -0.5), (0, 26.5, 0), (0, 0, 11), 50, 22, 0.6, M["rock"], 7.0)
    rock_face((8.9, 16.5, -0.5), (0, -26.5, 0), (0, 0, 11), 50, 22, 0.6, M["rock"], 11.0)
    rock_face((-11, 16.5, 9.2), (22, 0, 0), (0, -26.5, 0), 40, 40, 0.8, M["rock"], 5.0)
    for y in (0.5, 6.5, 12.5):  # the ribs
        B.torus((0, y, 0.2), 8.2, 0.3, M["iron"], rot=(R(90), 0, 0))
        for a in range(8, 180, 9):
            B.ball((8.2 * math.cos(R(a)), y - 0.3, 0.2 + 8.2 * math.sin(R(a))), 0.07, M["iron_light"], segs=8)
    for side in (-1, 1):  # the piers, and a caged ember on each
        for k, y in enumerate((-1.6, 4.4, 10.4)):
            if side < 0 and k == 2:
                continue
            x = side * 7.1
            B.box((x, y, 4.5), (1.5, 1.5, 9.4), M["rock_dark"], 0.1)
            B.box((x, y, 0.45), (1.9, 1.9, 0.9), M["iron"], 0.06)
            B.box((x, y, 3.6), (1.62, 1.62, 0.32), M["iron"], 0.04)
            lx = x - side * 0.95
            B.box((lx + side * 0.1, y, 2.75), (0.3, 0.18, 0.1), M["iron_dark"], 0.01)
            o = B.ball((lx, y, 2.5), 0.13, M["ember"], segs=16)
            B.shimmer(o, "warm", 2, 3.0, 1.5)
            B.cyl((lx, y, 2.5), 0.19, 0.46, M["cage"], verts=8, smooth=False)
            B.lamp((lx - side * 0.25, y, 2.5), 70, pal("glow", 16), radius=0.15)
    # the runnel: slag runs from the furnace down the hall to the moulds
    a, b = Vector((-3.55, 8.8, 0)), Vector((-3.3, -0.4, 0))
    turn = math.atan2(b.x - a.x, -(b.y - a.y))
    mid = (a + b) / 2
    o = B.box((mid.x, mid.y, 0.05), (0.34, (b - a).length, 0.05), M["fire"], rot=(0, 0, -turn + math.pi))
    B.shimmer(o, "warm", 1, 0.5, 0.6)
    for s in (-1, 1):
        B.box((mid.x + s * 0.26, mid.y, 0.06), (0.16, (b - a).length + 0.2, 0.14), M["iron_dark"], 0.02,
              rot=(0, 0, -turn + math.pi))
    for t in (0.2, 0.75):
        p = a + (b - a) * t
        B.lamp((p.x, p.y, 0.5), 150, pal("glow", 15), radius=0.4)
    tray = B.box((b.x, b.y - 0.75, 0.09), (1.5, 1.1, 0.18), M["iron_dark"], 0.02)
    for i in range(3):
        B.cut(tray, (b.x - 0.45 + i * 0.45, b.y - 0.75, 0.16), (0.3, 0.8, 0.14))
        o = B.box((b.x - 0.45 + i * 0.45, b.y - 0.75, 0.12), (0.3, 0.8, 0.04), M["fire"] if i < 2 else M["iron_light"])
        if i < 2:
            B.shimmer(o, "warm", 1, 1.0, 0.8)
    # the tunnel out to the moon's face: a cold lamp over a riveted door frame
    tx = 4.4
    frame = B.box((tx, 15.6, 2.3), (3.6, 1.0, 5.0), M["iron"], 0.08)
    B.cut(frame, (tx, 15.4, 2.0), (2.5, 2.0, 4.0))
    B.box((tx, 15.95, 2.0), (2.6, 0.1, 4.1), M["tunnel"])
    for s in (-1, 1):
        o = B.box((tx + s * 0.95, 15.85, 2.1), (0.12, 0.06, 3.4), M["cold"])
        B.shimmer(o, "cool", 2, 0.35)
    for i in range(7):
        for s in (-1, 1):
            B.ball((tx + s * 1.55, 15.05, 0.4 + i * 0.6), 0.07, M["iron_light"], segs=8)
    B.lamp((tx, 14.6, 2.6), 2600, pal("ice", 9), radius=0.6)
    # a quench trough, a rack of tools and a stack of pigs at the viewer's right
    trough = B.box((3.5, 0.9, 0.4), (2.3, 1.0, 0.8), M["iron_worn"], 0.04)
    B.cut(trough, (3.5, 0.9, 0.55), (2.1, 0.8, 0.7))
    B.box((3.5, 0.9, 0.66), (2.1, 0.8, 0.02), M["water"])
    for x in (2.55, 5.3):
        B.box((x, 4.6, 1.4), (0.14, 0.14, 2.8), M["iron_dark"], 0.01)
    B.box((3.92, 4.6, 2.7), (3.0, 0.12, 0.12), M["iron_dark"], 0.01)
    for i in range(7):
        x = 2.85 + i * 0.36
        length = 1.1 + 0.25 * ((i * 5) % 3)
        B.cyl((x, 4.56, 2.64 - length / 2), 0.03, length, M["iron_light"] if i % 2 else M["iron"], verts=8)
        if i % 3 == 0:
            B.box((x, 4.56, 2.64 - length), (0.26, 0.12, 0.14), M["iron_dark"], 0.015)
        else:
            B.box((x, 4.56, 2.64 - length), (0.06, 0.05, 0.3), M["iron"], 0.01)
    for row in range(4):
        for i in range(4 - row):
            B.box((2.2 + i * 0.5 + row * 0.25, 7.6, 0.11 + row * 0.2), (0.44, 1.2, 0.18), M["pig"], 0.04)
    for cx, cy, bottom in ((-2.0, 2.2, 3.5), (2.3, 3.3, 3.9), (-5.6, 3.5, 3.0), (5.9, 7.5, 3.4), (1.2, 9.0, 4.4)):
        chain(cx, cy, bottom, 9.0, M["iron"])


def terrain_mats():
    """What the smithy is made of."""
    return {
        "rock": B.mat("rock", (74, 44, 38), 0.9, bump=0.9, bscale=5, wear=(34, 22, 22), wscale=1.2, wamount=0.5,
                      grain=0.6),
        "rock_dark": B.mat("rock_dark", (58, 36, 32), 0.9, bump=0.8, bscale=7, wear=(30, 20, 20), wscale=1.6,
                           wamount=0.5, grain=0.6),
        "floor": B.mat("floor", (62, 42, 38), 0.75, bump=0.5, bscale=9, wear=(26, 18, 18), wscale=0.9, wamount=0.52,
                       grain=0.55),
        "stone": B.mat("stone", (86, 66, 58), 0.85, bump=0.7, bscale=12, wear=(44, 32, 30), wscale=3.0, wamount=0.55,
                       grain=0.5),
        "brick": B.mat("brick", (92, 50, 36), 0.85, bump=0.8, bscale=10, wear=(40, 24, 22), wscale=2.2, wamount=0.5,
                       grain=0.6),
        "iron": B.mat("iron", pal("grey", 4), 0.48, 0.8, bump=0.3, bscale=22, wear=pal("orrow", 3), wscale=3.0,
                      wamount=0.6, grain=0.4),
        "iron_dark": B.mat("iron_dark", pal("grey", 2), 0.55, 0.75, bump=0.3, bscale=30, grain=0.4),
        "iron_light": B.mat("iron_light", pal("grey", 8), 0.4, 0.85, bump=0.2, bscale=40, grain=0.3),
        "iron_worn": B.mat("iron_worn", pal("grey", 5), 0.45, 0.85, bump=0.4, bscale=26, wear=pal("grey", 2),
                           wscale=4.0, wamount=0.56, grain=0.45),
        "face": B.mat("anvil_face", pal("grey", 10), 0.22, 0.95, bump=0.1, bscale=80, grain=0.2),
        "pig": B.mat("pig", pal("grey", 6), 0.5, 0.8, bump=0.5, bscale=18, grain=0.4),
        "stock": B.mat("stock", pal("paint", 4), 0.65, bump=0.3, bscale=30, grain=0.4),
        "brass": B.mat("brass", pal("glow", 19), 0.4, 0.8, grain=0.3),
        "cage": B.mat("cage", pal("grey", 2), 0.6, 0.7, alpha=0.35),
        "black": B.mat("black", (6, 4, 5), 0.9),
        "water": B.mat("water", (10, 16, 22), 0.05, 0.3),
        "tunnel": B.mat("tunnel", pal("steel", 5), 0.7, emit=0.35, ecol=pal("ice", 6)),
        "fire": B.glow("fire", pal("shimmer_warm", 1), 7.0),
        "billet": B.glow("billet", pal("glow", 13), 1.6),
        "ember": B.glow("ember", pal("glow", 18), 9.0),
        "spark": B.glow("spark", pal("glow", 22), 8.0),
        "cold": B.glow("cold", pal("shimmer_cool", 3), 6.0),
    }


def smithy():
    """Builds the terrain, its lights and the eye that looks at it."""
    rnd = random.Random(17)
    M = terrain_mats()
    hall(M, rnd)
    furnace(M, rnd)
    gun_heap(M, rnd, (-1.9, 6.4))
    anvil_block(M)
    B.world(pal("orrow", 1), 0.35)
    # the furnace's glow on the smith from behind at the viewer's left, the tunnel's cold lamp from
    # the right, and a low fill from before it so that the face is read
    aim = Vector((0, FIGURE_Y, 1.7))
    for at, power, col, size in (((-3.6, 1.2, 2.9), 1300, pal("glow", 16), 1.6), ((3.9, 0.6, 3.4), 1100, pal("ice", 9), 1.4),
                                 ((-1.8, -8.4, 2.6), 330, pal("paint", 13), 4.0),
                                 ((-0.8, 0.4, 5.6), 420, pal("glow", 17), 1.5),
                                 ((2.6, -7.6, 0.9), 40, pal("steel", 11), 3.0)):
        rot = (aim - Vector(at)).to_track_quat("-Z", "Y").to_euler()
        B.lamp(at, power, col, kind="AREA", size=size, rot=rot)
    B.camera((0, -9.2, 1.6), look=(0, 0, 1.6), lens=28.0)
    B.lengthen(TERRAIN[1] - 680)  # the floor below, down to the replies of a talk


def anvil(frame=None, samples=72):
    """The Orrow's scene: frame None gives the terrain, lit and shadowed by the smith standing in
    it but without it (and its shimmer picture); a number gives that frame of the smith alone,
    cut to its place, clear wherever the hall shows or stands before it."""
    smithy()
    terrain = set(bpy.data.objects)
    smith(frame or 0)
    figure = [o for o in bpy.data.objects if o not in terrain]
    if frame is None:
        for o in figure:
            o.visible_camera = False
        return dict(width=TERRAIN[0], height=TERRAIN[1], samples=samples, shimmer=True)
    for o in terrain:
        if o.type in ("MESH", "CURVE"):
            o.is_holdout = True
    return dict(width=TERRAIN[0], height=TERRAIN[1], samples=samples, clear=True, border=FIGURE)
