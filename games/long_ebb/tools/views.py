"""The rooms seen in perspective: the title, the ending's scenes (built in ending_art.py), the four terrains of the
conversations and the four speakers. Three halls and their speakers are built in files of their
own (vellid.py, orrow.py, sesh.py); the bridge is built here and its Warden in warden.py. Each of
those files says how many frames its speaker has. rooms.py runs these; see its usage.
A terrain is 1920 x 680; a speaker's frame is the 640 x 640 part of it that places.TALK names,
rendered alone with the terrain's own light."""
import math

import bpy

import blend as B
from blend import pal
import ending_art
import orrow
import places
import sesh
import vellid
import warden as warden_figure

R = math.radians
TERRAIN = (1920, 680)
_fx, _fy, _fw, _fh = places.TALK["figure"]
FIGURE = (_fx * 2, _fy * 2, _fw * 2, _fh * 2)


def stage(lens=28.0, z=1.6, back=9.2):
    return B.camera((0, -back, z), look=(0, 0, z), lens=lens)


def split(build_terrain, build_figure, frame, samples=64):
    """Builds a terrain and its speaker; frame None renders the terrain alone (with its shimmer
    picture), a number renders that frame of the speaker alone."""
    build_terrain()
    terrain = set(bpy.data.objects)
    build_figure(frame or 0)
    figure = [o for o in bpy.data.objects if o not in terrain]
    if frame is None:
        for o in figure:
            o.hide_render = True
        return dict(width=TERRAIN[0], height=TERRAIN[1], samples=samples, shimmer=True)
    for o in terrain:
        if o.type in ("MESH", "CURVE"):
            o.visible_camera = False
    return dict(width=TERRAIN[0], height=TERRAIN[1], samples=samples, clear=True, border=FIGURE)


# ---------------------------------------------------------------------------------------------
# The ark's bridge, and the Warden: a human shape at a console


def station(x, y, side, k, wall, trim, dark):
    """A watch station of the bridge, seen from the seat's side: a desk whose board slopes to the
    seat, a glass along its top that still runs, keys that mostly do not, and nobody in the seat."""
    board = B.mat("station_board", pal("grey", 2), 0.45, 0.3, bump=0.1, bscale=50, grain=0.2)
    seat = B.mat("station_seat", pal("warden", 3), 0.85, bump=0.4, bscale=40, wear=pal("warden", 5), wscale=4.0,
                 wamount=0.62, grain=0.3)
    B.box((x, y, 0.45), (2.2, 1.0, 0.9), wall, 0.08)
    B.box((x, y - 0.52, 0.42), (1.8, 0.04, 0.5), dark, 0.02)
    B.box((x, y, 0.07), (2.36, 1.14, 0.14), dark, 0.03)
    tilt = (R(28), 0, 0)
    B.box((x, y - 0.25, 1.0), (2.3, 1.0, 0.1), wall, 0.03, rot=tilt)
    B.box((x, y - 0.27, 1.045), (2.1, 0.84, 0.03), board, 0.01, rot=tilt)
    o = B.box((x, y + 0.02, 1.2), (1.9, 0.2, 0.04), B.glow("desk", pal("shimmer_cool", 3), 1.5), rot=tilt)
    B.shimmer(o, "cool", 0, 1.6)
    c, s_ = math.cos(R(28)), math.sin(R(28))
    for row in range(2):
        for i in range(10):
            d = 0.34 + row * 0.2                         # how far down the board from the glass
            live = (i * 3 + row * 5 + k * 2 + (side > 0)) % 7 == 0
            col = pal("go", 4) if (i + row) % 3 == 0 else pal("signal", 10)
            B.box((x - 0.81 + i * 0.18, y + 0.02 - d * c, 1.21 - d * s_), (0.12, 0.12, 0.04),
                  B.glow("skey", col, 3.0 if live else 0.12), 0.01, rot=tilt)
    for sx in (-1, 1):
        B.cyl((x + sx * 1.02, y - 0.5, 0.45), 0.03, 0.04, trim, rot=(R(90), 0, 0), verts=10)
    B.lamp((x, y - 0.8, 1.6), 30, pal("warden", 13), radius=0.3)
    # the seat, turned a little away as it was left
    back = y - 1.75
    turn = side * R(14 + 9 * k)
    B.cyl((x, back, 0.3), 0.07, 0.6, trim, verts=16)
    B.cyl((x, back, 0.04), 0.36, 0.06, dark, verts=24, bevel=0.02)
    B.box((x, back, 0.66), (0.86, 0.8, 0.16), seat, 0.07, rot=(0, 0, turn))
    bx, by = x + 0.36 * math.sin(turn), back - 0.36 * math.cos(turn)
    B.box((bx, by, 1.22), (0.8, 0.14, 1.1), seat, 0.07, rot=(R(-7), 0, turn))
    B.box((bx, by - 0.01, 1.9), (0.5, 0.16, 0.3), seat, 0.07, rot=(R(-7), 0, turn))
    for sx in (-1, 1):
        ax = x + sx * 0.44 * math.cos(turn)
        ay = back + sx * 0.44 * math.sin(turn)
        B.box((ax, ay, 0.9), (0.09, 0.62, 0.07), trim, 0.03, rot=(0, 0, turn))
        B.cyl((ax, ay, 0.78), 0.025, 0.2, dark, verts=8)


def bridge_terrain():
    wall = B.mat("wall", pal("warden", 5), 0.6, 0.4, bump=0.2, bscale=20, grain=0.35)
    trim = B.mat("trim", pal("steel", 9), 0.4, 0.8, grain=0.2)
    dark = B.mat("dark", pal("warden", 2), 0.7)
    floor = B.mat("floor", pal("steel", 3), 0.5, 0.6, bump=0.3, bscale=40, grain=0.3)
    B.box((0, 6, -0.05), (30, 40, 0.1), floor)
    for i in range(-8, 9):
        B.box((i * 1.2, 6, 0.003), (0.04, 40, 0.01), dark)
    for k in range(9):                                   # the deck's plates: seams across, a stud at each crossing
        y = -5.0 + k * 2.0
        B.box((0, y, 0.003), (30, 0.04, 0.01), dark)
        for i in range(-8, 9):
            B.cyl((i * 1.2 + 0.14, y + 0.14, 0.012), 0.035, 0.02, trim, verts=10)
    B.box((0, 6, 7.2), (30, 40, 0.3), wall)
    # the great window: mullions before the dust
    # (the middle pane is the widest, so that no mullion stands behind the Warden's head)
    for i in range(4):
        for side in (-1, 1):
            B.box((side * (2.4 + i * 3.0), 12, 3.8), (0.35, 0.5, 7.0), trim, 0.05)
    B.box((0, 12, 1.0), (30, 0.6, 0.5), trim, 0.05)
    B.box((0, 12, 0.4), (30, 0.5, 0.9), wall)
    B.box((0, 12, 6.6), (30, 0.6, 1.2), wall, 0.05)
    for side in (-1, 1):
        B.box((side * 12, 4, 3.5), (0.4, 20, 7.5), wall)
        for k in range(3):
            y = 2.0 + k * 3.0
            x = side * (4.2 + k * 1.3)
            station(x, y, side, k, wall, trim, dark)
        o = B.ball((side * 7.5, 11.4, 6.0), 0.22, B.glow("warn", pal("shimmer_warm", 1), 6.0))
        B.shimmer(o, "warm", 2, 2.2)
        B.lamp((side * 7.5, 11.0, 5.8), 150, pal("glow", 16), radius=0.3)
    B.cyl((0, 0, 0.05), 1.9, 0.1, trim, verts=48)
    B.torus((0, 0, 0.1), 1.78, 0.03, dark)
    # the cables that feed the Warden come down from the ark's spine behind its back
    cable = B.mat("cable", pal("grey", 2), 0.8, bump=0.3, bscale=60)
    B.cyl((0, 1.0, 6.95), 0.55, 0.3, trim, verts=32, bevel=0.04)
    B.cyl((0, 1.0, 6.7), 0.36, 0.3, wall, verts=32, bevel=0.04)
    for sx, r in ((-0.17, 0.05), (0.0, 0.075), (0.16, 0.045)):
        B.tube([(sx * 0.6, 1.0, 6.9), (sx * 1.5, 1.0, 5.9), (sx * 0.7, 1.0, 5.0), (sx * 1.5, 1.0, 3.8),
                (sx * 0.8, 0.97, 2.8), (sx, 0.95, 1.6)], r, cable)
    for z in (5.6, 4.3):
        B.cyl((0, 1.0, z), 0.26, 0.09, trim, verts=24, bevel=0.02)
    # outside: Harbour's sun low in the dust
    B.ball((-24, 80, 9), 5.0, B.glow("harbour", pal("glow", 27), 1.6))
    B.ball((-24, 82, 9), 5.9, B.glow("harbour_haze", pal("glow", 20), 0.75))
    B.ball((-24, 84, 9), 7.4, B.glow("harbour_dust", pal("dust", 9), 0.55))
    B.world(pal("dust", 2), 1.0, dust=pal("dust", 6), dust2=pal("dust", 10), scale=1.3, stars=3.0, seed=9.0)
    B.lamp((0, -5, 5), 500, pal("warden", 14), kind="AREA", size=5.0, rot=(R(40), 0, 0))
    B.sun((R(82), 0, R(-10)), 2.0, pal("glow", 24))
    stage()


def warden(frame):
    """The ark's steward at its chart desk (tools/warden.py)."""
    warden_figure.build(frame)


def bridge(frame=None):
    return split(bridge_terrain, warden, frame)


# ---------------------------------------------------------------------------------------------
# The ark, the title, the ending


def ark(at, size, rot=(0, 0, 0), sail=0.0):
    """The Patient Hand: a long hull of drums and rings with a mast; made about the origin along
    x, then moved, turned and sized together. `sail` 0 is furled."""
    hullm = B.mat("arkhull", pal("steel", 9), 0.5, 0.6, bump=0.25, bscale=18, grain=0.4, wear=pal("steel", 5), wscale=3,
                  wamount=0.55)
    band = B.mat("arkband", pal("paint", 7), 0.6, wear=pal("steel", 5), wscale=5, wamount=0.5, grain=0.3)
    dark = B.mat("arkdark", pal("grey", 2), 0.8)
    lit = B.glow("arklit", pal("glow", 24), 5.0)
    foil = B.mat("arkfoil", pal("glow", 20), 0.3, 0.9, grain=0.2)
    before = set(bpy.data.objects)
    rx = (0, R(90), 0)
    B.cyl((0, 0, 0), 1.0, 9.0, hullm, rot=rx, verts=48)
    B.cyl((5.3, 0, 0), 1.0, 1.6, hullm, rot=rx, verts=48, r2=0.45)
    B.ball((6.1, 0, 0), 0.45, hullm)
    B.cyl((-5.2, 0, 0), 1.25, 1.4, band, rot=rx, verts=48)
    B.cyl((-6.3, 0, 0), 0.8, 1.0, dark, rot=rx, verts=24, r2=1.1)
    for x in (-3.2, -1.0, 1.2, 3.4):
        B.cyl((x, 0, 0), 1.08, 0.3, band, rot=rx, verts=48)
    B.torus((1.2, 0, 0), 2.4, 0.22, hullm, rot=rx)
    for k in range(4):
        a = k * math.pi / 2 + 0.4
        B.cyl((1.2, 1.2 * math.cos(a) * 1.4, 1.2 * math.sin(a) * 1.4), 0.07, 1.4, band, rot=(a - math.pi / 2, 0, 0))
    # the wound: plates gone amidships
    for x, a in ((-2.2, 0.5), (-1.9, 0.9), (-2.5, 0.2), (2.4, -0.6)):
        B.box((x, -1.0 * math.cos(a), 1.0 * math.sin(a)), (0.7, 0.3, 0.5), dark, rot=(a, 0, 0.2))
    for i in range(14):
        B.box((-4.0 + i * 0.62, -0.99, 0.25 * math.sin(i * 1.7)), (0.16, 0.06, 0.08), lit)
    B.cyl((3.0, 0, 2.6), 0.07, 5.2, band)
    B.cyl((3.0, 0, 2.6), 0.2 + 0.0 * sail, 4.2, foil, verts=10, smooth=False)
    made = [o for o in bpy.data.objects if o not in before]
    root = bpy.data.objects.new("ark", None)
    bpy.context.scene.collection.objects.link(root)
    for o in made:
        o.parent = root
    root.location, root.rotation_euler, root.scale = at, rot, (size, size, size)
    return root


def tug(at, size, rot=(0, 0, 0)):
    """The Marrow: a stub of a hull with a canopy and three bells."""
    paint = B.mat("tugpaint", pal("paint", 9), 0.55, wear=pal("steel", 6), wscale=6, wamount=0.55, grain=0.3)
    steel = B.mat("tugsteel", pal("steel", 7), 0.4, 0.8)
    before = set(bpy.data.objects)
    B.box((0, 0, 0), (2.2, 1.0, 0.8), paint, 0.15)
    B.box((1.2, 0, 0.1), (0.9, 0.8, 0.5), B.mat("canopy", pal("ice", 6), 0.1, 0.9), 0.12)
    for dy in (-0.32, 0, 0.32):
        B.cyl((-1.3, dy, 0), 0.2, 0.5, steel, rot=(0, R(90), 0), r2=0.1)
        B.cyl((-1.56, dy, 0), 0.15, 0.04, B.glow("burn", pal("signal", 13), 8.0), rot=(0, R(90), 0))
    made = [o for o in bpy.data.objects if o not in before]
    root = bpy.data.objects.new("tug", None)
    bpy.context.scene.collection.objects.link(root)
    for o in made:
        o.parent = root
    root.location, root.rotation_euler, root.scale = at, rot, (size, size, size)
    return root


SUNS = ((pal("glow", 26), 1.0), (pal("vellid", 15), 0.6), (pal("vellid", 13), 0.8), (pal("orrow", 13), 0.9),
        (pal("orrow", 10), 0.55), (pal("sesh", 14), 0.75), (pal("ice", 12), 0.5))


def title():
    B.world(pal("dust", 1), 1.0, dust=pal("dust", 5), dust2=pal("dust", 9), scale=1.1, stars=4.0, seed=2.0)
    # seven suns in the fold, strung from the lower left to the upper right
    spots = ((-30, 0), (-42, 14), (-58, 24), (26, 16), (44, 4), (6, -12), (-74, -14))
    for i, ((col, sz), (x, z)) in enumerate(zip(SUNS, spots)):
        B.ball((x, 200, z + 6), 2.6 * sz + 1.0, B.glow("sun%d" % i, col, 1.6))
    ark((2.5, 16, -4.2), 1.5, rot=(R(8), R(-4), R(24)))
    tug((-7.5, 9, -2.2), 0.42, rot=(0, R(-6), R(30)))
    B.sun((R(75), 0, R(60)), 4.0, pal("glow", 24))
    B.sun((R(60), 0, R(-140)), 0.8, pal("dust", 10))
    B.camera((0, -10, 0), look=(0, 10, 0), lens=30)
    return dict(width=1920, height=1080, samples=64)


SCENES = {"title": title}
SCENES.update(ending_art.SCENES)  # the ending's three scenes, and the ark alone in each
for _terrain, _speaker, _fn, _frames in (("lectern", "vellid", vellid.lectern, len(vellid.FRAMES)),
                                         ("anvil", "orrow", orrow.anvil, len(orrow.FRAMES)),
                                         ("shepherd", "sesh", sesh.shepherd, len(sesh.FRAMES)),
                                         ("bridge", "warden", bridge, warden_figure.FRAMES)):
    SCENES[_terrain] = (lambda fn=_fn: fn(None))
    for _k in range(_frames):
        SCENES["%s.%d" % (_speaker, _k)] = (lambda fn=_fn, k=_k: fn(k))
