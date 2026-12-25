"""Pilot one: a slim flight suit and a closed helmet whose dark mirrored visor shows only the room."""
import math

import bpy
import numpy as np

import blend as B
import sdf as S
from blend import pal
from parts import (R, Skin, V, bones, boot, curve, group, hand, hose, ring, seg, set_on, skeleton, stitches, strap)

NAME = "A"


def build():
    J = skeleton()
    drop = .034                                                    # how far the helmet sits down into the collar
    J["head"].z -= drop
    for s in (-1, 1):
        J["shoulder", s].z -= .022
    grit = (120, 112, 104)
    ink = pal("steel", 4)
    cloth = pal("steel", 6)
    rust = pal("paint", 8)
    bone = pal("vellid", 13)
    dark = pal("grey", 2)

    # ---- the suit: one skin from the neck to the boots
    body = S.trunk([(0.83, .135, .100, .008), (0.90, .160, .118, .012), (0.99, .152, .112, .008), (1.09, .132, .098, .002),
                    (1.20, .150, .108, .0), (1.31, .172, .116, .004), (1.385, .165, .102, .008), (1.44, .134, .088, .012),
                    (1.50, .078, .074, .014), (1.56, .072, .070, .012)])
    arms, legs = [], []
    for s in (-1, 1):
        sh, e, w = J["shoulder", s], J["elbow", s], J["wrist", s]
        arms.append(S.limb([sh - V(s * .045, 0, -.005), sh, sh.lerp(e, .5), e, e.lerp(w, .35), w], [.060, .060, .051, .045, .046, .034], .03))
        h, k, a = J["hip", s], J["knee", s], J["ankle", s]
        legs.append(S.limb([h + V(0, .012, 0), h.lerp(k, .4), k, k.lerp(a, .33) + V(0, .010, 0), a], [.092, .082, .060, .062, .045], .03))
    leg = S.join(*legs, k=0.012)
    arm = lambda X, Y, Z: np.minimum(arms[0](X, Y, Z), arms[1](X, Y, Z))  # noqa: E731

    def field(X, Y, Z):
        d = S.smin(body(X, Y, Z), leg(X, Y, Z), 0.035)
        return S.smin(d, arm(X, Y, Z), 0.004 + 0.045 * S.step(1.28, 1.40, Z))

    # where the suit is ribbed so that it bends: elbows, knees, the waist
    def ribbed(X, Y, Z):
        out = np.full_like(X, 1.0)
        for s in (-1, 1):
            for name, prev, r, front in (("elbow", "shoulder", .062, .0), ("knee", "hip", .078, .0)):
                j = J[name, s]
                u = (J[prev, s] - j).normalized()
                t = (X - j.x) * u.x + (Y - j.y) * u.y + (Z - j.z) * u.z
                near = (np.sqrt((X - j.x) ** 2 + (Y - j.y) ** 2 + (Z - j.z) ** 2) - r * 1.9)
                out = np.minimum(out, np.maximum(np.abs(t) - r, near))
        waist = np.maximum(np.abs(Z - 1.075 - 0.25 * np.abs(X)) - 0.036, np.abs(X) - 0.2)
        return np.minimum(out, waist)

    def ribs(X, Y, Z):
        q = ribbed(X, Y, Z)
        inn = S.step(0.0, -0.006, q)
        phase = np.zeros_like(X)
        for s in (-1, 1):
            for name, prev in (("elbow", "shoulder"), ("knee", "hip")):
                j = J[name, s]
                u = (J[prev, s] - j).normalized()
                t = (X - j.x) * u.x + (Y - j.y) * u.y + (Z - j.z) * u.z
                near = (X - j.x) ** 2 + (Y - j.y) ** 2 + (Z - j.z) ** 2 < 0.02
                phase = np.where(near, t, phase)
        phase = np.where(np.abs(X) < 0.2, np.where((Z > 0.98) & (Z < 1.2), Z - 0.25 * np.abs(X), phase), phase)
        return inn, inn * (0.0032 * np.cos(phase * 2 * math.pi / 0.0145) - 0.001)

    crease = S.folds(bones(J, elbow=.7, knee=.7, shoulder=.9, hip=1.0, wrist=.7, ankle=1.0), base=.40, size=.0062, seed=2.0)

    def fold(x, y, z):
        inn, r = ribs(x, y, z)
        return crease(x, y, z) * (1 - inn) + r

    def yoke(X, Y, Z):
        """The rust-painted shoulders, running down the outside of each arm to the elbow's ribs."""
        top = 1.335 + 0.55 * np.maximum(0, .10 - np.abs(X)) - Z
        out = np.full_like(X, 1.0)
        for s in (-1, 1):
            sh, e = J["shoulder", s], J["elbow", s]
            u = (e - sh).normalized()
            t = (X - sh.x) * u.x + (Y - sh.y) * u.y + (Z - sh.z) * u.z
            out = np.minimum(out, np.maximum(t - 0.135, .148 + .35 * np.maximum(0, t - .02) - X * s))
        return S.smin(np.maximum(top, np.abs(X) - 0.23), out, .02)

    def side(X, Y, Z):
        """A dark panel down the outside of each leg and up the flank."""
        out = np.full_like(X, 1.0)
        for s in (-1, 1):
            pts = [J["hip", s] + V(s * .09, .005, .12), J["hip", s] + V(s * .09, .005, 0), J["knee", s] + V(s * .06, .004, 0), J["ankle", s] + V(s * .05, .0, 0)]
            for a, b in zip(pts, pts[1:]):
                t = np.clip((Z - a.z) / (b.z - a.z), 0, 1)
                y = a.y + (b.y - a.y) * t
                inside = np.maximum(np.minimum(a.z, b.z) - Z, Z - np.maximum(a.z, b.z))
                out = np.minimum(out, np.maximum(np.maximum(np.abs(Y - y) - 0.026, inside), 0.03 - (X * s - (J["knee", s].x * s - 0.02))))
        return out

    suit_m = S.surface("a_suit", cloth, [("side", ink, dict(line=1.3)), ("yoke", rust, dict(line=1.5)),
                                         ("ribbed", dark, dict(line=1.2, rough=0.62, clean=True))],
                       rough=.72, weave=.5, weave_scale=520, fade=pal("steel", 9), fade_amount=.35, grime=.2, hollows=.55, sheen=.15)
    suit = S.mesh(field, (-.40, -.21, .235), (.40, .21, 1.55), .0052, suit_m, "suit", fold=fold,
                  zones=dict(side=side, yoke=yoke, ribbed=ribbed))
    skin = Skin(suit)

    # ---- hands and boots
    glove_m = S.surface("a_glove", dark, [("back", pal("steel", 5), dict(line=.9))], rough=.6, weave=.4, weave_scale=600, grime=.3, hollows=.6)
    boot_m = S.surface("a_boot", pal("grey", 3), [("cap", pal("grey", 1), dict(line=1.2, rough=.4))], rough=.5, weave=.15, grime=.3,
                       edge=pal("steel", 9), edge_at=(.56, .62), dust=grit, dust_z=.12, hollows=.6)
    sole_m = S.surface("a_sole", pal("grey", 2), rough=.9, grime=.4, dust=grit, dust_z=.05)
    steel = B.mat("a_steel", pal("steel", 11), .3, .95, bump=.05, bscale=60, grain=.15)
    gun = B.mat("a_gun", pal("grey", 4), .38, .9, grain=.2)
    rubber = B.mat("a_rubber", pal("grey", 2), .7, bump=.15, bscale=80)
    for s in (-1, 1):
        w, e = J["wrist", s], J["elbow", s]
        f0 = (w - e).normalized()
        c = w + f0 * 0.055
        plate = S.ball(tuple(c + V(s * .035, 0, 0)), (.03, .034, .036))
        hand(J, s, glove_m, 1.0, zones=dict(back=plate))
        seg(w - f0 * .034, w + f0 * .004, .0405, .0385, gun, 36, bevel=.003)
        ring(w - f0 * .015, f0, .0405, .0028, steel)
        k = J["knee", s]
        a = J["ankle", s]
        t = J["toe", s]
        cap = S.ball((t.x, t.y - .01, .03), (.075, .062, .055))
        _, _, at = boot(J, s, boot_m, sole_m, high=.27, shaft=.064, zones=dict(cap=cap),
                        fold=S.folds([(a, k, 1.0, .1, .06), (a, t, .8, 0, .05)], base=.1, size=.004, seed=s, pitch=24))
        up, u = at["up"], at["axis"]
        ring(up - u * .006, u, .0625, .0065, rubber)
        for h in (.055, .12):                                      # two straps with a steel tongue
            p = up - u * h
            r = .0645 - h * .10
            ring(p, u, r, .0075, rubber)
            d = (at["d"] * .55 + V(s * .9, 0, 0)).normalized()
            d = (d - u * d.dot(u)).normalized()
            o = B.box((0, 0, 0), (.026, .02, .008), steel, .002)
            set_on(o, p + d * (r + .007), d, u)

    # ---- the helmet: a bone-white shell, all its front one dark mirror
    H = J["head"]
    crown = S.ball((0, .008, H.z + .010), (.139, .164, .158))
    jaw = S.ball((0, -.050, H.z - .070), (.106, .112, .085))
    nape = S.limb([(0, .02, H.z - .13), (0, .03, H.z - .05)], [.108, .12])
    head = S.join(crown, jaw, nape, k=.07)
    head = S.both(head, lambda X, Y, Z: (H.z - .160 + .10 * Y) - Z, .012)

    def glass(X, Y, Z):
        """The opening: from brow to chin, round to the ears."""
        az = np.arctan2(np.abs(X), -(Y - .02))
        top = H.z + .088 - .040 * (az / 1.45) ** 2
        low = H.z - .078 + .070 * (az / 1.45) ** 1.6
        q = np.maximum(Z - top, low - Z)
        w = (az - 1.42) * .14
        return S.smax(q, w, .05) + np.where(Y > .05, .2, 0)
    rim = lambda X, Y, Z: np.maximum(np.abs(head(X, Y, Z) - .001) - .0045, np.abs(glass(X, Y, Z) - .004) - .0045) - .0008  # noqa: E731
    hull = S.less(head, lambda X, Y, Z: np.maximum(glass(X, Y, Z), -head(X, Y, Z) - .016), .003)
    band = lambda X, Y, Z: np.maximum(np.abs(X) - .020, .02 - Z + H.z + .02)  # noqa: E731
    line = lambda X, Y, Z: np.maximum(np.maximum(np.abs(Z - (H.z - .012 + .35 * (Y - .06))) - .011, .062 - Y), -1.0)  # noqa: E731
    shell_m = S.surface("a_shell", bone, [("band", rust, dict(line=.8)), ("line", ink, dict(line=.8))], rough=.32, coat=.5, grime=.12,
                        fade=pal("vellid", 11), fade_amount=.5, hollows=.4, edge=pal("grey", 7), edge_at=(.60, .66))
    lo, hi = (-.17, -.19, 1.43), (.17, .20, 1.83)
    S.mesh(hull, lo, hi, .0026, shell_m, "helmet", zones=dict(band=band, line=line))
    S.mesh(rim, lo, hi, .0022, gun, "rim")
    mirror = bpy.data.materials.new("a_mirror")
    nt = B._nodes(mirror)
    b = nt.nodes.new("ShaderNodeBsdfPrincipled")
    b.inputs["Base Color"].default_value = B.lin((112, 116, 134))
    b.inputs["Metallic"].default_value, b.inputs["Roughness"].default_value = 1.0, .055
    o = nt.nodes.new("ShaderNodeOutputMaterial")
    nt.links.new(b.outputs[0], o.inputs[0])
    S.mesh(S.both(S.grow(head, -.004), S.grow(glass, .010), .002), lo, hi, .0024, mirror, "visor", relax=6)
    for s in (-1, 1):                                              # the visor's pivots, over the ears
        p, n = Skin(bpy.data.objects["helmet"]).hit((s * .4, .035, H.z - .005), (-s, 0, 0))
        before = set(bpy.data.objects)
        B.cyl((0, 0, .003), .027, .012, gun, verts=40, bevel=.002)
        B.cyl((0, 0, .010), .018, .008, steel, verts=6, bevel=.002)
        group(before, p, n)
    # the collar it locks into
    c = J["neck"]
    seg((0, .012, 1.485 - drop), (0, .012, 1.512 - drop), .108, .112, gun, 64, bevel=.003)
    ring((0, .012, 1.500 - drop), (0, 0, 1), .113, .0045, steel)
    for a in (-60, 60, 150, 210):
        d = V(math.sin(R(a)), -math.cos(R(a)), 0)
        o = B.box((0, 0, 0), (.026, .018, .010), rubber, .002)
        set_on(o, V(0, .012, 1.500 - drop) + d * .116, d)
    soft = S.surface("a_neck", dark, rough=.8, weave=.4)
    S.mesh(S.limb([(0, .012, 1.405), (0, .012, 1.455)], [.118, .103]), (-.14, -.13, 1.38), (.14, .15, 1.465), .004, soft, "neckseal")

    # ---- a slim harness and what hangs on it
    web = S.surface("a_web", pal("grey", 3), rough=.8, weave=.8, weave_scale=300, grime=.3)
    for s in (-1, 1):
        strap(skin, [(s * .105, -.14, 1.135), (s * .098, -.15, 1.22), (s * .088, -.15, 1.33), (s * .090, -.12, 1.42), (s * .105, -.04, 1.47),
                     (s * .105, .05, 1.47), (s * .085, .13, 1.42)], .026, .0022, web, n=90)
    belt = [(.175 * math.sin(a), -.135 * math.cos(a) + .008, .985) for a in np.linspace(0, 2 * math.pi, 25)]
    strap(skin, belt, .034, .003, web, n=120, closed=True)
    p, n = skin.hit((0, -.4, .985), (0, 1, 0))
    before = set(bpy.data.objects)
    B.box((0, 0, .007), (.050, .038, .010), steel, .003)
    B.box((0, 0, .013), (.026, .018, .006), gun, .002)
    group(before, p, n)
    # the chest piece: two unions, a small lit gauge
    p, n = skin.hit((0, -.4, 1.285), (0, 1, 0))
    before = set(bpy.data.objects)
    B.box((0, 0, .010), (.140, .070, .026), S.surface("a_chest", pal("steel", 7), rough=.45, edge=pal("steel", 12), grime=.2), .007)
    B.box((0, .012, .024), (.050, .022, .006), gun, .002)
    B.box((0, .012, .0275), (.042, .014, .002), B.glow("a_gauge", pal("signal", 12), 2.2))
    for k in range(3):
        B.cyl((-.016 + .016 * k, -.017, .025), .0045, .006, steel if k else B.glow("a_go", pal("go", 5), 3), verts=14)
    for s in (-1, 1):
        B.cyl((s * .049, 0, .028), .0145, .018, steel, verts=28, bevel=.002)
        B.cyl((s * .049, 0, .034), .011, .018, rubber, verts=20)
    group(before, p, n)
    for s in (-1, 1):
        a = p + n * .042 + V(s * .049, 0, 0)
        hose([a, a + V(s * .01, -.022, -.015), a + V(s * .055, -.012, -.055), V(s * .160, -.055, 1.185), V(s * .163, .055, 1.20), V(s * .10, .135, 1.24)],
             .0088, rubber, ends=steel)
    # the pack: narrow, close to the back
    pack = S.join(S.brick((0, .150, 1.270), (.105, .040, .140), .026), S.brick((0, .185, 1.290), (.066, .022, .095), .018), k=.012)
    lid = lambda X, Y, Z: np.maximum(np.abs(X) - .075, np.abs(Z - 1.335) - .055)  # noqa: E731
    S.mesh(pack, (-.13, .09, 1.10), (.13, .23, 1.43), .0032,
           S.surface("a_pack", pal("steel", 5), [("lid", rust, dict(line=1.0))], rough=.5, grime=.25, edge=pal("steel", 11), edge_at=(.55, .61)),
           "pack", zones=dict(lid=lid))
    for s in (-1, 1):
        seg((s * .030, .207, 1.215), (s * .030, .207, 1.265), .008, None, steel, 16, bevel=.002)
    B.box((0, .209, 1.39), (.03, .004, .008), B.glow("a_tail", pal("stop", 5), 3.0))
    # a wrist slate on the left forearm, a pocket on the right thigh
    w, e = J["wrist", 1], J["elbow", 1]
    mid = e.lerp(w, .62)
    p, n = skin.hit(mid + V(.25, -.17, .03), mid - (mid + V(.25, -.17, .03)))
    before = set(bpy.data.objects)
    B.box((0, 0, .004), (.050, .082, .014), gun, .005)
    B.box((0, .006, .0118), (.038, .052, .002), B.glow("a_slate", pal("signal", 9), 1.4))
    for k in range(4):
        B.box((-.004 * (k % 2), .024 - .011 * k, .0132), (.026 - .006 * (k % 3), .0025, .001), B.glow("a_mark%d" % k, pal("signal", 15), 2.5))
    group(before, p, n, w - e)
    k = J["hip", -1].lerp(J["knee", -1], .42)
    p, n = skin.hit(k + V(-.12, -.4, 0), V(.12, .4, 0))
    before = set(bpy.data.objects)
    pocket = S.surface("a_pocket", ink, rough=.75, weave=.5, grime=.2)
    B.box((0, 0, .004), (.085, .115, .018), pocket, .007)
    B.box((0, .040, .012), (.089, .040, .010), pocket, .004)
    B.cyl((0, .032, .018), .006, .004, steel, verts=16)
    group(before, p, n)
    # the ark's open hand on the shoulder
    for s in (1,):
        sh = J["shoulder", s]
        p, n = skin.hit(sh + V(s * .4, -.10, -.055), V(-s, .22, 0))
        before = set(bpy.data.objects)
        B.cyl((0, 0, .001), .027, .003, S.surface("a_badge", ink, rough=.7), verts=40)
        gold = B.mat("a_gold", pal("glow", 24), .5, .2)
        B.box((0, -.007, .003), (.016, .015, .002), gold, .001)
        for dx, ln in ((-.0063, .012), (-.0021, .015), (.0021, .015), (.0063, .012)):
            B.box((dx, .000 + ln / 2, .003), (.0032, ln, .002), gold, .0006)
        o = B.box((.0112, -.002, .003), (.0034, .012, .002), gold, .0006, rot=(0, 0, R(-38)))
        group(before, p, n)
