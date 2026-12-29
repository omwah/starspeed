#!/usr/bin/env python3
"""Makes the game's 3D scenes as starspeed-studio timelines: for each, the set file scenes/3d/<name>.json and the
script scripts/studio/<name>.lua. Every change goes through the studio's own commands, so a scene opens in its window
like any other:

    starspeed-studio games/long_ebb window scene=first_departure

Usage, from the game's directory (the studio is found on the PATH unless it is named):

    python3 tools/scene_timelines.py [--studio PROGRAM] [--replace] [--pack DIR] [SCENE ...]
    python3 tools/scene_timelines.py --as NAME SCENE

With no SCENE, all of them are made. Run again with nothing changed, it writes nothing. Changes made in the studio's
window since are kept: the script then leaves that scene, and prints each difference between the scene as it is and as
the script makes it, to be copied into the tables below. --replace makes the scene again and loses those changes;
--as NAME makes it under another name (departure_from_script, say) to look at beside the changed one. After a run that
wrote something, or a change in the window, run tools/pictures_ledger.py. Standard library only."""
import argparse
import json
import os
import shutil
import subprocess
import sys

GAME = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
MADE_BY = "tools/scene_timelines.py"

# One beat is a second (70 ticks of the game's clock). The tables say their times in ticks.
TEMPO = 60

# The Patient Hand is Harbour's second body. Places found from a body are measured from its middle: right, ahead (her
# bow) and up, 24 units to a metre.
ARK = "sys.second"
DOCK = ARK + ".dock"

def beats(ticks):
    whole, rest = divmod(ticks, 70)
    return ticks / 70 if rest else whole


def clip(kind, at, ticks=None, title=None, when=None, **keys):
    """A clip at the tick `at`, lasting `ticks`."""
    out = {"at": beats(at), "kind": kind, **keys}
    if ticks is not None:
        out["beats"] = beats(ticks)
    if title:
        out["title"] = title
    if when:
        out["when"] = when
    return out


def move(at, ticks, body, movement, title=None, when=None, over=None, **params):
    out = clip("move", at, ticks, title, when, body=body, movement="starspeed." + movement, version=1, params=params)
    if over is not None:
        out["over"] = beats(over)
    return out


def camera_move(at, ticks, title, movement, /, **params):
    return clip("camera_move", at, ticks, title, movement="starspeed." + movement, version=1, params=params)


def cut(at, camera, title, when=None):
    return clip("camera", at, title=title, when=when, camera=camera)


def wheelhouse(at, title="The wheelhouse", when=None):
    return clip("cockpit", at, title=title, when=when, cockpit="seat")


def instruments(at, when=None, **values):
    return clip("values", at, when=when, cockpit="seat", values=values)


def glow(at, level, when=None):
    return clip("glow", at, when=when, body="tug", level=level)


def light(at, name, level, over=None, who="tug", when=None):
    """Turns the lamp `name` (content/model_looks.json) of a body to `level` per cent from the tick `at` on, over
    `over` ticks."""
    out = clip("light", at, when=when, body=who, light=name, level=level)
    if over:
        out["fade_in"] = beats(over)
    return out


def sidelights(level):
    """The tug's red and green lamps: at their full they flood its sides with their colours."""
    return [light(0, name, level) for name in ("port", "starboard")]


def airlock_air(at, level, ticks=None):
    """The air her airlock lets go of (an emitter of content/model_looks.json, shown where the lighting is on)."""
    return clip("particles", at, ticks, body="tug", emitter="airlock", level=level)


def sound(at, cue, ticks=None, fade_out=None, when=None):
    out = clip("sound", at, ticks, when=when, cue="effect." + cue)
    if fade_out:
        out["fade_out"] = beats(fade_out)
    return out


def fade(at, ticks, way):
    return clip("fade", at, ticks, fade=way, to="black")


def body(name, model, at, **keys):
    return {"id": name, "model": model, **keys, "at": at}


def tug(at):
    return body("tug", "ships:tug", at, kind="ship", owner="player")


def ark_lamps():
    """The lamps of the Patient Hand: a star system's body has none of its own, so they are those of a small ark that
    stands where she does and turned as she is, out of sight inside her hull."""
    return body("ark_lamps", "ships:ark", {"dock": DOCK, "offset": [-2529, -496, 16], "turn": "dock"}, kind="ship",
                owner="none")


SEAT = {"seat": {"of": "tug", "layout": "ship"}}


# ---- a new game ---------------------------------------------------------------------------------------------------

def ark_at_harbour():
    """Three shots. All of her on the left with her sun past her bow, the world on the right, and the Marrow coming in
    between the two; her right flank whole, the Marrow passing up it; the airlock from astern, the sun over her bow."""
    flank, airlock, dark, end = 490, 910, 1120, 1190

    def shot(title, at, until, fov, start, to, look_at, ease, level=False):
        # (`level`: the picture is level with the world, not with the ark, which lies a little nose up.)
        return camera_move(at, until - at, title, "camera_push_in", target=ARK, **{"from": start}, to=to,
                           look_at=look_at, level=level, fov=fov, ease=ease)

    return {
        "ticks": end,
        "set": {"seed": 1, "system": {"at": "Harbour"}, "sky": {"stars": True, "dust": False},
                "light": {"shade": 200},
                # The Marrow starts 30,000 units astern of the airlock and 18,000 off it, already turned as she
                # docks: her line passes outside the ark's drive block and her ring.
                "bodies": [tug({"dock": DOCK, "offset": [18000, -30000, -4010], "turn": "dock"}), ark_lamps()],
                # (Its cameras are the movements below: a new set's own camera is taken out.)
                "cameras": {}},
        "clips": [
            shot("Her, the sun and the world", 0, flank, 62, [23095, -47500, 950], [21095, -41500, 1450],
                 [8300, 20000, 700], "in_out", level=True),
            shot("Her right flank", flank, airlock, 55, [32000, 1500, -3000], [29500, 0, -2200], [0, 0, 0],
                 "linear"),
            shot("The airlock", airlock, end, 66, [7900, -7200, 1700], [6900, -5600, 1400], [4750, 3000, 1000],
                 "linear"),
            # One move from the first tick to the last, slowing all the way (50 units a tick at first, 30 at the cut
            # to her flank, 12 at the cut to the airlock), so that nothing jumps or changes pace at the cuts.
            move(0, end, "tug", "move_to", to={"dock": DOCK, "turn": "dock"}, ease="out"),
            # (She lies dark but for a lamp in her wound, until the airlock's come up as the Marrow nears. Its own
            # green is most of what shows of it against her; the red, on its far side, would only light her wall.)
            light(0, "port", 0),
            light(airlock, "starboard", 40),
            light(0, "airlock", 25, who="ark_lamps"),
            light(0, "flood", 0, who="ark_lamps"),
            light(700, "airlock", 100, 140, "ark_lamps"),
            light(airlock, "flood", 100, 70, "ark_lamps"),
            glow(0, 40),
            glow(airlock, 10),
            glow(dark, 0),
            clip("sound", flank, cue="effect.cockpit.ship_hum", row=1),
            fade(0, 70, "in"),
            fade(dark, end - dark, "out"),
        ],
    }


# ---- the first departure ------------------------------------------------------------------------------------------

def first_departure():
    """The tug backs off the airlock and turns out, the ark behind it, then the view from its wheelhouse as the drive
    begins. `args.to`, the system the journey is for, names the compass's mark."""
    out = {"of": "out", "at": [0, 0, 0]}
    return {
        "ticks": 665,
        "set": {"seed": 2, "system": {"at": "Harbour"}, "sky": {"stars": True, "dust": False},
                "bodies": [tug({"dock": DOCK, "turn": "dock"}),
                           # (Where it turns to and goes: a body that is not shown.)
                           body("out", "ships:tug", {"of": ARK, "at": [90000, 30000, 12000]}, shown=False),
                           ark_lamps()],
                "cameras": {"airlock": {"of": ARK, "at": [4600, 9000, 3200], "look_at": [3600, 600, 0], "fov": 55},
                            "behind": {"of": "tug", "at": [900, 3600, 700], "look_at": [0, 0, 0], "fov": 60}},
                "cockpits": SEAT},
        "clips": [
            cut(0, "airlock", "The airlock"),
            sound(0, "cockpit.ship_engines_start"),
            glow(0, 20),
            # (The flood that lit it goes out once it is clear, and the airlock's lamps go down behind it.)
            *sidelights(40),
            light(420, "flood", 0, 105, "ark_lamps"),
            light(420, "airlock", 30, 140, "ark_lamps"),
            # The last of the airlock's air, let go of as she parts from it.
            airlock_air(30, 100),
            airlock_air(50, 0, 50),
            # Off the airlock, then turned out, away from her.
            move(35, 210, "tug", "move_to", "Off the airlock", to={"dock": DOCK, "offset": [2400, 0, 500]},
                 ease="in_out"),
            move(245, 105, "tug", "face", "Turning out", toward="out"),
            cut(315, "behind", "From astern"),
            glow(350, 100),
            sound(350, "cockpit.pass_by"),
            move(350, 840, "tug", "move_to", "Away", to=out, ease="in", nose=True),
            instruments(560, speed=40, throttle=166,
                        compass={"from_arg": "to", "bearing": 0, "elevation": 0, "in_sight": True}),
            clip("values", 560, body="ark_lamps", values={"shown": False}),
            wheelhouse(560),
        ],
    }


# ---- the first sight of a system -----------------------------------------------------------------------------------

def first_sight():
    """The tug in the drive's rush, the place ahead as the rush falls away, then the wheelhouse. With `args.replaced`
    the game shows nothing of the tug coming out (it stands in its cockpit as the scene ends), so the scene shows it
    all; without, the cockpit shows the rush falling away after the scene, so the scene ends in the rush. `args.view`
    is the way the camera looks past the tug: "middle", or "left" or "right" for a place whose station is large and
    stands to that side, which is then seen whole beside the tug."""
    standing = {"arg": "replaced", "is": True}
    rushing = {"arg": "replaced", "is_not": True}
    return {
        "ticks": 525,
        "walk_args": [{"replaced": False, "view": "middle"}, {"replaced": True, "view": "middle"},
                      {"replaced": True, "view": "left"}, {"replaced": True, "view": "right"}],
        "set": {"seed": 3, "system": {"at": "trigger", "lamps": True}, "sky": {"stars": True, "dust": True},
                "bodies": [tug([0, -14000, 0])],
                "cameras": {"rush": {"of": "tug", "at": [-1500, 900, 420], "look_at": [0, 0, 0], "fov": 60,
                                     "motion": {"kind": "orbit", "degrees_per_second": 9}},
                            "ahead": {"of": "tug", "at": [420, -2300, 640], "look_at": [0, 2400, 0], "fov": 70,
                                      "motion": {"kind": "chase", "place_lag": 120, "turn_lag": 60}},
                            "ahead_left": {"of": "tug", "at": [-330, -2450, 640], "look_at": [-1060, 2400, 240],
                                           "fov": 76,
                                           "motion": {"kind": "chase", "place_lag": 120, "turn_lag": 60}},
                            "ahead_right": {"of": "tug", "at": [330, -2450, 640], "look_at": [1060, 2400, 240],
                                            "fov": 76,
                                            "motion": {"kind": "chase", "place_lag": 120, "turn_lag": 60}}},
                "cockpits": SEAT},
        "clips": [
            cut(0, "rush", "The rush"),
            clip("drive", 0, level=100, along="tug"),
            glow(0, 100),
            # (In the drive only its own fire lights it; its lamps come up as the place does.)
            *sidelights(20),
            light(0, "work", 0),
            light(0, "stern", 0),
            light(210, "work", 100, 70, when=standing),
            light(210, "stern", 100, 70, when=standing),
            sound(0, "drive.loop", when=rushing),
            sound(0, "drive.loop", 185, fade_out=10, when=standing),
            cut(175, "ahead", "The place ahead", when={"arg": "view", "is": "middle"}),
            cut(175, "ahead_right", "Ahead, to the right", when={"arg": "view", "is": "right"}),
            cut(175, "ahead_left", "Ahead, to the left", when={"arg": "view", "is": "left"}),
            # The tug comes out of the drive in the scene's picture.
            sound(175, "cockpit.drive_slowing", when=standing),
            clip("drive", 175, 105, when=standing, level=0, ease="out"),
            move(175, 245, "tug", "move_to", "Coming out", when=standing, to=[0, 0, 0], ease="out"),
            glow(280, 20, when=standing),
            glow(420, 0, when=standing),
            # The wheelhouse as the cockpit is then: still in the rush, as the drive's cockpit shows it, the slider
            # at its top (a speed past it is shown there) and no throttle's tick; or standing, the throttle at nothing.
            instruments(350, when=rushing, speed=1000000),
            wheelhouse(350, "Wheelhouse, in the rush", when=rushing),
            clip("end", 420, title="End, in the rush", when=rushing),
            instruments(455, when=standing, speed=0, throttle=0),
            wheelhouse(455, "Wheelhouse, standing", when=standing),
        ],
    }


# ---- home to Harbour with a loan aboard ----------------------------------------------------------------------------

def home_with_loan():
    """Out of the drive, in past the ark, to the airlock."""
    return {
        "ticks": 770,
        "set": {"seed": 4, "system": {"at": "Harbour"}, "sky": {"stars": True, "dust": True},
                "bodies": [tug({"dock": DOCK, "offset": [8000, -40000, 3000], "turn": "dock"}), ark_lamps()],
                "light": {"shade": 75},
                "cameras": {"behind": {"of": "tug", "at": [0, -1920, 432], "look_at": [0, 720, 0], "fov": 60,
                                       "motion": {"kind": "chase", "place_lag": 120, "turn_lag": 60}},
                            "flank": {"of": ARK, "at": [28000, 0, -2500], "look_at": [0, 0, 0], "fov": 55},
                            "airlock": {"of": ARK, "at": [7000, 5600, 1800], "look_at": [2700, 800, 0], "fov": 45}}},
        "clips": [
            cut(0, "behind", "Out of the drive"),
            clip("drive", 0, level=100, along="tug"),
            glow(0, 100),
            sound(0, "cockpit.drive_slowing"),
            clip("drive", 0, 105, level=0, ease="out"),
            move(0, 210, "tug", "move_to", "Slowing", to={"dock": DOCK, "offset": [5000, -22000, 1800], "turn": "dock"},
                 ease="out"),
            glow(70, 30),
            # (She has seen it come: the airlock is lit, and the flood comes up to meet it.)
            *sidelights(40),
            light(0, "flood", 0, who="ark_lamps"),
            light(420, "flood", 100, 140, "ark_lamps"),
            cut(210, "flank", "Past her flank"),
            move(210, 350, "tug", "move_to", "In past her",
                 to={"dock": DOCK, "offset": [0, -2500, 250], "turn": "dock"}, ease="in_out"),
            cut(560, "airlock", "The airlock"),
            move(560, 175, "tug", "move_to", "To the airlock", to={"dock": DOCK, "turn": "dock"}, ease="out"),
            glow(560, 10),
            glow(700, 0),
            fade(700, 70, "out"),
        ],
    }


# ---- leaving the Shoal ---------------------------------------------------------------------------------------------

def seen(x, y, z):
    """A place by how far to the right, ahead and up it is in the view the Fair wind's last shot looks: a way that has
    the light of a scene's bodies on its left, where the new sun is, and Harbour's world and sun out of the picture (a
    heading of 321 degrees and 40 down)."""
    return [(777 * x - 482 * y - 405 * z) // 1000, (629 * x + 595 * y + 500 * z) // 1000,
            (766 * z - 643 * y) // 1000]


BELLS = ("bell_above", "bell_below", "bell_left", "bell_right")


def leaving_the_shoal():
    """The ark, her sails spread, goes from Harbour: `args.outcome` "fair_wind" with the Marrow beside her and, last,
    the world she was bound for under its own sun; "cast_off" alone. The ark and the tug are of the set `ships` at a
    seventeenth of their size (no set takes the ark at her own), seen as near as makes them as large; the system's
    world and sun are in its sky and look the same from anywhere. (The tug keeps well on the eye's side of her in each
    shot, clear of her sails and her line: beside her it is a speck.)"""
    fair = {"arg": "outcome", "is_not": "cast_off"}
    alone = {"arg": "outcome", "is": "cast_off"}
    # (The new world and sun: no system of the game is there, so the two are models, as far off as makes them look as
    # large as a system's own. The turns are those of the bodies as the last shot shows them.)
    turned = {"heading": 16, "pitch": -21, "roll": -32}

    def onward(ahead):
        return {"of": "ark", "at": [0, ahead, 0]}

    # (Each shot's camera stands on a rig, a body not shown, which is put at its place as the shot starts; so the
    # camera stands still in the world while the ark goes on. It looks at the ark wherever she goes.)
    def rig(name, at=(0, 0, 0)):
        return body(name, "ships:tug", list(at), shown=False)

    def on_rig(name, fov):
        return {"of": name, "at": [0, 0, 0], "look": "ark", "fov": fov}

    def put_rig(at, name, offset):
        return move(at, 1, name, "place", to={"of": "ark", "at": offset})

    return {
        "ticks": 1821,
        "walk_args": [{"outcome": "fair_wind"}, {"outcome": "cast_off"}],
        "set": {"seed": 5, "system": {"at": "Harbour", "hide": [ARK]}, "sky": {"stars": True, "dust": False},
                "light": {"shade": 75},
                "bodies": [
                    body("ark", "ships:ark_unfurled", [0, 0, 0], kind="ship", owner="none"),
                    body("tug", "ships:tug_beside_ark", [0, 1300, 0], kind="ship", owner="player", shown=False),
                    # (She goes away from the sun: seen from ahead of her, the sun is behind her. The second of
                    # these two, at her middle, turns to the first, which is toward the sun.)
                    body("sunward_sun", "ships:tug", {"toward": "sys.sun", "distance": 4000000}, shown=False),
                    body("sunward", "ships:tug", {"of": "ark", "at": [0, 0, 0]}, shown=False),
                    body("far_world", "ships:far_world", seen(13000, 124300, 5500), turn=[141, 24, -8], shown=False),
                    body("far_sun", "ships:far_sun", seen(-4130, 9960, 650), turn=[110, 36, -20], shown=False),
                    rig("before_rig"), rig("astern_rig"), rig("arrive_rig", seen(750, -3900, 700)),
                ],
                # (The first is the view until a shot is cut to, while the picture is still black.)
                "cameras": {"opening": {"at": [0, 0, 0], "look_at": [0, 1000, 0], "fov": 60},
                            "before": on_rig("before_rig", 50), "astern": on_rig("astern_rig", 45),
                            "arrive": on_rig("arrive_rig", 52)}},
        "clips": [
            cut(0, "opening", "Black"),
            # (Her four bells, cold until now, light as she gets under way.)
            *[one for bell in BELLS for one in (light(0, bell, 0, who="ark"), light(140, bell, 100, 210, "ark"))],
            fade(0, 70, "in"),
            move(0, 1, "sunward", "face", toward="sunward_sun"),
            move(1, 1, "ark", "face_place", toward={"of": "sunward", "at": [0, -4000000, 0]}),
            clip("values", 3, when=fair, body="tug", values={"shown": True}),
            move(3, 417, "tug", "follow", "Beside her", when=fair, of="ark", offset=[-670, 3050, 270]),
            sound(3, "drive.run", 1117, fade_out=140),
            put_rig(3, "before_rig", [-1400, 4200, 600]),
            cut(3, "before", "Before her"),
            # (Timed over 6 seconds, and cut off by the next shot 3 ticks before its end.)
            move(3, 417, "ark", "move_to", "Under way", over=420, to=onward(700), ease="in"),
            put_rig(420, "astern_rig", [-600, -3400, 900]),
            cut(420, "astern", "Astern"),
            move(420, 700, "tug", "follow", "Beside her, astern", when=fair, of="ark", offset=[-670, -2160, 770]),
            move(420, 700, "ark", "move_to", "Going", to=onward(9000), ease="in"),
            fade(980, 140, "out"),
            clip("end", 1120, title="End, cast off", when=alone),
            # Fair wind: she comes to the world she was bound for.
            move(1120, 1, "ark", "place", when=fair, to=[0, 0, 0], **turned),
            move(1120, 1, "tug", "place", when=fair, to=seen(730, -2800, 250), **turned),
            clip("values", 1120, when=fair, body="far_world", values={"shown": True}),
            clip("values", 1120, when=fair, body="far_sun", values={"shown": True}),
            move(1121, 700, "ark", "move_to", "Arriving", when=fair, to=onward(900), ease="linear"),
            move(1121, 700, "tug", "move_to", "Arriving", when=fair, to={"of": "tug", "at": [0, 900, 0]},
                 ease="linear"),
            clip("camera", 1121, title="Coming in", when=fair, camera="arrive"),
            clip("fade", 1121, 140, when=fair, fade="in", to="black"),
            clip("fade", 1681, 140, when=fair, fade="out", to="black"),
        ],
    }


SCENES = {"ark_at_harbour": ark_at_harbour, "first_departure": first_departure, "first_sight": first_sight,
          "home_with_loan": home_with_loan, "leaving_the_shoal": leaving_the_shoal}


# ---- making them ---------------------------------------------------------------------------------------------------

class Refused(Exception):
    pass


class Studio:
    """The studio on one pack: its changes are held until `save`."""

    def __init__(self, program, pack):
        self.program = subprocess.Popen([program, "--by", MADE_BY, pack, "session"], stdin=subprocess.PIPE,
                                        stdout=subprocess.PIPE, encoding="utf-8")

    def __call__(self, command, **args):
        try:
            self.program.stdin.write(json.dumps({"command": command, "args": args}) + "\n")
            self.program.stdin.flush()
            line = self.program.stdout.readline()
        except OSError:
            line = ""
        if not line:
            sys.exit("starspeed-studio stopped before it answered the command %s." % command)
        answer = json.loads(line)
        if not answer["ok"]:
            raise Refused(answer["error"])
        return answer["result"]

    def close(self):
        try:
            self.program.stdin.close()
        except OSError:
            pass  # (it stopped by itself, which has been said)
        self.program.wait()


def make(studio, scene, tables, replace):
    """Holds the scene as the tables above have it."""
    studio("timeline.new", scene=scene, tempo=TEMPO, beats=beats(tables["ticks"]), made_by=MADE_BY, replace=replace)
    # (A new timeline for a set with cameras begins with a cut to one; one made again has the clips it had.)
    for one in studio("timeline.show", scene=scene)["timeline"]["clips"]:
        studio("clip.remove", scene=scene, id=one["id"])
    path = "scenes/3d/%s.json" % scene
    for key, value in tables["set"].items():
        studio("set.set", file=path, at=key, value=value)
    studio("timeline.set", scene=scene, walk_args=tables.get("walk_args"))
    for one in tables["clips"]:
        studio("clip.add", scene=scene, clip=one)
    studio("timeline.made", scene=scene)


def held(studio, scene):
    """The scene as the studio has it: its set, and its timeline without what the script's own mark says."""
    timeline = studio("timeline.show", scene=scene)["timeline"]
    timeline.pop("made_print", None)
    return {"set": studio("scene.show", scene=scene)["set"], "timeline": timeline}


def differences(now, made, at=""):
    """Each value that is not the same, by its place (a clip by its number)."""
    if isinstance(now, dict) and isinstance(made, dict):
        for key in list(now) + [k for k in made if k not in now]:
            yield from differences(now.get(key), made.get(key), "%s/%s" % (at, key))
    elif isinstance(now, list) and isinstance(made, list) and any(isinstance(v, dict) for v in now + made):
        name = lambda v, i: str(v.get("id", i)) if isinstance(v, dict) else str(i)
        yield from differences({name(v, i): v for i, v in enumerate(now)},
                               {name(v, i): v for i, v in enumerate(made)}, at)
    elif now != made:
        yield "%s\n    in the pack:   %s\n    in the script: %s" % (
            at.lstrip("/"), *("nothing" if v is None else json.dumps(v) for v in (now, made)))


def build(program, pack, scene, name, replace):
    """Makes the scene `scene` of the tables under the name `name`: whether it could be made."""
    tables = SCENES[scene]()
    studio = Studio(program, pack)
    try:
        before = None
        for one in studio("pack.list", kind="scenes")["scenes"]:
            if one["name"] == name and one.get("script") == "scripts/studio/%s.lua" % name:
                before = held(studio, name)
        try:
            make(studio, name, tables, replace)
        except Refused as why:
            print(why, file=sys.stderr)
            if before and before["timeline"].get("made_by") == MADE_BY:
                # (Made again without saving, only to compare.)
                make(studio, name, tables, True)
                print("\nWith this script that is --replace, or --as NAME. What differs:\n", file=sys.stderr)
                for one in differences(before, held(studio, name)):
                    print(one, file=sys.stderr)
            studio("discard")
            return False
        if held(studio, name) == before:
            studio("discard")
            print("The scene %s is as this script makes it: nothing was written." % name)
            return True
        problems = studio("save")["problems"]
        print("Wrote the scene %s." % name)
        for problem in problems:
            print(problem)
        return True
    except Refused as why:
        print(why, file=sys.stderr)
        return False
    finally:
        studio.close()


def main():
    parser = argparse.ArgumentParser(description="Makes the game's 3D scenes through starspeed-studio.")
    parser.add_argument("scenes", nargs="*", metavar="SCENE", help="which: %s (default: all)" % ", ".join(SCENES))
    parser.add_argument("--pack", default=GAME, help="the game's directory (default: this one)")
    parser.add_argument("--studio", default="starspeed-studio", help="the starspeed-studio program")
    parser.add_argument("--as", dest="name", metavar="NAME", help="make the one scene under another name")
    parser.add_argument("--replace", action="store_true", help="lose the changes made in the studio since")
    args = parser.parse_args()
    unknown = [s for s in args.scenes if s not in SCENES]
    if unknown:
        sys.exit("There is no scene named '%s'. This script makes these scenes: %s." % (unknown[0], ", ".join(SCENES)))
    if args.name and len(args.scenes) != 1:
        sys.exit("With --as, name the one scene to make under that name, for example "
                 "--as departure_from_script first_departure.")
    if not shutil.which(args.studio):
        sys.exit("The program '%s' was not found. Build starspeed-studio and name it, for example "
                 "--studio build/linux-release/app/starspeed-studio." % args.studio)
    made = [build(args.studio, args.pack, scene, args.name or scene, args.replace)
            for scene in args.scenes or SCENES]
    return 0 if all(made) else 1


if __name__ == "__main__":
    sys.exit(main())
