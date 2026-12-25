"""The four speakers as sprites: the frames each figure's sheet already has, cut into the tag it plays
while it is silent and the tag it plays while it speaks.

    python3 tools/speaker_sprites.py .          # writes sprites/<speaker>.json and scenes/2d/<speaker>.json
    python3 tools/speaker_sprites.py --check .  # exits 1 if they are not what this would write

The sheets (sprites/<speaker>.png) are the renders pictures.py (the Warden's: warden_body/call_warden_sheet.py) packs: this script reads none of their
pixels and writes none. It writes for each of the Warden, the Vellid keeper, the Orrow smith and the
Sesh rider:

- `sprites/<speaker>.json`: the sprite. Its frames are cut from the sheet where the figure's own file
  (warden_call.py, vellid.py, orrow.py, sesh.py) puts them, `COLUMNS` (the Warden's) or four to a row. A
  figure's LOOP, the one long turn it used to play whatever was said, is split in two: `idle` is the
  loop with the frames whose jaw is open taken out, `talk` the loop with only those. A run of one frame
  is one frame of the sprite, shown as long as the run was. A frame the loop never shows (the Vellid's
  `affront`, the Orrow's `wronged`, the Sesh's `sulk`) is in neither. The Warden has no such
  loop: warden_call.py gives the frames and the ticks of both its tags.
- `scenes/2d/<speaker>.json`: the speaker (kind "sprite") a conversation's `pan` names, its sprite put
  where the figure stood before, on a scene of the screen's size.

Time: the loop showed each of its entries for TICKS steps of the talk's scene, and the scene took a
step at every other tick of an 18.2065 Hz clock (two of them are 1400000 / 182065 of the game's 70 Hz
ticks). Each frame of a tag ends at the game's tick nearest to where its run ended, counted from the
tag's start (a half rounded up), so a tag plays as long as its part of the loop did and nothing
drifts. Standard library only.
"""
import json
import os
import sys

sys.dont_write_bytecode = True
HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)  # (python3 -I leaves the script's own directory out)
import orrow  # noqa: E402
import places  # noqa: E402
import sesh  # noqa: E402
import vellid  # noqa: E402
import warden_call  # noqa: E402

# The speakers: the figure's file, the name the scene gives it, its people's number and its terrain.
SPEAKERS = {"vellid": (vellid, "Vellid", 2, "lectern"), "orrow": (orrow, "Orrow", 3, "anvil"),
            "sesh": (sesh, "Sesh", 4, "shepherd"), "warden": (warden_call, "Warden", 5, "bridge")}
ACROSS = 4  # frames side by side on a sheet but the Warden's
# A scene's step in the game's ticks is STEP_TICKS / STEP_PER (two ticks of the 18.2065 Hz clock).
STEP_TICKS, STEP_PER = 2 * 700000, 182065
# How long a speaker talks for a node's words: the engine's own (docs/modding/experimental/sprites.md).
TALK_TICKS = {"least": 70, "per_letter": 4, "most": 1400}


def kinds(figure):
    """The frames of the sheet that `idle` plays and those `talk` plays: those the loop shows, by
    whether the pose's jaw is open."""
    shown = set(figure.LOOP)
    jaw = [pose.get("jaw", 0.0) for _, pose in figure.FRAMES]
    idle = sorted(k for k in shown if jaw[k] == 0)
    talk = sorted(k for k in shown if jaw[k] > 0)
    return idle, talk


def runs(loop, keep):
    """The loop's entries whose frame is in `keep`, in order, as runs of one frame: (frame, entries)."""
    out = []
    for frame in loop:
        if frame not in keep:
            continue
        if out and out[-1][0] == frame:
            out[-1][1] += 1
        else:
            out.append([frame, 1])
    return out


def game_ticks(steps):
    """The game's ticks nearest to `steps` steps of the scene (a half rounded up)."""
    return (steps * STEP_TICKS + STEP_PER // 2) // STEP_PER


def place(figure):
    """The part of the terrain's picture a figure's frames are: (x, y, width, height). The Warden, seen from nearer, has
    its own."""
    return getattr(figure, "PLACE", None) or tuple(v * 2 for v in places.TALK["figure"])


def cells(figure):
    """Where each frame of the sheet is: [x, y, width, height]."""
    _, _, fw, fh = place(figure)
    across = getattr(figure, "COLUMNS", ACROSS)
    count = len(figure.FRAMES)
    return [[(k % across) * fw, (k // across) * fh, fw, fh] for k in range(count)]


def sprite(name):
    """The sprite of a speaker, as sprites/<name>.json holds it."""
    figure = SPEAKERS[name][0]
    cut = cells(figure)
    frames, tags = [], {}
    if figure is warden_call:                                     # (its turns are written out, in the game's ticks)
        for tag, turn in (("idle", figure.idle()), ("talk", figure.talk())):
            tags[tag] = {"from": len(frames), "to": len(frames) + len(turn) - 1}
            frames += [{"cut": cut[frame], "ticks": ticks} for frame, ticks in turn]
        return {"format": 1, "sheet": name + ".png", "frames": frames, "tags": tags}
    for tag, keep in zip(("idle", "talk"), kinds(figure)):
        first, steps = len(frames), 0
        for frame, entries in runs(figure.LOOP, set(keep)):
            ticks = game_ticks(steps + entries * figure.TICKS) - game_ticks(steps)
            steps += entries * figure.TICKS
            frames.append({"cut": cut[frame], "ticks": ticks})
        tags[tag] = {"from": first, "to": len(frames) - 1}
    return {"format": 1, "sheet": name + ".png", "frames": frames, "tags": tags}


def scene(name):
    """The speaker a conversation names, as scenes/2d/<name>.json holds it."""
    figure, spoken, species, terrain = SPEAKERS[name]
    fx, fy, _, _ = place(figure)
    return {"kind": "sprite", "speaker": spoken, "species": species, "terrain": terrain, "sprite": name,
            "at": [fx, fy], "space": [1920, 1080], "idle": "idle", "talk": "talk", "talk_ticks": dict(TALK_TICKS)}


def sprite_text(record):
    """The sprite's text: one frame to a line."""
    lines = ["{", ' "format": %d,' % record["format"], ' "sheet": %s,' % json.dumps(record["sheet"]), ' "frames": [']
    lines += ["  %s%s" % (json.dumps(f), "," if k + 1 < len(record["frames"]) else "") for k, f in enumerate(record["frames"])]
    lines += [" ],", ' "tags": %s' % json.dumps(record["tags"]), "}"]
    return "\n".join(lines) + "\n"


def scene_text(record):
    return json.dumps(record, indent=1) + "\n"


def files(name):
    """The files written for a speaker: (path under the game, text)."""
    return [("sprites/%s.json" % name, sprite_text(sprite(name))), ("scenes/2d/%s.json" % name, scene_text(scene(name)))]


def write(game, name):
    """Writes a speaker's sprite and scene under `game`."""
    for path, text in files(name):
        os.makedirs(os.path.dirname(os.path.join(game, path)), exist_ok=True)
        with open(os.path.join(game, path), "w") as f:
            f.write(text)


def main():
    check = sys.argv[1:2] == ["--check"]
    args = sys.argv[2:] if check else sys.argv[1:]
    if len(args) != 1:
        sys.exit(__doc__)
    game = args[0]
    stale = []
    for name in SPEAKERS:
        if not check:
            write(game, name)
            continue
        for path, text in files(name):
            try:
                with open(os.path.join(game, path)) as f:
                    there = f.read()
            except OSError:
                there = None
            if there != text:
                stale.append(path)
    for path in stale:
        print("%s is not what tools/speaker_sprites.py writes" % path)
    sys.exit(1 if stale else 0)


if __name__ == "__main__":
    main()
