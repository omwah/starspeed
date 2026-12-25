"""The skeleton the three pilots stand on, and what they share: hands, boots, hoses, straps, stitches."""
import math

import bpy
import numpy as np
from mathutils import Matrix, Vector
from mathutils.bvhtree import BVHTree

import blend as B
import sdf as S

R = math.radians


def V(*p):
    return Vector(p)


def skeleton(wide=0.0, arms_out=0.0, tall=1.0, slouch=0.0, feet=0.0):
    """Where the joints are (metres), standing at ease: the weight a little on one leg, arms hanging.
    side 1 is the picture's right when the figure looks at us."""
    J = {}
    for s in (-1, 1):
        J["shoulder", s] = V(s * (0.185 + wide), 0.005 - slouch * 0.6, 1.415 - slouch * 0.4)
        J["elbow", s] = V(s * (0.247 + wide + arms_out), 0.03 - slouch * 0.5, 1.14 - slouch * 0.3)
        J["wrist", s] = V(s * (0.255 + wide + arms_out * 1.15), -0.065 - slouch * 0.6 - (0.02 if s > 0 else 0), 0.905)
        J["hip", s] = V(s * (0.088 + feet * 0.5), 0.0, 0.90)
        J["knee", s] = V(s * (0.108 + feet) + 0.006, -0.018 - (0.02 if s > 0 else 0), 0.495)
        J["ankle", s] = V(s * (0.118 + feet * 1.2), 0.03 - (0.025 if s > 0 else 0), 0.10)
        J["toe", s] = V(s * (0.118 + feet * 1.2 + (0.05 if s > 0 else 0.03)), -0.125 - (0.025 if s > 0 else 0), 0.045)
    J["neck"] = V(0, 0.015 - slouch, 1.50 - slouch * 0.3)
    J["head"] = V(0, -0.005 - slouch * 1.6, 1.665 - slouch * 0.5)
    return J


def bones(J, elbow=1.0, knee=1.0, shoulder=0.6, hip=0.6, wrist=0.6, ankle=0.8):
    out = []
    for s in (-1, 1):
        out += [(J["shoulder", s], J["elbow", s], shoulder, elbow, 0.07), (J["elbow", s], J["wrist", s], elbow, wrist, 0.07),
                (J["hip", s], J["knee", s], hip, knee, 0.09), (J["knee", s], J["ankle", s], knee, ankle, 0.09)]
    out += [((0, 0, 0.98), (0, 0, 1.42), 0.7, 0.1, 0.07)]
    return out


def seg(a, b, r1, r2=None, m=None, verts=20, bevel=0.0):
    a, b = Vector(a), Vector(b)
    d = b - a
    o = B.cyl((a + b) / 2, r1, d.length, m, verts=verts, r2=r2 if r2 is not None and r2 != r1 else None, bevel=bevel)
    o.rotation_euler = d.to_track_quat("Z", "Y").to_euler()
    return o


def ring(at, axis, r, thick, m, squash=1.0):
    o = B.torus(at, r, thick, m)
    o.rotation_euler = Vector(axis).to_track_quat("Z", "Y").to_euler()
    o.scale = (1, squash, 1)
    return o


def curve(points, n):
    """n points along a smooth line through the points (Catmull-Rom)."""
    P = [Vector(p) for p in points]
    P = [P[0] * 2 - P[1]] + P + [P[-1] * 2 - P[-2]]
    out = []
    for i in range(n):
        t = i / (n - 1) * (len(P) - 3)
        k = min(int(t), len(P) - 4)
        t -= k
        a, b, c, d = P[k:k + 4]
        out.append(0.5 * ((2 * b) + (c - a) * t + (2 * a - 5 * b + 4 * c - d) * t * t + (3 * b - a - 3 * c + d) * t ** 3))
    return out


def hose(points, r, m, ribs=0.0, pitch=0.012, ends=None):
    """A pipe through the points; with ribs it is corrugated. `ends`: a material for the sleeves at its ends."""
    if not ribs:
        P = curve(points, 40)
        o = B.tube([tuple(p) for p in P], r, m)
    else:
        rough = curve(points, 60)
        length = sum((b - a).length for a, b in zip(rough, rough[1:]))
        n = max(8, int(length / pitch * 6))
        P = curve(points, n)
        pts, faces = [], []
        up = Vector((0.31, 0.77, 0.55)).normalized()
        q = 20
        for i, p in enumerate(P):
            d = (P[min(i + 1, n - 1)] - P[max(i - 1, 0)]).normalized()
            x = (up - d * up.dot(d)).normalized()
            up = x
            y = d.cross(x)
            rr = r * (1 + ribs * math.sin(i / 6 * 2 * math.pi))
            pts += [p + (x * math.cos(a) + y * math.sin(a)) * rr for a in (2 * math.pi * j / q for j in range(q))]
        for i in range(n - 1):
            for j in range(q):
                k = (j + 1) % q
                faces.append((i * q + j, i * q + k, (i + 1) * q + k, (i + 1) * q + j))
        o = B.poly(pts, faces, m, smooth=True, name="hose")
    if ends is not None:
        for a, b in ((P[0], P[2 if not ribs else 8]), (P[-1], P[-3 if not ribs else -9])):
            u = (b - a).normalized()
            seg(a - u * 0.004, a + u * 0.022, r * 1.3, None, ends, 20, bevel=0.002)
    return o


class Skin:
    """A finished mesh that things can be laid on."""

    def __init__(self, *obs):
        self.trees = [(BVHTree.FromPolygons([v.co[:] for v in o.data.vertices], [p.vertices[:] for p in o.data.polygons]))
                      for o in obs]

    def hit(self, at, way):
        """Where a line from `at` along `way` meets it: the place and the way out."""
        best = None
        for t in self.trees:
            p, n, _, d = t.ray_cast(Vector(at), Vector(way).normalized())
            if p is not None and (best is None or d < best[2]):
                if n.dot(Vector(way)) > 0:
                    n = -n
                best = (p, n, d)
        return best and best[:2]

    def near(self, at):
        best = None
        for t in self.trees:
            p, n, _, d = t.find_nearest(Vector(at))
            if p is not None and (best is None or d < best[2]):
                best = (p, n, d)
        return best[:2]

    def line(self, points, above, n=40):
        return [self.near(p) for p in curve(points, n)] if above is None else \
            [q + m * above for q, m in (self.near(p) for p in curve(points, n))]


def strap(skin, points, width, thick, m, n=60, above=0.002, closed=False):
    """A flat band laid over a skin through the points."""
    C = curve(points, n)
    hits = [skin.near(p) for p in C]
    # (smoothed, so that it bridges the folds it lies on)
    P = [h[0] + h[1] * above for h in hits]
    N = [h[1] for h in hits]
    for _ in range(6):
        P = [P[0]] + [(P[i - 1] + P[i] * 2 + P[i + 1]) / 4 for i in range(1, n - 1)] + [P[-1]]
        N = [N[0]] + [(N[i - 1] + N[i] * 2 + N[i + 1]).normalized() for i in range(1, n - 1)] + [N[-1]]
    if closed:
        P[-1], N[-1] = P[0], N[0]
    pts, faces = [], []
    for i in range(n):
        d = (P[min(i + 1, n - 1)] - P[max(i - 1, 0)]).normalized()
        if closed and i in (0, n - 1):
            d = (P[1] - P[n - 2]).normalized()
        w = d.cross(N[i]).normalized() * width / 2
        t = N[i] * thick
        pts += [P[i] - w - t, P[i] - w * 0.94 + t, P[i] + w * 0.94 + t, P[i] + w - t]
    for i in range(n - 1):
        for j in range(4):
            k = (j + 1) % 4
            faces.append((i * 4 + j, i * 4 + k, (i + 1) * 4 + k, (i + 1) * 4 + j))
    if not closed:
        faces += [(0, 1, 2, 3), tuple(4 * (n - 1) + j for j in (3, 2, 1, 0))]
    o = B.poly(pts, faces, m, name="strap")
    b = o.modifiers.new("bevel", "BEVEL")
    b.width, b.segments, b.limit_method = min(thick, 0.0015), 2, "ANGLE"
    return o


def stitches(skin, points, m, gap=0.013, length=0.008, r=0.0011, across=False, above=0.0008):
    """A row of stitches on a skin along the points."""
    C = curve(points, 80)
    total = sum((b - a).length for a, b in zip(C, C[1:]))
    k = max(2, int(total / gap))
    C = curve(points, k * 2 + 1)
    pts, faces = [], []
    for i in range(1, 2 * k, 2):
        p, n = skin.near(C[i])
        d = (C[i + 1] - C[i - 1]).normalized()
        if across:
            d = d.cross(n).normalized()
        d = (d - n * d.dot(n)).normalized()
        w = d.cross(n)
        base = len(pts)
        for t, h in ((-0.5, 0.3), (0, 1.3), (0.5, 0.3)):
            c = p + d * length * t + n * (above + r * h)
            pts += [c + w * r * math.cos(a) + n * r * math.sin(a) for a in (0, 1.57, 3.14, 4.71)]
        for j in range(2):
            for q in range(4):
                e = (q + 1) % 4
                faces.append((base + j * 4 + q, base + j * 4 + e, base + j * 4 + 4 + e, base + j * 4 + 4 + q))
    return B.poly(pts, faces, m, smooth=True, name="stitches")


def set_on(o, at, out, up=(0, 0, 1)):
    """Stands an object made about the origin (its face up +z, its top +y) on a surface."""
    z = Vector(out).normalized()
    y = Vector(up)
    y = (y - z * y.dot(z)).normalized()
    x = y.cross(z)
    mw = Matrix((x, y, z)).transposed().to_4x4()
    mw.translation = Vector(at)
    o.matrix_world = mw @ o.matrix_world
    return o


def group(before, at, out, up=(0, 0, 1)):
    for o in set(bpy.data.objects) - before:
        set_on(o, at, out, up)


def hand(J, s, m, thick=1.0, vox=0.0028, curl=0.55, zones=None, fold=None, name="hand"):
    """A gloved hand hanging from the wrist, half closed; returns its mesh."""
    w = J["wrist", s]
    f = (w - J["elbow", s]).normalized()
    f = (f + V(0, 0.05, -0.55)).normalized()                      # it hangs straighter than the forearm
    n = V(-s * 1.0, 0.18, 0.0)                                      # the palm faces the thigh
    n = (n - f * n.dot(f)).normalized()
    x = f.cross(n).normalized()                                     # across the knuckles, to the front
    if x.y > 0:
        x = -x
    t = thick
    fs = [S.limb([w - f * 0.03, w + f * 0.03, w + f * 0.055 + n * 0.002], [0.030 * t, 0.029 * t, 0.030 * t])]
    rot = np.array([list(x), list(f), list(n)]).T
    fs.append(S.brick(w + f * 0.06, (0.040 * t ** 0.7, 0.042, 0.0155 * t), 0.014 * t, rot))
    fing = []
    for k, (ln, back) in enumerate(((0.92, 0.0), (1.0, 0.003), (0.95, 0.0), (0.78, -0.009))):
        base = w + f * (0.097 + back) + x * (0.0295 - 0.0197 * k) * t ** 0.7 + n * 0.0
        c = curl * (0.55 + 0.18 * k)
        p, pts = base - f * 0.02, [base - f * 0.02, base]
        p = base
        for seglen, more in ((0.042, 0.0), (0.027, 0.75), (0.022, 0.5)):
            c += more * curl
            d = f * math.cos(c) + n * math.sin(c) + x * (0.05 * (1.5 - k))
            p = p + d.normalized() * seglen * ln
            pts.append(p)
        fing.append(S.limb([tuple(q) for q in pts], [0.0105 * t, 0.0105 * t, 0.0098 * t, 0.0092 * t, 0.0082 * t], 0.004))
    b = w + f * 0.03 + x * 0.026
    th = [b, b + (x * 0.55 + f * 0.75 + n * 0.45).normalized() * 0.042]
    th.append(th[1] + (x * 0.15 + f * 1.0 + n * 0.5).normalized() * 0.032)
    th.append(th[2] + (f * 1.0 + n * 0.45 - x * 0.1).normalized() * 0.024)
    palm = S.join(*fs, S.limb([tuple(q) for q in th], [0.0165 * t, 0.0135 * t, 0.0118 * t, 0.0098 * t], 0.01), k=0.016)

    def field(X, Y, Z):
        d = fing[0](X, Y, Z)
        for g in fing[1:]:
            d = np.minimum(d, g(X, Y, Z))
        return S.smin(palm(X, Y, Z), d, 0.006)
    c = w + f * 0.08
    o = S.mesh(field, c - V(0.13, 0.13, 0.15), c + V(0.13, 0.13, 0.15), vox, m, name, fold=fold, zones=zones)
    o["wrist"] = tuple(w)
    return o, f, n, x


def boot_field(J, s, wide=1.0, high=0.26, shaft=0.062, toe=1.0):
    a, t = J["ankle", s], J["toe", s]
    d = V(t.x - a.x, t.y - a.y, 0).normalized()
    side = V(-d.y, d.x, 0)
    heel = V(a.x, a.y, 0) - d * 0.035
    up = a + (J["knee", s] - a).normalized() * (high - 0.10)
    leg = S.limb([tuple(a + V(0, 0, 0.0)), tuple(up)], [0.049 * wide, shaft])
    foot = S.limb([tuple(heel + V(0, 0, 0.055)), tuple(V(t.x, t.y, 0.052) - d * 0.05), tuple(V(t.x, t.y, 0.040) + d * 0.015)],
                  [0.045 * wide, 0.050 * wide, 0.041 * wide * toe], 0.04)
    instep = S.limb([tuple(a + V(0, 0, 0.01)), tuple(V(t.x, t.y, 0.066) - d * 0.05)], [0.047 * wide, 0.036 * wide])
    top = S.join(leg, foot, instep, k=0.035)
    return top, dict(d=d, side=side, up=up, axis=(J["knee", s] - a).normalized(), heel=heel)


def boot(J, s, m, sole_m, vox=0.0035, wide=1.0, high=0.26, shaft=0.062, toe=1.0, sole=0.026, welt=0.007, fold=None, zones=None):
    """A boot and its sole; the ground is z = 0."""
    top, at = boot_field(J, s, wide, high, shaft, toe)
    u, up = at["axis"], at["up"]
    cut = lambda X, Y, Z: (X - up.x) * u.x + (Y - up.y) * u.y + (Z - up.z) * u.z  # noqa: E731
    f = lambda X, Y, Z: S.smax(S.smax(top(X, Y, Z), cut(X, Y, Z), 0.006), sole * 0.7 - Z, 0.004)  # noqa: E731
    a = J["ankle", s]
    lo, hi = V(a.x - 0.14, a.y - 0.30, -0.004), V(a.x + 0.14, a.y + 0.16, high + 0.05)
    o = S.mesh(f, lo, hi, vox, m, "boot", fold=fold, zones=zones)
    d, side = at["d"], at["side"]

    def under(X, Y, Z):
        """The sole: the foot's outline at the height of its widest, stood on the ground, with treads cut in."""
        q = top(X, Y, np.full_like(Z, 0.05)) - welt
        out = S.smax(q, np.maximum(-Z, Z - sole), 0.005)
        along = (X - a.x) * d.x + (Y - a.y) * d.y
        tread = np.maximum(np.abs((along * 45) % 1 - 0.5) / 45 - 0.0035, Z - 0.010)
        inside = -(q + 0.02)
        out = S.smax(out, -np.maximum(tread, -inside - 0.03), 0.002)
        return out
    p = S.mesh(under, lo, hi, vox * 0.8, sole_m, "sole", relax=1)
    return o, p, at
