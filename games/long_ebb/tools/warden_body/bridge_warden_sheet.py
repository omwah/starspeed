"""Makes the Warden's sprite of the frames bridge_warden.py renders.

    bridge_warden_sheet.py <rendered frames> <game dir>      # sprites/bridge_warden.png and .json

The sheet is in full colour, the figure over its own soft shadow."""
import json
import os
import sys

sys.dont_write_bytecode = True
HERE = os.path.dirname(os.path.abspath(__file__))
sys.path[:0] = [HERE, os.path.join(HERE, "lib"), os.path.dirname(HERE)]
import numpy as np  # noqa: E402
from PIL import Image  # noqa: E402

import full_colour  # noqa: E402
from warden_frames import FRAMES, KINDS, REST, TURN_TICKS, TURNS  # noqa: E402

BOX, FEET, HEAD = (300, 450), (150, 385), (150, 40)      # of a rendered frame
SIDE, ACROSS = 45, 19    # what a cell leaves off at a frame's left and right, where nothing is; cells in a row
REACH = 100, 40          # how far from the feet a shadow goes


def frame(src, name):
    a = np.asarray(Image.open(os.path.join(src, name + ".png")).convert("RGBA"), np.float32) / 255
    h, w = a.shape[0] // 2, a.shape[1] // 2
    a = np.concatenate([a[..., :3] * a[..., 3:], a[..., 3:]], -1)[:h * 2, :w * 2].reshape(h, 2, w, 2, 4).mean((1, 3))
    a = np.pad(a, ((0, BOX[1] - h), (0, 0), (0, 0)))      # (the picture's edge cuts the box's empty foot off)
    rgb, a = a[..., :3] / np.maximum(a[..., 3:], 1e-3), a[..., 3]
    under = full_colour.shadow(os.path.join(src, name + ".shadow.png"), BOX, FEET, REACH)
    f = full_colour.over(rgb, a, under)
    if f[:, :SIDE].any() or f[:, -SIDE:].any():
        raise SystemExit("%s: wider than a cell of the sheet" % name)
    return f[:, SIDE:-SIDE]


def main():
    src, game = sys.argv[1:3]
    os.makedirs(os.path.join(game, "sprites"), exist_ok=True)
    w, h = BOX[0] - 2 * SIDE, BOX[1]
    feet, head = [FEET[0] - SIDE, FEET[1]], [HEAD[0] - SIDE, HEAD[1]]
    sheet = np.zeros((h * -(-len(FRAMES) // ACROSS), w * ACROSS, 4), dtype=np.uint8)
    frames, tags, turns = [], {}, {}
    for k, name in enumerate(FRAMES):
        x, y = k % ACROSS * w, k // ACROSS * h
        sheet[y:y + h, x:x + w] = frame(src, name)
        if name.startswith("turn_"):
            turns.setdefault(name[5:8], []).append({"cut": [x, y, w, h], "origin": feet, "ticks": TURN_TICKS})
            continue
        what, way, step = name.split("_")
        frames.append({"cut": [x, y, w, h], "origin": feet, "ticks": KINDS[what][int(step)]})
        t = tags.setdefault("%s_%s" % (what, way), {"from": len(frames) - 1})
        t["to"] = len(frames) - 1
        if way == "e":
            t["mirror_as"] = what + "_w"
        if what == "stand" and step == "0":
            still = [x, y, w, h]
        if what not in ("stand", "walk") and int(step) == len(KINDS[what]) - 1:      # and it rests: the standing frame again
            frames.append({"cut": still, "origin": feet, "ticks": REST})
            t["to"] += 1
    for t in TURNS:                                       # a turn, its way back (the same cells), and both to the west
        a, b = t.split("_")
        for tag, run in (("turn_%s_%s" % (a, b), turns[t]), ("turn_%s_%s" % (b, a), turns[t][::-1])):
            tags[tag] = {"from": len(frames), "to": len(frames) + len(run) - 1, "mirror_as": tag.replace("_e", "_w")}
            frames += run
    full_colour.write(os.path.join(game, "sprites", "bridge_warden.png"), sheet)
    with open(os.path.join(game, "sprites", "bridge_warden.json"), "w", encoding="utf-8") as f:
        f.write('{\n  "format": 1,\n  "sheet": "bridge_warden.png",\n  "frames": [\n    %s\n  ],\n  "tags": {\n    %s\n  },\n'
                '  "points": {"head": {"at": %s}},\n  "hit": "pixels"\n}\n' % (
                    ",\n    ".join(json.dumps(v) for v in frames), ",\n    ".join("%s: %s" % (json.dumps(n), json.dumps(t)) for n, t in tags.items()), json.dumps(head)))


if __name__ == "__main__":
    main()
