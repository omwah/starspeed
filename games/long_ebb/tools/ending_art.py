"""The ending's pictures: the Patient Hand as each of the three outcomes leaves her, built in Blender,
all in code. rooms.py runs these (through views.py) under six names:

    blender --background --factory-startup --python tools/rooms.py -- ending_fair,ending_fair_sail tools/build --quick 2

`ending_<outcome>` is the outcome's scene, the ark before the Shoal's sky; `ending_<outcome>_sail` is
the ark alone and clear around, from which pictures.py makes what rises at the end. The three are
`fair` (the sail unfurled and full of her sun's light, the tug beside her), `cast` (the same sail
seen from astern, going away under a cold sky, nobody by) and `winter` (the ark lying still under
the Ebb in a cold light, the sail furled, one window lit, the tug beside her with her drive out).

Every frame is 1920 x 1080 and composed the same way: the ark stands in the right-hand third
(`places.ENDING["sail"]` is the part of the frame she is kept inside), and the left is left to the
dark, where the layout sets the words. The camera sits at (0, -64, 0) and looks along +y with a
long lens, so that a unit at the ark is 50 pixels.
"""
import math
import random

import bpy

import blend as B
from blend import pal
import systems as S

R = math.radians
FRAME = (1920, 1080)
# The colour a light that must stay lit is rendered in when the ark is rendered alone: nothing else
# in the scene is of it, and pictures.py finds the lights by it.
BEACON = (255, 0, 255)


def hull(lit, mended, beacon, rnd):
    """The ark's hull about the origin, along x, bow at +x: drums, bands, the great ring and the
    drive. `lit` is how likely a window is to be lit (None: a single one is); `mended`, whether the
    wound amidships is plated over and welded (else it gapes, dark)."""
    hullm = B.mat("arkhull", pal("steel", 9), 0.5, 0.6, bump=0.25, bscale=18, grain=0.4, wear=pal("steel", 5), wscale=3,
                  wamount=0.55)
    plate = B.mat("arkplate", pal("steel", 11), 0.5, 0.6, bump=0.3, bscale=22, grain=0.3)
    band = B.mat("arkband", pal("paint", 7), 0.6, wear=pal("steel", 5), wscale=5, wamount=0.5, grain=0.3)
    dark = B.mat("arkdark", pal("grey", 2), 0.8)
    lamp = B.glow("arklit", BEACON if beacon else pal("glow", 26), 8.0)
    rx = (0, R(90), 0)
    main = B.cyl((0, 0, 0), 1.0, 9.0, hullm, rot=rx, verts=64)
    if mended:
        # new plate over the wound, and the weld that holds her spine
        B.cyl((-2.2, 0, 0), 1.03, 2.6, plate, rot=rx, verts=64)
        for x in (-3.5, -0.9):
            B.torus((x, 0, 0), 1.035, 0.035, B.glow("arkweld", pal("orrow", 11), 1.6), rot=rx)
    else:
        for loc, sz, rot_ in (((-2.2, -0.8, 0.45), (1.7, 1.3, 1.25), (0.45, 0.25, 0.3)),
                              ((-1.2, -0.95, 0.1), (1.0, 0.9, 0.6), (-0.3, 0.1, -0.4))):
            B.cut(main, loc, sz, rot=rot_)
        B.cyl((-2.1, 0, 0), 0.8, 3.2, dark, rot=rx, verts=32)
    # bow and stern
    B.cyl((5.3, 0, 0), 1.0, 1.6, hullm, rot=rx, verts=64, r2=0.45)
    B.ball((6.1, 0, 0), 0.45, hullm)
    B.cyl((6.9, 0, 0), 0.03, 1.4, band, rot=rx, verts=8)
    B.cyl((-5.2, 0, 0), 1.25, 1.4, band, rot=rx, verts=64)
    B.cyl((-6.3, 0, 0), 0.8, 1.0, dark, rot=rx, verts=32, r2=1.1)
    for x in (-3.9, 0.1, 2.3, 3.6, 4.4):
        B.cyl((x, 0, 0), 1.08, 0.3, band, rot=rx, verts=64)
    for i in range(34):
        B.torus((-4.3 + i * 0.26, 0, 0), 1.0, 0.008, dark, rot=rx)
    # windows: three rows down each side
    spots = []
    for side in (-1, 1):
        for a in (0.18, -0.2, 0.62):
            for i in range(40):
                spots.append((-4.2 + i * 0.22, side, a))
    if lit is None:
        chosen = [(1.74, -1, 0.18)]  # one, forward of the ring, on the side the eye sees
    else:
        chosen = [s for s in spots if rnd.random() < lit and not (mended and abs(s[0] + 2.2) < 1.35)]
    for x, side, a in chosen:
        B.box((x, side * 1.0 * math.cos(a), 1.0 * math.sin(a)), (0.09, 0.05, 0.05) if lit is not None else (0.13, 0.06, 0.09),
              lamp, rot=(-side * a, 0, 0))
    # the ring: four spokes, and lamps round its rim
    B.torus((1.2, 0, 0), 2.4, 0.22, hullm, rot=rx)
    for k in range(4):
        a = k * math.pi / 2 + 0.4
        B.cyl((1.2, 1.2 * math.cos(a) * 1.4, 1.2 * math.sin(a) * 1.4), 0.07, 1.4, band, rot=(a - math.pi / 2, 0, 0))
    if lit is not None:
        for k in range(48):
            a = 2 * math.pi * k / 48
            if rnd.random() < lit:
                for face in (-1, 1):
                    B.box((1.2 + face * 0.225, 2.4 * math.cos(a), 2.4 * math.sin(a)), (0.03, 0.07, 0.07), lamp, rot=(a, 0, 0))


def drive(col, strength, beacon):
    """What is left of her drive, lit: four bells at the stern and the light they throw astern."""
    rx = (0, R(90), 0)
    dark = B.mat("arkbell", pal("grey", 3), 0.7)
    fire = B.glow("arkdrive", BEACON if beacon else col, 9.0 * strength)
    for k in range(4):
        a = k * math.pi / 2 + 0.6
        y, z = 1.0 * math.cos(a) * 0.62, 1.0 * math.sin(a) * 0.62
        B.cyl((-6.9, y, z), 0.3, 0.5, dark, rot=rx, verts=20, r2=0.42)
        if k != 1:  # (one of the four is cold)
            B.cyl((-6.86, y, z), 0.26, 0.05, fire, rot=rx, verts=20)
    if beacon:
        return
    s = B.lin(col)
    S.soft_tube([(-7.0, 0, 0), (-9.5, 0, 0), (-14.0, 0, 0)], [0.9, 0.7, 0.2],
                [(0.0, (s[0], s[1], s[2], 0.55 * strength)), (0.4, (s[0], s[1], s[2], 0.2 * strength)),
                 (1.0, (s[0], s[1], s[2], 0.0))], 2.2, 1.4, count=40, name="arkwake")


def furled():
    """The mast with the sail rolled on it under its lashings, the yards folded down."""
    band = B.mat("mast", pal("paint", 7), 0.6, wear=pal("steel", 5), wscale=5, wamount=0.5, grain=0.3)
    dark = B.mat("lashing", pal("grey", 2), 0.8)
    foil = B.mat("arkfoil", pal("glow", 14), 0.4, 0.8, bump=0.5, bscale=40, grain=0.2)
    B.cyl((3.0, 0, 2.7), 0.07, 5.4, band)
    B.cyl((3.0, 0, 2.9), 0.26, 4.0, foil, verts=9, r2=0.2, smooth=False)
    B.cyl((3.0, 0, 2.9), 0.215, 4.0, foil, verts=7, r2=0.27, rot=(0, 0, 0.4), smooth=False)
    for k in range(7):
        B.torus((3.0, 0, 1.1 + k * 0.6), 0.265 - k * 0.006, 0.028, dark)
    for side in (-1, 1):
        B.cyl((3.0, side * 0.42, 3.0), 0.035, 4.2, band, rot=(-side * R(5), 0, 0), verts=10)


def unfurled(shine, radius=8.4, spread=R(112), gores=11, hub=2.9):
    """The sail spread: a fan of foil gores on ribs, standing across the hull on its mast, its face
    to the bow. `shine` is how much of its own light the foil gives back (the sun is in it)."""
    foil = B.mat("foil", pal("glow", 25), 0.35, 0.85, bump=0.5, bscale=9, grain=0.3, emit=shine, ecol=pal("glow", 19))
    foil2 = B.mat("foil2", pal("glow", 21), 0.4, 0.85, bump=0.5, bscale=9, grain=0.3, emit=shine, ecol=pal("glow", 15))
    rib = B.mat("rib", pal("steel", 8), 0.4, 0.8)
    band = B.mat("mast", pal("paint", 7), 0.6)
    x = 3.0

    def at(r, a, out=0.0):
        return (x + out, r * math.cos(a), hub + r * math.sin(a))

    for i in range(gores):
        a0 = math.pi / 2 - spread / 2 + spread * i / gores
        a1 = a0 + spread / gores
        am = (a0 + a1) / 2
        # (each gore bellies towards the bow between its ribs)
        pts = [at(0.5, a0), at(radius, a0), at(radius + 0.3, am, 0.55), at(radius, a1), at(0.5, a1), at(0.5, am, 0.2)]
        B.poly(pts, [(0, 1, 2, 5), (5, 2, 3, 4)], foil if i % 2 else foil2, solid=0.02)
    for i in range(gores + 1):
        a = math.pi / 2 - spread / 2 + spread * i / gores
        mid = at(radius / 2 + 0.2, a, -0.05)
        B.cyl(mid, 0.06, radius + 0.4, rib, rot=(a - math.pi / 2, 0, 0), verts=12)
        B.ball(at(radius + 0.5, a, -0.05), 0.14, band)
    for rr in (0.36 * radius, 0.66 * radius, 0.94 * radius):
        B.tube([at(rr, math.pi / 2 - spread / 2 + spread * i / 40, -0.08) for i in range(41)], 0.035, rib)
    B.cyl((x - 0.1, 0, hub), 0.75, 0.5, band, rot=(0, R(90), 0), verts=32)
    B.cyl((x, 0, hub / 2), 0.2, hub, rib)
    # stays from the ribs' ends down to the hull
    for side in (-1, 1):
        a = math.pi / 2 + side * spread / 2
        top = at(radius * 0.66, a, -0.08)
        foot = (x - 2.2, side * 0.9, 0.5)
        B.tube([top, tuple((p + q) / 2 for p, q in zip(top, foot)), foot], 0.02, rib)


def ark(at, size, rot, sail, lit, mended, drive_light=None, beacon=False, seed=41):
    """The Patient Hand, moved, turned and sized together. `sail` is None furled, or how much the
    spread sail shines; `drive_light` is (colour, strength) of a lit drive."""
    rnd = random.Random(seed)
    before = set(bpy.data.objects)
    hull(lit, mended, beacon, rnd)
    if sail is None:
        furled()
    else:
        unfurled(sail)
    if drive_light:
        drive(drive_light[0], drive_light[1], beacon)
    return S.gather(before, at, rot, size, "ark")


def stand(px, py, depth=0.0):
    """Where in the world a thing stands to be seen at pixel (px, py) of the frame, `depth` units
    beyond the plane the ark is measured in."""
    k = (64.0 + depth) / (60.0 / 36.0 * FRAME[0])
    return ((px - FRAME[0] / 2) * k, depth, (FRAME[1] / 2 - py) * k)


def shot(alone, samples=72):
    """The camera, and what rooms.py is to render: the scene, or the ark alone with nothing behind."""
    scene = bpy.context.scene
    scene.cycles.transparent_max_bounces = 32
    scene.cycles.max_bounces = 5
    B.camera((0, -64, 0), look=(0, 10, 0), lens=60.0)
    return dict(width=FRAME[0], height=FRAME[1], samples=samples, clear=alone)


def dark_sky():
    B.world((0, 0, 0), 0.0)


def fair(alone=False):
    """Fair wind: the sail spread before her gold sun, the Shoal's dust lit behind her, the tug at
    her bow."""
    sun_dir = (0.2, 1.0, 0.05)
    if alone:
        dark_sky()
    else:
        S.sky(sun_dir, ("glow", (3, 9, 15, 22, 29)), S.c("dust", 1), S.c("dust", 5), S.c("dust", 8), 3.0, scale=1.3, glow=1.0,
              wide=60.0, stars=0.6)
        S.sun_disc(sun_dir, pal("glow", 29), 0.012, 7.0)
    ark(stand(1560, 740), 1.08, (R(-5), R(3), R(-140)), sail=0.25, lit=0.7, mended=True,
        drive_light=(pal("glow", 28), 1.0), beacon=alone)
    if not alone:
        tug = S.tug(stand(1285, 850, -8.0), 0.6, rot=(0, R(4), R(-140)), beam=2.5)
        S.no_shadow(tug)
    S.light_from((-0.55, -0.75, 0.4), 4.6, pal("glow", 27), 0.02)
    S.light_from((0.5, 0.6, 0.3), 2.0, pal("glow", 22), 0.05)
    S.light_from((0.6, -0.5, -0.5), 0.5, pal("dust", 10), 0.3)
    return shot(alone)


def cast(alone=False):
    """Cast off: the same sail from astern, going away under a cold sky with the Ebb across it, her
    drive the only warm thing, nobody by."""
    sun_dir = (-0.9, 1.0, 0.5)
    if alone:
        dark_sky()
    else:
        S.sky(sun_dir, ("warden", (1, 4, 7, 10, 13)), S.c("steel", 0), S.c("steel", 3), S.c("warden", 5), 7.0, scale=1.6,
              glow=0.6, wide=30.0, stars=0.8, strength=0.7, ebb=((0.9, 1.0, 0.5), 0.86, 0.08))
    ark(stand(1540, 640, 26.0), 1.0, (R(4), R(-3), R(58)), sail=0.0, lit=0.22, mended=True,
        drive_light=(pal("ice", 13), 0.7), beacon=alone, seed=43)
    S.light_from((-0.7, 0.35, 0.5), 2.6, pal("ice", 12), 0.02)
    S.light_from((0.5, -0.8, 0.2), 0.9, pal("warden", 10), 0.3)
    return shot(alone)


def winter(alone=False):
    """Wintering: the Ebb come over the Shoal, the ark lying still in its cold light with her sail
    furled, the wound open and one window lit, and the tug beside her with her drive out."""
    sun_dir = (0.2, 1.0, 0.13)
    if alone:
        dark_sky()
    else:
        # the last of the Shoal's dust and stars behind her, pale and cold, and the Ebb's front across it
        S.sky(sun_dir, ("ice", (0, 1, 3, 6, 11)), S.c("steel", 1), S.c("steel", 3), S.c("warden", 4), 5.0, scale=1.5,
              glow=0.4, wide=300.0, stars=5.0, strength=1.1, ebb=((-0.6, 1.0, -0.35), 0.665, 0.06),
              murk=(S.c("steel", 0), S.c("steel", 2), S.c("steel", 4)))
    ark(stand(1530, 600, 14.0), 1.0, (R(6), R(-4), R(22)), sail=None, lit=None, mended=False, beacon=alone)
    if not alone:
        tug = S.tug(stand(1290, 800, 8.0), 0.9, rot=(0, R(-26), R(43)), beam=2.5, burning=False)
        S.no_shadow(tug)
    S.light_from((-0.55, -0.7, 0.5), 5.0, pal("ice", 13), 0.03)  # the key: cold, from over the eye's left shoulder
    S.light_from((0.35, 0.6, 0.75), 8.0, pal("ice", 15), 0.02)  # the rim: from behind her, along her back
    S.light_from((0.3, -0.5, -0.8), 0.5, pal("warden", 10), 0.3)  # what comes back from the Ebb under her
    return shot(alone)


SCENES = {}
for _name, _fn in (("fair", fair), ("cast", cast), ("winter", winter)):
    SCENES["ending_" + _name] = _fn
    SCENES["ending_" + _name + "_sail"] = (lambda fn=_fn: fn(True))
