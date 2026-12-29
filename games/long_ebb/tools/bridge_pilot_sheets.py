"""Makes the pilots' sprites of the frames bridge_pilots.py renders.

    bridge_pilot_sheets.py <rendered frames> <game dir>      # sprites/bridge_pilot_<n>.png, _dyes.png and .json, pilot_schemes.json
    bridge_pilot_sheets.py <rendered frames> --schemes <png> # a picture of every pilot in every scheme

The sheets are in full colour, each figure over its own soft shadow. The three colours a scheme changes are told by a
mask beside the sheet (`_dyes.png`): sixteen shades each, on entries nothing else of the pilots uses: 144 to 159 the
first, 128 to 143 the second, 112 to 127 the third. On the sheet those pixels have the colours of these entries, or lie
between two of them. A scheme is a table of 256 entries that puts those 48 on other entries of the palette and leaves
the rest as they are, so one sheet serves every scheme."""
import json
import os
import re
import sys

sys.dont_write_bytecode = True
HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import numpy as np  # noqa: E402
from PIL import Image, ImageDraw, ImageFont  # noqa: E402
from scipy.ndimage import gaussian_filter  # noqa: E402

import full_colour  # noqa: E402
import quantise as Q  # noqa: E402
from pilot_frames import FRAMES, KINDS, REST, TURNING, WALK  # noqa: E402

P = Q.pal()
COLOURS = np.array(P["colours"], dtype=np.float32) / 255
LIGHT = Q.oklab(COLOURS)[:, 0]
BOX, FEET, HEAD = (300, 450), (150, 385), (150, 40)      # of a rendered frame
SIDE, ACROSS = 45, 19    # what a cell of the sheet leaves off at a frame's left and right, where nothing is; cells in a row
with open(os.path.join(HERE, "pilot_schemes.json"), encoding="utf-8") as _f:
    SCHEMES = json.load(_f)
SLOT = [SCHEMES["ranges"][k] for k in ("first", "second", "third")]
SHADES = 16
REACH = 100, 40          # how far from the feet a shadow goes


# What the pilots' own colours (glass, rubber, brass, leather) are near: none of the schemes', no violet in the darks.
OWN = [i for i in Q.entries(P, only=["grey", "steel", "paint", "glow", "signal", "ice", "go", "stop"])] + \
    list(range(P["ramps"]["vellid"][0] + 9, P["ramps"]["vellid"][0] + 16))


def load(src, which, name):
    with np.load(os.path.join(src, which, name + ".npz")) as f:
        return f["rgb"], f["alpha"], f["slots"]


def slot_of(slots):
    """Which of the scheme's colours each pixel is of (0 for none, 1 to 3; 4 for leather)."""
    k = slots.argmax(-1)
    return np.where(slots.max(-1) > 0.45, k + 1, np.where(slots.min(-1) > 0.2, 4, 0))


def toned(rgb, a):
    """The pilots' glass, rubber and brass: as light as rendered, in the hues of the game's palette, which has greys
    where the render's are faintly brown."""
    lab, near = Q.oklab(rgb), Q.oklab(COLOURS[Q.quantise(rgb, OWN, dither=0, p=P)])
    on = (a > .5).astype(np.float32)
    much = np.maximum(gaussian_filter(on, 1.2), 1e-3)
    for i in (1, 2):
        lab[..., i] = np.where(gaussian_filter(on, 1.2) > .05, gaussian_filter(near[..., i] * on, 1.2) / much, lab[..., i])
    return Q.srgb(lab)


def ends(src, which):
    """The darkest and the lightest each of the three colours gets, standing: what its sixteen shades span."""
    got = [[], [], []]
    for way in "sne":
        rgb, a, slots = load(src, which, "stand_%s_0" % way)
        l, k = Q.oklab(rgb)[..., 0], slot_of(slots)
        for i in range(3):
            got[i].append(l[(k == i + 1) & (a > .9)])
    return [tuple(np.percentile(np.concatenate(g), (1.0, 99.6))) for g in got]


def along(colours, t):
    """The colours at places `t` (0 to 15) of sixteen, each a little of those beside it, as the game dyes: two ramps
    taken by turns come out as their mixture."""
    c = np.pad(colours, ((1, 1), (0, 0)), mode="reflect")
    c = (c[:-2] + 2 * c[1:-1] + c[2:]) / 4
    k = np.clip(t.astype(int), 0, SHADES - 2)
    return c[k] + (c[k + 1] - c[k]) * (t - k)[..., None]


def cloth(src, which, name, span):
    """A frame: its colours, how much of each pixel it covers, which of the three colours each pixel is of (0: none)
    and where in that colour's sixteen shades it lies."""
    rgb, a, slots = load(src, which, name)
    l, k = Q.oklab(rgb)[..., 0], slot_of(slots)
    rgb = toned(rgb, a)
    rgb = np.where((k == 4)[..., None], along(COLOURS[BROWN], np.clip(l / .78, 0, 1) * (SHADES - 1)), rgb)
    t = np.zeros_like(l)
    for i in range(3):
        lo, hi = span[i]
        t = np.where(k == i + 1, np.clip((l - lo) / (hi - lo), 0, 1) * (SHADES - 1), t)
    return rgb, a, np.where(k == 4, 0, k), t


def frame(src, which, name, span):
    """A frame laid over its shadow, and its mask."""
    rgb, a, k, t = cloth(src, which, name, span)
    mask = np.zeros(a.shape, dtype=np.uint8)
    for i in range(3):
        ramp = COLOURS[SLOT[i]:SLOT[i] + SHADES]
        low = np.clip(t.astype(int), 0, SHADES - 2)
        rgb = np.where((k == i + 1)[..., None], ramp[low] + (ramp[low + 1] - ramp[low]) * (t - low)[..., None], rgb)
        mask = np.where((k == i + 1) & (a > 0), SLOT[i] + np.rint(t).astype(int), mask)
    under = full_colour.shadow(os.path.join(src, which, name + ".shadow.png"), BOX, FEET, REACH)
    return full_colour.over(rgb, a, under), mask.astype(np.uint8)


def cell(f, name):
    if f[:, :SIDE].any() or f[:, -SIDE:].any():
        raise SystemExit("%s: wider than a cell of the sheet" % name)
    return f[:, SIDE:-SIDE]


def shades(ramps, lo, hi):
    """Sixteen entries of a ramp, even in lightness from `lo` to `hi` (0 black, 1 white). `paint+grey` takes the two
    ramps by turns, which the sheet's fine grain mixes to a duller colour than the palette has; `vellid:9-15` only
    those steps of a ramp."""
    e = []
    for one in ramps.split("+"):
        name, _, part = one.partition(":")
        first, count = P["ramps"][name]
        a, b = (int(v) for v in part.split("-")) if part else (0, count - 1)
        e.append(np.arange(first + a, first + b + 1))
    if len(e) > 1 and ":" not in ramps:
        return [int(e[k % len(e)][np.abs(LIGHT[e[k % len(e)]] - v).argmin()]) for k, v in enumerate(np.linspace(lo, hi, SHADES))]
    e = np.concatenate(e)
    return [int(e[np.abs(LIGHT[e] - v).argmin()]) for v in np.linspace(lo, hi, SHADES)]


BROWN = np.array(shades("paint+grey", 0.0, 0.78))    # leather


def table(scheme):
    t = list(range(256))
    for first, key in zip(SLOT, ("first", "second", "third")):
        t[first:first + SHADES] = shades(*scheme[key])
    return t


def font(size):
    return ImageFont.truetype("/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf", size)


def picture(src, path):
    """Every pilot in every scheme, on a floor as dark as the bridge's: the front, the side and the back."""
    pilots = SCHEMES["pilots"]
    most = max(len(p["schemes"]) for p in pilots.values())
    cw, ch, cut = 520, 420, (50, 45, 250, 420)
    im = Image.new("RGB", (cw * most, ch * len(pilots)), (28, 36, 50))
    d = ImageDraw.Draw(im)
    for r, (which, p) in enumerate(pilots.items()):
        span = ends(src, which)
        views = [cloth(src, which, "stand_%s_0" % way, span) for way in "sen"]
        for c, s in enumerate(p["schemes"]):
            t = np.array(table(s), dtype=np.uint8)
            for i, (rgb, a, k, at) in enumerate(views):
                for one in range(3):
                    rgb = np.where((k == one + 1)[..., None], along(COLOURS[t[SLOT[one]:SLOT[one] + SHADES]], at), rgb)
                whole = Image.fromarray(full_colour.over(rgb, a), "RGBA").crop(cut)
                im.paste(whole, (c * cw + (0, 160, 320)[i], r * ch + 40), whole)
            d.text((c * cw + 16, r * ch + 10), "%d.%d  %s" % (r + 1, c + 1, s["name"]), font=font(20), fill=(232, 236, 240))
    im.save(path)


def write(src, game):
    from collections import OrderedDict
    os.makedirs(os.path.join(game, "sprites"), exist_ok=True)
    w, h = BOX[0] - 2 * SIDE, BOX[1]
    feet, head = [FEET[0] - SIDE, FEET[1]], [HEAD[0] - SIDE, HEAD[1]]
    for which, p in SCHEMES["pilots"].items():
        span = ends(src, which)
        sheet = np.zeros((h * -(-len(FRAMES) // ACROSS), w * ACROSS, 4), dtype=np.uint8)
        dyes = np.zeros(sheet.shape[:2], dtype=np.uint8)
        frames, tags, turns = [], OrderedDict(), OrderedDict()
        for k, name in enumerate(FRAMES):
            x, y = k % ACROSS * w, k // ACROSS * h
            for whole, part in zip((sheet, dyes), frame(src, which, name, span)):
                whole[y:y + h, x:x + w] = cell(part, name)
            what, way, step = name.split("_")
            if what == "turn":
                turns.setdefault(way, []).append({"cut": [x, y, w, h], "origin": feet, "ticks": TURNING[int(step)]})
                continue
            frames.append({"cut": [x, y, w, h], "origin": feet, "ticks": WALK[which] if what == "walk" else KINDS[what][int(step)]})
            t = tags.setdefault("%s_%s" % (what, way), {"from": len(frames) - 1})
            t["to"] = len(frames) - 1
            if way == "e":
                t["mirror_as"] = what + "_w"
            if what == "stand" and step == "0":
                still = [x, y, w, h]
            if what not in ("stand", "walk") and int(step) == len(KINDS[what]) - 1:      # and it rests: the standing frame again
                frames.append({"cut": still, "origin": feet, "ticks": REST})
                t["to"] += 1
        for (a, b), cuts in turns.items():                 # a quarter turn there, and back by the same pictures
            for x, y, row in ((a, b, cuts), (b, a, cuts[::-1])):
                tags["turn_%s_%s" % (x, y)] = {"from": len(frames), "to": len(frames) + len(row) - 1,
                                               "mirror_as": "turn_%s_%s" % (x.replace("e", "w"), y.replace("e", "w"))}
                frames += row
        full_colour.write(os.path.join(game, "sprites", p["sprite"] + ".png"), sheet)
        Q.write_indexed(os.path.join(game, "sprites", p["sprite"] + "_dyes.png"), dyes, P)
        lines = ",\n    ".join(json.dumps(f) for f in frames)
        tag = ",\n    ".join("%s: %s" % (json.dumps(n), json.dumps(t)) for n, t in tags.items())
        with open(os.path.join(game, "sprites", p["sprite"] + ".json"), "w", encoding="utf-8") as f:
            f.write('{\n  "format": 1,\n  "sheet": "%s.png",\n  "dye_mask": "%s_dyes.png",\n  "frames": [\n    %s\n  ],\n  "tags": {\n    %s\n  },\n'
                    '  "points": {"head": {"at": %s}},\n  "hit": "pixels"\n}\n' % (p["sprite"], p["sprite"], lines, tag, json.dumps(head)))

    out = {"from": {k: [v, v + SHADES - 1] for k, v in SCHEMES["ranges"].items()}, "pilots": {}}
    for p in SCHEMES["pilots"].values():
        out["pilots"][p["sprite"]] = {"colours": p["colours"], "schemes": [
            dict(name=s["name"], **{k: shades(*s[k]) for k in ("first", "second", "third")}) for s in p["schemes"]]}
    t = json.dumps(out, indent=1)
    t = re.sub(r"\[[^\[\]{}]*\]", lambda m: " ".join(m.group(0).split()).replace("[ ", "[").replace(" ]", "]"), t)
    with open(os.path.join(game, "pilot_schemes.json"), "w", encoding="utf-8") as f:
        f.write(t + "\n")


def main():
    src = sys.argv[1]
    if sys.argv[2] == "--schemes":
        picture(src, sys.argv[3])
    else:
        write(src, sys.argv[2])


if __name__ == "__main__":
    main()
