"""The rooms seen in perspective: the title, the ending's scenes (built in ending_art.py), the four terrains of the
conversations and the four speakers. The title is the ark of ark_mk2.py with her sails stowed, the tug of the
game's own model (models/tug.glb) off her stern, and over them the seven suns of the Shoal, each the cockpit's
picture of it, standing as the chart has the seven systems seen from Harbour's side (SKY, below). Three halls and their speakers are built in files of their
own (vellid.py, orrow.py, sesh.py); the bridge is built here and its Warden in warden.py. Each of
those files says how many frames its speaker has. rooms.py runs these; see its usage.
A terrain is 1920 x 820; a speaker's frame is the 640 x 640 part of it that places.TALK names,
rendered alone with the terrain's own light."""
import json
import math
import os

import bpy

import blend as B
from blend import pal
import ending_art
import orrow
import places
import sesh
import systems as S
import vellid
import warden as warden_figure

R = math.radians
TERRAIN = (1920, 820)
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
    B.lengthen(TERRAIN[1] - 680)  # the floor below, down to the replies of a talk


def warden(frame):
    """The ark's steward at its chart desk (tools/warden.py)."""
    warden_figure.build(frame)


def bridge(frame=None):
    return split(bridge_terrain, warden, frame)


# ---------------------------------------------------------------------------------------------
# The ark, the title, the ending


def ark(at, size, rot=(0, 0, 0), sails=False):
    """The Patient Hand: the ship of ark_mk2.py, as systems.py builds her (the game's model and her other
    pictures are the same one), moved, turned and sized together. `sails` spreads her four sails out of the
    great ring; else they are stowed in it."""
    return S.ark(at, size, rot, sails=sails, shine=0.6 if sails else 0.0)


# How each part of the tug's model is seen, by the name of its colour (tools/ships_colours.json): painted
# plate (roughness, how much of it is worn to `wear`), bare metal (roughness, metal) or a light (strength).
TUG_LOOKS = {
    "tug_paint": ("paint", 0.55, 0.5), "tug_rust": ("paint", 0.7, 0.62), "human_white": ("paint", 0.5, 0.6),
    "human_hazard": ("paint", 0.5, 0.62), "human_signal": ("paint", 0.5, 0.66),
    "tug_steel": ("metal", 0.4, 0.8), "human_grey": ("metal", 0.5, 0.6), "human_dark": ("metal", 0.7, 0.3),
    "tug_tank": ("metal", 0.3, 0.7),
    "tug_cabin": ("light", 1.4), "tug_burn": ("light", 4.0), "tug_core": ("light", 2.5), "tug_go": ("light", 5.0),
    "human_lamp": ("light", 2.2),
}
TUG_LENGTH = 43.3  # the model's, in metres (tools/models.md)


def tug(at, size, rot=(0, 0, 0)):
    """The Marrow: the game's own model of her (models/tug.glb, built by ships.py), each part in its own colour:
    the hull on its two keels with the launch tunnel between them, the engine house aft with the drive's drum on
    its back and the three bells astern, the wheelhouse over the bow. Her plates are painted and worn, her metal
    is bare, and her glass, her lamps, her drive and her power casing give light. She is built along +x with her
    up along +z and her left side to +y, her middle the model's (her centre of mass), and is `size` long."""
    import glb_read
    before = set(bpy.data.objects)
    k = 1.0 / TUG_LENGTH
    for part in glb_read.read(os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "models", "tug.glb")):
        name = part["name"]
        col = tuple(int(round(v * 255)) for v in part["colour"])
        look = TUG_LOOKS.get(name, ("paint", 0.6, 0.6))
        if look[0] == "light":
            m = B.glow(name, col, look[1])
        elif look[0] == "metal":
            m = B.mat(name, col, look[1], look[2], bump=0.15, bscale=40, grain=0.25)
        else:
            m = B.mat(name, col, look[1], wear=pal("steel", 5), wscale=5, wamount=look[2], bump=0.2, bscale=30, grain=0.3)
        # (the model's axes are +x her left, +y up, +z forward, in metres)
        B.poly([(p[2] * k, p[0] * k, p[1] * k) for p in part["points"]], part["triangles"], m, name=name)
    return S.gather(before, at, rot, size, "tug")


# The sky of the title: the Shoal's seven suns as the chart has the seven systems (clusters/1.json), seen from
# Harbour's side of it. The eye looks across the chart along `heading` (degrees from the chart's +x toward its
# +y: the way from Harbour that passes between Anvil and Slag, the two farthest, so that neither stands behind
# Harbour's own sun and the other four stand two to each hand) from `above` degrees over the
# chart's plane, and from far enough off that nothing is made larger for being nearer: a system `across` units
# to the right of Harbour and `ahead` units beyond it, `up` units over it, stands `scale` * across pixels to the
# right of Harbour's sun and `scale` * (ahead * sin(above) + up * cos(above)) pixels over it. `harbour` is where
# Harbour's sun stands, in the picture's 960 x 540. A sun is the cockpit's own picture of it (suns.py, worked
# out large by system_bodies.py). Harbour's, which the ark lies at, has a face of `home` pixels' radius; another's
# is `face` * its number (systems.SCALE) / its distance from Harbour in the chart's units, so the farther are
# the smaller. Every sun stands where these sums put it: none is moved by hand. They are chosen so that each
# sun, its corona with it, is an eighth of the ark's width or more from the ark, and clear of the game's name,
# of the menu's lines (the widest page's reach x 460) and of the tug.
SKY = {"heading": -16.0, "above": 8.0, "scale": 2.7, "harbour": (685, 235), "home": 22.0, "face": 8.0}
HARBOUR_FACE = 0.44  # the share of its picture's half side that Harbour's sun's face takes (suns.py)
SKY_FAR = 600.0      # how far off the eye the suns' pictures stand
LENS = 30.0


def sky_places():
    """The seven suns of the title: for each place its name, where its middle is in the picture (960 x 540, from
    the top left) and its face's radius there, in pixels."""
    with open(os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "clusters", "1.json"), encoding="utf-8") as f:
        at = {s["name"].lower(): s["position"] for s in json.load(f)["systems"]}
    home = at["harbour"]
    turn, tilt = R(SKY["heading"]), R(SKY["above"])
    out = []
    for place in S.PLACES:
        dx, dy, dz = (at[place][i] - home[i] for i in range(3))
        ahead = dx * math.cos(turn) + dy * math.sin(turn)
        across = dx * math.sin(turn) - dy * math.cos(turn)
        x = SKY["harbour"][0] + SKY["scale"] * across
        y = SKY["harbour"][1] - SKY["scale"] * (ahead * math.sin(tilt) + dz * math.cos(tilt))
        far = math.sqrt(dx * dx + dy * dy + dz * dz)
        out.append((place, x, y, SKY["face"] * S.SCALE[place][1] / far if far else SKY["home"]))
    return out


def stand(x, y, depth):
    """The point `depth` before the title's eye that is seen at (x, y) of the picture (960 x 540)."""
    k = 18.0 / LENS * depth / 480.0
    return ((x - 480) * k, depth - 10.0, (270 - y) * k)


def title():
    B.world(pal("dust", 1), 1.0, dust=pal("dust", 5), dust2=pal("dust", 9), scale=1.1, stars=4.0, seed=2.0)
    for place, x, y, face in sky_places():
        share = HARBOUR_FACE if place == "harbour" else S.SUN_FACE[place]
        S.flat("sun_" + place, stand(x, y, SKY_FAR), 18.0 / LENS * SKY_FAR / 480.0 * face / share, 1.6)
    ark(stand(706, 440, 38.0), 1.9, rot=(R(8), R(-4), R(24)), sails=False)
    tx, ty, tz = stand(300, 440, 14.0)
    tug((tx, ty, tz), 2.2, rot=(R(-8), R(4), R(-28)))
    B.lamp((tx + 0.4, ty - 3.2, tz + 0.5), 260, pal("glow", 24), radius=0.6)  # (her near flank is turned from the sun)
    B.sun((R(75), 0, R(60)), 4.0, pal("glow", 24))
    B.sun((R(60), 0, R(-140)), 0.8, pal("dust", 10))
    B.camera((0, -10, 0), look=(0, 10, 0), lens=LENS)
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
