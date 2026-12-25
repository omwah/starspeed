"""The ark's plain automatons, built in code for Blender: one jointed model, eight of them (KINDS), told apart by old
paint and by what they carry (automaton_kit.py). Built once as rigid parts on bones; pose() then sets the bones, so a clip needs no rebuild.

Its own space: feet at z 0, looking along -y, 1.83 units tall."""
import math

import bpy
from mathutils import Matrix, Vector

import blend as B
from blend import pal

V = Vector
UP = V((0, 0, 1))
HIP, SHOULDER = 0.095, 0.262
THIGH, SHIN, ANKLE = 0.42, 0.40, 0.075
UPPER, FORE = 0.36, 0.35
WAIST = V((0, 0.0, 0.95))


def enamel(name, col, stain, crack, bare, seed, worn=0.605, cells=17.0):
    """Glazed white worn thin: crazed, stained in patches, and gone to the iron in places."""
    m = bpy.data.materials.new(name)
    m.use_nodes = True
    nt = m.node_tree
    nt.nodes.clear()
    N, L = nt.nodes.new, nt.links.new
    out, b = N("ShaderNodeOutputMaterial"), N("ShaderNodeBsdfPrincipled")
    L(b.outputs[0], out.inputs[0])
    b.inputs["Coat Weight"].default_value = 0.25
    co, mp = N("ShaderNodeTexCoord"), N("ShaderNodeMapping")
    mp.inputs["Location"].default_value = (seed * 3.1, seed * 1.7, seed * 2.3)
    L(co.outputs["Object"], mp.inputs[0])

    def noise(scale, detail):
        n = N("ShaderNodeTexNoise")
        n.inputs["Scale"].default_value, n.inputs["Detail"].default_value = scale, detail
        n.inputs["Roughness"].default_value = 0.65
        L(mp.outputs[0], n.inputs["Vector"])
        return n.outputs[0]

    def ramp(src, a, ca, z, cz):
        r = N("ShaderNodeValToRGB")
        e = r.color_ramp.elements
        e[0].position, e[0].color, e[1].position, e[1].color = a, ca, z, cz
        L(src, r.inputs[0])
        return r.outputs[0]

    def mix(f, a, c):
        x = N("ShaderNodeMix")
        x.data_type = "RGBA"
        L(f, x.inputs[0])
        L(a, x.inputs[6])
        x.inputs[7].default_value = c
        return x.outputs[2]
    k, w = (0, 0, 0, 1), (1, 1, 1, 1)
    base = ramp(noise(7.0, 5.0), 0.42, B.lin(col), 0.72, B.lin(stain))
    v = N("ShaderNodeTexVoronoi")
    v.feature = "DISTANCE_TO_EDGE"
    v.inputs["Scale"].default_value = cells
    L(mp.outputs[0], v.inputs["Vector"])
    base = mix(ramp(v.outputs["Distance"], 0.0, (.7, .7, .7, 1), 0.022, k), base, B.lin(crack))
    gone = ramp(noise(5.0, 9.0), worn, k, worn + 0.025, w)
    base = mix(gone, base, B.lin(bare))
    L(base, b.inputs["Base Color"])
    L(ramp(noise(5.0, 9.0), worn, (.27, .27, .27, 1), worn + 0.03, (.6, .6, .6, 1)), b.inputs["Roughness"])
    L(gone, b.inputs["Metallic"])
    bp = N("ShaderNodeBump")
    bp.inputs["Strength"].default_value = 0.25
    bp.inputs["Distance"].default_value = 0.01
    bp.invert = True
    L(gone, bp.inputs["Height"])
    L(bp.outputs[0], b.inputs["Normal"])
    return m


def seg(a, b, r1, r2=None, m=None, verts=16, bevel=0.0):
    a, b = V(a), V(b)
    d = b - a
    o = B.cyl((a + b) / 2, r1, d.length, m, verts=verts, r2=r2 if r2 not in (None, r1) else None, bevel=bevel)
    o.rotation_euler = d.to_track_quat("Z", "Y").to_euler()
    return o


def loft(rings, mats, bands=None, solid=0.012, cap=False, name="shell"):
    """A skin over closed rings; bands[i] says which of mats lies between ring i and i+1."""
    n = len(rings[0])
    pts = [p for r in rings for p in r]
    faces, mi = [], []
    for i in range(len(rings) - 1):
        for j in range(n):
            k = (j + 1) % n
            faces.append((i * n + j, i * n + k, (i + 1) * n + k, (i + 1) * n + j))
            mi.append(bands[i] if bands else 0)
    if cap:
        faces += [tuple(reversed(range(n))), tuple(range(len(pts) - n, len(pts)))]
        mi += [mi[0], mi[-1]]
    o = B.poly(pts, faces, mats[0], name=name, smooth=True)
    for m in mats[1:]:
        o.data.materials.append(m)
    for p, i in zip(o.data.polygons, mi):
        p.material_index = i
    if solid:
        s = o.modifiers.new("solid", "SOLIDIFY")
        s.thickness, s.offset = solid, 1.0
        b = o.modifiers.new("bevel", "BEVEL")
        b.width, b.segments, b.limit_method, b.angle_limit = 0.004, 2, "ANGLE", math.radians(50)
    return o


def ring(z, a, b, y=0.0, x=0.0, n=40, sq=2.0):
    out = []
    for j in range(n):
        t = 2 * math.pi * j / n
        c, s = math.cos(t), math.sin(t)
        out.append((x + a * math.copysign(abs(c) ** (2 / sq), c), y + b * math.copysign(abs(s) ** (2 / sq), s), z))
    return out


def frame(at, z, front):
    """A bone's matrix: its z along the bone, its -y as near `front` as may be."""
    z = V(z).normalized()
    y = -V(front)
    y = (y - z * y.dot(z)).normalized()
    x = y.cross(z)
    m = Matrix((x, y, z)).transposed().to_4x4()
    m.translation = at
    return m


def joint(s, w, l1, l2, pole):
    """The middle joint of two bones, and the end drawn into reach."""
    s, w = V(s), V(w)
    d = w - s
    if d.length > (l1 + l2) * 0.995:
        d = d.normalized() * (l1 + l2) * 0.995
        w = s + d
    a = (l1 * l1 - l2 * l2 + d.length_squared) / (2 * d.length)
    h = math.sqrt(max(0.0, l1 * l1 - a * a))
    p = V(pole)
    p = (p - d * p.dot(d) / d.length_squared).normalized()
    return s + d.normalized() * a + p * h, w


def hold(o, bone, m):
    """Puts a thing built about the origin into a bone's space at m."""
    o.parent = bone
    o.matrix_basis = m


# The kinds. `paint`: ramp and step of the old paint. Which of the chest's and the head's rings it is on; which
# shoulders and shins (-1 the figure's right, 1 its left); mends: a stapled crack, a plate let in, a bare steel shin.
# `chest`, `head`, `limb`: the same shells and rods, stretched. All share one skeleton.
KINDS = {
    "fitter": dict(paint=("mark", 0), seed=0.0, chestpaint=(3, 4), shins=(1,), crack=True),
    "porter": dict(paint=("stop", 4), seed=5.0, headpaint=(5, 6), shoulders=(1,), steelshin=(-1,), plate=True),
    "loader": dict(paint=("orrow", 13), seed=9.0, chestpaint=(1, 2, 5), shoulders=(-1, 1), chest=(1.36, 1.2, 1.0),
                   head=(1.16, 1.08, 0.8), limb=1.35, plate=True),
    "mender": dict(paint=("sesh", 8), seed=13.0, chestpaint=(5, 6, 7), shins=(-1,), chest=(1.04, 1.0, 1.0)),
    "damage_control": dict(paint=("warden", 6), stain=("steel", 7), seed=17.0, headpaint=(4, 5, 6, 7, 8),
                           shoulders=(-1, 1), shins=(-1, 1)),
    "gardener": dict(paint=("go", 4), seed=21.0, chestpaint=(1, 2), shoulders=(-1,), steelshin=(1,)),
    "sweeper": dict(paint=("ice", 7), seed=25.0, headpaint=(2, 3), shoulders=(-1,), shins=(1,)),
    "surveyor": dict(paint=("grey", 3), seed=29.0, chestpaint=(3, 4, 5, 6), headpaint=(0, 1), chest=(0.8, 0.86, 1.03),
                     head=(0.84, 0.92, 1.12), limb=0.86),
}


class Automaton:
    def __init__(self, name, kind, size=1.0):
        """One of KINDS, `size` times 1.83 units tall."""
        self.name, self.kind, self.size = name, kind, size
        k = self.k = dict(chestpaint=(), headpaint=(), shoulders=(), shins=(), steelshin=(), crack=False, plate=False,
                          chest=(1, 1, 1), head=(1, 1, 1), limb=1.0)
        k.update(KINDS[kind])
        paint, seed = pal(*k["paint"]), k["seed"]
        self.reach = SHOULDER * (1 + (k["chest"][0] - 1) * 0.9)   # the shoulders stand out with the chest
        self.bones = {}
        self.root = self._bone("root")
        white, stain = pal("vellid", 14), pal("paint", 13)
        self.white = enamel(name + "_enamel", white, stain, pal("paint", 7), pal("steel", 5), seed)
        self.paint = enamel(name + "_paint", paint, pal(*k.get("stain", ("paint", 9))), pal("paint", 4), white, seed + 1.3, worn=0.565,
                            cells=11.0)
        self.brass = B.mat("abrass", pal("paint", 11), 0.36, 1.0, bump=0.1, bscale=60, wear=pal("paint", 5), wscale=14,
                           wamount=0.58, grain=0.25)
        self.steel = B.mat("asteel", pal("steel", 11), 0.36, 0.9, bump=0.1, bscale=60, wear=pal("steel", 6), wscale=14,
                           wamount=0.6, grain=0.25)
        self.iron = B.mat("airon", pal("grey", 4), 0.5, 0.8, bump=0.15, bscale=60, grain=0.3)
        self.rubber = B.mat("arubber", pal("grey", 2), 0.85, bump=0.3, bscale=80)
        for n, f in (("pelvis", self._pelvis), ("chest", self._chest), ("head", self._head)):
            self._on(n, f, k.get(n, (1, 1, 1)))
        for s in (-1, 1):
            fat = (k["limb"], k["limb"], 1)
            self._on("upper%d" % s, lambda: self._upper(s), fat)
            self._on("fore%d" % s, lambda: self._fore(s), fat)
            self._on("hand%d" % s, lambda: self._hand(s))
            self._on("thigh%d" % s, lambda: self._thigh(s), fat)
            self._on("shin%d" % s, lambda: self._shin(s), fat)
            self._on("foot%d" % s, lambda: self._foot(s))
        import automaton_kit as kit
        self.flex = []                      # what is bent between two bones: called as a pose is set
        getattr(kit, kind, lambda a: None)(self)
        kit.bind(self)

    def _bone(self, n):
        o = bpy.data.objects.new(self.name + "_" + n, None)
        bpy.context.scene.collection.objects.link(o)
        self.bones[n] = o
        if n != "root":
            o.parent = self.root
        return o

    def _on(self, n, build, stretch=(1, 1, 1)):
        bone = self._bone(n)
        if tuple(stretch) != (1, 1, 1):
            o = bpy.data.objects.new(self.name + "_stretch", None)
            bpy.context.scene.collection.objects.link(o)
            o.parent, o.scale = bone, stretch
            bone = o
        before = set(bpy.data.objects)
        build()
        for o in set(bpy.data.objects) - before:
            o.parent = bone

    # ---- the parts, each about its own joint
    def _pelvis(self):                      # about the waist's foot, z 0 = hips' height
        loft([ring(-0.055, 0.06, 0.06, sq=2.4), ring(-0.02, 0.1, 0.082, sq=2.6), ring(0.03, 0.112, 0.09, sq=2.6),
              ring(0.06, 0.1, 0.08, sq=2.4)], [self.white], cap=True, solid=0)
        B.cyl((0, 0, 0), 0.05, 2 * HIP + 0.05, self.brass, rot=(0, math.pi / 2, 0), verts=24, bevel=0.006)
        for i in range(4):                  # the waist: a stack of rings on a rod
            B.cyl((0, 0, 0.072 + i * 0.03), 0.05 - 0.003 * (i % 2), 0.02, self.brass if i % 2 else self.steel, verts=24,
                  bevel=0.004)
        B.cyl((0, 0, 0.12), 0.034, 0.2, self.rubber, verts=16)

    def _chest(self):                       # about the waist
        P = [(0.075, 0.1, 0.088), (0.1, 0.13, 0.105), (0.17, 0.158, 0.12), (0.25, 0.185, 0.132), (0.29, 0.196, 0.136),
             (0.34, 0.203, 0.137), (0.36, 0.204, 0.136), (0.42, 0.2, 0.128), (0.47, 0.176, 0.11), (0.505, 0.12, 0.08),
             (0.515, 0.07, 0.06)]
        rings = [ring(z, a, b, sq=2.7, n=56) for z, a, b in P]
        bands = [1 if i in self.k["chestpaint"] else 0 for i in range(10)]
        loft(rings, [self.white, self.paint], bands, solid=0.012, name="chest")
        B.torus((0, 0, 0.08), 0.1, 0.008, self.brass).scale = (1, 0.88, 1)
        for sx in (-1, 1):                  # the side rods from the waist, seen under the shell
            seg((sx * 0.06, 0.02, -0.03), (sx * 0.085, 0.02, 0.12), 0.009, None, self.steel, 10)
        # a door in the front with a brass knob, three slots at the back
        def front(x, z, off=0.0):
            for (z0, a0, b0), (z1, a1, b1) in zip(P, P[1:]):
                if z <= z1:
                    t = (z - z0) / (z1 - z0)
                    a, b = a0 + (a1 - a0) * t + 0.012, b0 + (b1 - b0) * t + 0.012
                    return V((x, -b * (1 - abs(x / a) ** 2.7) ** (1 / 2.7) - off, z))
        door = [(-0.075, 0.14), (0.075, 0.14), (0.085, 0.24), (-0.085, 0.24)]
        for (x0, z0), (x1, z1) in zip(door, door[1:] + door[:1]):
            for i in range(4):
                a, b = i / 4, (i + 1) / 4
                seg(front(x0 + (x1 - x0) * a, z0 + (z1 - z0) * a), front(x0 + (x1 - x0) * b, z0 + (z1 - z0) * b), 0.003, None,
                    self.iron, 8)
        B.ball(front(0.06, 0.19, 0.004), 0.011, self.brass, segs=16)
        for i in range(4):
            B.box((0, 0.139 - 0.006 * i, 0.32 - i * 0.03), (0.15 - 0.012 * i, 0.02, 0.011), self.rubber, 0.003)
        for sx in (-1, 1):
            for x, z in ((0.1, 0.105), (0.125, 0.465)):
                B.ball(front(sx * x, z, 0.0), 0.0065, self.brass, segs=12)
        if self.k["plate"]:                 # the mend: a steel plate let in, with its rivets
            pts = [[front(-0.13 + 0.035 * i, 0.31 + 0.033 * j, 0.004) for i in range(5)] for j in range(4)]
            B.poly([p for r in pts for p in r], [(j * 5 + i, j * 5 + i + 1, j * 5 + i + 6, j * 5 + i + 5)
                                                 for j in range(3) for i in range(4)], self.steel, solid=0.007, smooth=True)
            for i in range(5):
                for j in (0, 3):
                    B.ball(front(-0.13 + 0.035 * i, 0.316 + 0.029 * j, 0.008), 0.0055, self.brass, segs=10)
        for sx in (-1, 1):                  # the yoke the arms hang on
            seg((sx * 0.17, 0, 0.45), (sx * self.reach / self.k["chest"][0], 0, 0.45), 0.032, None, self.steel, 16)
        for i in range(4):                  # the neck
            B.cyl((0, 0, 0.523 + i * 0.024), 0.047 - 0.003 * i, 0.017, self.brass if i % 2 else self.steel, verts=24, bevel=0.003)
        B.cyl((0, 0, 0.56), 0.034, 0.12, self.rubber, verts=16)

    def _head(self):                        # about the top of the neck
        P = [(-0.012, 0.045, 0.05, 0.0), (0.0, 0.07, 0.078, -0.004), (0.03, 0.094, 0.107, -0.008), (0.08, 0.114, 0.128, -0.006),
             (0.13, 0.123, 0.138, 0.0), (0.18, 0.121, 0.137, 0.004), (0.22, 0.106, 0.121, 0.008), (0.25, 0.079, 0.092, 0.01),
             (0.268, 0.043, 0.051, 0.011), (0.273, 0.006, 0.007, 0.011)]
        bands = [1 if i in self.k["headpaint"] else 0 for i in range(9)]
        loft([ring(z, a, b, y, n=48) for z, a, b, y in P], [self.white, self.paint], bands, solid=0.006, name="head")
        # the face: one amber lens, deep in a brass-ringed hood
        at = V((0, -0.128, 0.128))
        q = (math.pi / 2, 0, 0)
        B.cyl(at + V((0, 0.0, 0)), 0.066, 0.036, self.brass, rot=q, verts=40, bevel=0.006)
        B.cyl(at + V((0, -0.0135, 0)), 0.053, 0.012, self.rubber, rot=q, verts=40)
        self.lens = B.glow(self.name + "_lens", pal("glow", 15), 1.1)
        B.ball(at + V((0, -0.015, 0)), 0.044, self.lens, scale=(1, 0.42, 1))
        B.ball(at + V((0, -0.03, 0)), 0.02, B.glow(self.name + "_core", pal("glow", 23), 2.0), scale=(1, 0.5, 1))
        hood = [[(r * math.cos(a), -0.128 - d, 0.128 + r * math.sin(a)) for a in
                 [math.radians(12 + 156 * j / 20) for j in range(21)]] for r, d in ((0.071, -0.012), (0.075, 0.034))]
        B.poly(hood[0] + hood[1], [(j, j + 1, j + 22, j + 21) for j in range(20)], self.white, solid=0.008, smooth=True)
        B.lamp(at + V((0, -0.09, 0)), 0.35, pal("glow", 20), radius=0.03)
        for sx in (-1, 1):                  # the caps of the head's axle
            B.cyl((sx * 0.125, 0.0, 0.12), 0.034, 0.02, self.brass, rot=(0, math.pi / 2, 0), verts=24, bevel=0.005)
            B.cyl((sx * 0.135, 0.0, 0.12), 0.015, 0.016, self.steel, rot=(0, math.pi / 2, 0), verts=6)
        for i in range(3):                  # where a mouth would be: nothing but a small vent at the nape
            B.box((0, 0.122 - 0.006 * i, 0.065 - 0.017 * i), (0.075, 0.02, 0.007), self.rubber, 0.002)
        if self.k["crack"]:                 # the mend: a crack up the brow, stapled with brass
            def skin(x, z):
                for (z0, a0, b0, y0), (z1, a1, b1, y1) in zip(P, P[1:]):
                    if z <= z1:
                        t = (z - z0) / (z1 - z0)
                        a, b, y = a0 + (a1 - a0) * t, b0 + (b1 - b0) * t, y0 + (y1 - y0) * t
                        return V((x, y - (b + 0.007) * math.sqrt(max(0, 1 - (x / (a + 0.007)) ** 2)), z))
            path = [(0.05, 0.205), (0.066, 0.188), (0.074, 0.165), (0.092, 0.142), (0.094, 0.11), (0.1, 0.09)]
            B.tube([skin(x, z) for x, z in path], 0.0032, self.iron)
            for (x, z), dx in zip(path[:5], (0.013, 0.013, 0.011, 0.008, 0.008)):
                seg(skin(x - dx, z - 0.006), skin(x + dx, z + 0.006), 0.0036, None, self.brass, 8)

    def _upper(self, s):
        B.ball((0, 0, 0), 0.052, self.brass, segs=32)
        # the shoulder's cap
        painted = s in self.k["shoulders"]
        loft([ring(z, r, r * 1.05, n=32) for z, r in ((-0.066, 0.004), (-0.062, 0.03), (-0.045, 0.054), (-0.015, 0.068),
              (0.025, 0.071), (0.07, 0.064))], [self.paint if painted else self.white], solid=0.007)
        seg((0, 0, 0), (0, 0, UPPER), 0.02, None, self.steel, 16)
        seg((0, 0, 0.09), (0, 0, 0.21), 0.033, 0.029, self.brass, 20, 0.004)
        for k in (-1, 1):
            seg((0, k * 0.032, 0.07), (0, k * 0.032, UPPER - 0.01), 0.007, None, self.iron, 8)
        B.cyl((0, 0, UPPER), 0.042, 0.075, self.brass, rot=(0, math.pi / 2, 0), verts=28, bevel=0.005)
        B.cyl((0, 0, UPPER), 0.022, 0.09, self.steel, rot=(0, math.pi / 2, 0), verts=6, bevel=0.002)

    def _fore(self, s):
        seg((0, 0, 0), (0, 0, FORE), 0.018, None, self.steel, 14)
        loft([ring(z, r, r, n=28) for z, r in ((0.065, 0.034), (0.09, 0.043), (0.17, 0.045), (0.25, 0.037), (0.285, 0.031))],
             [self.white], solid=0.007)
        for z, r in ((0.068, 0.041), (0.284, 0.037)):
            B.torus((0, 0, z), r, 0.0055, self.brass)
        B.tube([(0, 0.035, 0.0), (0, 0.075, 0.06), (0, 0.062, 0.2), (0, 0.025, 0.32)], 0.008, self.rubber)

    def _hand(self, s):                     # z along the fingers, -y the way the palm faces; the thumb inward
        B.ball((0, 0, 0), 0.03, self.brass, segs=24)
        B.box((0, 0, 0.055), (0.072, 0.026, 0.07), self.iron, 0.008)
        B.box((0, 0.013, 0.055), (0.055, 0.01, 0.05), self.brass, 0.004)
        for k in range(4):
            x = (k - 1.5) * 0.02
            p, c = V((x, 0, 0.09)), 0.75
            for ln in (0.042, 0.032, 0.026):
                q = p + V((0, -math.sin(c), math.cos(c))) * ln
                B.ball(p, 0.0115, self.steel, segs=12)
                seg(p, q, 0.0098, 0.0085, self.brass, 10)
                p, c = q, c + 0.62
            B.ball(p, 0.009, self.brass, segs=10)
        p = V((-s * 0.036, -0.006, 0.03))
        for d in (V((-s * 0.5, -0.6, 0.6)), V((s * 0.1, -0.7, 0.7))):
            q = p + d.normalized() * 0.042
            B.ball(p, 0.013, self.steel, segs=12)
            seg(p, q, 0.011, 0.0095, self.brass, 10)
            p = q

    def _thigh(self, s):                    # z runs down the leg
        B.cyl((0, 0, 0), 0.052, 0.05, self.brass, rot=(0, math.pi / 2, 0), verts=28, bevel=0.005)
        seg((0, 0, 0), (0, 0, THIGH), 0.024, None, self.steel, 16)
        for k in (-1, 1):
            seg((0, k * 0.036, 0.05), (0, k * 0.036, THIGH - 0.02), 0.008, None, self.iron, 8)
        loft([ring(z, a, b, n=28) for z, a, b in ((0.085, 0.045, 0.05), (0.12, 0.058, 0.064), (0.2, 0.06, 0.065),
              (0.28, 0.05, 0.055), (0.3, 0.042, 0.048))], [self.white], solid=0.007)
        B.cyl((0, 0, THIGH), 0.046, 0.08, self.brass, rot=(0, math.pi / 2, 0), verts=28, bevel=0.005)
        B.cyl((0, 0, THIGH), 0.022, 0.096, self.steel, rot=(0, math.pi / 2, 0), verts=6, bevel=0.002)

    def _shin(self, s):
        seg((0, 0, 0), (0, 0, SHIN), 0.02, None, self.steel, 14)
        bare = s in self.k["steelshin"]   # a shin that was mended with plain steel
        m = self.steel if bare else self.white
        loft([ring(z, a, b, n=32) for z, a, b in ((0.055, 0.042, 0.046), (0.085, 0.054, 0.06), (0.14, 0.06, 0.068),
              (0.24, 0.05, 0.056), (0.31, 0.04, 0.045), (0.33, 0.038, 0.042))],
             [m, self.paint], [0, 1, 0, 0, 0] if s in self.k["shins"] else None, solid=0.007)
        B.torus((0, 0, 0.33), 0.044, 0.006, self.brass)
        B.cyl((0, 0, SHIN), 0.033, 0.07, self.brass, rot=(0, math.pi / 2, 0), verts=24, bevel=0.004)

    def _foot(self, s):                     # about the ankle, flat on the ground at z -ANKLE
        g = -ANKLE
        loft([ring(g + 0.018, 0.056, 0.125, -0.045, sq=2.8), ring(g + 0.035, 0.055, 0.122, -0.045, sq=2.8),
              ring(g + 0.055, 0.046, 0.092, -0.03, sq=2.6), ring(g + 0.072, 0.03, 0.045, 0.0)], [self.iron], cap=True, solid=0)
        loft([ring(g, 0.056, 0.126, -0.045, sq=2.8), ring(g + 0.02, 0.059, 0.129, -0.045, sq=2.8)], [self.rubber], cap=True, solid=0)
        B.box((0, -0.12, g + 0.04), (0.07, 0.05, 0.018), self.brass, 0.006)

    # ---- posing
    def pose(self, at=(0, 0), heading=0.0, drop=0.03, lean=0.0, twist=0.0, tilt=0.0, yaw=0.0, pitch=0.0, roll=0.0, feet=None,
             hands=None, shift=0.0, hipyaw=0.0, hiproll=0.0):
        """drop: how far the hips sink. feet: {side: (y, z, toe[, x])}. shift, hipyaw, hiproll: the hips over the
        standing foot, turned with the stride, let down on the swinging side. hands: {side: (wrist, fingers, palm)} in own space;
        a hand may name "chest" as a fourth to move with the chest."""
        self.root.matrix_world = Matrix.Translation((at[0], at[1], 0)) @ Matrix.Rotation(heading, 4, "Z") @ Matrix.Scale(self.size, 4)
        S = lambda n, m: setattr(self.bones[n], "matrix_basis", m)
        hipz = ANKLE + THIGH + SHIN - drop
        back = 0.35 * math.sin(lean) * 0.5
        pelvis = (Matrix.Translation((shift, back, hipz)) @ Matrix.Rotation(hipyaw, 4, "Z") @ Matrix.Rotation(hiproll, 4, "Y")
                  @ Matrix.Rotation(lean * 0.35, 4, "X"))
        S("pelvis", pelvis)
        waist = V((shift, back, hipz + 0.09))
        turn = Matrix.Rotation(twist, 4, "Z") @ Matrix.Rotation(lean, 4, "X") @ Matrix.Rotation(tilt, 4, "Y")
        chest = Matrix.Translation(waist) @ turn
        S("chest", chest)
        S("head", chest @ Matrix.Translation((0, 0, 0.6)) @ Matrix.Rotation(yaw, 4, "Z") @ Matrix.Rotation(pitch - lean * 0.6, 4, "X")
          @ Matrix.Rotation(roll, 4, "Y"))
        rot = chest.to_3x3()
        for s in (-1, 1):
            y, z, toe, x = (tuple((feet or {}).get(s, (0.0, 0.0, 0.0))) + (s * (HIP + 0.012),))[:4]
            hip, ank = pelvis @ V((s * HIP, 0, 0)), V((x, y, ANKLE + z))
            k, ank = joint(hip, ank, THIGH, SHIN, (s * 0.05, -1, 0))
            S("thigh%d" % s, frame(hip, k - hip, (0, -1, 0)))
            S("shin%d" % s, frame(k, ank - k, (0, -1, 0)))
            S("foot%d" % s, Matrix.Translation(ank) @ Matrix.Rotation(toe, 4, "X") @ Matrix.Rotation(s * 0.12, 4, "Z"))
            h = (hands or {}).get(s) or ((s * 0.31, -0.05, -0.17), (s * 0.05, -0.2, -1), (-s, -0.1, 0), "chest")
            w, f, n = V(h[0]), V(h[1]).normalized(), V(h[2])
            if len(h) > 3:
                w, f, n = chest @ w, rot @ f, rot @ n
            sh = chest @ V((s * self.reach, 0, 0.45 * self.k["chest"][2]))
            e, w = joint(sh, w, UPPER, FORE, (s * 0.45, 0.55, -0.7))
            S("upper%d" % s, frame(sh, e - sh, w - e + V((0, -0.01, 0))))
            S("fore%d" % s, frame(e, w - e, (e - sh) * -1 + V((0, -0.01, 0))))
            S("hand%d" % s, frame(w, f, n))
        for f in self.flex:
            f()


CYCLE = 0.83          # how far a whole cycle (two steps) carries it, in its own units
STANCE = 0.6          # the share of a cycle a foot is on the ground
HEEL, BALL = 0.08, -0.10   # the sole's two pivots, from the ankle


def foot(q):
    """A foot at q (0 to 1) of its own cycle, against the body: the ankle's y, its rise, the foot's pitch (toe down
    positive). 0 the heel strikes, 0.09 flat, 0.36 the heel leaves, 0.6 the toe leaves, then it swings. While it
    stands, whichever pivot is down goes back exactly as fast as the body goes on."""
    def stand(q):
        a = CYCLE * (q - STANCE / 2)
        if q < 0.09:
            pitch, pivot = -0.32 * (1 - q / 0.09), HEEL
        elif q < 0.36:
            return a, 0.0, 0.0
        else:
            t = (q - 0.36) / (STANCE - 0.36)
            pitch, pivot = 0.68 * t ** 1.6, BALL
        c, s = math.cos(pitch), math.sin(pitch)
        y, z = -pivot, ANKLE
        return a + pivot + y * c - z * s, y * s + z * c - ANKLE, pitch
    if q < STANCE:
        return stand(q)
    t = (q - STANCE) / (1 - STANCE)
    (y0, z0, f0), (y1, z1, f1) = stand(STANCE - 1e-9), stand(0.0)
    v = CYCLE * (1 - STANCE)               # leaves and meets the ground at the ground's own speed
    h = (2 * t ** 3 - 3 * t * t + 1, t ** 3 - 2 * t * t + t, -2 * t ** 3 + 3 * t * t, t ** 3 - t * t)
    y = h[0] * y0 + h[1] * v + h[2] * y1 + h[3] * v * 0.6
    lift = math.sin(math.pi * t ** 0.8)
    u = min(1.0, t / 0.7)
    u = u * u * (3 - 2 * u)
    return y, z0 + (z1 - z0) * t + 0.03 * lift, f0 + (f1 - f0) * u


def walk(p, load=False, tool=0):
    """The body at p (0 to 1) of a cycle, as pose() takes it. At 0 the right heel strikes, at 0.5 the left. The weight goes
    over the standing foot, the hips turn with the stride and the chest against them, and the body is lowest
    just after a heel strikes and highest as the legs pass. An arm with a `tool` (-1 or 1) swings little."""
    w = 2 * math.pi
    c = math.cos
    feet = {s: foot((p + (0.5 if s > 0 else 0.0)) % 1.0) + (s * 0.078,) for s in (-1, 1)}
    over = c(w * (p - 0.31))
    k = 0.5 if load else 1.0
    kw = dict(feet=feet, drop=0.031 + 0.014 * c(2 * w * (p - 0.06)), shift=-0.026 * over, hipyaw=0.11 * c(w * p),
              hiproll=0.045 * over, twist=-0.10 * k * c(w * (p - 0.04)), tilt=-0.02 * over, lean=-0.03 if load else 0.035)
    kw["yaw"] = -kw["twist"]
    if not load:
        kw["hands"] = {}
        for s in (-1, 1):
            sw = s * c(w * (p - 0.05)) * (0.3 if s == tool else 1.0)   # forward with the other side's leg
            kw["hands"][s] = ((s * 0.315, -0.055 - 0.15 * sw, -0.165 + 0.03 * abs(sw) + 0.012 * sw),
                              (s * 0.05, -0.3 - 0.4 * sw, -1), (-s, -0.1, 0), "chest")
    return kw


def driver(a, side):
    """The fitter's driver, in its fist; returns the bone that spins."""
    spin = bpy.data.objects.new("driver", None)
    bpy.context.scene.collection.objects.link(spin)
    before = set(bpy.data.objects)
    seg((0, 0, -0.06), (0, 0, 0.07), 0.02, 0.017, a.paint, 8, 0.004)
    seg((0, 0, 0.07), (0, 0, 0.095), 0.021, None, a.brass, 20, 0.003)
    seg((0, 0, 0.09), (0, 0, 0.36), 0.011, None, a.steel, 12)
    seg((0, 0, 0.35), (0, 0, 0.4), 0.018, None, a.steel, 6, 0.002)
    for o in set(bpy.data.objects) - before - {spin}:
        o.parent = spin
    spin.parent = a.bones["hand%d" % side]
    # held across the palm, pointing out past the thumb's side
    spin.matrix_basis = Matrix.Translation((0, -0.034, 0.088)) @ Matrix.Rotation(-side * math.pi / 2, 4, "Y")
    return spin


def part(m, name="part"):
    """A spare for the panel: a coil between two cheeks, 0.34 across, held by its cheeks' grips."""
    root = bpy.data.objects.new(name, None)
    bpy.context.scene.collection.objects.link(root)
    before = set(bpy.data.objects)
    for sx in (-1, 1):
        B.box((sx * 0.13, 0, 0), (0.022, 0.2, 0.2), m["dark"], 0.012)
        B.cyl((sx * 0.158, 0, 0.0), 0.014, 0.13, m["steel"], verts=12, rot=(math.pi / 2, 0, 0))
        for y in (-0.055, 0.055):
            seg((sx * 0.13, y, 0), (sx * 0.158, y, 0), 0.009, None, m["steel"], 10)
    seg((-0.12, 0, 0), (0.12, 0, 0), 0.055, None, m["dark"], 24)
    for i in range(9):
        B.torus((-0.1 + i * 0.025, 0, 0), 0.062, 0.0125, m["copper"], rot=(0, math.pi / 2, 0))
    B.box((0, 0, -0.09), (0.26, 0.15, 0.018), m["steel"], 0.004)
    B.ball((0.06, -0.078, -0.07), 0.012, m["amber"], segs=12)
    for o in set(bpy.data.objects) - before - {root}:
        o.parent = root
    return root
