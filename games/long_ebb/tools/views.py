"""The rooms seen in perspective: the title, the ending's scenes (built in ending_art.py), the four terrains of the
conversations and the four speakers. The title is the ark of ark_mk2.py with her sails stowed, the tug of the
game's own model (models/tug.glb) off her stern, and over them the seven suns of the Shoal, each the cockpit's
picture of it, standing as the chart has the seven systems seen from Harbour's side (SKY, below). Three halls and their speakers are built in files of their
own (vellid.py, orrow.py, sesh.py); the bridge is built here and its Warden in warden_body/. Each of
those files says how many frames its speaker has. rooms.py runs these; see its usage.
A terrain is 1920 x 820; a speaker's frame is the 640 x 640 part of it that places.TALK names (the Warden's: warden_call.PLACE),
rendered alone with the terrain's own light."""
import json
import math
import os

import bpy
from mathutils import Vector

import blend as B
from blend import pal
import bridge_room
import ending_art
import orrow
import places
import sesh
import systems as S
import vellid

R = math.radians
TERRAIN = (1920, 820)
_fx, _fy, _fw, _fh = places.TALK["figure"]
FIGURE = (_fx * 2, _fy * 2, _fw * 2, _fh * 2)


UP, BACK = 1.6, 9.2    # where a hall is seen from: the eye's height, and how far it stands back


def stage(lens=28.0, z=UP, back=BACK):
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
# The ark's bridge behind the Warden: the one that is walked about (bridge_room.py), seen from near

# The Warden stands at its desk, a person's height as in the room, METRE of the room's units to a metre; the picture is
# CALL_WIDE metres across at its face, the head at HEAD and the cap's top a little under the upper edge.
METRE = bridge_room.TALL / 1.85
WARDEN_AT = (0, 0.31, 0.06)
HEAD = WARDEN_AT[2] + 1.62 * METRE
CALL_WIDE = 1.48
CALL_EYE = (0, -7.0, HEAD - 0.16)


def bridge_terrain():
    bridge_room.shell()
    bridge_room.desk(bridge_room._materials())
    # (the sky as it is for who stands where the Warden does, the sun to one side of its head and the world to the other)
    bridge_room.outside(eye=CALL_EYE, stood=(0, 1.0, 2.25), sun_seen=(-1.55, 2.72))
    bpy.context.view_layer.update()
    for o in bpy.data.objects:                           # (the sill's middle pot would grow out of the Warden's shoulder)
        if o.type == "MESH":
            x, y, z = zip(*(o.matrix_world @ Vector(p) for p in o.bound_box))
            if (0.12 < (min(x) + max(x)) / 2 < 0.9 and max(x) - min(x) < 1 and min(z) > bridge_room.SILL and max(z) < 2.6
                    and abs((min(y) + max(y)) / 2 - (bridge_room.BACK - 0.22)) < 0.45):
                o.hide_render = True
    # the three lamps the Warden has for itself
    k = 0.307
    for d, power, colour, size, rot in (((-2.6, -4.2, 2.3), 260, pal("glow", 28), 2.0, (52, 0, -30)),
                                        ((3.4, -3.0, 0.1), 110, pal("warden", 12), 3.0, (80, 0, 48)),
                                        ((-1.8, 3.2, 1.9), 500, pal("glow", 22), 1.5, (-62, 0, -150))):
        B.lamp((d[0] * k, WARDEN_AT[1] + d[1] * k, HEAD + d[2] * k), power * k * k, colour, kind="AREA", size=size * k,
               rot=tuple(R(v) for v in rot))
    wide = CALL_WIDE * METRE
    middle = HEAD + 0.275 * METRE - wide * 9 / 16 / 2
    camera = bpy.context.scene.camera
    camera.location = CALL_EYE
    camera.rotation_euler = (Vector((0, 0.2, middle)) - camera.location).to_track_quat("-Z", "Y").to_euler()
    camera.data.lens = 36 * 7.2 / wide
    camera.data.shift_y = (1080 - TERRAIN[1]) / 2 / 1920   # (of a picture 1080 high, its upper part)


def bridge():
    """The bridge alone: its Warden is rendered by warden_body/call_warden.py, built once for all its frames."""
    return split(bridge_terrain, lambda frame: None, None, samples=128)


# ---------------------------------------------------------------------------------------------
# The ark, the title, the ending


def ark(at, size, rot=(0, 0, 0), sails=False):
    """The Patient Hand: the ship of ark_mk2.py, as systems.py builds her (the game's model and her other
    pictures are the same one), moved, turned and sized together. `sails` spreads her four sails out of the
    great ring; else they are stowed in it."""
    return S.ark(at, size, rot, sails=sails, shine=0.6 if sails else 0.0)


def tug(at, size, rot=(0, 0, 0)):
    """The Marrow: the game's own model of her, as systems.py shows it, `size` long."""
    return S.marrow(at, size, rot)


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
# of the menu's lines (the widest page's reach x 460) and of the tug. `heights` are how high each system is for
# this picture: lower than in the chart, whose map in three dimensions has them far above and below one another;
# by those the suns would stand over the game's name and behind the ark.
SKY = {"heading": -16.0, "above": 8.0, "scale": 2.7, "harbour": (685, 235), "home": 22.0, "face": 8.0,
       "heights": {"harbour": 20, "margin": 10, "lectern": 35, "anvil": 25, "slag": 5, "shepherd": 30, "lowwater": 15}}
HARBOUR_FACE = 0.44  # the share of its picture's half side that Harbour's sun's face takes (suns.py)
SKY_FAR = 600.0      # how far off the eye the suns' pictures stand
LENS = 30.0


def sky_places():
    """The seven suns of the title: for each place its name, where its middle is in the picture (960 x 540, from
    the top left) and its face's radius there, in pixels."""
    with open(os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "clusters", "1.json"), encoding="utf-8") as f:
        at = {s["name"].lower(): s["position"][:2] for s in json.load(f)["systems"]}
    at = {place: (*flat, SKY["heights"][place]) for place, flat in at.items()}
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
                                         ("shepherd", "sesh", sesh.shepherd, len(sesh.FRAMES))):
    SCENES[_terrain] = (lambda fn=_fn: fn(None))
    for _k in range(_frames):
        SCENES["%s.%d" % (_speaker, _k)] = (lambda fn=_fn, k=_k: fn(k))
SCENES["bridge"] = bridge
