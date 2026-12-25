"""Pilot three: an old suit, patched by many hands, with a soft hood, round goggles and a breathing mask."""
import math

import bpy
import numpy as np
from mathutils import Vector

import blend as B
import sdf as S
from blend import pal
from parts import (R, Skin, V, bones, boot, curve, group, hand, hose, ring, seg, set_on, skeleton, stitches, strap)

NAME = "C"


def build():
    J = skeleton(slouch=.022, wide=.006, arms_out=.026, feet=.006)
    J["head"].z -= .012
    for s in (-1, 1):
        J["shoulder", s].z -= .025
    khaki, pale = (112, 105, 80), (150, 142, 114)
    trouser = (74, 72, 66)
    hood_c, hood_f = pal("orrow", 5), pal("orrow", 8)
    hood_c = tuple(int(a * .75 + b * .25) for a, b in zip(hood_c, (60, 50, 45)))
    leather, dark = pal("paint", 4), pal("grey", 2)
    grit = (120, 112, 104)
    PATCH = dict(p1=pal("sesh", 7), p2=pal("steel", 9), p3=pal("paint", 7), p4=pal("vellid", 10))
    PATCH = {k: tuple(int(a * .8 + b * .2) for a, b in zip(v, khaki)) for k, v in PATCH.items()}
    brass = B.mat("c_brass", pal("paint", 11), .36, .95, bump=.12, bscale=50, wear=pal("paint", 5), wscale=9, wamount=.58, grain=.25)
    steel = B.mat("c_steel", pal("steel", 9), .42, .9, bump=.12, bscale=50, wear=pal("paint", 5), wscale=14, wamount=.62, grain=.3)
    gun = B.mat("c_gun", pal("grey", 4), .45, .8, grain=.3)
    rubber = B.mat("c_rubber", pal("grey", 2), .75, bump=.2, bscale=70)
    thread = B.mat("c_thread", pal("vellid", 13), .9)
    thread2 = B.mat("c_thread2", pal("grey", 1), .9)

    # ---- patches: where each lies (a place near it, the way it faces, across, up, turn), on which piece
    class Patch:
        def __init__(self, zone, at, out, w, h, turn=0.0):
            self.zone, self.at, self.w, self.h = zone, Vector(at), w, h
            z = Vector(out).normalized()
            y = V(0, 0, 1) - z * z.z
            y.normalize()
            x = y.cross(z)
            c, s = math.cos(R(turn)), math.sin(R(turn))
            self.x, self.y, self.z = x * c + y * s, y * c - x * s, z

        def field(self, X, Y, Z):
            q = (X - self.at.x, Y - self.at.y, Z - self.at.z)
            u, v, d = (q[0] * a.x + q[1] * a.y + q[2] * a.z for a in (self.x, self.y, self.z))
            # (cut by hand: its edges are not quite straight)
            wob = .002 * np.sin(u * 90 + self.at.x * 50) + .002 * np.sin(v * 80 + self.at.z * 40)
            return np.maximum(np.maximum(np.abs(u) - self.w / 2, np.abs(v) - self.h / 2) + wob, np.abs(d) - .055)

        def sew(self, skin, m):
            a, b = self.w / 2 - .005, self.h / 2 - .005
            for p, q in (((-a, -b), (a, -b)), ((a, -b), (a, b)), ((a, b), (-a, b)), ((-a, b), (-a, -b))):
                pts = []
                for t in np.linspace(0, 1, 7):
                    o = self.at + self.x * (p[0] + (q[0] - p[0]) * t) + self.y * (p[1] + (q[1] - p[1]) * t)
                    h = skin.hit(o + self.z * .12, -self.z)
                    if h:
                        pts.append(h[0])
                if len(pts) > 3:
                    stitches(skin, pts, m, gap=.0125, length=.0075, r=.0013)

    def zones(ps):
        out = {}
        for k in PATCH:
            mine = [p for p in ps if p.zone == k]
            out[k] = (lambda X, Y, Z, mine=mine: np.minimum.reduce([p.field(X, Y, Z) for p in mine]) if mine else np.full_like(X, 1.0))
        return out

    def raised(ps):
        return lambda x, y, z: sum(.0022 * S.step(.001, -.002, p.field(x, y, z)) for p in ps) if ps else 0

    def cloth(name, col, fade, **k):
        o = dict(rough=.92, weave=1.0, weave_scale=300, fade=fade, fade_amount=.65, stain=pal("paint", 2), stain_amount=.35, grime=.35,
                 hollows=.7, sheen=.1)
        o.update(k)
        return S.surface(name, col, [(z, c, dict(line=.7)) for z, c in PATCH.items()] + o.pop("more", []), **o)

    # ---- the suit: one loose skin, gathered by its belt, tucked into the boots
    trunk = S.trunk([(0.80, .150, .118, .01), (0.92, .186, .145, .010), (1.015, .166, .130, .002),
                     (1.12, .186, .146, -.004), (1.27, .194, .146, -.010), (1.38, .172, .122, -.012), (1.44, .125, .096, -.010), (1.50, .085, .085, -.010)])
    legs, arms = [], []
    for s in (-1, 1):
        h, k, a = J["hip", s], J["knee", s], J["ankle", s]
        legs.append(S.limb([h + V(0, .012, 0), h.lerp(k, .45), k + V(0, -.002, 0), k.lerp(a, .42) + V(s * .004, .012, -.01), a.lerp(k, .30)],
                           [.106, .100, .084, .090, .066], .03))
        sh, e, w = J["shoulder", s], J["elbow", s], J["wrist", s]
        arms.append(S.limb([sh - V(s * .05, 0, -.004), sh, sh.lerp(e, .5), e + V(0, .006, 0), e.lerp(w, .5), w - (w - e).normalized() * .030], [.066, .070, .064, .060, .060, .038], .03))
    leg = S.join(*legs, k=.012)
    arm = lambda X, Y, Z: np.minimum(arms[0](X, Y, Z), arms[1](X, Y, Z))  # noqa: E731

    def field(X, Y, Z):
        return S.smin(S.smin(trunk(X, Y, Z), leg(X, Y, Z), .03), arm(X, Y, Z), .004 + .045 * S.step(1.25, 1.38, Z))

    # the lacing that draws an old pressure suit tight: down the outside of each thigh and upper arm
    LACE = []                                                      # (from, to, the way it faces, how thick the limb is)
    for s in (-1, 1):
        h, k, sh, e = J["hip", s], J["knee", s], J["shoulder", s], J["elbow", s]
        LACE.append((h + V(0, 0, .02), h.lerp(k, .80), V(s, -.45, 0).normalized(), .104))
        LACE.append((sh.lerp(e, .26), sh.lerp(e, .84), V(s, -.75, 0).normalized(), .068))

    def lace(X, Y, Z):
        out = np.full_like(X, 1.0)
        for a, b, d, r_ in LACE:
            u = (b - a).normalized()
            w = u.cross(d)
            q = (X - a.x, Y - a.y, Z - a.z)
            t, v, o = (q[0] * n.x + q[1] * n.y + q[2] * n.z for n in (u, w, d))
            out = np.minimum(out, np.maximum(np.maximum(np.abs(v) - .0145, np.maximum(-t, t - (b - a).length) - .012), np.maximum(r_ * .5 - o, o - r_ * 1.6)))
        return out
    e1, w1 = J["elbow", 1], J["wrist", 1]
    e0, w0 = J["elbow", -1], J["wrist", -1]
    cp = [Patch("p1", (-.108, -.13, .745), (-.25, -1, 0), .095, .115, 5),
          Patch("p3", (.115, -.155, 1.225), (.35, -1, 0), .080, .085, -7),
          Patch("p2", (.075, .17, 1.23), (.2, 1, 0), .125, .105, 4),
          Patch("p4", (-.095, .16, .87), (-.25, 1, 0), .105, .115, -8),
          Patch("p4", e1 + V(.03, .04, .01), (.55, .8, 0), .075, .105, 3),
          Patch("p2", J["knee", -1] + V(-.004, -.08, .012), (-.1, -1, 0), .105, .130, 6),
          Patch("p3", J["knee", 1] + V(.01, -.085, -.035), (.12, -1, 0), .085, .095, -9)]
    cf = S.folds(bones(J, elbow=1.5, shoulder=1.0, wrist=1.0, hip=1.0, knee=1.5, ankle=1.8), base=.6, size=.0100, seed=8.0, pitch=17)
    cr = raised(cp)

    def fold(x, y, z):
        """Limb folds above the belt; below it, and just above, upright pleats gathered by the belt."""
        th = np.arctan2(x, -y)
        body = S.step(.26, .20, np.abs(x)) * S.step(1.20, 1.03, z) * S.step(.86, .95, z)
        pleat = .010 * (S.noise(th * 5.5, z * 2.5, 7.0 + z * 0) * .7 + .55 * S.ridge(S.noise(th * 9.0, z * 2.0, 1.0 + z * 0)) - .2)
        pleat = pleat * (.35 + 1.0 * S.step(1.0, .74, z)) + .004 * np.exp(-((z - 1.045) / .03) ** 2) * np.sin(th * 26)
        return cf(x, y, z) * (1 - body * .8) + pleat * body + cr(x, y, z)
    # the closing flap down the front
    flap = lambda X, Y, Z: np.maximum(np.abs(X - .030 - .10 * np.maximum(0, Z - 1.0)) - .021, np.maximum(Y, .93 - Z))  # noqa: E731
    coat = S.mesh(field, (-.42, -.25, .20), (.42, .25, 1.51), .0050,
                  cloth("c_coat", khaki, pale, dust=grit, dust_z=.45, more=[("flap", (88, 82, 64), dict(line=1.0)), ("lace", (44, 42, 38), dict(line=1.2))]), "coat", fold=fold,
                  zones=dict(zones(cp), flap=flap, lace=lace))
    sk = Skin(coat)
    cord = B.mat("c_cord", pal("vellid", 11), .9)
    for a, b, d, r_ in LACE:
        a, b = a + d * r_, b + d * r_
        stitches(sk, [a, a.lerp(b, .5), b], cord, gap=.0165, length=.037, r=.0022, across=True, above=.0035)
        # the tube that swells and pulls the laces
        w = (b - a).normalized().cross(d) * (1 if d.x > 0 else -1)
        if w.y < 0:
            w = -w
        P = [sk.near(a.lerp(b, f / 23) + w * .026) for f in range(24)]
        P = [q + n * .005 for q, n in P]
        for _ in range(3):
            P = [P[0]] + [(P[i - 1] + P[i] * 2 + P[i + 1]) / 4 for i in range(1, 23)] + [P[-1]]
        B.tube([tuple(q) for q in P], .0062, rubber, name="capstan")
    for i, p in enumerate(cp):
        p.sew(sk, thread if i % 3 else thread2)
    for z in (1.10, 1.17, 1.24, 1.31):                              # the flap's toggles
        p, n = sk.hit((.030 + .10 * (z - 1.0), -.5, z), (0, 1, 0))
        before = set(bpy.data.objects)
        B.cyl((0, 0, .007), .0058, .036, brass, rot=(0, R(90), 0), verts=16, bevel=.002)
        B.torus((0, 0, .005), .0072, .0018, thread2, rot=(0, R(90), 0))
        group(before, p, n)

    # ---- the belt, with a pouch; the sling of the air bottle
    web = S.surface("c_leather", leather, rough=.6, grime=.45, fade=pal("paint", 8), fade_amount=.5, bump=.4, bump_scale=70, edge=pal("paint", 10),
                    edge_at=(.56, .64))
    ringy = [(.178 * math.sin(a), -.142 * math.cos(a) + .002, 1.012 - .010 * math.sin(a)) for a in np.linspace(0, 2 * math.pi, 25)]
    strap(sk, ringy, .040, .0035, web, n=130, closed=True, above=.002)
    p, n = sk.hit((.012, -.5, 1.010), (0, 1, 0))
    before = set(bpy.data.objects)
    o = B.torus((0, 0, .008), .024, .0042, brass)
    o.scale = (1.05, .95, 1)
    B.cyl((.004, 0, .010), .0026, .046, brass, rot=(0, R(90), 0), verts=10)
    group(before, p, n)
    p, n = sk.hit((.115, -.5, .985), (0, 1, 0))
    before = set(bpy.data.objects)
    B.box((0, -.02, .020), (.082, .088, .040), web, .012)
    B.box((0, .006, .030), (.088, .046, .030), web, .010)
    B.cyl((0, -.010, .047), .006, .004, brass, verts=16)
    group(before, p, n)
    across = [(-.152, -.02, 1.52), (-.140, -.13, 1.41), (-.03, -.165, 1.225), (.07, -.16, 1.12), (.170, -.08, 1.045), (.17, .06, 1.02), (.06, .15, 1.10), (-.05, .15, 1.27),
              (-.135, .10, 1.44), (-.152, -.02, 1.52)]
    strap(sk, across, .034, .003, web, n=120, closed=True, above=.003)

    # the bottle, slung aslant on the back
    up = V(-.42, .0, 1).normalized()
    c = V(.005, .205, 1.235)
    paint_m = S.surface("c_bottle", pal("sesh", 6), rough=.5, metal=0, fade=pal("sesh", 9), fade_amount=.4, stain=pal("paint", 5), stain_amount=.6,
                        edge=pal("steel", 11), edge_at=(.53, .58), grime=.35, hollows=.4)
    S.mesh(S.limb([c - up * .135, c + up * .115], [.058, .058]), (-.20, .12, 1.0), (.20, .29, 1.47), .0032, paint_m, "bottle")
    seg(c + up * .168, c + up * .200, .017, None, brass, 24, bevel=.002)
    ring(c + up * .206, up, .021, .005, steel)
    for t in (-.10, .075):
        ring(c + up * t, up, .0605, .007, web)
    v = c + up * .188
    hose([v, v + V(-.045, .01, .004), V(-.180, .13, 1.455), V(-.205, .0, 1.482), V(-.188, -.115, 1.420), V(-.135, -.190, 1.295), V(-.098, -.196, 1.225)], .0105, rubber, ends=brass)

    # ---- the regulator on the chest: a tin box, a dial, the mask's hose
    p, n = sk.hit((-.095, -.5, 1.180), (0, 1, 0))
    before = set(bpy.data.objects)
    tin = S.surface("c_tin", pal("steel", 6), rough=.5, metal=.5, stain=pal("paint", 6), stain_amount=.5, edge=pal("steel", 12), edge_at=(.55, .6), grime=.3)
    B.box((0, 0, .020), (.086, .100, .044), tin, .008)
    B.cyl((-.006, -.014, .044), .024, .010, brass, verts=40, bevel=.002)
    B.cyl((-.006, -.014, .0485), .020, .003, B.glow("c_dial", pal("vellid", 14), .6), verts=40)
    B.box((-.001, -.010, .0505), (.002, .018, .001), rubber, rot=(0, 0, R(-50)))
    B.cyl((.030, -.032, .044), .0045, .006, B.glow("c_pip", pal("glow", 18), 3.0), verts=16)
    group(before, p, n)
    box_top = p + n * .040 + V(.012, 0, .045)

    # ---- hood and cowl
    H = J["head"]
    head = S.ball((0, H.y + .012, H.z + .018), (.112, .132, .140))
    point = S.ball((0, H.y + .062, H.z + .062), (.078, .090, .080))
    neck = S.limb([(0, H.y + .030, H.z - .06), (0, -.006, 1.42)], [.102, .120])
    hoodie = S.join(S.join(head, point, k=.07), neck, k=.05)
    hoodie = S.both(hoodie, lambda X, Y, Z: 1.425 - Z, .006)

    def face_hole(X, Y, Z):
        """The hood's opening, before the face."""
        z = (Z - (H.z - .012)) / .118
        w = .086 * (1 - .12 * z)
        q = np.sqrt((X / w) ** 2 + z ** 2) - 1
        return np.maximum(q * .086, Y - (H.y - .025))
    inner = S.join(S.ball((0, H.y + .004, H.z + .014), (.100, .122, .128)), S.limb([(0, H.y + .01, H.z - .06), (0, -.006, 1.40)], [.088, .100]), k=.04)
    roll = lambda X, Y, Z: S.smax(np.sqrt((np.maximum(0, np.abs(S.join(head, neck, k=.05)(X, Y, Z) - .004))) ** 2 + (face_hole(X, Y, Z) - .006) ** 2) - .0095,  # noqa: E731
                                   Y - (H.y - .015), .01)
    hf = S.folds([((0, H.y + .03, H.z - .02), (0, 0, 1.42), .9, 1.6, .07),
                  ((0, H.y + .02, H.z + .16), (0, H.y + .03, H.z - .02), .5, .6, .1)], base=.5, size=.0095, seed=3.0, pitch=19)
    hood_m = S.surface("c_hood", hood_c, rough=.95, weave=1.2, weave_scale=260, fade=hood_f, fade_amount=.6, grime=.35, hollows=.75, sheen=.15)
    full = lambda X, Y, Z: S.smin(S.smax(S.smax(hoodie(X, Y, Z), -inner(X, Y, Z), .004), -face_hole(X, Y, Z), .004), roll(X, Y, Z), .006)  # noqa: E731
    hood = S.mesh(full, (-.17, -.20, 1.40), (.17, .20, H.z + .19), .0036, hood_m, "hood", fold=hf)
    sh = Skin(hood)
    # the steel ring the hood is clamped into
    rc = V(0, -.008, 1.444)
    seg(rc - V(0, 0, .020), rc + V(0, 0, .012), .139, .135, steel, 72, bevel=.004)
    ring(rc + V(0, 0, .016), (0, 0, 1), .131, .0065, rubber)
    ring(rc - V(0, 0, .022), (0, 0, 1), .139, .0050, gun)
    for a in range(22, 360, 45):
        d = V(math.sin(R(a)), -math.cos(R(a)), 0)
        before = set(bpy.data.objects)
        B.cyl((0, 0, .004), .0085, .012, brass, verts=6, bevel=.001)
        B.box((0, 0, .013), (.022, .004, .009), brass, .0015)
        group(before, rc + d * .138, d)
    # a seam over the crown, sewn
    stitches(sh, [(0.004, H.y - .035, H.z + .22), (0.004, H.y + .03, H.z + .22), (0.004, H.y + .12, H.z + .16), (0.004, H.y + .17, H.z + .05), (0.004, H.y + .15, H.z - .05)],
             thread, gap=.013, length=.010, r=.0014, across=True)
    # the head inside it, wrapped in dark cloth: nothing of a face to see
    wrap = S.surface("c_wrap", pal("grey", 2), rough=.95, weave=1.2, weave_scale=240, grime=.3, hollows=.5)
    S.mesh(S.ball((0, H.y + .006, H.z + .004), (.080, .102, .118)), (-.10, -.18, H.z - .13), (.10, .12, H.z + .14), .004, wrap, "wrap",
           fold=S.folds([((0, H.y, H.z - .12), (0, H.y, H.z + .12), .5, .5, .1)], base=.6, size=.004, seed=1.0, pitch=30))

    # ---- goggles: two brass cups on a leather bridge
    ey = H.y - .096
    lea = S.join(S.limb([(-.056, ey + .022, H.z + .020), (-.033, ey, H.z + .018), (.033, ey, H.z + .018), (.056, ey + .022, H.z + .020)], [.022, .033, .033, .022], .01), k=.01)
    S.mesh(lea, (-.10, ey - .05, H.z - .04), (.10, ey + .08, H.z + .07), .0026, web, "gogglepad")
    for s in (-1, 1):
        a = V(s * .0335, ey - .012, H.z + .018)
        d = V(s * .16, -1, 0).normalized()
        seg(a - d * .012, a + d * .030, .0300, None, brass, 48, bevel=.002)
        ring(a + d * .030, d, .0290, .0040, brass)
        ring(a + d * .012, d, .0305, .0022, gun)
        for k in range(6):
            q = d.cross(V(0, 0, 1)).normalized()
            t = a + d * .013 + (q * math.cos(k * math.pi / 3 + .5) + V(0, 0, 1) * math.sin(k * math.pi / 3 + .5)) * .0305
            B.ball(t, .0028, steel, segs=12)
        lens = B.ball(a + d * .022, .027, S.surface("c_lens%d" % s, (10, 26, 24), rough=.05, coat=1.0, grime=0, hollows=0), scale=(1, 1, .45), segs=40)
        lens.rotation_euler = d.to_track_quat("Z", "Y").to_euler()
        # the strap, back into the hood
        P = [V(s * .060, ey + .016, H.z + .020), V(s * .078, ey + .045, H.z + .022), V(s * .092, ey + .085, H.z + .024)]
        pts, faces = [], []
        for q in curve(P, 10):
            pts += [q + V(0, 0, .013), q - V(0, 0, .013)]
        for i in range(9):
            faces.append((2 * i, 2 * i + 1, 2 * i + 3, 2 * i + 2))
        B.poly(pts, faces, web, solid=.004, name="gogglestrap")

    # ---- the mask: a rubber snout, two filters, a valve
    m0 = V(0, H.y - .100, H.z - .056)
    snout = S.join(S.ball(tuple(m0 + V(0, .012, 0)), (.058, .042, .052)), S.ball(tuple(m0 + V(0, -.022, -.006)), (.034, .034, .034)),
                   S.ball(tuple(m0 + V(0, -.008, .036)), (.022, .026, .022)), k=.03)
    rub = S.surface("c_mask", pal("grey", 3), rough=.55, grime=.35, bump=.25, bump_scale=90, hollows=.5, fade=pal("grey", 6), fade_amount=.3)
    S.mesh(snout, (-.09, m0.y - .08, m0.z - .07), (.09, m0.y + .08, m0.z + .08), .0026, rub, "snout")
    for s in (-1, 1):
        d = V(s * .80, -.50, -.30).normalized()
        a = m0 + V(s * .028, -.010, -.008)
        seg(a, a + d * .030, .017, None, gun, 28, bevel=.002)
        seg(a + d * .026, a + d * .056, .0290, None, tin, 44, bevel=.003)
        ring(a + d * .034, d, .0292, .0022, steel)
        ring(a + d * .056, d, .0250, .0026, brass)
        seg(a + d * .054, a + d * .0575, .0240, None, rubber, 32)
        for k in range(-2, 3):
            q = V(0, 0, 1).cross(d).normalized()
            L = 2 * math.sqrt(.022 ** 2 - (.008 * k) ** 2)
            o = B.box((0, 0, 0), (L, .0022, .002), gun)
            set_on(o, a + d * .058 + d.cross(q) * .008 * k, d, d.cross(q))
    v = m0 + V(0, -.050, -.012)
    dv = V(0, -.80, -.60).normalized()
    seg(v - dv * .004, v + dv * .020, .019, None, brass, 36, bevel=.002)
    seg(v + dv * .018, v + dv * .026, .014, None, gun, 6)
    a = m0 + V(-.012, -.030, -.034)
    hose([a, a + V(-.004, -.030, -.040), V(-.040, -.245, 1.475), V(-.074, -.250, 1.36), tuple(box_top + V(0, -.012, .045)), tuple(box_top)], .0128, rubber,
         ribs=.13, pitch=.0105, ends=brass)

    # ---- hands: two gloves that were never a pair; cuffs, wraps
    for s in (-1, 1):
        w, e = J["wrist", s], J["elbow", s]
        f0 = (w - e).normalized()
        gm = S.surface("c_glove%d" % s, hood_c if s < 0 else (40, 42, 46), rough=.75, grime=.4, fade=hood_f if s < 0 else (78, 80, 84),
                       fade_amount=.5, bump=.4, bump_scale=70, hollows=.65)
        hand(J, s, gm, 1.08, curl=.62)
        seg(w - f0 * .034, w + f0 * .002, .0530, .0500, steel, 48, bevel=.004)
        ring(w - f0 * .016, f0, .0525, .0045, gun)
        seg(w + f0 * .002, w + f0 * .014, .044, .042, rubber, 40, bevel=.003)
        for k in (-1, 1):
            q = f0.cross(V(0, 1, 0)).normalized() * k
            set_on(B.box((0, 0, 0), (.016, .022, .010), brass, .002), w - f0 * .016 + q * .054, q, f0)
    wrapc = S.surface("c_bands", (92, 84, 72), rough=.95, weave=1.4, weave_scale=240, grime=.4, stain=pal("paint", 4), stain_amount=.3, hollows=.7,
                      dust=grit, dust_z=.35)
    f0 = (w0 - e0).normalized()
    for i in range(5):                                               # cloth bands about the right forearm
        t = .24 + .085 * i
        o = ring(e0.lerp(w0, t), f0 + V(.10 * (-1) ** i, .12, 0), (.0715, .072, .071, .067, .061)[i], .0085, wrapc)
        o.scale = (1, 1, 1.5)

    # ---- boots with cloth wound about the shins
    for s in (-1, 1):
        k, a, t = J["knee", s], J["ankle", s], J["toe", s]
        u = (k - a).normalized()
        q = a + u * .10
        leg = S.limb([a + u * .055 + V(0, .004, 0), a + u * .150 + V(0, .012, 0)], [.068, .084])
        turns = lambda x, y, z, a=a, u=u, s=s: (lambda r: .0075 * (r % 1) ** .7 - .002)(  # noqa: E731
            ((x - a.x) * u.x + (y - a.y) * u.y + (z - a.z) * u.z) / .034 + s * np.arctan2(x - a.x, -(y - a.y)) / (2 * math.pi) + 4)
        small = S.folds([(a, k, .5, .5, .1)], base=.6, size=.003, seed=s, pitch=30)
        S.mesh(leg, (a.x - .12, a.y - .13, .10), (a.x + .14, a.y + .15, .40), .0034, wrapc, "wraps",
               fold=lambda x, y, z, turns=turns, small=small: turns(x, y, z) + small(x, y, z))
        bm = S.surface("c_boot%d" % s, (66, 48, 36), rough=.6, grime=.45, fade=(112, 84, 60), fade_amount=.5, bump=.4, bump_scale=60, dust=grit, dust_z=.16,
                       hollows=.65, edge=(128, 100, 74), edge_at=(.56, .66))
        sm = S.surface("c_sole%d" % s, pal("grey", 3), rough=.95, grime=.4, dust=grit, dust_z=.06)
        _, _, at = boot(J, s, bm, sm, wide=1.10, high=.205, shaft=.060, sole=.028,
                        fold=S.folds([(a, k, 1.3, .1, .06), (a, t, 1.2, .2, .05)], base=.4, size=.006, seed=s + 3, pitch=24))
        d = at["d"]
        # one boot is laced, the other is mended with a strap
        bs = Skin([o for o in bpy.data.objects if o.name.startswith("boot")][-1])
        side = V(-d.y, d.x, 0)
        if True:
            for i in range(5):
                b = a + V(0, 0, .035 - .010 * i) + d * (.052 + .016 * i)
                for z in (-1, 1):
                    A, Bp = b + side * .024 * z + V(0, 0, .002), b - side * .024 * z + d * .012
                    pts = [bs.near(A.lerp(Bp, f) + V(0, 0, .03) + d * .02) for f in (0, .33, .66, 1)]
                    B.tube([tuple(x + n * .003) for x, n in pts], .0020, cord, name="lace")
