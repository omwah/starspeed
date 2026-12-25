"""The Warden at a person's size, whole: the approved head and jaw (tools/warden.py) on a body with arms and legs.

Metres; the feet stand on z = 0 and it looks along -y. `Warden()` builds it once; `pose(p)` moves it: the coat, the
mantle and the sleeve are cloth whose points are worked out anew, the rest are stiff parts on joints. A pose is a
dictionary (REST has every name). Arms are given as places for the wrist, for the sleeved arm (the picture's right,
side 1); the bare arm's are mirrored.
"""
import math

import bpy
import numpy as np
from mathutils import Matrix, Vector

import blend as B
import sdf as S
import warden as old
from blend import pal

R = math.radians
EYES = "dark"                    # which eyes (eyes.py): amber, dark, tall
FACE = "feather"                 # the face (owl.py): heart, feather, rings; None: the first mask, with EYES
SHAPE = "square1"                # that face's head (owl.SHAPES)
COLOUR = "tawny"                  # the glaze of the mask and the limbs (owl.COLOURS); None: white
HEAD = .360                      # metres to a unit of the head's own space
NECK = (0.0, .012, 1.512)        # the head's pivot: the top of the neck, at the chin's height
SHOULDER = (.180, .012, 1.392)
UPPER, FORE = .285, .262
HIP = (.086, .008, .900)
THIGH, SHIN = .408, .398
ANKLE = .102
HAND = .315

V = Vector


def g(x, s):
    return np.exp(-(x / s) ** 2)


def step(a, b, x):
    t = np.clip((x - a) / (b - a), 0, 1)
    return t * t * (3 - 2 * t)


# where a wrist goes: place, the way the fingers lie, the way the palm faces, the curls (index first), the
# spread, the thumb's fold, the side the elbow bends to; `loose` False: a place of the room, not of the body
ARMS = {
    "hang": dict(w=(.268, -.055, .862), f=(.02, -.20, -1), n=(-1, .45, 0), c=(.10, .16, .22, .30), s=.25, t=.12, e=(.45, .9, 0)),
    "ready": dict(w=(.225, -.250, 1.030), f=(-.35, -.90, .05), n=(-.75, .1, -.65), c=(.35, .42, .5, .58), s=.2, t=.2, e=(.7, .5, -.5)),
    "low": dict(w=(.250, -.190, .955), f=(-.22, -.80, -.45), n=(-.80, .2, -.45), c=(.25, .32, .40, .48), s=.2, t=.15, e=(.6, .7, -.3)),
    "tell": dict(w=(.262, -.240, 1.225), f=(.02, -.24, 1), n=(-.25, -1, -.15), c=(0, 0, .04, 1.55), s=.6, t=1.3, e=(.6, .5, -.6)),
    "offer": dict(w=(.245, -.300, 1.120), f=(.02, -.96, .12), n=(-.15, .12, 1), c=(.12, .18, .26, .38), s=.55, t=-.1, e=(.55, .5, -.6)),
    "half": dict(w=(.250, -.260, 1.200), f=(-.05, -.55, .85), n=(-.5, -.8, -.35), c=(.5, .6, .8, 1.0), s=.35, t=.5, e=(.6, .5, -.6)),
    "three": dict(w=(.268, -.225, 1.300), f=(.04, -.16, 1), n=(-.22, -1, -.12), c=(0, 0, .04, 1.55), s=.75, t=1.3, e=(.6, .5, -.6)),
    "one": dict(w=(.268, -.225, 1.300), f=(.04, -.16, 1), n=(-.22, -1, -.12), c=(0, 1.55, 1.6, 1.6), s=.3, t=1.4, e=(.6, .5, -.6)),
    "two": dict(w=(.268, -.225, 1.300), f=(.04, -.16, 1), n=(-.22, -1, -.12), c=(0, 0, 1.55, 1.6), s=.7, t=1.4, e=(.6, .5, -.6)),
    "heart": dict(w=(.150, -.178, 1.385), f=(-.93, -.10, .34), n=(.05, 1, .05), c=(.22, .28, .34, .4), s=.3, t=.1, e=(.7, .1, -.8)),
}

REST = dict(breath=0.0, lean=0.0, turn=0.0, tilt=0.0, hips=(0.0, 0.0, 0.0), yaw=0.0, bow=0.0, roll=0.0, jaw=0.0, purse=0.0,
            lids=.18, brow=0.0, look=(0.0, 0.0), lamp=1.0, left=ARMS["hang"], right=ARMS["hang"])


def blend_arm(a, b, t, late=None):
    """Between two arm poses; the fingers may be at another time (`late`) than the wrist."""
    q = t if late is None else late
    out = {}
    for k in ("w", "e"):
        out[k] = tuple(x + (y - x) * t for x, y in zip(a[k], b[k]))
    for k in ("f", "n"):
        va, vb = V(a[k]).normalized(), V(b[k]).normalized()
        try:
            v = va.slerp(vb, max(0, min(1, t)))
        except ValueError:
            v = va.lerp(vb, t)
        out[k] = tuple(v)
    out["c"] = tuple(x + (y - x) * q for x, y in zip(a["c"], b["c"]))
    for k in ("s", "t"):
        out[k] = a[k] + (b[k] - a[k]) * q
    out["loose"] = a.get("loose", 1.0) + (b.get("loose", 1.0) - a.get("loose", 1.0)) * t
    return out


def mix(a, b, t, late=None):
    """Between two poses."""
    out = {}
    for k in REST:
        x, y = a.get(k, REST[k]), b.get(k, REST[k])
        if k in ("left", "right"):
            out[k] = blend_arm(x, y, t, late)
        elif isinstance(x, tuple):
            out[k] = tuple(u + (v - u) * t for u, v in zip(x, y))
        else:
            out[k] = x + (y - x) * t
    return out


# ---------------------------------------------------------------------------------------------
# materials


def enamel(name, chips=.60, stain=.74):
    """The mask's glaze on a limb: white, crazed, stained, and chipped to the iron here and there."""
    N = S.Nodes(name)
    nt, lin = N.nt, B.lin
    import owl
    C = owl.COLOURS[COLOUR] if FACE and COLOUR else None          # the limbs wear the mask's colours, and its spots
    light, patch, deep, line = (C["limb"], C["face"], C["stain"], C["crack"]) if C else (pal("vellid", 14), pal("paint", 13), pal("vellid", 9), pal("paint", 8))
    base = N.mix(N.ramp(N.noise(13.0, 5), .42, stain), lin(light), lin(patch))
    base = N.mix(N.math("MULTIPLY", N.ramp(N.noise(5.0, 6), .52, .72), .55), base, lin(deep))
    if C:
        d = nt.nodes.new("ShaderNodeTexVoronoi")
        d.inputs["Scale"].default_value, d.inputs["Randomness"].default_value = 36.0, .55
        nt.links.new(N.co, d.inputs["Vector"])
        base = N.mix(N.math("MULTIPLY", N.ramp(d.outputs["Distance"], .46, .36), .6), base, lin(C["rim"]))
        base = N.mix(N.ramp(d.outputs["Distance"], .30, .24), base, lin(C["spot"]))
    v = nt.nodes.new("ShaderNodeTexVoronoi")
    v.feature = "DISTANCE_TO_EDGE"
    v.inputs["Scale"].default_value = 58.0
    nt.links.new(N.co, v.inputs["Vector"])
    base = N.mix(N.ramp(v.outputs["Distance"], .030, 0.0), base, lin(line))
    n = N.noise(24.0, 7, .62)
    rim, chip = N.ramp(n, chips + .045, chips + .055), N.ramp(n, chips + .060, chips + .068)
    base = N.mix(rim, base, lin(pal("paint", 7)))
    base = N.mix(chip, base, lin(pal("grey", 3)))
    base = N.mix(N.math("MULTIPLY", N.ramp(N.hollow(.03), .9, .3), .7), base, (.010, .007, .005, 1))
    b = nt.nodes.new("ShaderNodeBsdfPrincipled")
    b.inputs["Metallic"].default_value = C["metal"] if C else 0
    N.put(b.inputs["Base Color"], base)
    N.put(b.inputs["Roughness"], N.math("ADD", .22, N.math("MULTIPLY", chip, .35)))
    N.put(b.inputs["Coat Weight"], N.math("SUBTRACT", .35, N.math("MULTIPLY", chip, .35)))
    b.inputs["Coat Roughness"].default_value = .08
    bp = nt.nodes.new("ShaderNodeBump")
    bp.inputs["Strength"].default_value, bp.inputs["Distance"].default_value = .7, .0012
    nt.links.new(N.math("SUBTRACT", 1.0, chip), bp.inputs["Height"])
    nt.links.new(bp.outputs[0], b.inputs["Normal"])
    out = nt.nodes.new("ShaderNodeOutputMaterial")
    nt.links.new(b.outputs[0], out.inputs[0])
    return N.m


def on_rest(m):
    """Lays a material's patterns on the cloth as it was before it moved (the mesh's `rest`), so they move with it."""
    nt = m.node_tree
    for n in [n for n in nt.nodes if n.type == "TEX_COORD"]:
        a = nt.nodes.new("ShaderNodeAttribute")
        a.attribute_name = "rest"
        for l in list(n.outputs["Object"].links):
            to = l.to_socket
            nt.links.remove(l)
            nt.links.new(a.outputs["Vector"], to)
        nt.nodes.remove(n)


def keep_rest(o, P):
    at = o.data.attributes.get("rest") or o.data.attributes.new("rest", "FLOAT_VECTOR", "POINT")
    at.data.foreach_set("vector", np.asarray(P, np.float32).ravel())


def coords(o):
    P = np.empty(len(o.data.vertices) * 3, np.float32)
    o.data.vertices.foreach_get("co", P)
    return P.reshape(-1, 3).astype(float)


def put_coords(o, P):
    o.data.vertices.foreach_set("co", np.asarray(P, np.float32).ravel())
    o.data.update()


def sheet_faces(rows, cols, closed=False):
    f = []
    for i in range(rows - 1):
        for j in range(cols if closed else cols - 1):
            k = (j + 1) % cols
            f.append((i * cols + j, i * cols + k, (i + 1) * cols + k, (i + 1) * cols + j))
    return f


def sheet_normals(P):
    """Outward normals of a grid of points (rows down, columns round)."""
    du = np.gradient(P, axis=1)
    dv = np.gradient(P, axis=0)
    n = np.cross(du, dv)
    return n / np.maximum(np.linalg.norm(n, axis=2), 1e-9)[..., None]


class Sweep:
    """A round pipe along points that change; as many points each time."""

    def __init__(self, n, r, m, name="sweep", q=8):
        self.n, self.r, self.q = n, r, q
        self.o = B.poly(np.zeros((n * q, 3)), sheet_faces(n, q, True) + [tuple(range(q)), tuple((n - 1) * q + j for j in reversed(range(q)))],
                        m, name=name, smooth=True)
        rest = np.zeros((n * q, 3))
        rest[:, 2] = np.repeat(np.arange(n), q) * r * 1.5
        rest[:, 0] = np.tile(np.cos(np.arange(q) * 2 * np.pi / q), n) * r
        keep_rest(self.o, rest)

    def set(self, P):
        P = np.asarray(P, float)
        d = np.gradient(P, axis=0)
        d /= np.maximum(np.linalg.norm(d, axis=1), 1e-9)[:, None]
        up = np.array((.31, .77, .55))
        out = np.empty((self.n, self.q, 3))
        a = np.arange(self.q) * 2 * np.pi / self.q
        for i in range(self.n):
            x = up - d[i] * (up @ d[i])
            x /= np.linalg.norm(x)
            up = x
            y = np.cross(d[i], x)
            out[i] = P[i] + self.r * (np.cos(a)[:, None] * x + np.sin(a)[:, None] * y)
        put_coords(self.o, out.reshape(-1, 3))


def smooth_line(pts, n):
    from parts import curve
    return np.array([tuple(p) for p in curve(pts, n)])


def frame(x, z, at):
    """A joint's place in the world: z its long axis (pointing back to the joint before), x its hinge."""
    z = V(z).normalized()
    x = V(x)
    x = (x - z * x.dot(z)).normalized()
    y = z.cross(x)
    m = Matrix((x, y, z)).transposed().to_4x4()
    m.translation = V(at)
    return m


def two_bones(a, w, l1, l2, pole):
    """The middle joint between a and w, and w itself (drawn in when out of reach)."""
    a, w, pole = V(a), V(w), V(pole)
    d = w - a
    if d.length > (l1 + l2) * .998:
        d = d.normalized() * (l1 + l2) * .998
        w = a + d
    k = (l1 * l1 - l2 * l2 + d.length_squared) / (2 * d.length)
    h = math.sqrt(max(0.0, l1 * l1 - k * k))
    pole = (pole - d * pole.dot(d) / d.length_squared).normalized()
    return a + d.normalized() * k + pole * h, w


# ---------------------------------------------------------------------------------------------


class Warden:
    def __init__(self):
        before = set(bpy.data.objects)
        self.root = bpy.data.objects.new("warden_body", None)
        bpy.context.scene.collection.objects.link(self.root)
        self.soft, self.lights = [], []
        self._materials()
        self._head()
        head_things = set(bpy.data.objects) - before
        self._coat()
        self._mantle()
        self._arms()
        self._legs()
        for o in set(bpy.data.objects) - head_things - before:
            if o.type == "MESH" and "rest" not in o.data.attributes:
                P = coords(o)
                keep_rest(o, np.array([tuple(o.matrix_basis @ V(p)) for p in P]))
        done = set()
        for o in set(bpy.data.objects) - head_things - before:
            for m in (o.data.materials if o.type == "MESH" else ()):
                if m and m.name not in done:
                    done.add(m.name)
                    on_rest(m)
        for o in set(bpy.data.objects) - before:
            if o.parent is None and o is not self.root:
                o.parent = self.root
        self._shape = self._lid = None
        self.knees = {}
        self.pose({})

    # ---- small makers
    def _materials(self):
        M = self.M = {}
        M["coat"] = S.surface("wb_coat", pal("steel", 6), rough=.92, weave=.6, weave_scale=620, fade=pal("steel", 9), fade_amount=.45,
                              grime=.3, hollows=.55, sheen=.12)
        M["mantle"] = S.surface("wb_mantle", pal("warden", 2), rough=.92, weave=.6, weave_scale=620, fade=pal("warden", 4), fade_amount=.5,
                                grime=.25, hollows=.45, sheen=.12)
        M["lining"] = S.surface("wb_lining", pal("orrow", 5), rough=.9, weave=.5, fade=pal("orrow", 3), fade_amount=.5, grime=.25)
        M["enamel"] = enamel("wb_enamel")
        M["enamel_worn"] = enamel("wb_enamel_worn", chips=.555, stain=.66)
        big = 3.0
        M["brass"] = B.mat("wb_brass", pal("paint", 11), .36, 1.0, bump=.10, bscale=50 * big, wear=pal("paint", 5), wscale=7 * big, wamount=.6, grain=.25)
        M["gold"] = B.mat("wb_gold", pal("glow", 26), .3, 1.0)
        M["steel"] = B.mat("wb_steel", pal("steel", 10), .38, .9, bump=.12, bscale=45 * big, wear=pal("steel", 5), wscale=8 * big, wamount=.6, grain=.3)
        M["iron"] = B.mat("wb_iron", pal("grey", 3), .5, .8, bump=.15, bscale=40 * big, grain=.3)
        M["rubber"] = B.mat("wb_rubber", pal("grey", 2), .85, bump=.2, bscale=60 * big)
        M["thread"] = B.mat("wb_thread", pal("vellid", 10), .9)
        M["sole"] = B.mat("wb_sole", pal("grey", 1), .85, bump=.2, bscale=200)

    def joint(self, name, make):
        """An empty with the parts `make` builds about the origin."""
        before = set(bpy.data.objects)
        make()
        e = bpy.data.objects.new(name, None)
        bpy.context.scene.collection.objects.link(e)
        for o in set(bpy.data.objects) - before - {e}:
            if o.parent is None:
                o.parent = e
        return e

    def bar(self, a, b, r1, r2=None, m=None, verts=24, bevel=0.0):
        a, b = V(a), V(b)
        d = b - a
        o = B.cyl((a + b) / 2, r1, d.length, m, verts=verts, r2=r2 if r2 is not None and r2 != r1 else None, bevel=bevel)
        o.rotation_euler = d.to_track_quat("Z", "Y").to_euler()
        return o

    def shell(self, keys, m, length, n=64, rows=44, thick=.0035, rims=True, power=2.0, open_=None, name="shell"):
        """A glazed plate round a limb. keys: (0 to 1 down the limb, half width, half depth, middle x, middle y); the limb
        runs along -z. `open_` (middle angle, half width) leaves a slot open. Returns a function giving places on it."""
        ks = np.array(keys, float)

        def at(t, a, off=0.0):
            t = np.asarray(t, float)
            hx, hy, cx, cy = (S._smooth(ks[:, 0], ks[:, i], np.clip(t, ks[0, 0], ks[-1, 0])) for i in (1, 2, 3, 4))
            c, s_ = np.cos(a), np.sin(a)
            k = (np.abs(c) ** power + np.abs(s_) ** power) ** (-1 / power)
            return np.stack(np.broadcast_arrays(cx + (hx + off) * c * k, cy + (hy + off) * s_ * k, -t * length), -1)
        T = np.linspace(ks[0, 0], ks[-1, 0], rows)
        if open_:
            A = np.linspace(open_[0] + open_[1], open_[0] + 2 * math.pi - open_[1], n + 1)
        else:
            A = np.arange(n) * 2 * math.pi / n
        P = at(T[:, None], A[None, :])
        o = B.poly(P.reshape(-1, 3), sheet_faces(rows, len(A), not open_), m, solid=thick, name=name, smooth=True)
        if rims:
            for row in (P[0], P[-1]):
                B.tube([tuple(p) for p in row], .0032, self.M["brass"], cyclic=not open_)
            if open_:
                for col in (P[:, 0], P[:, -1]):
                    B.tube([tuple(p) for p in col[::4]], .0026, self.M["brass"])
        return at

    def mend(self, at, path, r=.0030, staples=0.0):
        """A brass seam along places (t, angle) of a shell; with staples across it every so far."""
        pts = [tuple(at(t, R(a), .0022)) for t, a in path]
        line = smooth_line(pts, 40) if len(pts) > 2 else np.array(pts)
        # (a break is not a curve: the seam keeps its corners)
        B.tube([tuple(p) for p in np.repeat(np.array(pts), 2, axis=0)], r, self.M["brass"])
        if staples:
            for (t0, a0), (t1, a1) in zip(path, path[1:]):
                p0, p1 = V(at(t0, R(a0), .003)), V(at(t1, R(a1), .003))
                k = max(1, int((p1 - p0).length / staples))
                for i in range(k):
                    u = (i + .5) / k
                    t, a = t0 + (t1 - t0) * u, a0 + (a1 - a0) * u
                    c, up = V(at(t, R(a), .003)), V(at(t, R(a), .02))
                    d = (p1 - p0).normalized().cross((up - c).normalized()).normalized()
                    self.bar(c - d * .008, c + d * .008, .0016, None, self.M["steel"], 8)
                    for s in (-1, 1):
                        B.ball(c + d * .008 * s, .0026, self.M["steel"], segs=10)

    def rivet(self, at, places, r=.0034, m=None):
        for t, a in places:
            B.ball(tuple(at(t, R(a), .001)), r, m or self.M["brass"], segs=12)

    # ---- the head, as approved
    def _head(self):
        old.FACE = FACE
        import owl
        owl.SHAPE, owl.COLOUR = SHAPE, COLOUR if FACE else None
        old.build(dict(right="desk", left="desk", lids=.18))
        self.head = bpy.data.objects["head"]
        for o in old.figure_parts:
            if o is self.head or o.parent is self.head:
                continue
            if o.name.startswith("warden") and o.type == "EMPTY":
                continue
            if o.type in ("MESH", "CURVE", "LIGHT"):
                bpy.data.objects.remove(o)
        self.desk = list(old.desk_parts)
        e = [o for o in bpy.data.objects if o.type == "EMPTY" and o.name == "warden"]
        self.head.parent = None
        for o in e:
            bpy.data.objects.remove(o)
        self.head.scale = (HEAD,) * 3
        for o in old.eye_parts:                                  # (its first eyes; eyes.py makes the new ones)
            bpy.data.objects.remove(o)
        import eyes
        self.eyes = eyes.Eyes(self.head, bpy.data.materials["enamel"], EYES if not FACE else old._owl().K["look"], old._owl() if FACE else None)
        for o in self.head.children:
            if o.type == "LIGHT":
                self.lights.append((o, o.data.energy * (HEAD / 1.55) ** 2, None))
                o.data.shadow_soft_size *= HEAD / 1.55
        for o in self.desk:                                     # (the pose hides the desk's parts; whoever wants it takes it)
            o.hide_render = True

    def lift(self, up):
        """The chin so much higher than the pose has it, for a view from above (the peak hides the eyes there)."""
        self.head.rotation_euler = (self.chin @ Matrix.Rotation(-up, 3, "X")).to_euler()

    # ---- the bend of the body
    def D(self, P):
        """Where places of the resting body go: hips, lean, turn, tilt and breath."""
        p = self.p
        P = np.asarray(P, float).copy()
        one = P.ndim == 1
        P = P.reshape(-1, 3)
        z = P[:, 2]
        br = p["breath"]
        up = step(1.10, 1.36, z)
        front = step(.02, -.10, P[:, 1])
        P[:, 1] -= .0075 * br * g(z - 1.30, .13) * front
        P[:, 0] *= 1 + .016 * br * g(z - 1.31, .14)
        P[:, 2] += .0075 * br * up
        w = step(.92, 1.32, z)
        for ang, (i, j) in ((p["lean"], (1, 2)), (p["tilt"], (0, 2)), (p["turn"], (0, 1))):
            if not ang:
                continue
            a = w * ang
            c, s = np.cos(a), np.sin(a)
            ci, cj = (.01 if i == 1 else 0.0), (1.0 if j == 2 else .01)
            u, v = P[:, i] - ci, P[:, j] - cj
            if (i, j) == (1, 2):                                  # forward: -y
                P[:, i], P[:, j] = ci + u * c - v * s, cj + u * s + v * c
            else:
                P[:, i], P[:, j] = ci + u * c + (v * s if j == 2 else -v * s), cj + v * c - (u * s if j == 2 else -u * s)
        h = np.array(p["hips"], float)
        P += h * (.35 + .65 * step(.55, .90, z))[:, None]
        return P[0] if one else P

    def skirt(self, P, Q):
        """The coat's skirt makes way for the thighs and goes a little with them. P: places at rest, Q: as D has them."""
        low = step(.94, .86, P[:, 2])
        if not low.any():
            return Q
        Q = Q.copy()
        push = np.zeros(len(P))
        for side, (hip, knee) in self.knees.items():
            there = step(-.055, .055, P[:, 0] * side)
            y = hip.y + (knee.y - hip.y) * np.clip((hip.z - P[:, 2]) / (hip.z - knee.z), 0, 1)
            deep = np.clip((P[:, 1] - .016) / .15, -1, 1)                # -1 the front, 1 the back
            cx = hip.x + (knee.x - hip.x) * np.clip((hip.z - P[:, 2]) / (hip.z - knee.z), 0, 1)
            wide = .120 * np.exp(-((P[:, 0] - cx) / .110) ** 2)
            soft = lambda v: .5 * (v + np.sqrt(v * v + .020 ** 2)) - .006  # noqa: E731
            front = soft(P[:, 1] - (y - wide)) * step(.12, -.58, deep)
            back = soft((y + wide) - P[:, 1]) * step(-.12, .58, deep)
            push += there * (back - front + .30 * (y - .012) * (1 - np.abs(deep) * .5))
        Q[:, 1] += push * low
        return Q

    def turning(self):
        """The turn of the body at the shoulders."""
        p = self.p
        return (Matrix.Rotation(p["turn"], 3, "Z") @ Matrix.Rotation(p["tilt"], 3, "Y") @ Matrix.Rotation(p["lean"], 3, "X"))

    def add_soft(self, before):
        """Everything made since `before` moves with the body's bend, point by point."""
        bpy.context.view_layer.update()
        for o in list(set(bpy.data.objects) - before):
            if o.type == "CURVE":
                dg = bpy.context.evaluated_depsgraph_get()
                me = bpy.data.meshes.new_from_object(o.evaluated_get(dg))
                n = bpy.data.objects.new(o.name, me)
                bpy.context.scene.collection.objects.link(n)
                n.matrix_world = o.matrix_world
                bpy.data.objects.remove(o)
                o = n
                me.shade_smooth()
            if o.type != "MESH":
                continue
            o.data.transform(o.matrix_basis)
            o.matrix_basis = Matrix()
            P = coords(o)
            keep_rest(o, P)
            self.soft.append((o, P))

    # ---- the coat
    COAT = [(.555, .212, .178, .020), (.70, .196, .158, .018), (.86, .176, .136, .014), (.95, .163, .124, .011), (1.06, .146, .110, .008),
            (1.18, .158, .115, .006), (1.30, .178, .120, .006), (1.385, .172, .106, .010), (1.435, .128, .086, .012), (1.480, .076, .074, .012)]

    def on_coat(self, a, z, off=0.0):
        """A place on the coat: `a` round it (-90 degrees is the front)."""
        ks = np.array(self.COAT)
        a, z = np.broadcast_arrays(np.asarray(a, float), np.asarray(z, float))
        hx, hy, cy = (S._smooth(ks[:, 0], ks[:, i], z) for i in (1, 2, 3))
        c, s = np.cos(a), np.sin(a)
        e = 2.3
        k = (np.abs(c) ** e + np.abs(s) ** e) ** (-1 / e)
        low = step(.98, .60, z)                                   # the skirt hangs in flutes
        k = k * (1 + low * (.042 * np.sin(a * 9 + .7) + .020 * np.sin(a * 17 + 2.1)))
        return np.stack([(hx + off) * c * k, cy + (hy + off) * s * k, z], -1)

    def _coat(self):
        M = self.M
        before = set(bpy.data.objects)
        front = -math.pi / 2
        rows, cols = 190, 260
        Z = np.linspace(1.480, .555, rows)
        gap = R(1.0) + R(27) * step(.93, .58, Z) ** 1.1
        A = front + gap[:, None] + (2 * math.pi - 2 * gap[:, None]) * np.linspace(0, 1, cols)[None, :]
        # (the skirt's back is cut up the middle, one side lying over the other)
        P = self.on_coat(A, Z[:, None])
        N = sheet_normals(P)
        if (N[60, cols // 4] * (P[60, cols // 4] - np.array((0, 0, P[60, cols // 4, 2])))).sum() < 0:
            N = -N
        crease = S.folds([((0, .01, .98), (0, .01, 1.42), .8, .3, .10), ((.15, .02, 1.40), (.17, .02, 1.10), .9, .2, .08),
                          ((-.15, .02, 1.40), (-.17, .02, 1.10), .9, .2, .08), ((.13, .02, .95), (.17, .02, .55), .5, 0, .10),
                          ((-.13, .02, .95), (-.17, .02, .55), .5, 0, .10)], base=.35, size=.0050, seed=5.0, pitch=16)
        Q = P.reshape(-1, 3)
        P = P + N * crease(Q[:, 0], Q[:, 1], Q[:, 2]).reshape(rows, cols)[..., None]
        coat = B.poly(P.reshape(-1, 3), sheet_faces(rows, cols), M["coat"], solid=.005, name="coat", smooth=True)
        hem = [P[-1], P[90:, 0], P[90:, -1]]
        for line in hem:
            B.tube([tuple(p) for p in line[::3]], .0032, M["coat"])
        # a lining of rust red inside the skirt
        inner = P[96:, :] - N[96:, :] * .006
        B.poly(inner.reshape(-1, 3), sheet_faces(rows - 96, cols), M["lining"], name="skirt_lining", smooth=True)
        # the placket and its buttons
        e = R(8.5)
        zs = np.linspace(1.455, .925, 60)
        pl = self.on_coat((front + np.linspace(-e, e, 12))[None, :], zs[:, None], .0045)
        B.poly(pl.reshape(-1, 3), sheet_faces(60, 12), M["coat"], solid=.005, name="placket", smooth=True)
        for i in range(6):
            z = 1.335 - i * .076
            at = V(self.on_coat(front + R(1.5), z, .0095))
            B.ball(at, .0118, M["brass"], scale=(1, .5, 1), segs=24)
            B.torus(at, .0122, .0020, M["iron"], rot=(math.pi / 2, 0, 0))
        # a half belt behind, on two buttons
        band = self.on_coat(np.linspace(R(55), R(125), 40)[None, :], (1.045 + np.linspace(-.019, .019, 6))[:, None], .006)
        B.poly(band.reshape(-1, 3), sheet_faces(6, 40), M["coat"], solid=.005, name="half_belt", smooth=True)
        for a in (60, 120):
            B.ball(tuple(self.on_coat(R(a), 1.045, .0105)), .0118, M["brass"], scale=(1, .5, 1), segs=24)
        # the sewn patch beside the placket, and a second on the skirt; pocket flaps
        for a, z, w, h, m in ((-90 + 34, 1.135, .058, .066, "lining"), (180 - 118 + 0, .70, .070, .078, "mantle"), (-90 - 50, .78, .05, .06, "lining")):
            n = 14
            aa, zz = np.linspace(-1, 1, n), np.linspace(-1, 1, n)
            half = w / .32 / 2
            c = np.stack([np.stack([self.on_coat(R(a) + half * u + .03 * v, z - h / 2 * v + .003 * u, .0052) for u in aa]) for v in zz])
            B.poly(c.reshape(-1, 3), sheet_faces(n, n), M[m], solid=.0022, name="patch", smooth=True)
            edge = [c[1, 1:-1], c[-2, 1:-1], c[1:-1, 1], c[1:-1, -2]]
            for line in edge:
                for i in range(0, len(line) - 1, 2):
                    q0, q1 = V(line[i]), V(line[i + 1])
                    out = V((q0.x, q0.y * 1.3, 0)).normalized() * .0022
                    self.bar(q0 + out, q1 + out, .0010, None, M["thread"], 6)
        for s in (-1, 1):
            aa = np.linspace(-.24, .24, 14)
            fl = np.stack([self.on_coat(front + s * R(58) + aa * 1.0, .915 - .044 * v + .008 * s * aa / .24, .007 + .002 * v) for v in np.linspace(0, 1, 6)])
            B.poly(fl.reshape(-1, 3), sheet_faces(6, 14), M["coat"], solid=.005, name="flap", smooth=True)
        # the collar: tall, open at the throat, lined in rust red
        rings = []
        for i in range(8):
            t = i / 7
            th = front + R(42) + (2 * math.pi - R(84)) * np.linspace(0, 1, 61)
            back = .5 - .5 * np.cos(th - front)
            tall = .024 + .094 * back
            r = .0720 + .0270 * t + .008 * t * t
            rings.append(np.stack([r * np.cos(th), .014 + r * 1.04 * np.sin(th), 1.470 + tall * t], -1))
        rings = np.array(rings)
        B.poly(rings.reshape(-1, 3), sheet_faces(8, 61), M["coat"], solid=.006, name="collar", smooth=True)
        B.tube([tuple(p) for p in rings[-1]], .0032, M["brass"])
        inn = rings.copy()
        c = np.array((0, .014, 0))
        inn[..., :2] = c[:2] + (inn[..., :2] - c[:2]) * (1 - .0048 / .085)
        B.poly(inn.reshape(-1, 3), sheet_faces(8, 61), M["lining"], solid=.001, name="collar_lining", smooth=True)
        a = np.linspace(0, 2 * math.pi, 49)
        band = np.stack([np.stack([.0655 * np.cos(a), .014 + .068 * np.sin(a), z - cut * step(.55, .95, -np.sin(a))], -1)
                         for z, cut in ((1.440, 0.0), (1.503, .016))])
        B.poly(band.reshape(-1, 3), sheet_faces(2, 49), M["lining"], solid=.002, name="stock", smooth=True)
        self.add_soft(before)

    # ---- the mantle
    ROWS, COLS = 40, 170

    def _mantle(self):
        front = -math.pi / 2
        T = np.linspace(0, 1, self.ROWS)[:, None]
        gap = R(5) + R(24) * T ** 1.3
        A = front + gap + (2 * math.pi - 2 * gap) * np.linspace(0, 1, self.COLS)[None, :]
        z = 1.486 - .300 * T ** 1.30
        a = .080 + .168 * step(-.10, .42, T) + .034 * T
        b = .078 + .070 * step(-.10, .50, T) + .032 * T
        fold = T ** .9 * (.058 * np.sin(A * 11 + .6) + .026 * np.sin(A * 23 + 2.0))
        hang = .014 * T * np.sin(A * 11 + 2.2)
        k = 1 + fold
        self.cape = np.stack([a * k * np.cos(A), .014 + b * k * np.sin(A), z + hang], -1)
        self.cape_o = B.poly(self.cape.reshape(-1, 3), [f[::-1] for f in sheet_faces(self.ROWS, self.COLS)], self.M["mantle"], solid=.0055, name="mantle", smooth=True)
        keep_rest(self.cape_o, self.cape.reshape(-1, 3))
        self.cape_o.data.materials.append(self.M["lining"])       # its inner side
        md = [m for m in self.cape_o.modifiers if m.type == "SOLIDIFY"][0]
        md.offset, md.material_offset = 1.0, 1
        self._link_up()
        self.braid = [Sweep(self.COLS, .0034, self.M["brass"], "hem"), Sweep(self.ROWS, .0034, self.M["brass"], "edge"),
                      Sweep(self.ROWS, .0034, self.M["brass"], "edge")]
        # the clasp: a lamp in a brass ring
        M = self.M
        self.lamp_m = B.glow("wb_lamp", pal("glow", 14), 1.2)
        self.core_m = B.glow("wb_core", pal("glow", 27), 3.0)

        def clasp():
            k = .30
            B.torus((0, 0, 0), .085 * k, .022 * k, M["brass"], rot=(math.pi / 2, 0, 0))
            B.ball((0, 0, 0), .072 * k, self.lamp_m, scale=(1, .5, 1))
            B.ball((0, -.03 * k, 0), .034 * k, self.core_m, scale=(1, .5, 1))
            B.cyl((0, .006, 0), .024, .008, M["iron"], rot=(math.pi / 2, 0, 0), verts=32)
            for a in range(0, 360, 60):
                B.ball((.085 * k * math.cos(R(a)), -.012 * k, .085 * k * math.sin(R(a))), .017 * k, M["steel"], segs=16)
            self.lights.append((B.lamp((0, -.075, .006), 1.0, pal("glow", 20), radius=.024), 5.0 * (.30 / 1.15) ** 2, "lamp"))
        self.clasp = self.joint("clasp", clasp)
        self.pins = [Sweep(12, .0034, M["brass"], "pin") for _ in (0, 1)]
        self.feeds = [Sweep(24, .0085, M["rubber"], "feed", 14) for _ in (0, 1)]

    def _drape(self, arms):
        """The mantle as cloth: hung from the neck, held loosely to its own cut, laid on the shoulders, the arms and the
        coat. It goes on from where it was at the last pose, so poses are to be given in the order they are seen."""
        shape = (self.ROWS, self.COLS, 3)
        goal = self.D(self.cape.reshape(-1, 3)).reshape(shape)
        links = self._links
        T = np.linspace(0, 1, self.ROWS)[:, None, None]
        hold = np.where(T < .10, 1.0, .10 * (1 - T) ** 2 + .012)
        c = [np.array(self.D(np.array((x, .012, z)))) for x, z in ((-.055, 1.02), (-.055, 1.34), (.055, 1.02), (.055, 1.34))]
        solid = list(arms) + [(c[0], c[1], .124), (c[2], c[3], .124)]
        if self.X is None:
            self.X, self.last, self.solid = goal.copy(), goal.copy(), solid
        X, last = self.X, self.last
        STEPS = 5
        for k in range(STEPS):
            u = (k + 1) / STEPS
            now = [(a0 + (a1 - a0) * u, b0 + (b1 - b0) * u, r) for (a0, b0, r), (a1, b1, _) in zip(self.solid, solid)]
            X, last = X + (X - last) * .82, X
            X[..., 2] -= .00035
            X = X + (goal - X) * hold
            for it in range(14):
                push = np.zeros(shape)
                for (sa, sb, rest, stiff) in links:
                    d = X[sb] - X[sa]
                    n = np.sqrt((d * d).sum(-1))
                    f = (d * ((n - rest) / np.maximum(n, 1e-7) * stiff)[..., None])
                    push[sa] += f
                    push[sb] -= f
                X = X + push * .22
                if it % 2:
                    P = X.reshape(-1, 3)
                    for a, b, r in now:
                        d = b - a
                        t = np.clip(((P - a) @ d) / (d @ d), 0, 1)
                        q = P - a - t[:, None] * d
                        n = np.linalg.norm(q, axis=1)
                        P = P + q / np.maximum(n, 1e-6)[:, None] * np.maximum(0, r - n)[:, None]
                    X = P.reshape(shape)
                X[:4] = goal[:4]
        self.X, self.last, self.solid = X, last, solid
        put_coords(self.cape_o, X.reshape(-1, 3))
        for s, line in zip(self.braid, (X[-1], X[:, 0], X[:, -1])):
            s.set(line)
        return X

    def _link_up(self):
        """The cloth's threads: across, along, slantwise, and over two places against sharp folds."""
        C, out = self.cape, []
        e = slice(None)

        def pair(sa, sb, stiff):
            out.append((sa, sb, np.linalg.norm(C[sb] - C[sa], axis=-1), stiff))
        pair((slice(None, -1), e), (slice(1, None), e), 1.0)
        pair((e, slice(None, -1)), (e, slice(1, None)), 1.0)
        pair((slice(None, -1), slice(None, -1)), (slice(1, None), slice(1, None)), .4)
        pair((slice(None, -1), slice(1, None)), (slice(1, None), slice(None, -1)), .4)
        pair((slice(None, -2), e), (slice(2, None), e), .25)
        pair((e, slice(None, -2)), (e, slice(2, None)), .25)
        pair((slice(None, -5), e), (slice(5, None), e), .15)
        pair((e, slice(None, -5)), (e, slice(5, None)), .15)
        self._links, self.X = out, None

    def settle(self, p, start=None, steps=30):
        """Moves to a pose by way of standing, so that the mantle comes to lie as it would."""
        a = start or {}
        for i in range(steps + 14):
            self.pose(mix(a, p, min(1.0, i / steps)))

    # ---- the arms
    def _hand(self, side, plate):
        """Palm, four fingers of three bones, a thumb of two. Its own space: z along the fingers, y the way the palm faces;
        the thumb is at x = side."""
        M, k, x = self.M, HAND, side

        def palm():
            B.ball((0, 0, 0), .070 * k, M["brass"], segs=24)
            B.cyl((0, 0, .045 * k), .062 * k, .05 * k, M["steel"], verts=28, bevel=.008 * k)
            B.box((0, 0, .16 * k), (.2 * k, .06 * k, .2 * k), M["iron"], .02 * k)
            # the back of the hand: a glazed plate, a little domed, in a brass rim
            n = 15
            u = np.linspace(-1, 1, n)
            w = lambda v: .104 * (1 - .16 * (v < 0) * v * v)  # noqa: E731
            G = np.array([[(w(v) * a * k, -(.040 + .022 * (1 - a * a) * (1 - .5 * v * v)) * k, (.165 + .100 * v * (1 - .10 * a * a)) * k) for a in u] for v in u])
            B.poly(G.reshape(-1, 3), sheet_faces(n, n), plate, solid=.010 * k, name="hand_plate", smooth=True)
            B.tube([tuple(p) for p in np.concatenate([G[0], G[1:, -1], G[-1, -2::-1], G[-2:0:-1, 0]])], .0075 * k, M["brass"], cyclic=True)
            B.cyl((0, 0, .285 * k), .040 * k, .27 * k, M["steel"], rot=(0, math.pi / 2, 0), verts=20, bevel=.01 * k)
            for f in range(4):
                u_ = f - 1.5
                self.bar((-x * u_ * .03 * k, -.045 * k, .07 * k), (-x * u_ * .066 * k, -.034 * k, .30 * k), .007 * k, None, M["iron"], 8)
        out = dict(palm=self.joint("palm", palm), fingers=[], thumb=[])

        def bone(length, r, tip):
            def make():
                B.ball((0, 0, 0), (r + .006) * k, M["steel"], segs=20)
                self.bar((0, 0, 0), (0, 0, length * k), r * k, (r - .004) * k, M["brass"], 16)
                B.torus((0, 0, length * k * .2), r * k, .004 * k, M["iron"])
                if tip:
                    B.ball((0, 0, length * k), tip * k, M["brass"], segs=16)
            return make
        for f in range(4):
            u_, scale = f - 1.5, (1.0, 1.1, 1.02, .82)[f]
            chain, parent, at = [], out["palm"], (-x * u_ * .066 * k, -.004 * k, .30 * k)
            for i, (ln, r) in enumerate(((.135, .031), (.095, .027), (.075, .023))):
                j = self.joint("f%d%d" % (f, i), bone(ln * scale, r, .021 if i == 2 else 0))
                j.parent, j.location = parent, at
                j.rotation_mode = "QUATERNION"
                parent, at = j, (0, 0, ln * scale * k)
                chain.append(j)
            out["fingers"].append((u_, chain))
        for ln, r, tip in ((.13, .036, 0), (.10, .030, .027)):
            j = self.joint("thumb", bone(ln, r, tip))
            j.parent = out["palm"]
            out["thumb"].append((j, ln))
        out["x"] = x
        return out

    def _set_hand(self, h, m, c, spread, thumb):
        h["palm"].matrix_basis = m
        x, k = h["x"], HAND
        for f, (u, chain) in enumerate(h["fingers"]):
            fan = spread * u * -.22 * x
            curl = c[f]
            for i, (j, more) in enumerate(zip(chain, (curl, .9 * curl + .12, .7 * curl + .1))):
                q = Matrix.Rotation(-more, 3, "X")
                if i == 0:
                    q = Matrix.Rotation(fan, 3, "Y") @ q
                j.rotation_quaternion = q.to_quaternion()
        p = V((x * .12, .01, .10)) * k
        d = V((x * .50, .18 + thumb, .72)).normalized()
        for (j, ln), more in zip(h["thumb"], (0.0, thumb)):
            d = (d + V((-x * more * .3, more * .6, 0))).normalized()
            j.matrix_basis = frame((1, 0, 0) if abs(d.x) < .9 else (0, 1, 0), d, p)
            p = p + d * ln * k

    def _arms(self):
        M = self.M
        # the bare arm: steel rods, glazed plates, a round brass elbow

        def upper():
            B.ball((0, 0, 0), .050, M["steel"])
            B.torus((0, 0, -.045), .036, .006, M["brass"])
            self.bar((0, 0, 0), (0, 0, -UPPER), .014, None, M["steel"], 16)
            for s in (-1, 1):
                self.bar((s * .024, 0, -.05), (s * .024, 0, -UPPER + .012), .0055, None, M["iron"], 10)
            at = self.shell([(.20, .040, .040, 0, 0), (.35, .044, .046, 0, 0), (.6, .040, .043, 0, 0), (.83, .034, .036, 0, 0)], M["enamel"], UPPER)
            self.mend(at, [(.24, 40), (.42, 62), (.55, 48), (.80, 74)])
        self.b_upper = self.joint("b_upper", upper)

        def elbow():
            B.cyl((0, 0, 0), .034, .058, M["brass"], rot=(0, math.pi / 2, 0), verts=40, bevel=.004)
            B.cyl((0, 0, 0), .021, .070, M["steel"], rot=(0, math.pi / 2, 0), verts=28, bevel=.003)
            for s in (-1, 1):
                B.cyl((s * .036, 0, 0), .007, .006, M["iron"], rot=(0, math.pi / 2, 0), verts=6)

        def fore():
            elbow()
            self.bar((0, 0, 0), (0, 0, -FORE), .013, None, M["steel"], 16)
            at = self.shell([(.17, .036, .038, 0, 0), (.36, .0405, .044, 0, .002), (.62, .034, .036, 0, .001), (.86, .0255, .0265, 0, 0)],
                            M["enamel_worn"], FORE, open_=(R(90), R(16)))
            self.mend(at, [(.20, -62), (.33, -84), (.42, -70), (.60, -96), (.74, -88), (.85, -112)], staples=.034)
            self.mend(at, [(.42, -70), (.50, -42), (.47, -20)])
            self.rivet(at, [(.23, -20), (.23, -160), (.80, -30), (.80, -150)])
            for s in (-1, 1):
                self.bar((s * .019, .006, -.03), (s * .017, .004, -FORE + .022), .0045, None, M["iron"], 10)
            B.torus((0, 0, -FORE + .020), .020, .005, M["brass"])
            # the cable in the open slot, looping out by the elbow
            B.tube([(0, .030, .012), (0, .062, -.035), (0, .056, -.085), (0, .034, -.13), (0, .028, -.19), (0, .022, -FORE + .012)], .0062, M["rubber"])
            B.cyl((0, .030, .010), .010, .014, M["brass"], verts=16)
        self.b_fore = self.joint("b_fore", fore)
        self.b_hand = self._hand(-1, M["enamel_worn"])

        # the sleeved arm: cloth from the shoulder to a deep cuff with three stripes
        self.SR, self.SC = 90, 56
        self.sleeve = B.poly(np.zeros((self.SR * self.SC, 3)), sheet_faces(self.SR, self.SC, True), M["coat"], name="sleeve", smooth=True)
        self.L = UPPER + FORE - .030
        s = np.linspace(0, 1, self.SR)
        th = np.arange(self.SC) * 2 * math.pi / self.SC
        self.sleeve_r = S._smooth(np.array((0, .12, .30, .52, .62, 1.0)), np.array((.050, .058, .053, .050, .051, .043)), s)
        flat = np.stack([np.cos(th)[None, :] * self.sleeve_r[:, None], np.sin(th)[None, :] * self.sleeve_r[:, None],
                         np.repeat(-s[:, None] * self.L, self.SC, 1)], -1)
        keep_rest(self.sleeve, flat.reshape(-1, 3) + np.array((.4, 0, 1.4)))
        f = S.folds([((0, 0, 0), (0, 0, -UPPER), .5, 1.0, .08), ((0, 0, -UPPER), (0, 0, -self.L), 1.0, .5, .08)], base=.35, size=.0056, seed=8.0)
        q = flat.reshape(-1, 3)
        self.sleeve_fold = f(q[:, 0], q[:, 1], q[:, 2]).reshape(self.SR, self.SC)

        def cuff():
            z = -FORE + .030
            self.bar((0, 0, 0), (0, 0, -FORE), .013, None, M["steel"], 16)
            c = .0485
            n, rows = 48, 12
            a = np.arange(n) * 2 * math.pi / n
            G = np.stack([np.stack([(c + .004 * t + .0012 * np.sin(3 * a)) * np.cos(a), (c + .004 * t + .0012 * np.sin(3 * a)) * np.sin(a),
                                    np.full(n, z + .078 - .078 * t)], -1) for t in np.linspace(0, 1, rows)])
            B.poly(G.reshape(-1, 3), sheet_faces(rows, n, True), M["mantle"], solid=.004, name="cuff", smooth=True)
            for row in (G[0], G[-1]):
                B.tube([tuple(p) for p in row], .0030, M["brass"], cyclic=True)
            for i in range(3):
                B.torus((0, 0, z + .092 + .013 * i), .0478 + .0012 * i, .0024, M["gold"])
            for i in (0, 1):
                B.ball((.053, 0, z + .022 + .030 * i), .0065, M["brass"], scale=(.6, 1, 1), segs=16)
            B.cyl((0, 0, z + .004), .044, .004, M["iron"], verts=32)
        self.cuff = self.joint("cuff", cuff)
        self.s_hand = self._hand(1, M["enamel"])

    def _set_sleeve(self, s, e, w):
        s, e, w = (np.array(v) for v in (s, e, w))
        u, v = (e - s) / np.linalg.norm(e - s), (w - e) / np.linalg.norm(w - e)
        bend = math.acos(max(-1, min(1, float(u @ v))))
        # its middle line: straight, round the elbow, straight
        t = np.linspace(0, 1, self.SR) * self.L
        c = .055
        C = np.empty((self.SR, 3))
        for i, d in enumerate(t):
            if d < UPPER - c:
                C[i] = s + u * d
            elif d > UPPER + c:
                C[i] = e + v * (d - UPPER)
            else:
                q = (d - UPPER + c) / (2 * c)
                a, b = e - u * c, e + v * c
                C[i] = (1 - q) ** 2 * a + 2 * q * (1 - q) * e + q * q * b
        T = np.gradient(C, axis=0)
        T /= np.linalg.norm(T, axis=1)[:, None]
        h = np.cross(u, v)
        h = h / np.linalg.norm(h) if np.linalg.norm(h) > 1e-4 else np.array((1.0, 0, 0))
        th = np.arange(self.SC) * 2 * math.pi / self.SC
        near = np.exp(-((t - UPPER) / .075) ** 2)
        out = np.empty((self.SR, self.SC, 3))
        inward = v - u                                            # to the elbow's hollow
        for i in range(self.SR):
            y = np.cross(T[i], h)
            y /= np.linalg.norm(y)
            x = np.cross(y, T[i])
            d = np.cos(th)[:, None] * x + np.sin(th)[:, None] * y
            hollow = np.clip(d @ inward, 0, 2) / 2
            r = self.sleeve_r[i] + self.sleeve_fold[i] * (1 + .5 * bend * near[i])
            r = r + near[i] * bend * (.0045 * np.cos((t[i] - UPPER) * 2 * math.pi / .030) * hollow * 2 - .010 * hollow)
            out[i] = C[i] + d * r[:, None]
        put_coords(self.sleeve, out.reshape(-1, 3))

    # ---- the legs: glazed plates on steel rods, brass knees, iron feet
    def _legs(self):
        M = self.M
        self.legs = {}
        for side in (-1, 1):
            hurt = side < 0

            def thigh():
                B.ball((0, 0, 0), .052, M["steel"])
                B.torus((0, 0, -.052), .042, .006, M["brass"])
                self.bar((0, 0, 0), (0, 0, -THIGH), .017, None, M["steel"], 16)
                for s in (-1, 1):
                    self.bar((s * .036, 0, -.05), (s * .036, 0, -THIGH + .014), .0075, None, M["iron"], 12)
                at = self.shell([(.16, .066, .072, 0, 0), (.36, .070, .077, 0, -.003), (.62, .060, .066, 0, -.003), (.85, .046, .050, 0, -.002)],
                                M["enamel"], THIGH, thick=.004, power=2.2)
                if hurt:
                    self.mend(at, [(.18, -120), (.38, -98), (.52, -112), (.66, -84), (.84, -96)], .0034, staples=.040)
                    self.mend(at, [(.52, -112), (.60, -140), (.72, -148)], .0034)
                else:                                           # a riveted brass plate over a hole
                    n = 14
                    G = np.array([[at(.60 + .085 * v, R(-72 + 26 * a), .0035) for a in np.linspace(-1, 1, n)] for v in np.linspace(-1, 1, n)])
                    B.poly(G.reshape(-1, 3), sheet_faces(n, n), M["brass"], solid=.003, name="plate", smooth=True)
                    self.rivet(lambda t, a, off: at(t, a, off + .005), [(.60 + .068 * v, -72 + 21 * a) for a in (-1, 0, 1) for v in (-1, 0, 1) if a or v], m=M["steel"])
                self.rivet(at, [(.80, -55), (.80, -125), (.21, -60), (.21, -120)])

            def shin():
                B.cyl((0, 0, 0), .043, .072, M["brass"], rot=(0, math.pi / 2, 0), verts=44, bevel=.005)
                B.cyl((0, 0, 0), .027, .088, M["steel"], rot=(0, math.pi / 2, 0), verts=32, bevel=.004)
                for s in (-1, 1):
                    B.cyl((s * .045, 0, 0), .010, .008, M["iron"], rot=(0, math.pi / 2, 0), verts=6)
                # the knee's own small guard, domed
                n = 21
                u = np.linspace(-1, 1, n)
                G = []
                for v in u:
                    row = []
                    for a in u:
                        rr = min(1.0, math.hypot(a, v))
                        q = math.atan2(v, a)
                        a_, v_ = max(abs(a), abs(v)) * math.cos(q), max(abs(a), abs(v)) * math.sin(q)
                        rr = max(abs(a), abs(v))
                        row.append((a_ * .040, -.030 - .032 * math.sqrt(1 - .82 * rr * rr), v_ * .050 + .004))
                    G.append(row)
                G = np.array(G)
                B.poly(G.reshape(-1, 3), sheet_faces(n, n), M["enamel"], solid=.004, name="knee", smooth=True)
                B.tube([tuple(p) for p in np.concatenate([G[0], G[1:, -1], G[-1, -2::-1], G[-2:0:-1, 0]])[::2]], .0032, M["brass"], cyclic=True)
                self.bar((0, 0, 0), (0, 0, -SHIN), .016, None, M["steel"], 16)
                for s in (-1, 1):
                    self.bar((s * .026, .010, -.03), (s * .022, .006, -SHIN + .010), .0065, None, M["iron"], 12)
                at = self.shell([(.165, .046, .050, 0, 0), (.36, .052, .060, 0, .010), (.60, .042, .047, 0, .006), (.86, .032, .036, 0, 0)],
                                M["enamel_worn"] if not hurt else M["enamel"], SHIN, thick=.004, power=2.1)
                for s in ((-1, 1) if not hurt else (1,)):         # straps of brass round the plate
                    t = .30 if s < 0 else .72
                    B.tube([tuple(at(t, a, .002)) for a in np.linspace(0, 2 * math.pi, 40, endpoint=False)], .0040, M["brass"], cyclic=True)
                if hurt:
                    self.mend(at, [(.17, -70), (.30, -92), (.40, -78), (.50, -100)], .0032)
                else:
                    self.mend(at, [(.34, -118), (.45, -96), (.55, -104), (.68, -80)], .0032, staples=.036)
                self.rivet(at, [(.80, -50), (.80, -130), (.22, -45), (.22, -135)])
                B.torus((0, 0, -SHIN + .034), .025, .006, M["brass"])

            def foot():                                          # its own space: the ankle at the origin, the toe to -y
                B.cyl((0, 0, 0), .026, .062, M["brass"], rot=(0, math.pi / 2, 0), verts=36, bevel=.004)
                B.cyl((0, 0, 0), .015, .072, M["steel"], rot=(0, math.pi / 2, 0), verts=24, bevel=.003)
                g0 = -ANKLE
                body = S.join(S.limb([(0, .045, g0 + .046), (0, -.065, g0 + .044), (side * .004, -.160, g0 + .032)], [.035, .042, .034], .04),
                              S.limb([(0, .008, g0 + .074), (0, -.075, g0 + .052)], [.034, .032], .03), k=.030)
                floor_ = lambda X, Y, Z: g0 + .020 - Z  # noqa: E731
                body = S.both(body, floor_, .004)
                notch = S.ball((0, .004, .006), (.05, .046, .042))
                body = S.less(body, notch, .006)
                cut = lambda y, slope: (lambda X, Y, Z: np.abs(Y - y + slope * (Z - g0)) / math.sqrt(1 + slope * slope) - .0016)  # noqa: E731
                up = S.less(S.less(S.less(body, cut(-.108, .35), .002), cut(-.062, .35), .002), cut(.030, -.3), .002)
                S.mesh(up, (-.07, -.22, g0), (.07, .11, .03), .0022, M["enamel_worn"] if hurt else M["enamel"], "foot")
                S.mesh(S.grow(body, -.004), (-.07, -.22, g0), (.07, .11, .03), .003, M["iron"], "foot_core")
                sole = lambda X, Y, Z: S.smax(body(X, Y, np.full_like(Z, g0 + .040)) - .004, np.maximum(g0 - Z, Z - g0 - .018), .004)  # noqa: E731
                S.mesh(sole, (-.08, -.23, g0 - .006), (.08, .12, g0 + .03), .0026, M["sole"], "sole", relax=1)
                toe = lambda X, Y, Z: np.maximum(np.maximum(body(X, Y, Z) - .0022, -body(X, Y, Z) - .003), Y + .168)  # noqa: E731
                S.mesh(toe, (-.07, -.22, g0), (.07, -.12, .0), .0020, M["brass"], "toe_cap")
                for s in (-1, 1):
                    B.ball((s * .041, -.052, g0 + .046), .0042, M["brass"], segs=12)
            self.legs[side] = dict(thigh=self.joint("thigh", thigh), shin=self.joint("shin", shin), foot=self.joint("foot", foot))

        def pelvis():
            B.ball((0, .008, .945), .001, M["iron"])
            B.box((0, .010, .930), (.18, .075, .060), M["iron"], .012)
            B.cyl((0, .010, .985), .040, .10, M["steel"], verts=32, bevel=.004)
        self.pelvis = self.joint("pelvis", pelvis)

    STANCE = {-1: ((-.112, .030, ANKLE), -16), 1: ((.118, -.020, ANKLE), 20)}

    # ---- moving it
    def pose(self, p):
        self.p = dict(REST)
        self.p.update(p)
        p = self.p
        self.pelvis.matrix_basis = Matrix.Translation(V(p["hips"]))
        # legs
        for side, parts in self.legs.items():
            at, yaw, *pitch = p.get("stance", self.STANCE)[side]     # (and the toe's rise in degrees, walking)
            toe = Matrix.Rotation(R(yaw), 3, "Z")
            hip = V((HIP[0] * side, HIP[1], HIP[2])) + V(p["hips"])
            knee, ankle = two_bones(hip, at, THIGH, SHIN, toe @ V((0, -1, 0)))
            x = toe @ V((1, 0, 0))
            parts["thigh"].matrix_basis = frame(x, hip - knee, hip)
            parts["shin"].matrix_basis = frame(x, knee - ankle, knee)
            parts["foot"].matrix_basis = Matrix.Translation(ankle) @ (toe @ Matrix.Rotation(-R(sum(pitch)), 3, "X")).to_4x4()
            self.knees[side] = (hip, knee)
        for o, P in self.soft:
            put_coords(o, self.skirt(P, self.D(P)))
        # arms
        capsules = []
        turn = self.turning()
        for side, name in ((-1, "right"), (1, "left")):
            a = p[name]
            mir = V((side, 1, 1))
            sh = V(self.D(np.array((SHOULDER[0] * side, SHOULDER[1], SHOULDER[2]))))
            raw = V(a["w"]) * mir
            loose = a.get("loose", 1.0)
            w = raw.lerp(V(self.D(np.array(raw)) if raw.z > 1.0 else self.D(np.array((raw.x, raw.y, 1.36))) + np.array((0, 0, raw.z - 1.36))), loose)
            q = Matrix().to_3x3().lerp(turn, loose)
            f, n, pole = q @ (V(a["f"]) * mir), q @ (V(a["n"]) * mir), q @ (V(a["e"]) * mir)
            el, w = two_bones(sh, w, UPPER, FORE, pole)
            f = f.normalized()
            n = (n - f * n.dot(f)).normalized()
            hand = Matrix((n.cross(f), n, f)).transposed().to_4x4()
            hand.translation = w
            hinge = (el - sh).cross(w - el)
            hinge = hinge.normalized() if hinge.length > 1e-6 else V((1, 0, 0))
            if hinge.x < 0:
                hinge = -hinge
            if side < 0:
                self.b_upper.matrix_basis = frame(hinge, sh - el, sh)
                self.b_fore.matrix_basis = frame(hinge, el - w, el)
                self._set_hand(self.b_hand, hand, a["c"], a["s"], a["t"])
                capsules += [(np.array(sh), np.array(el), .062), (np.array(el), np.array(w), .058)]
            else:
                self._set_sleeve(sh, el, w)
                self.cuff.matrix_basis = frame(hinge, el - w, el)
                self._set_hand(self.s_hand, hand, a["c"], a["s"], a["t"])
                capsules += [(np.array(sh), np.array(el), .070), (np.array(el), np.array(w), .064)]
        G = self._drape(capsules)
        # the clasp and its pins
        c = V(self.D(np.array((0, -.118, 1.452))))
        self.clasp.matrix_basis = Matrix.Translation(c) @ (turn @ Matrix.Rotation(R(-14), 3, "X")).to_4x4()
        for s, sw in zip((-1, 1), self.pins):
            edge = G[8, 4 if s > 0 else -5]
            a, b = c + turn @ V((s * .025, 0, 0)), V(edge) + turn @ V((0, -.007, 0))
            sw.set([tuple(a.lerp(b, i / 11) + turn @ V((0, -.004 * math.sin(math.pi * i / 11), 0))) for i in range(12)])
        self.lamp_m.node_tree.nodes["Emission"].inputs[1].default_value = 1.2 * p["lamp"]
        self.core_m.node_tree.nodes["Emission"].inputs[1].default_value = 3.0 * p["lamp"]
        # the head
        shape = (round(p["jaw"], 3), round(p["purse"], 3))
        if shape != self._shape:
            old.remouth(shape[0], shape[1], 0.0)
            self._shape = shape
        lid = (round(p["lids"], 3), round(p["brow"], 3), round(p["look"][0], 3), round(p["look"][1], 3))
        if lid != self._lid:
            self.eyes.set(*lid)
            self._lid = lid
        neck = V(self.D(np.array(NECK)))
        look = turn @ Matrix.Rotation(p["yaw"], 3, "Z") @ Matrix.Rotation(p["bow"], 3, "X") @ Matrix.Rotation(p["roll"], 3, "Y")
        self.head.rotation_mode = "XYZ"
        self.head.location, self.head.rotation_euler, self.head.scale = neck, look.to_euler(), (HEAD,) * 3
        self.chin = look
        for s, sw in zip((-1, 1), self.feeds):
            nape = neck + look @ (V((s * .10, .27, .20)) * HEAD)
            away = look @ V((s * .012, .05, -.02))
            low = V(self.D(np.array((s * .040, .098, 1.468))))
            sw.set(smooth_line([nape - away * .4, nape, nape + away, low + V((0, .012, .035)), low - V((0, .02, .03))], 24))
        size = self.root.scale[0]
        for o, e, by in self.lights:
            if o.name in bpy.data.objects:
                o.data.energy = e * size * size * (p["lamp"] if by == "lamp" else 1.0)
