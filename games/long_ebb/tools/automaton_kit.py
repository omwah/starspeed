"""What each kind of automaton carries and wears, over the same body (automaton.py, KINDS). Each function dresses one:
things worn go on its bones; things held in a set pose go on its root and are posed by STAND."""
import math

import bpy
from mathutils import Matrix, Vector

import blend as B
from blend import pal

V = Vector
R = math.radians


def _seg(*a, **k):
    import automaton
    return automaton.seg(*a, **k)


class on:
    """Everything built inside goes on a bone."""
    def __init__(self, a, bone):
        self.bone = a.bones[bone]

    def __enter__(self):
        self.before = set(bpy.data.objects)

    def __exit__(self, *e):
        for o in set(bpy.data.objects) - self.before:
            if o.parent is None:
                o.parent = self.bone


def fist(wrist, fingers, out, side):
    """A hand closed round something that points `out` past its thumb: (wrist, fingers, palm)."""
    out = V(out).normalized()
    f = V(fingers)
    f = (f - out * f.dot(out)).normalized()
    return tuple(wrist), tuple(f), tuple(f.cross(out) if side > 0 else out.cross(f))


def loader(a):
    """Broad, with a small crane on its back: jib, chain and hook."""
    with on(a, "chest"):
        B.box((0.0, 0.2, 0.3), (0.3, 0.09, 0.3), a.iron, 0.015)
        _seg((0.13, 0.22, 0.12), (0.13, 0.22, 0.86), 0.028, None, a.steel, 16)
        B.cyl((0.13, 0.22, 0.6), 0.042, 0.06, a.brass, verts=20, bevel=0.005)
        _seg((0.13, 0.24, 0.84), (0.37, -0.36, 1.02), 0.026, 0.018, a.paint, 14)
        _seg((0.13, 0.22, 0.62), (0.26, -0.09, 0.93), 0.012, None, a.steel, 10)
        B.cyl((0.37, -0.36, 1.0), 0.04, 0.03, a.brass, rot=(0, R(90), R(22)), verts=24, bevel=0.004)
        for i in range(9):
            B.torus((0.37, -0.395, 0.955 - i * 0.03), 0.012, 0.0045, a.steel, rot=(R(90), 0, R(90) * (i % 2)))
        B.box((0.37, -0.395, 0.66), (0.05, 0.035, 0.06), a.paint, 0.008)
        B.tube([(0.37, -0.395, 0.63), (0.37, -0.395, 0.59), (0.41, -0.395, 0.55), (0.38, -0.395, 0.5), (0.33, -0.395, 0.52),
                (0.325, -0.395, 0.56)], 0.012, a.steel)
    for s in (-1, 1):
        with on(a, "pelvis"):               # a wide belt with a pouch at each hip
            B.box((s * 0.15, 0.0, -0.01), (0.07, 0.13, 0.12), a.iron, 0.012)


def mender(a):
    """A welder: a dark face shield tipped up on its brow, two gas bottles, a torch and its hose."""
    m = B.mat("shield", pal("grey", 3), 0.35, 0.5, wear=pal("steel", 7), wscale=10, wamount=0.6)
    with on(a, "head"):                     # the shield, hinged at the head's axle, swung up like a peak
        tip = Matrix.Rotation(R(-82), 4, "X")
        n, rows = 17, 7
        pts = []
        for i in range(rows):
            for j in range(n):
                t = R(-78 + 156 * j / (n - 1))
                z = -0.13 + 0.27 * i / (rows - 1)
                r = 0.158 - 0.03 * (2 * i / (rows - 1) - 1) ** 2
                pts.append(V((0, 0, 0.13)) + tip @ V((r * math.sin(t), -r * math.cos(t) * 1.12 - 0.015, z)))
        B.poly(pts, [(i * n + j, i * n + j + 1, (i + 1) * n + j + 1, (i + 1) * n + j) for i in range(rows - 1) for j in range(n - 1)],
               m, solid=0.008, smooth=True)
        c = V((0, 0, 0.13)) + tip @ V((0, -0.197, 0.015))
        B.box(c, (0.13, 0.02, 0.055), a.brass, 0.005, rot=(R(-82), 0, 0))
        B.box(c + tip @ V((0, -0.008, 0)), (0.11, 0.02, 0.038), B.mat("darkglass", pal("go", 1), 0.08), 0.003, rot=(R(-82), 0, 0))
        for s in (-1, 1):
            B.cyl((s * 0.15, 0, 0.125), 0.028, 0.02, a.steel, rot=(0, R(90), 0), verts=20, bevel=0.004)
    with on(a, "chest"):
        for x, mm in ((-0.075, a.paint), (0.075, a.steel)):
            B.cyl((x, 0.225, 0.24), 0.062, 0.4, mm, verts=28)
            B.ball((x, 0.225, 0.44), 0.062, mm, segs=28)
            B.cyl((x, 0.225, 0.52), 0.018, 0.05, a.brass, verts=16)
            B.torus((x, 0.225, 0.545), 0.026, 0.006, a.brass)
        for z in (0.13, 0.34):
            B.box((0, 0.215, z), (0.29, 0.135, 0.02), a.iron, 0.006)
    with on(a, "root"):
        a.hose = B.tube([(0.075, 0.225, 1.5), (0.2, 0.33, 1.42), (0.42, 0.24, 0.98), (0.5, 0.0, 0.78), (0.42, -0.24, 0.86), (0.33, -0.31, 1.03)],
               0.011, a.rubber)
    a.torch = _held(a, 1, lambda: (
        _seg((0, 0, -0.06), (0, 0, 0.09), 0.018, None, a.brass, 14), _seg((0, 0, 0.09), (0, 0, 0.26), 0.009, None, a.steel, 12),
        _seg((0, 0, 0.26), (0, 0.05, 0.31), 0.011, 0.007, a.brass, 12),
        B.ball((0, 0.056, 0.316), 0.011, B.glow("pilot_flame", pal("signal", 13), 6.0), segs=12)))


def _held(a, side, build):
    """Something in a fist, built along +z (the way the thumb points)."""
    o = bpy.data.objects.new("held", None)
    bpy.context.scene.collection.objects.link(o)
    before = set(bpy.data.objects)
    build()
    for q in set(bpy.data.objects) - before:
        if q.parent is None:
            q.parent = o
    o.parent = a.bones["hand%d" % side]
    o.matrix_basis = Matrix.Translation((0, -0.034, 0.088)) @ Matrix.Rotation(-side * math.pi / 2, 4, "Y")
    return o


def damage_control(a):
    """A broad-brimmed helmet, two splayed extinguisher tanks with a hose to a horn on its chest, and a breaker bar."""
    red = B.mat("tank", pal("stop", 3), 0.38, 0.2, wear=pal("steel", 6), wscale=9, wamount=0.58, grain=0.3)
    with on(a, "head"):                     # the brim: low and long at the nape, short over the lens
        n, rows = 48, []
        for r, dz in ((0.118, 0.012), (0.15, 0.0), (0.182, -0.016)):
            line = []
            for j in range(n):
                t = 2 * math.pi * j / n
                c, s = math.cos(t), math.sin(t)
                back = max(0.0, s)
                k = 1 + (r - 0.118) / 0.064 * (0.36 * back - 0.12 * max(0.0, -s))
                line.append((r * c * (1 + 0.02 * k), 0.006 + r * 1.12 * s * k, 0.2 + dz - (r - 0.118) * 1.0 * back))
            rows.append(line)
        pts = [q for line in rows for q in line]
        B.poly(pts, [(i * n + j, i * n + (j + 1) % n, (i + 1) * n + (j + 1) % n, (i + 1) * n + j) for i in range(2) for j in range(n)],
               a.paint, solid=0.009, smooth=True)
        B.tube([(0, -0.113, 0.225), (0, -0.08, 0.27), (0, 0.01, 0.292), (0, 0.09, 0.27), (0, 0.125, 0.215)], 0.013, a.brass)
        B.box((0, -0.127, 0.232), (0.06, 0.012, 0.05), a.brass, 0.006, rot=(R(-24), 0, 0))
    with on(a, "chest"):
        for s in (-1, 1):                   # the tanks lean apart, their valves above the shoulders
            lo, hi = V((s * 0.075, 0.235, 0.05)), V((s * 0.165, 0.245, 0.5))
            d = (hi - lo).normalized()
            _seg(lo, hi, 0.08, None, red, 36)
            B.ball(lo, 0.08, red, segs=32)
            B.ball(hi, 0.08, red, segs=32)
            for t in (0.24, 0.74):
                _seg(lo.lerp(hi, t) - d * 0.022, lo.lerp(hi, t) + d * 0.022, 0.084, None, a.white if t > 0.5 else a.iron, 36)
            _seg(hi + d * 0.07, hi + d * 0.13, 0.024, None, a.brass, 18)
            _seg(hi + d * 0.125 - V((0.045, 0, 0)), hi + d * 0.125 + V((0.045, 0, 0)), 0.009, None, a.steel, 10)
            B.cyl(hi + d * 0.1 + V((s * 0.032, 0, 0)), 0.026, 0.02, a.brass, rot=(0, R(90), 0), verts=20, bevel=0.003)
        B.box((0, 0.17, 0.3), (0.2, 0.09, 0.26), a.iron, 0.012)
        _seg((-0.19, 0.247, 0.6), (0.19, 0.247, 0.6), 0.011, None, a.steel, 12)
        # over its right shoulder to the horn, clipped to its chest
        B.tube([(-0.14, 0.247, 0.6), (-0.17, 0.2, 0.71), (-0.165, 0.02, 0.645), (-0.135, -0.13, 0.5), (-0.115, -0.185, 0.4), (-0.105, -0.185, 0.36)],
               0.0165, a.rubber)
        _seg((-0.105, -0.185, 0.37), (-0.09, -0.19, 0.3), 0.021, None, a.brass, 18)
        _seg((-0.09, -0.19, 0.305), (-0.055, -0.21, 0.13), 0.022, 0.058, a.rubber, 28)
        B.box((-0.092, -0.16, 0.33), (0.07, 0.05, 0.03), a.steel, 0.005)

    def bar():                              # one end a claw, the other a blade and a spike
        _seg((0, 0, -0.44), (0, 0, 0.46), 0.0165, None, a.steel, 8)
        _seg((0, 0, -0.09), (0, 0, 0.1), 0.021, None, a.rubber, 14)
        _seg((0, 0, 0.44), (0, 0, 0.52), 0.032, None, a.steel, 8, 0.004)
        B.box((0, -0.085, 0.485), (0.075, 0.13, 0.024), a.steel, 0.006, rot=(R(12), 0, 0))
        _seg((0, 0.02, 0.49), (0, 0.155, 0.455), 0.022, 0.003, a.steel, 10)
        for s in (-1, 1):
            B.tube([(s * 0.006, 0, -0.42), (s * 0.018, 0.0, -0.5), (s * 0.024, -0.03, -0.56), (s * 0.026, -0.075, -0.59)], 0.0125, a.steel)
        for z in (-0.3, 0.34):
            _seg((0, 0, z - 0.03), (0, 0, z + 0.03), 0.02, None, a.paint, 14)
    a.bar = _held(a, 1, bar)


def gardener(a):
    """A planting frame on its back, green over both shoulders; a watering can and a trowel."""
    leaf = [B.mat("leaf%d" % i, pal("go", 2 + i), 0.55, grain=0.3) for i in range(3)]
    soil = B.mat("soil", pal("paint", 2), 0.95, bump=0.5, bscale=60)
    with on(a, "chest"):
        for s in (-1, 1):
            _seg((s * 0.2, 0.17, 0.04), (s * 0.2, 0.2, 0.72), 0.011, None, a.steel, 10)
            _seg((s * 0.2, 0.36, 0.1), (s * 0.2, 0.36, 0.56), 0.008, None, a.steel, 10)
        import random
        rnd = random.Random(4)
        for z, tall in ((0.12, 0.15), (0.5, 0.26)):
            B.box((0, 0.275, z), (0.46, 0.19, 0.085), a.paint if z > 0.3 else a.white, 0.012)
            B.box((0, 0.275, z + 0.04), (0.43, 0.165, 0.012), soil)
            for i in range(9):
                x, y = -0.19 + i * 0.0475, 0.275 + rnd.uniform(-0.05, 0.05)
                h = tall * rnd.uniform(0.6, 1.1)
                lean = rnd.uniform(-0.05, 0.05)
                _seg((x, y, z + 0.04), (x + lean, y, z + 0.04 + h), 0.004, None, leaf[0], 6)
                for k in range(5):
                    t = (k + 1.5) / 6
                    w = rnd.uniform(0, 360)
                    c = V((x + lean * t, y, z + 0.04 + h * t))
                    d = V((math.cos(R(w)), math.sin(R(w)), 0.35)).normalized() * 0.042
                    o = B.ball(c + d, 0.046, leaf[(i + k) % 3], scale=(1, 0.5, 0.14), segs=12)
                    o.rotation_euler = (0, R(-20), R(w))
    can = V((0.375, -0.09, 0.4))
    a.can = a._bone("can")
    with on(a, "can"):
        B.cyl(can, 0.09, 0.19, a.paint, verts=32, bevel=0.008, r2=0.075)
        B.torus(can + V((0, 0, 0.095)), 0.075, 0.006, a.brass)
        B.tube([can + V((0, 0.07, 0.07)), can + V((0, 0.07, 0.26)), can + V((0, 0.03, 0.29)), can + V((0, -0.03, 0.29)), can + V((0, -0.07, 0.26)),
                can + V((0, -0.07, 0.08))], 0.009, a.brass)
        _seg(can + V((0, -0.07, -0.05)), can + V((0, -0.25, 0.13)), 0.018, 0.012, a.paint, 14)
        _seg(can + V((0, -0.245, 0.125)), can + V((0, -0.275, 0.155)), 0.014, 0.035, a.brass, 20)
    a.trowel = _held(a, -1, lambda: (
        _seg((0, 0, -0.06), (0, 0, 0.07), 0.016, None, a.brass, 14), _seg((0, 0, 0.07), (0, 0, 0.13), 0.007, None, a.steel, 10),
        B.ball((0, 0, 0.2), 0.08, a.steel, scale=(0.5, 0.14, 1), segs=20)))


def sweeper(a):
    """A big drum lies across its back, wider than its shoulders; a hose runs from it to a broad floor head; it stoops."""
    with on(a, "chest"):
        B.cyl((0, 0.3, 0.24), 0.165, 0.52, a.white, rot=(0, R(90), 0), verts=56, bevel=0.012)
        for x in (-0.2, 0.2):
            B.cyl((x, 0.3, 0.24), 0.169, 0.045, a.paint, rot=(0, R(90), 0), verts=56, bevel=0.004)
        for s in (-1, 1):
            B.torus((s * 0.262, 0.3, 0.24), 0.12, 0.009, a.brass, rot=(0, R(90), 0))
            B.cyl((s * 0.268, 0.3, 0.24), 0.04, 0.03, a.steel, rot=(0, R(90), 0), verts=24, bevel=0.005)
            _seg((s * 0.14, 0.1, 0.42), (s * 0.14, 0.24, 0.36), 0.016, None, a.iron, 10)
        B.cyl((0.02, 0.3, 0.43), 0.035, 0.07, a.brass, verts=20, bevel=0.005)
        B.cyl((-0.1, 0.27, 0.42), 0.024, 0.05, a.steel, verts=16, bevel=0.004)
    top, low = BROOM
    d = (top - low).normalized()
    with on(a, "root"):
        _seg(top, low, 0.018, None, a.steel, 18)
        for t in (0.56, 0.8):
            _seg(low.lerp(top, t) - d * 0.06, low.lerp(top, t) + d * 0.06, 0.021, None, a.rubber, 18)
        _seg(low + d * 0.0, low + d * 0.12, 0.05, 0.022, a.brass, 24)
        B.box(low, (0.5, 0.15, 0.075), a.paint, 0.018)
        B.box(low - V((0, 0, 0.055)), (0.52, 0.16, 0.04), a.rubber, 0.008)
        for x in (-0.23, 0.23):
            B.cyl((x, low.y + 0.09, 0.04), 0.04, 0.03, a.steel, rot=(0, R(90), 0), verts=24, bevel=0.004)
        a.hose = B.tube([top, top + d * 0.12, top + V((0.12, 0.12, 0.13)), (0.42, 0.2, 1.42), (0.4, 0.33, 1.15), (0.27, 0.42, 1.1)], 0.026, a.rubber)


BROOM = (V((0.2, -0.06, 1.42)), V((-0.02, -0.72, 0.11)))


def surveyor(a):
    """Slim and long-headed: a folded tripod over the shoulder, a mast with a vane on its head, a reel at the hip."""
    with on(a, "head"):
        _seg((-0.115, 0.02, 0.13), (-0.115, 0.03, 0.5), 0.006, 0.004, a.steel, 10)
        B.ball((-0.115, 0.03, 0.505), 0.012, a.brass, segs=14)
        for z, w in ((0.36, 0.13), (0.42, 0.1), (0.47, 0.07)):
            _seg((-0.115 - w / 2, 0.03, z), (-0.115 + w / 2, 0.03, z), 0.004, None, a.brass, 8)
        B.cyl((0.112, -0.09, 0.2), 0.022, 0.1, a.brass, rot=(R(90), 0, 0), verts=20, bevel=0.004)   # a second, small sight
        B.cyl((0.112, -0.143, 0.2), 0.015, 0.006, B.glow("sight", pal("glow", 14), 0.9), rot=(R(90), 0, 0), verts=20)
    f, b = TRIPOD
    d = (b - f).normalized()
    side = d.cross(V((0, 0, 1))).normalized()
    up = side.cross(d)
    a.tripod = a._bone("tripod")
    with on(a, "tripod"):
        for k in range(3):
            o = side * math.cos(R(120 * k + 90)) + up * math.sin(R(120 * k + 90))
            _seg(f + o * 0.022, b - d * 0.1 + o * 0.036, 0.011, 0.015, a.brass, 12)
            _seg(f + o * 0.022, f + o * 0.022 - d * 0.05, 0.011, 0.002, a.steel, 10)
        _seg(b - d * 0.12, b - d * 0.07, 0.062, None, a.iron, 28)
        _seg(b - d * 0.07, b + d * 0.05, 0.045, None, a.paint, 28)
        c = b + d * 0.0 + up * 0.075
        _seg(c - side * 0.1, c + side * 0.1, 0.032, None, a.brass, 24)
        _seg(c + side * 0.1, c + side * 0.125, 0.038, None, a.steel, 24)
    with on(a, "pelvis"):
        B.cyl((-0.135, -0.02, -0.03), 0.075, 0.05, a.paint, rot=(0, R(90), 0), verts=32, bevel=0.006)
        B.cyl((-0.165, -0.02, -0.03), 0.02, 0.03, a.brass, rot=(0, R(90), 0), verts=20)


TRIPOD = (V((0.27, -0.42, 1.12)), V((0.235, 0.52, 1.66)))


def _stand():
    top, low = BROOM
    d = (top - low).normalized()
    up = V((0, 0, 1))
    t0, t1 = TRIPOD
    grip = lambda p, f, out, s, back=0.088: fist(V(p) - V(f).normalized() * back - (V(f).cross(V(out)) if s > 0 else V(out).cross(V(f))).normalized() * 0.034, f, out, s)
    return {
        "fitter": dict(hands={1: fist((0.4, -0.24, 1.1), (-0.75, -0.6, 0), (0.25, -0.3, 1), 1)}, pitch=0.05),
        "porter": None,
        "loader": dict(hands={s: ((s * 0.44, -0.1, 0.83), (s * 0.05, -0.25, -1), (-s, 0.0, 0.0)) for s in (-1, 1)}, pitch=0.04, drop=0.03),
        "mender": dict(hands={1: fist((0.4, -0.25, 1.06), (-0.75, -0.6, 0), (0.1, -0.55, 0.8), 1)}, pitch=0.05),
        "damage_control": dict(hands={1: fist((0.42, -0.17, 0.96), (-0.35, -0.9, 0), (0.17, -0.1, 1), 1)}, yaw=0.06),
        "gardener": dict(hands={1: ((0.375, -0.09, 0.775), (0, 0, -1), (-1, 0, 0)),
                                -1: fist((-0.36, -0.28, 1.05), (0.6, -0.8, 0), (-0.1, -0.6, 0.7), -1)}, pitch=0.08),
        "sweeper": dict(lean=0.2, drop=0.07, pitch=0.22, hands={1: grip(low.lerp(top, 0.8), (-1, -0.2, 0.0), d, 1),
                                                                 -1: grip(low.lerp(top, 0.56), (1, -0.2, 0.0), d, -1)}),
        "surveyor": dict(hands={1: grip(t0.lerp(t1, 0.2), (-0.9, 0.0, 0.35), (t0 - t1).normalized(), 1)}, yaw=-0.12),
    }


STAND = _stand()


def _bend(a, hose, share):
    """Ties a hose's points, as it stands, to two bones: share gives (first, second, how much of the second) of each."""
    pts = hose.data.splines[0].points
    here = lambda n: Matrix() if n == "root" else a.bones[n].matrix_basis
    own = [(here(f).inverted() @ p.co.to_3d(), here(g).inverted() @ p.co.to_3d()) for p, (f, g, k) in zip(pts, share)]

    def follow():
        for p, (u, v), (f, g, k) in zip(pts, own, share):
            p.co = tuple((here(f) @ u).lerp(here(g) @ v, k)) + (1.0,)
    a.flex.append(follow)


def bind(a):
    """Ties what was set out for the standing pose to the bones that carry it, so that it goes along as they move."""
    a.stand = STAND.get(a.kind) or {}
    a.pose(**a.stand)
    a.chest0 = a.bones["chest"].matrix_basis.copy()
    if a.kind == "mender":
        _bend(a, a.hose, [("chest", "hand1", k) for k in (0, 0, 0.35, 0.7, 1, 1)])
    if a.kind == "sweeper":
        _bend(a, a.hose, [("root", "chest", k) for k in (0, 0, 0.3, 0.8, 1, 1)])
    if a.kind == "surveyor":
        inv = a.chest0.inverted()

        def shoulder():
            a.tripod.matrix_basis = a.bones["chest"].matrix_basis @ inv
        a.flex.append(shoulder)
    if a.kind == "gardener":
        was = a.bones["hand1"].matrix_basis.translation.copy()

        def hang():
            a.can.matrix_basis = Matrix.Translation(a.bones["hand1"].matrix_basis.translation - was)
        a.flex.append(hang)


def _with_chest(a, side):
    """The hand of the standing pose, told against the chest."""
    w, f, n = a.stand["hands"][side][:3]
    inv = a.chest0.inverted()
    r = inv.to_3x3()
    return tuple(inv @ V(w)), tuple(r @ V(f)), tuple(r @ V(n)), "chest"


def stride(a, p):
    """The walk at p (0 to 1) of a cycle for this one, with what it carries, as pose() takes it."""
    import automaton
    kind = a.kind
    kw = automaton.walk(p, tool=1 if kind == "fitter" else 0)
    kw["pitch"] = 0.08
    h = kw["hands"]
    sway = 0.012 * math.cos(4 * math.pi * (p - 0.12))          # what is held gives a little, twice a cycle
    if kind in ("mender", "damage_control", "surveyor"):
        w, f, n, c = _with_chest(a, 1)
        h[1] = ((w[0], w[1], w[2] + (0 if kind == "surveyor" else sway)), f, n, c)
    if kind == "surveyor":
        kw["yaw"] -= 0.12
    if kind == "loader":
        for s in (-1, 1):
            w, f, n, c = h[s]
            h[s] = ((s * 0.44, w[1], w[2]), f, n, c)
    if kind == "gardener":
        w, f, n = a.stand["hands"][1]
        h[1] = ((w[0] + kw["shift"], w[1] + 0.035 * math.cos(2 * math.pi * (p - 0.05)), w[2] - 0.5 * (kw["drop"] - 0.031)), f, n)
        w, f, n, c = _with_chest(a, -1)
        h[-1] = ((w[0], w[1], w[2] + sway), f, n, c)
    if kind == "sweeper":                   # the floor head glides on as fast as the body goes
        kw.update(lean=0.2, pitch=0.22, drop=kw["drop"] + 0.035, hands=a.stand["hands"])
        kw["twist"] *= 0.5
        kw["yaw"] *= 0.5
    return kw
