"""Pilot two: a heavy repair suit, plates over canvas, and a closed iron helmet with one narrow slit and a lamp."""
import math

import bpy
import numpy as np

import blend as B
import sdf as S
from blend import pal
from parts import (R, Skin, V, bones, boot, boot_field, curve, group, hand, hose, ring, seg, set_on, skeleton, stitches, strap)

NAME = "B"


def build():
    J = skeleton(wide=.056, arms_out=.068, feet=.030)
    for s in (-1, 1):
        J["shoulder", s].z += .015
        J["wrist", s].y -= .015
    paint = pal("glow", 20)
    paint = tuple(int(v * .86) for v in paint)
    canvas = (104, 94, 80)
    iron = pal("steel", 6)
    bare = pal("steel", 12)
    dark = pal("grey", 2)

    # ---- the canvas under the plates
    body = S.trunk([(0.80, .165, .125, .01), (0.90, .195, .150, .012), (1.00, .195, .150, .008), (1.12, .185, .145, .004),
                    (1.30, .195, .145, .0), (1.42, .165, .120, .01), (1.50, .110, .10, .014)])
    arms, legs = [], []
    for s in (-1, 1):
        sh, e, w = J["shoulder", s], J["elbow", s], J["wrist", s]
        arms.append(S.limb([sh - V(s * .05, 0, 0), sh, sh.lerp(e, .5), e, e.lerp(w, .4), w], [.080, .085, .074, .068, .072, .056], .03))
        h, k, a = J["hip", s], J["knee", s], J["ankle", s]
        legs.append(S.limb([h + V(0, .012, 0), h.lerp(k, .4), k, k.lerp(a, .4) + V(0, .012, 0), a], [.112, .108, .088, .092, .080], .03))
    leg = S.join(*legs, k=.012)
    arm = lambda X, Y, Z: np.minimum(arms[0](X, Y, Z), arms[1](X, Y, Z))  # noqa: E731

    def field(X, Y, Z):
        d = S.smin(body(X, Y, Z), leg(X, Y, Z), .03)
        return S.smin(d, arm(X, Y, Z), .004 + .04 * S.step(1.30, 1.42, Z))
    crease = S.folds(bones(J, elbow=1.0, knee=1.0, shoulder=.8, hip=1.0, wrist=1.0, ankle=1.3), base=.45, size=.0085, seed=11.0, pitch=19)

    # the elbows and knees are bellows
    def bellows(X, Y, Z):
        out, phase = np.full_like(X, 1.0), np.zeros_like(X)
        for s in (-1, 1):
            for name, prev, r in (("elbow", "shoulder", .066), ("knee", "hip", .076)):
                j = J[name, s]
                u = (J[prev, s] - j).normalized()
                t = (X - j.x) * u.x + (Y - j.y) * u.y + (Z - j.z) * u.z
                d2 = np.sqrt((X - j.x) ** 2 + (Y - j.y) ** 2 + (Z - j.z) ** 2)
                q = np.maximum(np.abs(t) - r, d2 - r * 2.1)
                phase = np.where(d2 < r * 2.1, t, phase)
                out = np.minimum(out, q)
        return out, phase

    def fold(x, y, z):
        q, t = bellows(x, y, z)
        inn = S.step(.004, -.008, q)
        return crease(x, y, z) * (1 - inn) + inn * (.0095 * np.abs(np.cos(t * math.pi / .026)) ** .7 - .004)
    suit_m = S.surface("b_suit", canvas, [("bellows", pal("grey", 3), dict(line=1.5, rough=.75, clean=True))], rough=.88, weave=.9,
                       weave_scale=330, fade=(142, 130, 112), fade_amount=.4, stain=pal("paint", 3), stain_amount=.35, grime=.35,
                       hollows=.65, dust=(120, 112, 104), dust_z=.55)
    suit = S.mesh(field, (-.52, -.27, .285), (.52, .27, 1.52), .0055, suit_m, "suit", fold=fold,
                  zones=dict(bellows=lambda x, y, z: bellows(x, y, z)[0]))
    skin = Skin(suit)

    # ---- metals
    plate_m = S.surface("b_plate", paint, [("mark", pal("grey", 1), dict(line=.6))], rough=.48, fade=pal("glow", 16), fade_amount=.45,
                        stain=pal("paint", 4), stain_amount=.5, edge=bare, edge_at=(.535, .575), grime=.35, hollows=.6, bump=.25, bump_scale=90)
    iron_m = S.surface("b_iron", iron, rough=.42, metal=.75, stain=pal("paint", 5), stain_amount=.45, edge=bare, edge_at=(.53, .58),
                       grime=.35, hollows=.6, bump=.2, bump_scale=70)
    steel = B.mat("b_steel", pal("steel", 11), .32, .95, bump=.08, bscale=60, grain=.25)
    gun = B.mat("b_gun", pal("grey", 4), .42, .85, grain=.25)
    rubber = B.mat("b_rubber", pal("grey", 2), .75, bump=.2, bscale=70)
    brass = B.mat("b_brass", pal("paint", 11), .36, .95, bump=.1, bscale=50, wear=pal("paint", 5), wscale=9, wamount=.6, grain=.25)

    def bolts(points, m=steel, r=.0055, h=.005):
        for p, n in points:
            before = set(bpy.data.objects)
            B.cyl((0, 0, h * .3), r, h, m, verts=6, bevel=.0008)
            group(before, p, n)

    # ---- the breastplate: a barrel, open at the arms, with a stand-up collar
    barrel = S.trunk([(1.075, .200, .165, .0), (1.14, .222, .186, .0), (1.28, .238, .196, .0), (1.40, .215, .172, .004),
                      (1.485, .140, .134, .008), (1.52, .125, .126, .008)], power=2.7)
    holes = S.join(*[S.limb([(s * .19, .0, 1.375), (s * .40, .01, 1.33)], [.098, .118]) for s in (-1, 1)], k=.001)
    hard = S.less(barrel, holes, .012)
    groove = lambda X, Y, Z: S.smax(np.abs(np.abs(X) - .135) - .0022, np.maximum(np.abs(Z - 1.25) - .13, Y), .002)  # noqa: E731
    seam = lambda X, Y, Z: np.abs(Z - 1.135) - .0022  # noqa: E731
    cut = lambda X, Y, Z: np.maximum(np.minimum(groove(X, Y, Z), seam(X, Y, Z)), -(barrel(X, Y, Z) + .006))  # noqa: E731

    def mark(X, Y, Z):
        """A hazard band across the plate's foot, in front."""
        band = np.maximum(np.abs(Z - 1.105) - .018, -Z)
        stripe = np.abs(((X + Z * .9) / .052) % 1 - .5) * .052 - .013
        return np.maximum(band, stripe)
    chest = S.mesh(S.less(hard, cut, .002), (-.27, -.22, 1.06), (.27, .22, 1.53), .0034, plate_m, "chest", zones=dict(mark=mark))
    cs = Skin(chest)
    bolts([cs.hit((x, -.5, z), (0, 1, 0)) for x in (-.155, .155) for z in (1.17, 1.26)] +
          [cs.hit((x, -.5, 1.16), (0, 1, 0)) for x in (-.105, .105)])
    # ---- the shoulders: a cup over each, in two laps
    for s in (-1, 1):
        sh, e = J["shoulder", s], J["elbow", s]
        u = (e - sh).normalized()
        for i, (at, r, low, m) in enumerate(((.075, .100, .060, iron_m), (.012, .118, .048, plate_m))):
            c = sh + u * at + V(s * .012, 0, .004)
            cup = S.shell(S.ball(tuple(c), (r, r * 1.02, r)), .010)
            k = np.array(u)
            f = S.both(cup, lambda X, Y, Z, c=c, k=k, low=low: (X - c.x) * k[0] + (Y - c.y) * k[1] + (Z - c.z) * k[2] - low, .004)
            f = S.both(f, lambda X, Y, Z, s=s: .150 - X * s, .006)
            no = lambda X, Y, Z: np.full_like(X, 1.0)  # noqa: E731
            stripe = lambda X, Y, Z, c=c, k=k: np.abs((X - c.x) * k[0] + (Y - c.y) * k[1] + (Z - c.z) * k[2] - .012) - .009  # noqa: E731
            o = S.mesh(f, c - V(.14, .14, .14), c + V(.14, .14, .14), .0032, m, "pauldron", zones=dict(mark=stripe if i and s > 0 else no))
        ss = Skin(o)
        bolts([ss.hit(c + V(s * .10, y, .30), V(-s * .10 * .2, -y * .3, -1)) for y in (-.055, .055)])
        # a guard on the forearm, a ring at the wrist
        w = J["wrist", s]
        f0 = (w - e).normalized()
        a, b = e.lerp(w, .42), e.lerp(w, .93)
        tube_ = S.shell(S.limb([a, b], [.084, .066]), .008)
        g = S.both(tube_, lambda X, Y, Z, a=a, f0=f0: np.maximum(-((X - a.x) * f0.x + (Y - a.y) * f0.y + (Z - a.z) * f0.z),
                                                                (X - b.x) * f0.x + (Y - b.y) * f0.y + (Z - b.z) * f0.z), .004)
        g = S.both(g, lambda X, Y, Z, s=s, a=a: -((X - a.x) * s) - .032, .006)
        no = lambda X, Y, Z: np.full_like(X, 1.0)  # noqa: E731
        S.mesh(g, a - V(.13, .13, .22), a + V(.13, .13, .13), .003, plate_m if s < 0 else iron_m, "guard", zones=dict(mark=no))
        for t in (.25, .75):
            ring(a.lerp(b, t), f0, .076 - .012 * t, .0055, rubber)
        seg(w - f0 * .014, w + f0 * .030, .060, .057, gun, 40, bevel=.004)
        ring(w + f0 * .008, f0, .061, .004, steel)

    # ---- the helmet: an iron pot with a welded face, a slit, a lamp
    HZ = 1.655
    pot = S.trunk([(1.500, .110, .126, .008), (1.56, .115, .133, .006), (1.67, .122, .139, .006), (1.735, .118, .136, .008),
                   (1.785, .099, .117, .010), (1.813, .064, .078, .012), (1.823, .022, .028, .013)], power=2.2)
    face = S.both(S.grow(pot, .011), lambda X, Y, Z: np.maximum(np.maximum(np.abs(X) - .089 + .25 * np.maximum(0, 1.60 - Z), Y + .035),
                                                               np.abs(Z - 1.655) - .108), .008)
    slit = lambda X, Y, Z: S.smax(np.maximum(np.abs(Z - 1.692) - .0125, np.abs(X) - .073), Y, .003)  # noqa: E731
    brow = S.both(S.grow(pot, .026), lambda X, Y, Z: np.maximum(np.maximum(np.abs(X) - .086, Y + .05), np.abs(Z - 1.7185 - .25 * (Y + .128)) - .0065), .004)
    vents = lambda X, Y, Z: np.maximum(np.maximum(np.abs(((Z - 1.572) / .017 + .5) % 1 - .5) * .017 - .0042, np.abs(Z - 1.589) - .030), np.abs(np.abs(X) - .027) - .0175)  # noqa: E731
    vents_ = lambda X, Y, Z: np.maximum(np.maximum(vents(X, Y, Z), Y), -(pot(X, Y, Z) + .006))  # noqa: E731
    slit_ = lambda X, Y, Z: np.maximum(slit(X, Y, Z), -(pot(X, Y, Z) + .020))  # noqa: E731
    lap = lambda X, Y, Z: np.maximum(np.abs(Z - 1.7635) - .0018, -(pot(X, Y, Z) + .004))  # noqa: E731
    keel = S.both(S.grow(pot, .009), lambda X, Y, Z: np.maximum(np.maximum(np.abs(X) - .013, 1.70 - Z), -.085 - Y), .003)
    full = S.less(S.less(S.join(S.less(pot, lap, .002), face, brow, keel, k=.003), slit_, .003), vents_, .002)
    mk = lambda X, Y, Z: np.maximum(np.abs(X) - .012, np.maximum(1.768 - Z, -.2 - Y))  # noqa: E731
    helm = S.mesh(full, (-.19, -.20, 1.49), (.19, .20, 1.87), .0027, plate_m, "helmet", zones=dict(mark=lambda X, Y, Z: np.full_like(X, 1.0)))
    hs = Skin(helm)
    # the glass far back in the slit: near black, with an ember's shine
    glass = S.surface("b_glass", (26, 14, 6), rough=.08, grime=0, hollows=0, coat=1.0)
    S.mesh(S.both(S.grow(pot, -.007), lambda X, Y, Z: np.maximum(np.maximum(np.abs(Z - 1.692) - .02, np.abs(X) - .081), Y), .001),
           (-.12, -.19, 1.66), (.12, .02, 1.73), .0026, glass, "slitglass", relax=5)
    S.mesh(S.both(S.grow(pot, -.010), lambda X, Y, Z: np.maximum(np.maximum(np.abs(Z - 1.589) - .04, np.abs(X) - .056), Y), .001),
           (-.09, -.19, 1.54), (.09, .02, 1.64), .003, rubber, "ventback")
    bolts([hs.hit((x, -.6, z), (0, 1, 0)) for x in (-.077, .077) for z in (1.575, 1.635, 1.742)] +
          [hs.hit((x, -.6, 1.556), (0, 1, 0)) for x in (-.024, .024)], r=.0052)
    bolts([hs.hit((.5 * math.sin(a), -.5 * math.cos(a), 1.742), (-math.sin(a), math.cos(a), 0)) for a in [R(v) for v in range(70, 291, 22)]], r=.0045)
    # the lamp, on its bracket at the temple
    L = V(-.128, -.088, 1.768)
    aim = V(.10, -1, -.16).normalized()
    before = set(bpy.data.objects)
    B.cyl((0, 0, -.020), .031, .058, iron_m, verts=40, bevel=.005)
    B.cyl((0, 0, -.058), .021, .02, iron_m, verts=32, bevel=.004)
    B.cyl((0, 0, .014), .035, .011, brass, verts=48, bevel=.003)
    B.ball((0, 0, .010), .028, B.glow("b_lamp", pal("glow", 30), 5.0), scale=(1, 1, .45))
    for a in (0, 90):                                               # a cage over the glass
        B.tube([(.0325 * math.cos(R(a)), .0325 * math.sin(R(a)), .018), (.0205 * math.cos(R(a)), .0205 * math.sin(R(a)), .036), (0, 0, .040),
                (-.0205 * math.cos(R(a)), -.0205 * math.sin(R(a)), .036), (-.0325 * math.cos(R(a)), -.0325 * math.sin(R(a)), .018)], .0024, steel)
    group(before, L, aim)
    seg(L + V(.004, .03, -.03), V(-.112, -.038, 1.70), .009, None, gun, 16)
    before = set(bpy.data.objects)
    B.cyl((0, 0, .004), .021, .014, gun, verts=8, bevel=.002)
    p, n = hs.hit((-.5, -.038, 1.70), (1, 0, 0))
    group(before, p, n)
    hose([L - aim * .066, L - aim * .09 + V(-.005, .02, -.02), V(-.144, .06, 1.70), V(-.126, .115, 1.56), V(-.10, .185, 1.47)], .0065, rubber)
    beam = B.lamp(L + aim * .06, 6.0, pal("glow", 30), radius=.03, kind="SPOT", rot=aim.to_track_quat("-Z", "Y").to_euler())
    beam.data.spot_size, beam.data.spot_blend = R(70), .8
    # a small socket at the other temple, and the ring the pot sits in
    p, n = hs.hit((.5, -.02, 1.665), (-1, 0, 0))
    before = set(bpy.data.objects)
    B.cyl((0, 0, .004), .030, .014, gun, verts=40, bevel=.003)
    B.cyl((0, 0, .012), .014, .010, brass, verts=24, bevel=.002)
    group(before, p, n)
    o = seg((0, .008, 1.500), (0, .008, 1.532), .145, .141, iron_m, 72, bevel=.005)
    ring((0, .008, 1.534), (0, 0, 1), .138, .0055, steel)
    for a in range(30, 360, 60):
        d = V(math.sin(R(a)), -math.cos(R(a)), 0)
        o = B.box((0, 0, 0), (.034, .026, .014), gun, .003)
        set_on(o, V(0, .008, 1.516) + d * .145, d)

    # ---- air: two fat hoses from under the chin round to the pack
    for s in (-1, 1):
        a, n = cs.hit((s * .078, -.5, 1.435), (0, 1, 0))
        n = (n + V(0, 0, -.25)).normalized()
        hose([a + n * .008, a + n * .055 + V(s * .015, 0, -.012), V(s * .195, -.215, 1.345), V(s * .240, -.17, 1.21), V(s * .262, -.02, 1.165), V(s * .245, .13, 1.19), V(s * .16, .22, 1.23)],
             .0170, rubber, ribs=.13, pitch=.0125, ends=brass)
    # a gauge and a valve on the chest
    p, n = cs.hit((.045, -.5, 1.315), (0, 1, 0))
    before = set(bpy.data.objects)
    B.cyl((0, 0, .006), .036, .018, brass, verts=48, bevel=.003)
    B.cyl((0, 0, .0145), .030, .003, B.glow("b_dial", pal("vellid", 14), .55), verts=48)
    B.box((.006, .006, .0165), (.0024, .026, .001), B.glow("b_needle", pal("stop", 5), 1.2), rot=(0, 0, R(-45)))
    for a in range(-120, 121, 40):
        B.box((.025 * math.sin(R(a)), .025 * math.cos(R(a)), .0162), (.0022, .006, .001), rubber, rot=(0, 0, R(-a)))
    group(before, p, n)
    p, n = cs.hit((-.052, -.5, 1.315), (0, 1, 0))
    before = set(bpy.data.objects)
    B.cyl((0, 0, .012), .010, .03, brass, verts=20)
    B.torus((0, 0, .026), .025, .0048, B.mat("b_red", pal("stop", 4), .5, wear=bare, wscale=30, wamount=.6))
    for a in (0, 60, 120):
        B.box((0, 0, .026), (.050, .005, .005), gun, .001, rot=(0, 0, R(a)))
    group(before, p, n)

    # ---- the pack: a steel frame with two bottles and a box between
    for s in (-1, 1):
        x = s * .088
        seg((x, .262, 1.10), (x, .262, 1.42), .058, None, plate_m if s > 0 else iron_m, 48, bevel=.004)
        B.ball((x, .262, 1.42), .058, plate_m if s > 0 else iron_m, scale=(1, 1, .7))
        B.ball((x, .262, 1.10), .058, plate_m if s > 0 else iron_m, scale=(1, 1, .5))
        seg((x, .262, 1.455), (x, .262, 1.485), .014, None, brass, 20, bevel=.002)
        B.torus((x, .262, 1.487), .017, .0045, steel)
        for z in (1.165, 1.345):
            ring((x, .262, z), (0, 0, 1), .059, .0055, gun)
    B.box((0, .200, 1.26), (.30, .05, .34), iron_m, .012)
    B.box((0, .300, 1.255), (.075, .050, .16), iron_m, .008)
    for k in range(5):
        B.box((0, .327, 1.21 + .022 * k), (.052, .004, .009), rubber, .001)
    B.box((0, .327, 1.322), (.03, .004, .008), B.glow("b_tail", pal("stop", 5), 3.0))

    # ---- the belt, its pouches and tools
    web = S.surface("b_web", pal("paint", 4), rough=.7, weave=.6, weave_scale=280, grime=.4, stain=pal("grey", 1))
    belt = [(.222 * math.sin(a), -.176 * math.cos(a) + .008, 1.020) for a in np.linspace(0, 2 * math.pi, 25)]
    strap(skin, belt, .050, .004, web, n=140, closed=True, above=.003)
    bs = lambda x, z=1.020: skin.hit((x, -.6, z), (0, 1, 0))  # noqa: E731
    p, n = bs(0)
    before = set(bpy.data.objects)
    B.box((0, 0, .012), (.074, .058, .010), steel, .004)
    B.box((0, 0, .018), (.044, .030, .008), gun, .003)
    group(before, p, n)
    pouch = S.surface("b_pouch", pal("paint", 5), rough=.8, weave=.7, weave_scale=300, grime=.4, fade=pal("paint", 9), fade_amount=.4, hollows=.6)
    for x, w, h in ((.105, .080, .095), (-.100, .062, .080)):
        p, n = bs(x, 1.0)
        before = set(bpy.data.objects)
        o = B.box((0, -.012, .024), (w, h, .046), pouch, .010)
        B.box((0, h * .32 - .012, .034), (w + .006, h * .42, .034), pouch, .008)
        B.cyl((0, h * .20 - .012, .053), .007, .004, brass, verts=20)
        group(before, p, n)
    # a big spanner at the left hip, a coil of line at the right
    p, n = skin.hit((.178, -.6, .965), (0, 1, 0))
    n = (n + V(.1, -.4, .1)).normalized()
    before = set(bpy.data.objects)
    B.box((0, -.115, .022), (.020, .22, .010), steel, .003)
    for y, r in ((.005, .026), (-.235, .021)):
        B.cyl((0, y, .022), r, .013, steel, verts=6, bevel=.002)
        B.box((0, y + (.016 if y > 0 else -.013), .022), (r * .85, r * 1.1, .02), rubber, .001)
    B.torus((0, -.012, .022), .020, .005, web, rot=(R(90), 0, 0))
    group(before, p, n)
    p, n = skin.hit((-.125, .7, .93), (0, -1, 0))
    before = set(bpy.data.objects)
    line_m = S.surface("b_line", pal("vellid", 11), rough=.9, weave=1.0, weave_scale=200, grime=.4)
    for k in range(4):
        o = B.torus((.002 * k, -.006 * (k % 2), .014 + .009 * k), .060 - .002 * (k % 2), .0062, line_m)
        o.scale = (.82, 1.15, 1)
    B.box((0, .064, .028), (.022, .030, .052), web, .004)
    group(before, p, n)

    # ---- knees, gloves, boots
    knee_m = plate_m
    for s in (-1, 1):
        k, h, a = J["knee", s], J["hip", s], J["ankle", s]
        u = (h - a).normalized()
        f = S.both(S.shell(S.ball((k.x, k.y - .012, k.z), (.106, .118, .098)), .013), lambda X, Y, Z, k=k: Y - k.y + .052, .008)
        S.mesh(f, k - V(.12, .13, .12), k + V(.12, .05, .12), .0032, knee_m, "kneecap", zones=dict(mark=lambda X, Y, Z: np.full_like(X, 1.0)))
        ks = Skin(bpy.data.objects[-1] if False else [o for o in bpy.data.objects if o.name.startswith("kneecap")][-1])
        bolts([x for x in (ks.hit(k + V(dx, -.4, 0), (0, 1, 0)) for dx in (-.055, .055)) if x])
        for dz in (.030, -.030):
            c = k + u * dz + V(0, .006, 0)
            ring(c, u, .092, .0060, rubber)
        glove = S.surface("b_glove%d" % s, (58, 54, 52), [("back", paint, dict(line=1.0))], rough=.78, weave=.3, weave_scale=300,
                          fade=(92, 84, 74), fade_amount=.5, grime=.45, hollows=.7, bump=.4, bump_scale=60)
        w = J["wrist", s]
        c = w + (w - J["elbow", s]).normalized() * .07
        hand(J, s, glove, 1.42, vox=.0032, curl=.62, zones=dict(back=S.ball(tuple(c + V(s * .05, 0, 0)), (.04, .046, .05))))
        t = J["toe", s]
        boot_m = S.surface("b_boot%d" % s, pal("grey", 3), rough=.6, weave=.3, grime=.4, edge=pal("steel", 8), edge_at=(.56, .62), dust=(120, 112, 104),
                           dust_z=.16, stain=pal("paint", 4), stain_amount=.35, hollows=.6)
        sole = S.surface("b_sole%d" % s, pal("steel", 4), rough=.55, metal=.5, grime=.4, edge=bare, edge_at=(.54, .6), dust=(120, 112, 104), dust_z=.06)
        o, _, at = boot(J, s, boot_m, sole, vox=.0036, wide=1.38, high=.31, shaft=.106, toe=1.12, sole=.040, welt=.010,
                        fold=S.folds([(a, k, 1.0, .1, .06), (a, t, .8, 0, .05)], base=.2, size=.006, seed=s, pitch=20))
        d = at["d"]
        # a steel cap over the toes, three buckled straps
        top, _ = boot_field(J, s, 1.38, .31, .092, 1.12)
        cap = S.both(S.shell(S.grow(top, .008), .014),
                     lambda X, Y, Z, t=t, d=d: np.maximum(-((X - t.x) * d.x + (Y - t.y) * d.y) - .018, .034 - Z), .005)
        S.mesh(cap, (t.x - .12, t.y - .12, 0), (t.x + .12, t.y + .10, .13), .003, iron_m, "toecap")
        up, u = at["up"], at["axis"]
        ring(up - u * .004, u, .1045, .0085, rubber)
        for i, hh in enumerate((.050, .110)):
            p = up - u * hh
            r = .107 - .19 * hh
            ring(p, u, r, .0085, rubber)
            dd = (d * .5 + V(s, 0, 0)).normalized()
            dd = (dd - u * dd.dot(u)).normalized()
            set_on(B.box((0, 0, 0), (.034, .028, .012), steel, .003), p + dd * (r + .008), dd, u)
