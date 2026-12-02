"""The rooms seen in perspective: the title, the ending's scene and sail, the four terrains of the
conversations and the four speakers (four frames each). rooms.py runs these; see its usage.
A terrain is 1920 x 680; a speaker's frame is the 640 x 640 part of it that places.TALK names,
rendered alone with the terrain's own light."""
import math

import bpy

import blend as B
from blend import pal
import places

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
# Lectern: the stacks of the Vellid archive, and a folded-paper moth


def lectern_terrain():
    stone = B.mat("stone", pal("vellid", 7), 0.8, bump=0.3, bscale=6, grain=0.4)
    leaf = B.mat("leaf", pal("vellid", 12), 0.7, grain=0.5, bscale=40)
    dark = B.mat("dark", pal("dust", 3), 0.8)
    B.box((0, 6, -0.05), (30, 40, 0.1), stone)
    for i in range(1, 8):
        B.box((0, -6 + i * 3.2, 0.005), (30, 0.05, 0.02), dark)
    for side in (-1, 1):
        for k in range(6):
            y = -3.5 + k * 3.4
            x = side * (3.6 + 0.0 * k)
            B.box((x + side * 0.9, y, 4.5), (2.6, 1.9, 9.0), dark, 0.03)
            for j in range(22):
                w = 2.5 + 0.18 * ((j * 7 + k * 3) % 4)
                B.box((x + side * 0.8, y, 0.25 + j * 0.4), (w, 2.05 + 0.1 * ((j * 5 + k) % 3), 0.3), leaf, 0.02)
            lampm = B.glow("lamp", pal("shimmer_warm", 2), 2.0)
            o = B.ball((side * 2.1, y - 0.9, 3.3), 0.13, lampm)
            B.shimmer(o, "warm", 2, 3.0 + k)
            B.cyl((side * 2.1, y - 0.9, 5.3), 0.012, 3.8, dark)
            B.lamp((side * 2.0, y - 1.0, 3.2), 60, pal("glow", 22), radius=0.2)
    # the far window: a tall slit of cold light, and the reading stand before it
    o = B.box((0, 17.5, 5.0), (2.2, 0.1, 9.0), B.glow("window", pal("ice", 13), 3.5))
    B.shimmer(o, "cool", 2, 0.35, 0.6)
    B.box((0, 17.6, 5.0), (30, 0.2, 12), dark)
    for sx in (-1.5, 1.5):
        B.box((sx, 17.3, 5.0), (0.5, 0.5, 10), stone, 0.05)
    B.cyl((0, 0, 0.1), 1.5, 0.2, stone, verts=48, bevel=0.03)
    B.cyl((0, 0, 0.28), 1.1, 0.16, stone, verts=48, bevel=0.03)
    B.world(pal("dust", 2), 0.6)
    B.lamp((0, 14, 8), 5000, pal("ice", 13), kind="AREA", size=4.0, rot=(R(-70), 0, 0))
    B.lamp((0, -5, 5), 500, pal("vellid", 14), kind="AREA", size=5.0, rot=(R(40), 0, 0))
    stage()


def moth(frame):
    paper = B.mat("paper", pal("vellid", 15), 0.75, grain=0.25, bscale=60)
    shade = B.mat("paper2", pal("vellid", 11), 0.75, grain=0.25, bscale=60)
    ink = B.mat("ink", pal("dust", 5), 0.6)
    rise = (0.0, 0.5, 1.0, 0.5)[frame]
    a = R(16 + 16 * rise)
    y = 0.0
    # the body: two long folded pyramids, nose up
    B.cyl((0, y, 2.15), 0.26, 1.5, shade, verts=4, r2=0.02, smooth=False)
    B.cyl((0, y, 0.95), 0.26, 0.9, shade, verts=4, r2=0.04, rot=(R(180), 0, 0), smooth=False)
    B.cyl((0, y - 0.05, 2.95), 0.2, 0.34, paper, verts=4, r2=0.05, smooth=False)
    for side in (-1, 1):
        c, s = math.cos(a), math.sin(a)

        def P(u, v, fold=0.0):
            # u out along the wing, v up; the wing leans back by its angle and creases by `fold`
            return (side * (0.12 + u * c), y + u * s * 0.9 + fold, 1.4 + v + u * s * 0.35)
        up = [P(0, 0.9), P(1.3, 1.75, 0.12), P(1.25, 0.75), P(0, 0.15)]
        tip = [P(1.3, 1.75, 0.12), P(1.62, 1.2, -0.1), P(1.25, 0.75)]
        low = [P(0, 0.15), P(1.25, 0.75), P(0.95, -0.55, 0.14), P(0, -0.5)]
        tail = [P(0.95, -0.55, 0.14), P(0.55, -1.05, -0.05), P(0, -0.5)]
        B.poly(up, [(0, 1, 2, 3)], paper, solid=0.015)
        B.poly(tip, [(0, 1, 2)], shade, solid=0.015)
        B.poly(low, [(0, 1, 2, 3)], shade, solid=0.015)
        B.poly(tail, [(0, 1, 2)], paper, solid=0.015)
        o = B.ball(P(0.85, 1.15, -0.03), 0.14, ink, scale=(1, 0.2, 1))
        B.tube([(side * 0.08, y, 3.05), (side * 0.3, y - 0.1, 3.4), (side * (0.62 + 0.05 * rise), y - 0.15, 3.5)], 0.014,
               ink)


def lectern(frame=None):
    return split(lectern_terrain, moth, frame)


# ---------------------------------------------------------------------------------------------
# Anvil: an Orrow forge hall, and a furnace mask


def anvil_terrain():
    rock = B.mat("rock", pal("orrow", 4), 0.85, bump=0.6, bscale=3, grain=0.5)
    iron = B.mat("iron", pal("grey", 4), 0.45, 0.8, bump=0.2, bscale=20, grain=0.3)
    lava = B.glow("lava", pal("shimmer_warm", 1), 7.0)
    B.box((0, 6, -0.05), (30, 40, 0.1), rock)
    B.box((0, 18, 6), (30, 0.4, 14), rock)
    B.box((0, 6, 11), (30, 40, 0.4), rock)
    for side in (-1, 1):
        for k in range(5):
            y = -3 + k * 4.2
            B.box((side * 5.2, y, 5.5), (1.8, 1.8, 11), rock, 0.12)
            B.box((side * 5.2, y, 0.5), (2.4, 2.4, 1.0), iron, 0.1)
            B.box((side * 5.2, y, 7.2), (2.2, 2.2, 0.5), iron, 0.08)
        o = B.box((side * 2.7, 6, 0.01), (0.5, 30, 0.04), lava)
        B.shimmer(o, "warm", 1, 0.5, 0.5)
        B.lamp((side * 2.7, 2, 0.5), 300, pal("glow", 14), radius=0.5)
        B.lamp((side * 2.7, 9, 0.5), 300, pal("glow", 14), radius=0.5)
        for k in range(3):
            y = 0.5 + k * 4.2
            B.cyl((side * 4.1, y, 2.4), 0.07, 0.5, iron)
            o = B.cyl((side * 4.1, y, 2.95), 0.1, 0.6, B.glow("jet", pal("shimmer_cool", 3), 6.0), r2=0.0)
            B.shimmer(o, "cool", 2, 2.5)
    # the furnace mouth and the great anvil before it
    o = B.cyl((0, 17.7, 2.6), 2.6, 0.3, lava, rot=(R(90), 0, 0), verts=48)
    B.shimmer(o, "warm", 2, 0.4, 0.8)
    B.box((0, 17.6, 0.6), (6.4, 0.5, 1.6), iron, 0.1)
    B.lamp((0, 15.5, 3), 4000, pal("glow", 14), radius=1.5)
    B.box((0, 9, 0.6), (2.2, 1.4, 1.2), iron, 0.1)
    B.box((0, 9, 1.55), (3.4, 1.3, 0.7), iron, 0.12)
    B.cyl((-2.1, 9, 1.6), 0.36, 1.2, iron, rot=(0, R(90), 0), r2=0.05)
    B.cyl((0, 0, 0.08), 1.7, 0.16, iron, verts=8, bevel=0.03, smooth=False)
    for cx in (-0.9, 0.9):
        for j in range(26):
            B.torus((cx, 0, 3.75 + j * 0.28), 0.1, 0.03, iron, rot=(R(90), 0, R(90) if j % 2 else 0))
    B.world(pal("orrow", 1), 0.5)
    B.lamp((0, -5, 5), 700, pal("orrow", 14), kind="AREA", size=5.0, rot=(R(40), 0, 0))
    stage()


def mask(frame):
    iron = B.mat("mask", pal("orrow", 6), 0.4, 0.85, bump=0.35, bscale=14, grain=0.4)
    dark = B.mat("soot", pal("grey", 2), 0.7, 0.5)
    heat = (2.0, 4.0, 7.0, 4.0)[frame]
    fire = B.glow("fire", pal("glow", 17), heat)
    jaw = (0.0, 0.03, 0.07, 0.03)[frame]
    y = 0.0
    face = B.box((0, y, 2.2), (1.9, 0.7, 2.5), iron, 0.16)
    # the face narrows to the chin: cut two wedges away
    for side in (-1, 1):
        B.cut(face, (side * 1.25, y, 1.25), (1.0, 2.0, 2.6), rot=(0, side * R(-24), 0))
        B.cut(face, (side * 0.45, y - 0.3, 2.65), (0.52, 0.5, 0.2), rot=(0, side * R(14), 0))
        B.box((side * 0.45, y + 0.02, 2.65), (0.5, 0.3, 0.18), fire, rot=(0, side * R(14), 0))
        B.box((side * 0.5, y - 0.36, 2.86), (0.75, 0.12, 0.14), dark, 0.03, rot=(0, side * R(14), 0))
        B.cyl((side * 0.8, y, 3.3), 0.17, 0.4, iron, r2=0.11)
        B.cyl((side * 0.8, y, 3.5), 0.2, 0.06, dark)
        B.cyl((side * 1.02, y, 2.3), 0.16, 0.3, dark, rot=(0, R(90), 0))
    B.cut(face, (0, y - 0.3, 1.7 - jaw), (0.8, 0.5, 0.62))
    B.box((0, y + 0.05, 1.7 - jaw), (0.8, 0.3, 0.62), fire)
    for i in range(5):
        B.box((-0.3 + i * 0.15, y - 0.33, 1.7 - jaw), (0.05, 0.1, 0.66), dark)
    B.box((0, y - 0.08, 1.18 - jaw), (0.7, 0.6, 0.3), iron, 0.06)
    B.box((0, y - 0.38, 2.3), (0.2, 0.2, 0.6), iron, 0.05, rot=(R(-12), 0, 0))
    B.box((0, y - 0.3, 3.3), (1.5, 0.2, 0.22), dark, 0.05)
    B.lamp((0, y - 0.9, 1.7), 30 * heat, pal("glow", 16), radius=0.2)


def anvil(frame=None):
    return split(anvil_terrain, mask, frame)


# ---------------------------------------------------------------------------------------------
# Shepherd: a Sesh comet tent, and a ribbon of kelp


def shepherd_terrain():
    cloth = B.mat("cloth", pal("sesh", 6), 0.85, bump=0.4, bscale=30, grain=0.4)
    cloth2 = B.mat("cloth2", pal("sesh", 9), 0.85, bump=0.4, bscale=30, grain=0.4)
    rib = B.mat("rib", pal("ice", 11), 0.5, grain=0.3)
    rug = B.mat("rug", pal("dust", 6), 0.9, wear=pal("sesh", 5), wscale=3, wamount=0.5, bump=0.3)
    B.box((0, 6, -0.05), (30, 40, 0.1), rug)
    for k in range(7):
        y = -4 + k * 3.0
        B.torus((0, y, 0), 6.2, 0.12, rib, rot=(R(90), 0, 0))
        if k < 6:
            for j in range(8):
                a0, a1 = R(4 + j * 21.5), R(4 + (j + 1) * 21.5 - 1.5)
                pts = [(6.3 * math.cos(a0), y, 6.3 * math.sin(a0)), (6.3 * math.cos(a1), y, 6.3 * math.sin(a1)),
                       (6.3 * math.cos(a1), y + 3.0, 6.3 * math.sin(a1)), (6.3 * math.cos(a0), y + 3.0, 6.3 * math.sin(a0))]
                if (j + k) % 5 == 2 and 2 < j < 6:
                    continue  # an open panel: the dust shows through
                B.poly(pts, [(0, 1, 2, 3)], cloth if (j + k) % 2 else cloth2, solid=0.03)
        if k % 2 == 0:
            for sx in (-2.6, 2.6):
                o = B.ball((sx, y + 1.5, 3.6), 0.2, B.glow("lantern", pal("shimmer_warm", 2), 2.0), scale=(1, 1, 1.4))
                B.shimmer(o, "warm", 2, 2.0)
                B.lamp((sx, y + 1.5, 3.3), 120, pal("glow", 20), radius=0.3)
                B.cyl((sx, y + 1.5, 4.8), 0.01, 2.2, rib)
    # the open end: the herded comet and its tail
    ice = B.glow("comet", pal("ice", 14), 1.2)
    o = B.ball((2.5, 60, 9), 2.2, ice)
    B.shimmer(o, "cool", 0, 0.2)
    o = B.cyl((11, 60, 14.5), 2.0, 18, B.glow("tail", pal("shimmer_cool", 2), 1.0), rot=(0, R(57), 0), r2=0.1)
    B.shimmer(o, "cool", 2, 0.12, 0.4)
    for i in range(5):
        B.cyl((-3.4 + i * 0.5, 4 + i * 0.8, 0.25), 0.3 + 0.05 * i, 0.5, cloth2, verts=10, smooth=False)
    B.cyl((0, 0, 0.06), 1.6, 0.12, rib, verts=40)
    B.world(pal("dust", 3), 1.0, dust=pal("dust", 7), dust2=pal("sesh", 6), scale=1.6, stars=3.0, seed=4.0)
    B.lamp((0, -5, 5), 600, pal("sesh", 14), kind="AREA", size=5.0, rot=(R(40), 0, 0))
    B.lamp((0, 16, 4), 2500, pal("ice", 12), kind="AREA", size=6.0, rot=(R(-90), 0, 0))
    stage()


def kelp(frame):
    blade = B.mat("blade", pal("sesh", 10), 0.5, grain=0.3, bscale=18)
    blade2 = B.mat("blade2", pal("sesh", 7), 0.5, grain=0.3, bscale=18)
    bead = B.glow("bead", pal("sesh", 15), 1.6)
    ph = frame * math.pi / 2
    for n, (x0, wd, tall, m, off) in enumerate(((0.0, 0.34, 3.0, blade, 0.0), (-0.55, 0.22, 2.4, blade2, 1.3),
                                                (0.6, 0.2, 2.1, blade2, 2.4))):
        pts, faces = [], []
        steps = 40
        for i in range(steps + 1):
            t = i / steps
            z = 0.12 + t * tall
            sway = 0.34 * t * math.sin(t * 5.5 + off + ph) + 0.1 * t * math.sin(t * 11 + ph * 2 + off)
            twist = 0.9 * math.sin(t * 4 + off + ph)
            w = wd * (0.35 + 0.65 * math.sin(math.pi * min(1.0, t * 1.15 + 0.08)) ** 0.6)
            cx = x0 + sway
            pts.append((cx - w * math.cos(twist), -w * math.sin(twist), z))
            pts.append((cx + w * math.cos(twist), w * math.sin(twist), z))
            if i:
                faces.append((2 * i - 2, 2 * i - 1, 2 * i + 1, 2 * i))
            if i % 9 == 5:
                B.ball((cx, -0.1, z), 0.085 if n == 0 else 0.06, bead)
        B.poly(pts, faces, m, solid=0.03, smooth=True)
    B.cyl((0, 0, 0.16), 0.9, 0.2, B.mat("root", pal("sesh", 3), 0.8, bump=0.5, bscale=8), verts=9, r2=0.5, smooth=False)
    B.lamp((0, -1.2, 2.0), 40, pal("sesh", 15), radius=0.3)


def shepherd(frame=None):
    return split(shepherd_terrain, kelp, frame)


# ---------------------------------------------------------------------------------------------
# The ark's bridge, and the Warden: a human shape at a console


def bridge_terrain():
    wall = B.mat("wall", pal("warden", 5), 0.6, 0.4, bump=0.2, bscale=20, grain=0.35)
    trim = B.mat("trim", pal("steel", 9), 0.4, 0.8, grain=0.2)
    dark = B.mat("dark", pal("warden", 2), 0.7)
    floor = B.mat("floor", pal("steel", 3), 0.5, 0.6, bump=0.3, bscale=40, grain=0.3)
    B.box((0, 6, -0.05), (30, 40, 0.1), floor)
    for i in range(-8, 9):
        B.box((i * 1.2, 6, 0.003), (0.04, 40, 0.01), dark)
    B.box((0, 6, 7.2), (30, 40, 0.3), wall)
    # the great window: mullions before the dust
    for i in range(-4, 5):
        B.box((i * 3.0, 12, 3.8), (0.35, 0.5, 7.0), trim, 0.05)
    B.box((0, 12, 1.0), (30, 0.6, 0.5), trim, 0.05)
    B.box((0, 12, 0.4), (30, 0.5, 0.9), wall)
    B.box((0, 12, 6.6), (30, 0.6, 1.2), wall, 0.05)
    for side in (-1, 1):
        B.box((side * 12, 4, 3.5), (0.4, 20, 7.5), wall)
        for k in range(3):
            y = 2.0 + k * 3.0
            x = side * (4.2 + k * 1.3)
            B.box((x, y, 0.55), (2.2, 1.0, 1.1), wall, 0.08)
            o = B.box((x, y - 0.42, 1.2), (1.9, 0.5, 0.06), B.glow("desk", pal("shimmer_cool", 3), 1.5), rot=(R(25), 0, 0))
            B.shimmer(o, "cool", 0, 1.6)
            B.lamp((x, y - 0.8, 1.6), 30, pal("warden", 13), radius=0.3)
        o = B.ball((side * 7.5, 11.4, 6.0), 0.22, B.glow("warn", pal("shimmer_warm", 1), 6.0))
        B.shimmer(o, "warm", 2, 2.2)
        B.lamp((side * 7.5, 11.0, 5.8), 150, pal("glow", 16), radius=0.3)
    B.cyl((0, 0, 0.05), 1.7, 0.1, trim, verts=48)
    # outside: Harbour's sun low in the dust
    B.ball((-14, 80, 9), 5.0, B.glow("harbour", pal("glow", 26), 1.5))
    B.world(pal("dust", 2), 1.0, dust=pal("dust", 6), dust2=pal("dust", 10), scale=1.3, stars=3.0, seed=9.0)
    B.lamp((0, -5, 5), 500, pal("warden", 14), kind="AREA", size=5.0, rot=(R(40), 0, 0))
    B.sun((R(82), 0, R(-10)), 2.0, pal("glow", 24))
    stage()


def warden(frame):
    suit = B.mat("suit", pal("warden", 3), 0.7, grain=0.2)
    rim = B.mat("rimm", pal("warden", 6), 0.5, 0.3)
    desk = B.mat("console", pal("steel", 6), 0.45, 0.7, grain=0.25)
    turn = (0.0, 0.1, 0.0, -0.1)[frame]
    reach = (0.0, 0.0, 0.08, 0.0)[frame]
    y = 0.3
    # seen from behind the console: head, shoulders, two arms down to the board
    B.box((0, y, 1.75), (1.05, 0.5, 1.3), suit, 0.2)
    B.box((0, y, 2.38), (1.5, 0.52, 0.3), suit, 0.14)
    B.cyl((0, y, 2.62), 0.13, 0.22, suit)
    B.ball((turn * 0.3, y - 0.02, 2.95), 0.3, suit, scale=(0.92, 1.0, 1.1), rot=(0, 0, turn))
    B.box((turn * 0.3, y - 0.26, 2.97), (0.36, 0.06, 0.1), rim, 0.02, rot=(0, 0, turn))
    for side in (-1, 1):
        r = reach if side == 1 else 0.0
        B.tube([(side * 0.72, y, 2.36), (side * 0.86, y - 0.1, 1.85), (side * (0.62 - r), y - 0.55, 1.42 + r)], 0.13, suit)
        B.ball((side * (0.62 - r), y - 0.57, 1.42 + r), 0.14, rim)
    B.box((0, y + 0.1, 0.55), (0.9, 0.6, 1.1), suit, 0.1)
    board = B.box((0, y - 0.75, 1.15), (2.5, 0.6, 0.14), desk, 0.04, rot=(R(20), 0, 0))
    B.box((0, y - 0.7, 0.55), (2.1, 0.4, 1.1), desk, 0.05)
    for i in range(7):
        on = (i + frame) % 4 == 0
        col = pal("go", 6) if i % 3 else pal("signal", 12)
        B.box((-0.9 + i * 0.3, y - 0.83, 1.2 + 0.0), (0.16, 0.1, 0.05), B.glow("key%d" % i, col, 6.0 if on else 0.8),
              rot=(R(20), 0, 0))
    B.box((0, y - 1.0, 1.1), (1.6, 0.05, 0.1), B.glow("strip", pal("signal", 11), 2.0), rot=(R(20), 0, 0))
    B.lamp((0, y - 1.0, 2.0), 25, pal("signal", 12), radius=0.3)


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


def ending_scene():
    B.world(pal("dust", 2), 0.35)
    ark((0.5, 12, -0.6), 1.55, rot=(R(12), R(-6), R(-20)))
    # Harbour's dock: a ring the ark lies in, with four arms
    steel = B.mat("dock", pal("steel", 6), 0.5, 0.7, bump=0.2, bscale=20, grain=0.3)
    ring = B.torus((-6.5, 14.5, -0.9), 4.6, 0.3, steel, rot=(R(12 + 90), R(-6), R(-20 + 90)))
    for k in range(4):
        B.box((-6.5, 14.5, -0.9), (0.25, 0.25, 9.0), steel, rot=(R(12) + k * math.pi / 4, R(-6), R(-20)))
    tug((6.8, 6, 2.6), 0.5, rot=(R(10), 0, R(160)))
    B.sun((R(70), 0, R(-70)), 5.0, pal("glow", 25))
    B.sun((R(50), 0, R(120)), 0.6, pal("warden", 12))
    B.camera((0, -10, 0), look=(0, 10, 0), lens=30)
    return dict(width=1920, height=1080, samples=64, clear=True)


def ending():
    """The ark's sail, unfurled: a fan of foil gores on ribs, seen square on, clear around it."""
    foil = B.mat("foil", pal("glow", 21), 0.35, 0.85, bump=0.5, bscale=9, grain=0.3)
    foil2 = B.mat("foil2", pal("glow", 17), 0.4, 0.85, bump=0.5, bscale=9, grain=0.3)
    rib = B.mat("rib", pal("steel", 8), 0.4, 0.8)
    band = B.mat("band", pal("paint", 7), 0.6)
    n = 11
    spread = R(122)
    for i in range(n):
        a0 = math.pi / 2 - spread / 2 + spread * i / n
        a1 = a0 + spread / n
        am = (a0 + a1) / 2
        pts = [(0.5 * math.cos(a0), 0, 0.5 * math.sin(a0)), (8.6 * math.cos(a0), 0, 8.6 * math.sin(a0)),
               (8.9 * math.cos(am), 0.5, 8.9 * math.sin(am)), (8.6 * math.cos(a1), 0, 8.6 * math.sin(a1)),
               (0.5 * math.cos(a1), 0, 0.5 * math.sin(a1)), (0.5 * math.cos(am), 0.2, 0.5 * math.sin(am))]
        B.poly(pts, [(0, 1, 2, 5), (5, 2, 3, 4)], foil if i % 2 else foil2, solid=0.02)
    for i in range(n + 1):
        a = math.pi / 2 - spread / 2 + spread * i / n
        B.cyl((4.6 * math.cos(a), -0.05, 4.6 * math.sin(a)), 0.06, 9.0, rib, rot=(0, math.pi / 2 - a, 0), verts=12)
        B.ball((9.1 * math.cos(a), -0.05, 9.1 * math.sin(a)), 0.14, band)
    for rr in (3.0, 5.6, 8.0):
        pts = [(rr * math.cos(math.pi / 2 - spread / 2 + spread * i / 40), -0.08, rr * math.sin(math.pi / 2 - spread / 2 + spread * i / 40))
               for i in range(41)]
        B.tube(pts, 0.035, rib)
    B.cyl((0, -0.1, 0), 0.75, 0.5, band, rot=(R(90), 0, 0), verts=32)
    B.cyl((0, -0.1, -1.2), 0.22, 2.6, rib)
    B.world(pal("dust", 4), 0.6)
    B.sun((R(40), 0, R(25)), 4.0, pal("glow", 28))
    B.camera((0, -30, 3.9), ortho=17.0, rot=(R(90), 0, 0))
    return dict(width=1200, height=1080, samples=64, clear=True)


SCENES = {"title": title, "ending_scene": ending_scene, "ending": ending}
for _terrain, _speaker, _fn in (("lectern", "vellid", lectern), ("anvil", "orrow", anvil), ("shepherd", "sesh", shepherd),
                                ("bridge", "warden", bridge)):
    SCENES[_terrain] = (lambda fn=_fn: fn(None))
    for _k in range(4):
        SCENES["%s.%d" % (_speaker, _k)] = (lambda fn=_fn, k=_k: fn(k))
