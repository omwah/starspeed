"""Makes the Warden's sprite of the frames bridge_warden.py renders.

    bridge_warden_sheet.py <rendered frames> <game dir>      # sprites/bridge_warden.png and .json"""
import json
import os
import sys

sys.dont_write_bytecode = True
HERE = os.path.dirname(os.path.abspath(__file__))
sys.path[:0] = [HERE, os.path.join(HERE, "lib"), os.path.dirname(HERE)]
import numpy as np  # noqa: E402
from PIL import Image  # noqa: E402
from scipy.ndimage import gaussian_filter  # noqa: E402

import quantise as Q  # noqa: E402
from warden_frames import FRAMES, KINDS, REST, TURN_TICKS, TURNS  # noqa: E402

P = Q.pal()
BOX, FEET, HEAD = (300, 450), (150, 385), (150, 40)      # of a rendered frame
SIDE, ACROSS = 45, 19    # what a cell leaves off at a frame's left and right, where nothing is; cells in a row
SHADOW = P["ramps"]["grey"][0]


def blue(size=64, seed=7):
    """Noise with no low frequencies (0 to 1, it tiles), as the pilots' sheets have it."""
    a = np.random.default_rng(seed).random((size, size))
    for _ in range(12):
        a = a - gaussian_filter(a, 1.6, mode="wrap")
        a = a.ravel().argsort().argsort().reshape(size, size) / (size * size)
    return a


GRAIN = blue()
COLOURS = np.array(P["colours"], dtype=np.float32) / 255
LIGHT = Q.oklab(COLOURS)[:, 0]
BROWN = Q.entries(P, only=["paint"]) + Q.entries(P, only=["vellid"])[13:]      # (mixed of all the ramps, tan comes out speckled blue and orange)


def browns(rgb, least=.022):
    """Where the picture is brown, tan or cream, and at the least so strongly: the glaze of the mask and the limbs."""
    lab = Q.oklab(rgb)
    hue, much = np.degrees(np.arctan2(lab[..., 2], lab[..., 1])), np.hypot(lab[..., 1], lab[..., 2])
    return (hue > 42) & (hue < 100) & (much > least) & (much < .125)


def mixed(rgb, grain, parts=4, strength=.6, allowed=None):
    """Entries whose fine mixture comes near a colour the palette lacks (the grey-green of the coat, the ivory of the enamel in
    shade): of each pixel, `parts` entries that together make up for each other's error, one of them taken by the grain."""
    off, got = np.zeros_like(rgb), []
    for _ in range(parts):
        e = Q.quantise(np.clip(rgb + off * strength, 0, 1), allowed, dither=0, p=P)
        off += rgb - COLOURS[e]
        got.append(e)
    got = np.stack(got, -1)
    got = np.take_along_axis(got, LIGHT[got].argsort(-1, kind="stable"), -1)
    return np.take_along_axis(got, np.clip(grain * parts, 0, parts - 1).astype(int)[..., None], -1)[..., 0]


def frame(src, name):
    a = np.asarray(Image.open(os.path.join(src, name + ".png")).convert("RGBA"), np.float32) / 255
    h, w = a.shape[0] // 2, a.shape[1] // 2
    a = np.concatenate([a[..., :3] * a[..., 3:], a[..., 3:]], -1)[:h * 2, :w * 2].reshape(h, 2, w, 2, 4).mean((1, 3))
    a = np.pad(a, ((0, BOX[1] - h), (0, 0), (0, 0)))      # (the picture's edge cuts the box's empty foot off)
    rgb, a = a[..., :3] / np.maximum(a[..., 3:], 1e-3), a[..., 3]
    h, w = a.shape
    grain = np.tile(GRAIN, (h // 64 + 1, w // 64 + 1))[:h, :w] - .5
    rgb = np.clip(rgb, 0, 1)
    idx = np.where(browns(rgb), mixed(rgb, grain + .5, 2, .8, BROWN), mixed(rgb, grain + .5))
    y, x = np.mgrid[0:h, 0:w]
    out = np.hypot((x - FEET[0]) / 66.0, (y - FEET[1] - 2) / 19.0)
    shadow = np.where(out + .45 * (grain + .5) < 1.0, SHADOW, 0)
    f = np.where(a < .5, shadow, idx).astype(np.uint8)
    if f[:, :SIDE].any() or f[:, -SIDE:].any():
        raise SystemExit("%s: wider than a cell of the sheet" % name)
    return f[:, SIDE:-SIDE]


def main():
    src, game = sys.argv[1:3]
    os.makedirs(os.path.join(game, "sprites"), exist_ok=True)
    w, h = BOX[0] - 2 * SIDE, BOX[1]
    feet, head = [FEET[0] - SIDE, FEET[1]], [HEAD[0] - SIDE, HEAD[1]]
    sheet = np.zeros((h * -(-len(FRAMES) // ACROSS), w * ACROSS), dtype=np.uint8)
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
    Q.write_indexed(os.path.join(game, "sprites", "bridge_warden.png"), sheet, P)
    with open(os.path.join(game, "sprites", "bridge_warden.json"), "w", encoding="utf-8") as f:
        f.write('{\n  "format": 1,\n  "sheet": "bridge_warden.png",\n  "frames": [\n    %s\n  ],\n  "tags": {\n    %s\n  },\n'
                '  "points": {"head": {"at": %s}},\n  "hit": "pixels"\n}\n' % (
                    ",\n    ".join(json.dumps(v) for v in frames), ",\n    ".join("%s: %s" % (json.dumps(n), json.dumps(t)) for n, t in tags.items()), json.dumps(head)))


if __name__ == "__main__":
    main()
