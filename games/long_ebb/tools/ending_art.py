"""The ending's pictures: the Patient Hand as each of the three outcomes leaves her, built in Blender,
all in code. rooms.py runs these (through views.py) under six names:

    blender --background --factory-startup --python tools/rooms.py -- ending_fair,ending_fair_sail tools/build --quick 2

`ending_<outcome>` is the outcome's scene, the ark before the Shoal's sky; `ending_<outcome>_sail` is
the ark alone and clear around, from which pictures.py makes what rises at the end. The three are
`fair` (her four sails spread out of the great ring and full of her sun's light, the tug beside her),
`cast` (the same sails seen from astern, going away under a cold sky, nobody by) and `winter` (the
ark lying still under the Ebb in a cold light, her sails stowed in the ring, one window lit, the tug
beside her with her drive out). She is the ship of ark_mk2.py, the one the game's model and the other
pictures show.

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
# She leaves with all three loans, so both outcomes she leaves in show what each put on her.
ALL_LOANS = ("chart", "weld", "line")


def drive(col, strength, beacon):
    """What is left of her drive, lit: three of her four bells alight at their mouths (one is cold) and the light
    they throw astern."""
    import ark_mk2 as A2
    rx = (0, R(90), 0)
    fire = B.glow("arkdrive", BEACON if beacon else col, 9.0 * strength)
    off, mouth = A2.DRIVE["off"], A2.DRIVE["mouth"]
    for k in range(4):
        a = k * math.pi / 2
        if k != 1:  # (one of the four is cold)
            B.cyl((-A2.HALF - 0.01, off * math.cos(a), off * math.sin(a)), mouth * 0.82, 0.04, fire, rot=rx, verts=16)
    if beacon:
        return
    s = B.lin(col)
    S.soft_tube([(-7.1, 0, 0), (-9.6, 0, 0), (-14.1, 0, 0)], [1.0, 0.75, 0.2],
                [(0.0, (s[0], s[1], s[2], 0.55 * strength)), (0.4, (s[0], s[1], s[2], 0.2 * strength)),
                 (1.0, (s[0], s[1], s[2], 0.0))], 2.2, 1.4, count=40, name="arkwake")


def ark(at, size, rot, sail, lit, loans=(), drive_light=None, beacon=False, seed=41):
    """The Patient Hand (the ship of ark_mk2.py, as systems.py builds her), moved, turned and sized together.
    `sail` is None with her four sails stowed in the ring, or how much the four, spread out of it, shine;
    `lit` is how likely a window is to be lit (None: a single one is, and every other lamp of hers is out);
    `loans` are those home with her (ark_mk2.py's LOANS: without the weld the wound gapes); `drive_light` is (colour,
    strength) of a lit drive."""
    import ark_mk2 as A2
    rnd = random.Random(seed)

    def change(parts):
        # (a window is two triangles, one after the other)
        panes = [n for n in range(len(parts.mats) - 1) if parts.mats[n] in (A2.PANE, A2.WINDOW)][::2]
        if lit is None:
            # one window, on the upper deck of her right flank abaft the airlock, on the side the eye sees
            want = A2.P(-1.3, -0.95, 0.21)
            near = min(panes, key=lambda n: sum((v - w) ** 2 for v, w in zip(parts.tris[n].mean(axis=0), want)))
            parts.mats[:] = [A2.COLLAR if kind[0] == "lamp" else kind for kind in parts.mats]
            for n in panes:
                parts.mats[n] = parts.mats[n + 1] = A2.WINDOW if n == near else A2.PANE
        else:
            for n in panes:
                parts.mats[n] = parts.mats[n + 1] = A2.WINDOW if rnd.random() < lit else A2.PANE

    made = S.ark((0, 0, 0), 1.0, sails=sail is not None, loans=loans, change=change,
                 lamp=(BEACON if beacon else None, 8.0), shine=sail or 0.0)
    if drive_light:
        before = set(bpy.data.objects)
        drive(drive_light[0], drive_light[1], beacon)
        for o in bpy.data.objects:
            if o not in before and o.parent is None:
                o.parent = made
    made.location, made.rotation_euler, made.scale = at, rot, (size, size, size)
    return made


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
    """Fair wind: her four sails spread before her gold sun, the Shoal's dust lit behind her, the tug
    off her bow."""
    sun_dir = (0.2, 1.0, 0.05)
    if alone:
        dark_sky()
    else:
        S.sky(sun_dir, ("glow", (3, 9, 15, 22, 29)), S.c("dust", 1), S.c("dust", 5), S.c("dust", 8), 3.0, scale=1.3, glow=1.0,
              wide=60.0, stars=0.6)
        S.sun_disc(sun_dir, pal("glow", 29), 0.012, 7.0)
    ark(stand(1480, 505), 0.82, (R(-5), R(3), R(-132)), sail=1.0, lit=0.7, loans=ALL_LOANS,
        drive_light=(pal("glow", 28), 1.0), beacon=alone)
    if not alone:
        tug = S.tug(stand(1225, 680, -8.0), 0.6, rot=(0, R(4), R(-140)), beam=2.5)
        S.no_shadow(tug)
    S.light_from((-0.55, -0.75, 0.4), 4.6, pal("glow", 27), 0.02)
    S.light_from((0.5, 0.6, 0.3), 2.0, pal("glow", 22), 0.05)
    S.light_from((0.6, -0.5, -0.5), 0.5, pal("dust", 10), 0.3)
    return shot(alone)


def cast(alone=False):
    """Cast off: the same sails from astern, going away under a cold sky with the Ebb across it, her
    drive the only warm thing, nobody by. (Her bow is up and to the right of the sail there, so that the wake
    line ahead of it is seen.)"""
    sun_dir = (-0.9, 1.0, 0.5)
    if alone:
        dark_sky()
    else:
        S.sky(sun_dir, ("warden", (1, 4, 7, 10, 13)), S.c("steel", 0), S.c("steel", 3), S.c("warden", 5), 7.0, scale=1.6,
              glow=0.6, wide=30.0, stars=0.8, strength=0.7, ebb=((0.9, 1.0, 0.5), 0.86, 0.08))
    ark(stand(1540, 505, 15.5), 0.98, (R(4), R(-13), R(46)), sail=0.2, lit=0.22, loans=ALL_LOANS,
        drive_light=(pal("ice", 13), 0.7), beacon=alone, seed=43)
    S.light_from((-0.7, 0.35, 0.5), 2.6, pal("ice", 12), 0.02)
    S.light_from((0.5, -0.8, 0.2), 0.9, pal("warden", 10), 0.3)
    return shot(alone)


def winter(alone=False):
    """Wintering: the Ebb come over the Shoal, the ark lying still in its cold light with her sails
    furled in the ring, the wound open and one window lit, and the tug beside her with her drive out."""
    sun_dir = (0.2, 1.0, 0.13)
    if alone:
        dark_sky()
    else:
        # the last of the Shoal's dust and stars behind her, pale and cold, and the Ebb's front across it
        S.sky(sun_dir, ("ice", (0, 1, 3, 6, 11)), S.c("steel", 1), S.c("steel", 3), S.c("warden", 4), 5.0, scale=1.5,
              glow=0.4, wide=300.0, stars=5.0, strength=1.1, ebb=((-0.6, 1.0, -0.35), 0.665, 0.06),
              murk=(S.c("steel", 0), S.c("steel", 2), S.c("steel", 4)))
    ark(stand(1530, 600, 14.0), 0.87, (R(6), R(-4), R(22)), sail=None, lit=None, beacon=alone)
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
