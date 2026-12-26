#!/usr/bin/env python3
"""Makes the first scene of a new game, ark_at_harbour, as a starspeed-studio timeline: the set file
scenes/3d/ark_at_harbour.json and the script scripts/studio/ark_at_harbour.lua. Every change goes through the studio's
own commands, so the scene opens in its window like any other:

    starspeed-studio games/long_ebb window scene=ark_at_harbour

Usage, from the game's directory (the studio is found on the PATH unless it is named):

    python3 tools/opening_scene.py [--studio PROGRAM] [--as NAME] [--replace] [PACK]

Run again with nothing changed, it writes nothing. Changes made in the studio's window since are kept: the script
then stops, writes nothing and prints each difference between the scene as it is and as the script makes it, to be
copied into the tables below. --replace makes the scene again and loses those changes; --as NAME makes it under
another name (ark_from_script, say) to look at beside the changed one. After a run that wrote something, or a change
in the window, run tools/pictures_ledger.py. Standard library only."""
import argparse
import json
import os
import shutil
import subprocess
import sys

GAME = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
MADE_BY = "tools/opening_scene.py"
SCENE = "ark_at_harbour"

# One beat is a second (70 ticks), so the beats below are seconds.
TEMPO = 60
ARK_FLANK = 7   # the cut to her right side
AIRLOCK = 13    # the cut to the airlock
DARK = 16       # the Marrow is at the airlock's mark in all but name; the picture begins to go
END = 17        # docked, and black

# The Patient Hand is Harbour's second body. Every camera place is measured from her middle: right, ahead (her bow)
# and up, 24 units to a metre.
ARK = "sys.second"

SET = {"seed": 1, "system": {"at": "Harbour"}, "sky": {"stars": True, "dust": False}}
# The Marrow starts 30,000 units astern of the airlock and 18,000 off it, already turned as she docks: her line passes
# outside the ark's drive block and her ring.
BODIES = {
    "tug": {"model": "ships:tug", "kind": "ship", "owner": "player",
            "at": {"dock": ARK + ".dock", "offset": [18000, -30000, -4010], "turn": "dock"}},
}


def shot(title, at, until, fov, start, end, look_at, ease, level=False):
    """A camera that goes from `start` to `end` over the beats `at` to `until`, looking at `look_at`. `level`: the picture
    is level with the world, not with the ark (she lies a little nose up)."""
    return {"at": at, "beats": until - at, "kind": "camera_move", "title": title, "movement": "starspeed.camera_push_in", "version": 1,
            "params": {"target": ARK, "from": start, "to": end, "look_at": look_at, "level": level, "fov": fov,
                       "ease": ease}}


CLIPS = [
    # Three shots. All of her on the left with her sun past her bow, the world on the right, and the Marrow coming in
    # between the two; her right flank whole, the Marrow passing up it; the airlock from astern, the sun over her bow.
    shot("Her, the sun and the world", 0, ARK_FLANK, 62, [23095, -47500, 950], [21095, -41500, 1450], [8300, 20000, 700], "in_out", level=True),
    shot("Her right flank", ARK_FLANK, AIRLOCK, 55, [32000, 1500, -3000], [29500, 0, -2200], [0, 0, 0], "linear"),
    shot("The airlock", AIRLOCK, END, 66, [7900, -7200, 1700], [6900, -5600, 1400], [4750, 3000, 1000], "linear"),
    # One move from the first tick to the last, slowing all the way (50 units a tick at first, 30 at the cut to her
    # flank, 12 at the cut to the airlock), so that nothing jumps or changes pace at the cuts.
    {"at": 0, "beats": END, "kind": "move", "body": "tug", "movement": "starspeed.move_to", "version": 1,
     "params": {"to": {"dock": ARK + ".dock", "turn": "dock"}, "ease": "out"}},
    {"at": 0, "kind": "glow", "body": "tug", "level": 40},
    {"at": AIRLOCK, "kind": "glow", "body": "tug", "level": 10},
    {"at": DARK, "kind": "glow", "body": "tug", "level": 0},
    {"at": ARK_FLANK, "kind": "sound", "cue": "effect.cockpit.ship_hum", "row": 1},
    {"at": 0, "beats": 1, "kind": "fade", "fade": "in", "to": "black"},
    {"at": DARK, "beats": END - DARK, "kind": "fade", "fade": "out", "to": "black"},
]


class Refused(Exception):
    pass


class Studio:
    """The studio on one pack: its changes are held until `save`."""

    def __init__(self, program, pack):
        self.program = subprocess.Popen([program, "--by", MADE_BY, pack, "session"], stdin=subprocess.PIPE,
                                        stdout=subprocess.PIPE, encoding="utf-8")

    def __call__(self, command, **args):
        self.program.stdin.write(json.dumps({"command": command, "args": args}) + "\n")
        self.program.stdin.flush()
        line = self.program.stdout.readline()
        if not line:
            sys.exit("starspeed-studio stopped before it answered the command %s." % command)
        answer = json.loads(line)
        if not answer["ok"]:
            raise Refused(answer["error"])
        return answer["result"]

    def close(self):
        self.program.stdin.close()
        self.program.wait()


def make(studio, scene, replace):
    """Holds the scene as the tables above have it."""
    studio("timeline.new", scene=scene, tempo=TEMPO, beats=END, made_by=MADE_BY, replace=replace)
    # A new timeline comes with a camera of its own and a cut to it, which this scene has no use for.
    for clip in studio("timeline.show", scene=scene)["timeline"]["clips"]:
        studio("clip.remove", scene=scene, id=clip["id"])
    for camera in studio("scene.show", scene=scene)["set"].get("cameras", {}):
        studio("scene.remove_camera", scene=scene, id=camera)
    path = "scenes/3d/%s.json" % scene
    for key, value in SET.items():
        studio("set.set", file=path, at=key, value=value)
    for body, values in BODIES.items():
        studio("scene.set_body", scene=scene, id=body, values=values)
    for clip in CLIPS:
        studio("clip.add", scene=scene, clip=clip)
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


def main():
    parser = argparse.ArgumentParser(description="Makes the scene ark_at_harbour through starspeed-studio.")
    parser.add_argument("pack", nargs="?", default=GAME, help="the game's directory (default: this one)")
    parser.add_argument("--studio", default="starspeed-studio", help="the starspeed-studio program")
    parser.add_argument("--as", dest="scene", default=SCENE, metavar="NAME", help="make it under another name")
    parser.add_argument("--replace", action="store_true", help="lose the changes made in the studio since")
    args = parser.parse_args()
    if not shutil.which(args.studio):
        sys.exit("The program '%s' was not found. Build starspeed-studio and name it, for example "
                 "--studio build/linux-release/app/starspeed-studio." % args.studio)
    studio = Studio(args.studio, args.pack)
    try:
        before = None
        for one in studio("pack.list", kind="scenes")["scenes"]:
            if one["name"] == args.scene and one.get("script") == "scripts/studio/%s.lua" % args.scene:
                before = held(studio, args.scene)
        try:
            make(studio, args.scene, args.replace)
        except Refused as why:
            print(why, file=sys.stderr)
            if before and before["timeline"].get("made_by") == MADE_BY:
                # (Made again without saving, only to compare.)
                make(studio, args.scene, True)
                print("\nWith this script that is --replace, or --as NAME. What differs:\n", file=sys.stderr)
                for one in differences(before, held(studio, args.scene)):
                    print(one, file=sys.stderr)
            studio("discard")
            return 1
        if held(studio, args.scene) == before:
            studio("discard")
            print("The scene %s is as this script makes it: nothing was written." % args.scene)
            return 0
        problems = studio("save")["problems"]
        print("Wrote the scene %s." % args.scene)
        for problem in problems:
            print(problem)
        return 0
    except Refused as why:
        print(why, file=sys.stderr)
        return 1
    finally:
        studio.close()


if __name__ == "__main__":
    sys.exit(main())
