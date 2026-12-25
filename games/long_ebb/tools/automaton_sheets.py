"""Makes the automatons' sprites of the frames automaton_frames.py renders.

    automaton_sheets.py <rendered frames> <game dir> [kind ...]      # sprites/automaton_<kind>.png and .json

The feet are at each frame's origin."""
import json
import os
import sys

sys.dont_write_bytecode = True
sys.path[:0] = [os.path.dirname(os.path.abspath(__file__))] + [p for p in os.environ.get("TOOLS", "").split(":") if p]
import numpy as np  # noqa: E402
from PIL import Image  # noqa: E402
from scipy.spatial import cKDTree  # noqa: E402

import quantise as Q  # noqa: E402
from automaton_poses import KINDS, ONCE, frames, tags  # noqa: E402
from bridge_pilot_sheets import GRAIN  # noqa: E402

P = Q.pal()
FEET, OVER, WIDEST = (280, 410), 2, 4096
HUE = np.array([1.0, 1.6, 1.6], dtype=np.float32)
GREENS = ("sesh", "signal", "go")       # only for whose paint they are: elsewhere they would speckle the yellows
PAINTED = {"mender": ("sesh", "signal"), "gardener": ("go", "sesh")}
SHADOW = P["ramps"]["grey"][0]
MIX, ROUNDS = 0.35, 8
WORDS = 325              # how far above the feet what it says stands


def own(kind):
    e = np.array(Q.entries(P, without=["dust"] + [g for g in GREENS if g not in PAINTED.get(kind, ())] + list(P["cycled"])))
    lab = Q.oklab(np.array(P["colours"], dtype=np.float32)[e] / 255)
    return e, lab, cKDTree(lab * HUE)


def mixed(rgb, grain, of):
    """The palette's entries for a picture (n x 3), a colour the palette lacks (the enamel's creams) as a fine mixture of
    the entries about it: for each pixel the entries that come to its colour together, one of them taken by the grain."""
    entries, lab, tree = of
    want = Q.oklab(rgb)
    owed = np.zeros_like(want)
    got = np.empty((ROUNDS, len(want)), dtype=np.int64)
    for i in range(ROUNDS):
        got[i] = tree.query((want + owed * MIX) * HUE, workers=4)[1]
        owed += want - lab[got[i]]
    order = np.argsort(lab[:, 0][got], axis=0, kind="stable")
    pick = np.clip(((grain + .5) * ROUNDS).astype(int), 0, ROUNDS - 1)
    return entries[np.take_along_axis(got, np.take_along_axis(order, pick[None], 0), 0)[0]]


def frame(path, of, shadow=True):
    a = np.asarray(Image.open(path).convert("RGBA"), dtype=np.float32) / 255
    rgb, al = a[..., :3], a[..., 3:]
    lin = np.where(rgb <= .04045, rgb / 12.92, ((rgb + .055) / 1.055) ** 2.4) * al
    h, w = a.shape[0] // OVER, a.shape[1] // OVER

    def small(v):
        return v[:h * OVER, :w * OVER].reshape(h, OVER, w, OVER, -1).mean(axis=(1, 3))
    lin, al = small(lin), small(al)
    lin = np.clip(lin / np.maximum(al, 1e-4), 0, 1)
    rgb = np.where(lin <= .0031308, lin * 12.92, 1.055 * np.maximum(lin, 1e-6) ** (1 / 2.4) - .055)
    grain = np.tile(GRAIN, (h // 64 + 1, w // 64 + 1))[:h, :w] - .5
    on = al[..., 0] >= .5
    idx = np.zeros((h, w), dtype=np.int64)
    idx[on] = mixed(rgb[on], grain[on], of)
    y, x = np.mgrid[0:h, 0:w]
    out = np.hypot((x - FEET[0]) / 60.0, (y - FEET[1] - 2) / 17.5)
    under = np.where(out + .45 * (grain + .5) < 1.0, SHADOW, 0) if shadow else 0
    return np.where(on, idx, under).astype(np.uint8)


def sheet(kind, names, load):
    """Packs some frames, each picture once: the sheet, the cut and the origin (the feet) of each frame. The frames of a
    movement in one facing have cuts of one size, as small as hold them."""
    pics, groups = {n: load(n) for n in names}, {}
    for n in names:
        groups.setdefault(n[:2], []).append(n)
    cells = []
    for g, mine in groups.items():
        seen = np.any([pics[n] > 0 for n in mine], axis=0)
        ys, xs = np.nonzero(seen.any(1))[0], np.nonzero(seen.any(0))[0]
        box = int(xs[0]) - 1, int(ys[0]) - 1, int(xs[-1]) + 2, int(ys[-1]) + 2
        if box[0] < 0 or box[1] < 0 or box[2] > seen.shape[1] or box[3] > seen.shape[0]:
            raise SystemExit("%s %s_%s: a frame reaches the edge of what is rendered" % ((kind,) + g))
        cells += [(n, box) for n in mine]
    cells.sort(key=lambda c: c[1][1] - c[1][3])       # the tallest first: rows of like heights
    room = sum((x1 - x0) * (y1 - y0) for _, (x0, y0, x1, y1) in cells)
    wide = min(WIDEST, int((room * 1.03) ** .5) + 150)
    cuts, x, y, tall = {}, 0, 0, 0
    for n, (x0, y0, x1, y1) in cells:
        w, h = x1 - x0, y1 - y0
        if x + w > wide:
            x, y, tall = 0, y + tall, 0
        tall = max(tall, h)
        cuts[n] = [x, y, w, h], [FEET[0] - x0, FEET[1] - y0], pics[n][y0:y1, x0:x1]
        x += w
    if y + tall > WIDEST:
        raise SystemExit("%s: more than a sheet holds (%d x %d)" % (kind, wide, y + tall))
    out = np.zeros((y + tall, wide), dtype=np.uint8)
    for (x, y, w, h), _, pic in cuts.values():
        out[y:y + h, x:x + w] = pic
    return out, {n: c[:2] for n, c in cuts.items()}


def write(game, name, pic, cuts, runs, head, sheet_of=None):
    lines, tag, heads = [], [], []
    for t, run in runs:
        what, way = t.rsplit("_", 1)
        more = {"repeat": 1} if what in ONCE else {}
        if ONCE.get(what):
            more["next"] = ONCE[what] + "_" + way
        tag.append("%s: %s" % (json.dumps(t), json.dumps(dict({"from": len(lines), "to": len(lines) + len(run) - 1}, **more))))
        for i, (f, _) in enumerate(run, len(lines)):
            at = [cuts[f][1][0], cuts[f][1][1] - WORDS]
            if heads and heads[-1]["at"] == at:
                heads[-1]["to"] = i
            else:
                heads.append({"from": i, "to": i, "at": at})
        lines += [json.dumps({"cut": cuts[f][0], "origin": cuts[f][1], "ticks": n}) for f, n in run]
    if not sheet_of:
        Q.write_indexed(os.path.join(game, "sprites", name + ".png"), pic, P)
    points = ',\n  "points": {"head": [\n    %s\n  ]}' % ",\n    ".join(json.dumps(h) for h in heads) if head else ""
    with open(os.path.join(game, "sprites", name + ".json"), "w", encoding="utf-8") as f:
        f.write('{\n  "format": 1,\n  "sheet": "%s.png",\n  "frames": [\n    %s\n  ],\n  "tags": {\n    %s\n  }%s,\n  "hit": "pixels"\n}\n'
                % (sheet_of or name, ",\n    ".join(lines), ",\n    ".join(tag), points))
    print(name, "%d x %d," % pic.shape[::-1], len(cuts), "pictures,", len(lines), "frames", flush=True)


def main():
    src, game = sys.argv[1:3]
    for kind in sys.argv[3:] or KINDS:
        of = own(kind)

        def load(f):
            return frame(os.path.join(src, kind, "%s_%s_%d.png" % f), of, shadow=f[0] != "part")
        names = [f for f in frames(kind) if f[0] != "part"]
        made = sheet(kind, names, load)
        write(game, "automaton_" + kind, *made, tags(kind), True)
        full = {"hold": "stand", "carry": "walk"}
        loaded = [(full[t.split("_")[0]] + t[-2:], run) for t, run in tags(kind) if t.split("_")[0] in full]
        if loaded:                           # the costume it walks in with its part, on the same sheet
            write(game, "automaton_%s_loaded" % kind, *made, loaded, True, "automaton_" + kind)
        parts = [f for f in frames(kind) if f[0] == "part"]
        if parts:                            # what the porter sets down, by itself, from where the porter stands (a
                                             # costume, since only a room's actors are drawn at its scale)
            write(game, "automaton_part", *sheet("part", parts, load),
                  [(t + f[1], [(f, 350)]) for t in ("part_", "stand_", "walk_") for f in parts], False)


if __name__ == "__main__":
    main()
