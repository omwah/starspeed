"""Soft shapes for the pilot figures: distance fields worked out with numpy, turned into meshes by
OpenVDB (which Blender brings along), folded like cloth, and coloured by zones kept on the mesh.
A field is a function that takes X, Y, Z arrays (metres; the figure looks along -y, z is up) and gives
the distance to a surface, negative inside."""
import math
import time

import bpy
import numpy as np
import openvdb

import blend as B


# ---- numbers
def lerp(a, b, t):
    return a + (b - a) * t


def step(a, b, x):
    t = np.clip((x - a) / (b - a), 0.0, 1.0)
    return t * t * (3 - 2 * t)


def smin(a, b, k):
    """The nearer of two surfaces, melted together over k."""
    h = np.clip(0.5 + 0.5 * (b - a) / k, 0, 1)
    return b + (a - b) * h - k * h * (1 - h)


def smax(a, b, k):
    return -smin(-a, -b, k)


_rng = np.random.RandomState(7)
_perm = _rng.permutation(256)
_perm = np.concatenate([_perm, _perm, _perm])
_val = _rng.rand(256) * 2 - 1


def noise(x, y, z):
    """Smooth value noise, about -1 to 1."""
    xi, yi, zi = np.floor(x).astype(int), np.floor(y).astype(int), np.floor(z).astype(int)
    fx, fy, fz = x - xi, y - yi, z - zi
    u, v, w = (f * f * f * (f * (f * 6 - 15) + 10) for f in (fx, fy, fz))
    out = 0
    for dx in (0, 1):
        for dy in (0, 1):
            for dz in (0, 1):
                h = _val[_perm[_perm[_perm[(xi + dx) & 255] + ((yi + dy) & 255)] + ((zi + dz) & 255)]]
                out = out + h * (u if dx else 1 - u) * (v if dy else 1 - v) * (w if dz else 1 - w)
    return out


def ridge(n, sharp=1.0):
    """Turns noise into folds: rounded crests with narrow valleys between."""
    return 1 - np.abs(n) ** sharp * 2


# ---- fields
def ball(c, r):
    r = np.broadcast_to(np.asarray(r, float), (3,))

    def f(X, Y, Z):
        q = np.sqrt(((X - c[0]) / r[0]) ** 2 + ((Y - c[1]) / r[1]) ** 2 + ((Z - c[2]) / r[2]) ** 2)
        return (q - 1) * float(min(r))
    return f


def limb(pts, rs, k=0.02, flat=None):
    """A chain of round cones through points, each as thick as its radius says."""
    pts = [np.array(p, float) for p in pts]

    def f(X, Y, Z):
        out = None
        for a, b, r0, r1 in zip(pts, pts[1:], rs, rs[1:]):
            d = b - a
            t = np.clip(((X - a[0]) * d[0] + (Y - a[1]) * d[1] + (Z - a[2]) * d[2]) / max(1e-9, d @ d), 0, 1)
            q = np.sqrt((X - a[0] - t * d[0]) ** 2 + (Y - a[1] - t * d[1]) ** 2 + (Z - a[2] - t * d[2]) ** 2) \
                - lerp(r0, r1, t * t * (3 - 2 * t) * 0.5 + t * 0.5)
            out = q if out is None else smin(out, q, k)
        return out
    return f


def trunk(keys, power=2.3):
    """A body of rounded-square slices: keys are (z, half width, half depth, middle y), upward."""
    ks = np.array(keys, float)

    def f(X, Y, Z):
        zz = np.clip(Z, ks[0, 0], ks[-1, 0])
        # (a smooth line through the keys)
        a, b, c = (_smooth(ks[:, 0], ks[:, i], zz) for i in (1, 2, 3))
        q = (np.abs(X / a) ** power + np.abs((Y - c) / b) ** power) ** (1 / power)
        d = (q - 1) * np.minimum(a, b)
        return smax(d, np.maximum(ks[0, 0] - Z, Z - ks[-1, 0]), 0.03)
    return f


def _smooth(xs, ys, x):
    """Monotone cubic through (xs, ys)."""
    h = np.diff(xs)
    s = np.diff(ys) / h
    m = np.zeros_like(ys)
    m[0], m[-1] = s[0], s[-1]
    for i in range(1, len(xs) - 1):
        m[i] = 0 if s[i - 1] * s[i] <= 0 else 2 * s[i - 1] * s[i] / (s[i - 1] + s[i])
    i = np.clip(np.searchsorted(xs, x, side="right") - 1, 0, len(xs) - 2)
    t = (x - xs[i]) / h[i]
    t2, t3 = t * t, t * t * t
    return ((2 * t3 - 3 * t2 + 1) * ys[i] + (t3 - 2 * t2 + t) * h[i] * m[i] + (-2 * t3 + 3 * t2) * ys[i + 1]
            + (t3 - t2) * h[i] * m[i + 1])


def brick(c, half, r=0.01, rot=None):
    """A box with rounded edges; rot is a 3x3 matrix whose columns are the box's own axes."""
    half = np.array(half, float) - r

    def f(X, Y, Z):
        q = (X - c[0], Y - c[1], Z - c[2])
        if rot is not None:
            m = np.array(rot)
            q = tuple(m[0, i] * q[0] + m[1, i] * q[1] + m[2, i] * q[2] for i in range(3))
        a = [np.abs(q[i]) - half[i] for i in range(3)]
        out = np.sqrt(sum(np.maximum(v, 0) ** 2 for v in a))
        return out + np.minimum(np.maximum(np.maximum(a[0], a[1]), a[2]), 0) - r
    return f


def drum(a, b, r, edge=0.004):
    """A flat-ended round bar from a to b."""
    a, b = np.array(a, float), np.array(b, float)
    L = np.linalg.norm(b - a)
    u = (b - a) / L

    def f(X, Y, Z):
        q = (X - a[0], Y - a[1], Z - a[2])
        t = q[0] * u[0] + q[1] * u[1] + q[2] * u[2]
        rad = np.sqrt(np.maximum(0, q[0] ** 2 + q[1] ** 2 + q[2] ** 2 - t * t))
        dx, dz = rad - r + edge, np.abs(t - L / 2) - L / 2 + edge
        return np.minimum(np.maximum(dx, dz), 0) + np.sqrt(np.maximum(dx, 0) ** 2 + np.maximum(dz, 0) ** 2) - edge
    return f


def join(*fs, k=0.02):
    def f(X, Y, Z):
        out = fs[0](X, Y, Z)
        for g in fs[1:]:
            out = smin(out, g(X, Y, Z), k)
        return out
    return f


def less(a, b, k=0.004):
    return lambda X, Y, Z: smax(a(X, Y, Z), -b(X, Y, Z), k)


def both(a, b, k=0.004):
    return lambda X, Y, Z: smax(a(X, Y, Z), b(X, Y, Z), k)


def grow(a, r):
    return lambda X, Y, Z: a(X, Y, Z) - r


def shell(a, t):
    """A skin of thickness t about a surface's inside."""
    return lambda X, Y, Z: np.maximum(a(X, Y, Z), -a(X, Y, Z) - t)


def flip(f):
    return lambda X, Y, Z: f(-X, Y, Z)


# ---- meshes
def mesh(f, lo, hi, vox, m=None, name="soft", fold=None, zones=None, relax=2):
    """The surface of field f inside the box lo..hi. `fold(x, y, z)` moves each point out along its normal
    (metres); `zones` {name: field} are kept on the mesh for the material."""
    t0 = time.time()
    lo, hi = np.array(lo, float), np.array(hi, float)
    n = np.ceil((hi - lo) / vox).astype(int) + 1
    band = 4 * vox
    # (first the middles of blocks of 8, then every place of the blocks the surface may pass through)
    Q = 8
    m_ = -(-n // Q)
    cx = np.meshgrid(*(lo[i] + (np.arange(m_[i]) * Q + (Q - 1) / 2) * vox for i in range(3)), indexing="ij")
    C = f(*(c.astype(np.float32) for c in cx))
    D = np.repeat(np.repeat(np.repeat(np.where(C > 0, band, -band), Q, 0), Q, 1), Q, 2).astype(np.float32)
    near = np.argwhere(np.abs(C) < Q * vox * 1.35 + 0.004)
    off = np.stack(np.meshgrid(*(np.arange(Q),) * 3, indexing="ij"), -1).reshape(-1, 3)
    idx = (near[:, None, :] * Q + off[None]).reshape(-1, 3)
    W = (lo + idx * vox).astype(np.float32)
    for k in range(0, len(idx), 400000):
        i, w = idx[k:k + 400000], W[k:k + 400000]
        D[i[:, 0], i[:, 1], i[:, 2]] = np.clip(f(w[:, 0], w[:, 1], w[:, 2]), -band, band)
    D = np.ascontiguousarray(D[:n[0], :n[1], :n[2]])
    # (closed where it meets the box)
    for ax in range(3):
        for e in (0, -1):
            s = [slice(None)] * 3
            s[ax] = e
            D[tuple(s)] = np.maximum(D[tuple(s)], vox * 0.5)
    g = openvdb.FloatGrid(band)
    g.copyFromArray(D)
    pts, _, quads = g.convertToPolygons(0.0)
    P = lo + pts.astype(float) * vox
    P = _relax(P, quads, relax)
    if fold is not None:
        N = _normals(P, quads)
        P = P + N * fold(P[:, 0], P[:, 1], P[:, 2])[:, None]
        P = _relax(P, quads, 1)
    me = bpy.data.meshes.new(name)
    me.vertices.add(len(P))
    me.vertices.foreach_set("co", P.astype(np.float32).ravel())
    q = quads.astype(np.int32)
    me.loops.add(q.size)
    me.loops.foreach_set("vertex_index", q.ravel())
    me.polygons.add(len(q))
    me.polygons.foreach_set("loop_start", np.arange(0, q.size, 4, dtype=np.int32))
    me.update(calc_edges=True)
    me.validate()
    me.shade_smooth()
    for k, z in (zones or {}).items():
        at = me.attributes.new(k, "FLOAT", "POINT")
        at.data.foreach_set("value", np.asarray(z(P[:, 0], P[:, 1], P[:, 2]), dtype=np.float32) * 1000)  # in mm
    o = bpy.data.objects.new(name, me)
    bpy.context.scene.collection.objects.link(o)
    if m is not None:
        me.materials.append(m)
    print('mesh', name, len(P), round(time.time() - t0, 1), 's', flush=True)
    return o


def _relax(P, q, times):
    for _ in range(times):
        S, C = np.zeros_like(P), np.zeros(len(P))
        for a, b in ((0, 1), (1, 2), (2, 3), (3, 0)):
            np.add.at(S, q[:, a], P[q[:, b]])
            np.add.at(S, q[:, b], P[q[:, a]])
            np.add.at(C, q[:, a], 1)
            np.add.at(C, q[:, b], 1)
        P = P * 0.4 + 0.6 * S / np.maximum(C, 1)[:, None]
    return P


def _normals(P, q):
    f = np.cross(P[q[:, 2]] - P[q[:, 0]], P[q[:, 3]] - P[q[:, 1]])
    N = np.zeros_like(P)
    for i in range(4):
        np.add.at(N, q[:, i], f)
    N = N / np.maximum(np.linalg.norm(N, axis=1), 1e-12)[:, None]
    return N


# ---- cloth
def folds(bones, base=0.25, size=0.006, seed=0.0, pitch=26.0):
    """How cloth folds on limbs: rings of folds, slanted and broken, crowding at the joints.
    bones: (a, b, depth at a, depth at b, reach) with the folds dying away `reach` metres from each end."""
    bs = [(np.array(a, float), np.array(b, float), da, db, reach) for a, b, da, db, reach in bones]

    def f(x, y, z):
        total, weight = np.zeros_like(x), np.full_like(x, 1e-9)
        for i, (a, b, da, db, reach) in enumerate(bs):
            d = b - a
            L = np.linalg.norm(d)
            u = d / L
            q = (x - a[0], y - a[1], z - a[2])
            s = q[0] * u[0] + q[1] * u[1] + q[2] * u[2]
            t = np.clip(s, 0, L)
            r = [q[j] - t * u[j] for j in range(3)]
            dist = np.sqrt(r[0] ** 2 + r[1] ** 2 + r[2] ** 2)
            w = np.exp(-(dist / 0.045) ** 2) + 1e-12
            # noise drawn long round the limb and short along it, its rings bent by a slower noise
            sw = s + 0.022 * noise(x * 11 + seed + i * 5.1, y * 11, z * 11 + 3.3)
            e = 9.0
            n = noise(r[0] * e + u[0] * sw * pitch + seed + i * 9.7, r[1] * e + u[1] * sw * pitch + 4.0,
                      r[2] * e + u[2] * sw * pitch)
            n2 = noise(r[0] * e * 2 + u[0] * sw * pitch * 2.1 + seed, r[1] * e * 2 + u[1] * sw * pitch * 2.1 + 14.0,
                       r[2] * e * 2 + u[2] * sw * pitch * 2.1)
            amount = base + da * np.exp(-(np.abs(s) / reach) ** 2) + db * np.exp(-(np.abs(s - L) / reach) ** 2)
            total += w * amount * ((ridge(n, 0.8) - 0.35) * 0.8 + 0.25 * ridge(n2, 0.9))
            weight += w
        return size * total / weight
    return f


# ---- materials
class Nodes:
    """A short way to write a node tree."""

    def __init__(self, name):
        self.m = bpy.data.materials.new(name)
        self.nt = B._nodes(self.m)
        self.co = self.nt.nodes.new("ShaderNodeTexCoord").outputs["Object"]

    def put(self, sock, v):
        if hasattr(v, "node"):
            self.nt.links.new(v, sock)
        else:
            sock.default_value = v

    def math(self, op, a, b=0.0, c=None, clamp=False):
        n = self.nt.nodes.new("ShaderNodeMath")
        n.operation, n.use_clamp = op, clamp
        self.put(n.inputs[0], a)
        self.put(n.inputs[1], b)
        if c is not None:
            self.put(n.inputs[2], c)
        return n.outputs[0]

    def ramp(self, x, a, b):
        """0 below a, 1 above b (or the other way round)."""
        n = self.nt.nodes.new("ShaderNodeMapRange")
        n.clamp = True
        self.put(n.inputs[0], x)
        n.inputs[1].default_value, n.inputs[2].default_value = a, b
        return n.outputs[0]

    def mix(self, t, a, b, how="MIX"):
        n = self.nt.nodes.new("ShaderNodeMix")
        n.data_type, n.blend_type = "RGBA", how
        self.put(n.inputs[0], t)
        self.put(n.inputs[6], a)
        self.put(n.inputs[7], b)
        return n.outputs[2]

    def noise(self, scale, detail=5.0, rough=0.6, stretch=None):
        n = self.nt.nodes.new("ShaderNodeTexNoise")
        n.inputs["Scale"].default_value = scale
        n.inputs["Detail"].default_value = detail
        n.inputs["Roughness"].default_value = rough
        v = self.co
        if stretch:
            mp = self.nt.nodes.new("ShaderNodeMapping")
            mp.inputs["Scale"].default_value = stretch
            self.nt.links.new(v, mp.inputs[0])
            v = mp.outputs[0]
        self.nt.links.new(v, n.inputs["Vector"])
        return n.outputs[0]

    def attr(self, name):
        n = self.nt.nodes.new("ShaderNodeAttribute")
        n.attribute_name = name
        return n.outputs["Fac"]

    def height(self):
        n = self.nt.nodes.new("ShaderNodeSeparateXYZ")
        self.nt.links.new(self.co, n.inputs[0])
        return n.outputs[2]

    def edges(self):
        return self.nt.nodes.new("ShaderNodeNewGeometry").outputs["Pointiness"]

    def hollow(self, dist=0.05):
        n = self.nt.nodes.new("ShaderNodeAmbientOcclusion")
        n.inputs["Distance"].default_value = dist
        n.samples = 8
        return n.outputs["AO"]


def surface(name, col, zones=(), rough=0.8, metal=0.0, weave=0.0, weave_scale=420.0, fade=None, fade_amount=0.5,
            stain=None, stain_amount=0.5, edge=None, edge_at=(0.52, 0.56), hollows=0.6, dust=None, dust_z=0.25, coat=0.0,
            grime=0.25, bump=0.0, bump_scale=60.0, sheen=0.0):
    """A worn surface. zones: (attribute, colour, options) painted where the attribute is below 0; options:
    line (mm, a dark seam along the zone's edge), rough, metal, seam_only."""
    N = Nodes(name)
    nt = N.nt
    lin = B.lin
    base = lin(col)
    r, mt = rough, metal
    if fade is not None:
        base = N.mix(N.math("MULTIPLY", N.ramp(N.noise(4.5, 6), 0.42, 0.68), fade_amount), base, lin(fade))
    seam = None
    for at, zc, op in zones:
        d = N.attr(at)
        inside = N.ramp(d, 0.35, -0.35)
        if zc is not None:
            c = lin(zc)
            if fade is not None and not op.get("clean"):
                c = N.mix(N.math("MULTIPLY", N.ramp(N.noise(7.0, 6), 0.45, 0.7), fade_amount * 0.6), c,
                          lin(tuple(int(lerp(a, b, 0.45)) for a, b in zip(zc, fade))))
            base = N.mix(inside, base, c)
            if "rough" in op:
                r = N.math("ADD", N.math("MULTIPLY", inside, op["rough"]), N.math("MULTIPLY", N.math("SUBTRACT", 1.0, inside), r))
            if "metal" in op:
                mt = N.math("ADD", N.math("MULTIPLY", inside, op["metal"]), N.math("MULTIPLY", N.math("SUBTRACT", 1.0, inside), mt))
        if op.get("line"):
            s = N.ramp(N.math("ABSOLUTE", d), op["line"], op["line"] * 0.35)
            seam = s if seam is None else N.math("MAXIMUM", seam, s)
    if stain is not None:
        base = N.mix(N.math("MULTIPLY", N.ramp(N.noise(8.0, 8, 0.7), 0.52, 0.68), stain_amount), base, lin(stain))
    if grime:
        base = N.mix(grime, base, N.ramp(N.noise(38.0, 6, 0.75), 0.25, 0.65), "MULTIPLY")
    if edge is not None:
        chip = N.math("ADD", N.edges(), N.math("MULTIPLY", N.math("SUBTRACT", N.noise(45.0, 5, 0.7), 0.5), 0.12))
        e = N.ramp(chip, *edge_at)
        base = N.mix(e, base, lin(edge))
        mt = N.math("MAXIMUM", mt, N.math("MULTIPLY", e, 0.8))
        r = N.math("SUBTRACT", r, N.math("MULTIPLY", e, 0.2))
    if seam is not None:
        base = N.mix(N.math("MULTIPLY", seam, 0.7), base, (0.004, 0.004, 0.005, 1))
    if hollows:
        base = N.mix(N.math("MULTIPLY", N.ramp(N.hollow(), 0.85, 0.25), hollows), base, (0.006, 0.006, 0.008, 1))
    if dust is not None:
        low = N.math("MULTIPLY", N.ramp(N.height(), dust_z, 0.0), N.ramp(N.noise(14.0, 6), 0.3, 0.6))
        base = N.mix(N.math("MULTIPLY", low, 0.75), base, lin(dust))
    b = nt.nodes.new("ShaderNodeBsdfPrincipled")
    N.put(b.inputs["Base Color"], base)
    N.put(b.inputs["Roughness"], r)
    N.put(b.inputs["Metallic"], mt)
    if coat:
        b.inputs["Coat Weight"].default_value = coat
        b.inputs["Coat Roughness"].default_value = 0.12
    if sheen:
        b.inputs["Sheen Weight"].default_value = sheen
        b.inputs["Sheen Roughness"].default_value = 0.5
    h = 0.0
    if weave:
        h = N.math("MULTIPLY", N.noise(weave_scale, 2, 0.5), weave)
    if bump:
        h = N.math("ADD", h, N.math("MULTIPLY", N.noise(bump_scale, 6, 0.6), bump))
    if seam is not None:
        h = N.math("SUBTRACT", h, N.math("MULTIPLY", seam, 1.0))
    if hasattr(h, "node"):
        bp = nt.nodes.new("ShaderNodeBump")
        bp.inputs["Strength"].default_value = 0.6
        bp.inputs["Distance"].default_value = 0.0025
        nt.links.new(h, bp.inputs["Height"])
        nt.links.new(bp.outputs[0], b.inputs["Normal"])
    out = nt.nodes.new("ShaderNodeOutputMaterial")
    nt.links.new(b.outputs[0], out.inputs[0])
    return N.m
