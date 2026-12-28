"""Paints what the engine room shows in a socket whose part a hit knocked out: `broken.<part>`, 80 x 80
each, one for each of the eleven parts that go in a socket, the same part on the same seat, wrecked, and one
for each picture of a part that has none of its own (tools/unpictured_art.py), which stands on no seat.

    broken_art.py <game dir>                    # lays them into pictures/room_parts.png and names them in sheets.cuts.json
    broken_art.py <game dir> --check            # exits 1 if the sheet and its cuts do not hold what this would draw
    broken_art.py <game dir> --preview out.png  # writes each part whole and broken side by side, enlarged, and no more

Nothing is rendered anew. A part's wreck is made from its own picture on the sheet (its still one, if it
moves): what is drawn of the part over its seat is cut into pieces along ragged lines, the pieces turned and
shifted apart, a chunk knocked out of it and left lying, cracks run across it with a little heat left in
them, and soot laid round the break; everything that was lit is dead and the whole is darker and greyer, the
seat too, so that a wreck is told from a working part by its shape and by its darkness at the size of a
socket. WRECKS says, part by part, where it breaks. The only chance is numpy's seeded generator, so two runs
give the same bytes. They take a row of their own under every other cut of `room_parts` (the two minds' wrecks,
for which that row has no room, stand beside their whole pictures; those of the parts without pictures are in the row under it), and come last in its order, so no other
cut's number changes. tools/sheets.py lays the same when it packs the sheets anew. Plating has no
socket and a loose spare is only counted, so neither has a wreck. Needs numpy, scipy and Pillow.
"""
import json
import math
import os
import sys

sys.dont_write_bytecode = True

import numpy as np
from PIL import Image, ImageDraw
from scipy.ndimage import affine_transform, binary_dilation, binary_fill_holes

import quantise as Q
import unpictured_art

P = Q.pal()
SIDE = 80
PARTS = ("spin_coil", "thrust_bell", "lance_emitter", "lance_lens", "fore_screen", "aft_screen", "cell_stack",
         "star_compass", "range_eye", "gun_mind", "wing_mind") + unpictured_art.NAMES
SEATS = {"spin_coil": "cradle", "thrust_bell": "cradle", "lance_emitter": "rack", "lance_lens": "rack",
         "fore_screen": "pad", "aft_screen": "pad", "cell_stack": "tray", "star_compass": "gimbal",
         "range_eye": "gimbal", "gun_mind": "gimbal", "wing_mind": "gimbal"}
# A row of its own under the row of what is held, nine squares of 80; the two minds' at the end of the third row,
# after their whole pictures (tools/mind_art.py).
TOP = 400
HEIGHT = TOP + SIDE
PLACES = {"broken." + part: (k * SIDE, TOP) for k, part in enumerate(PARTS[:9])}
PLACES.update({"broken.gun_mind": (640, 160), "broken.wing_mind": (720, 160)})
PLACES.update({"broken." + part: ((4 + k) * SIDE, HEIGHT) for k, part in enumerate(unpictured_art.NAMES)})
# The ramps whose entries are something lit: in a wreck they are dead.
LIT = ("signal", "go", "stop", "mark", "sesh", "dust", "vellid", "warden", "orrow")

# Where each part breaks, in the pixels of its 80 x 80 picture.
#   pieces  a part of it broken off: the corners of what comes away, how far it turns (degrees, clockwise)
#           about which point, and how far it is shifted
#   holes   a chunk knocked out, dark where it was; with `lies` it is left lying there, turned
#   cracks  lines run across it (ragged between the points given)
#   soot    burnt blots: middle and radius
WRECKS = {
    # the cap and the top ring sheared off and tipped over, the middle ring split
    "spin_coil": {
        "pieces": [{"of": [(10, 2), (70, 2), (70, 33), (52, 37), (38, 34), (10, 38)], "turn": 24, "about": (58, 34),
                    "shift": (7, 1)}],
        "holes": [{"of": [(17, 52), (30, 50), (33, 60), (26, 70), (16, 66)], "lies": (-6, 8), "turn": -35}],
        "cracks": [[(44, 38), (41, 47), (46, 55), (42, 66), (45, 73)], [(41, 47), (30, 50)]],
        "soot": [(40, 37, 9), (22, 60, 7)],
    },
    # a bite out of the skirt, lying beside it, and the bell split from the bite to its throat
    "thrust_bell": {
        "pieces": [{"of": [(39, 8), (60, 8), (74, 74), (47, 74), (44, 50), (41, 30)], "turn": 9, "about": (40, 14),
                    "shift": (3, 2)}],
        "holes": [{"of": [(12, 70), (15, 52), (24, 44), (33, 57), (30, 72)], "lies": (-5, 4), "turn": -28}],
        "cracks": [[(24, 44), (31, 36), (30, 27), (35, 20)], [(31, 36), (38, 40)]],
        "soot": [(42, 40, 9), (24, 56, 8)],
    },
    # the barrel snapped off the block and hanging, the block cracked
    "lance_emitter": {
        "pieces": [{"of": [(43, 26), (72, 30), (72, 62), (41, 56)], "turn": 38, "about": (44, 42), "shift": (-1, 5)}],
        "holes": [{"of": [(9, 22), (20, 20), (22, 31), (13, 35), (8, 30)], "lies": (4, 26), "turn": 40}],
        "cracks": [[(20, 31), (24, 38), (21, 45), (27, 51)], [(24, 38), (31, 36)]],
        "soot": [(41, 42, 8), (15, 27, 6)],
    },
    # the glass smashed, a shard gone from it, and the ring broken open
    "lance_lens": {
        "pieces": [{"of": [(44, 12), (66, 16), (66, 44), (56, 42), (50, 28)], "turn": 26, "about": (60, 44),
                    "shift": (4, 3)}],
        "holes": [{"of": [(30, 27), (42, 29), (46, 40), (37, 49), (29, 41)], "lies": (-17, 24), "turn": 55}],
        "cracks": [[(37, 38), (27, 30)], [(37, 38), (30, 50), (33, 58)], [(40, 40), (50, 47), (53, 56)],
                   [(40, 36), (47, 27)], [(37, 44), (42, 55)]],
        "soot": [(38, 38, 9)],
    },
    # the arcs in pieces, and the bar that throws them snapped in two
    "fore_screen": {
        "pieces": [{"of": [(46, 12), (74, 20), (74, 50), (56, 50), (52, 30)], "turn": 30, "about": (60, 36),
                    "shift": (4, 6)},
                   {"of": [(38, 44), (60, 50), (60, 70), (38, 70)], "turn": 14, "about": (40, 56), "shift": (2, 2)}],
        "holes": [{"of": [(30, 19), (43, 16), (47, 31), (37, 36), (31, 30)], "lies": (-12, 4), "turn": -50}],
        "cracks": [[(22, 28), (28, 37), (25, 44)], [(27, 50), (32, 57), (29, 64)]],
        "soot": [(42, 38, 10), (38, 56, 6)],
    },
    "aft_screen": {
        "pieces": [{"of": [(46, 30), (74, 36), (74, 62), (50, 62), (47, 46)], "turn": 28, "about": (52, 48),
                    "shift": (3, 5)}],
        "holes": [{"of": [(27, 36), (40, 40), (42, 50), (33, 52), (25, 45)], "lies": (-8, 12), "turn": 48}],
        "cracks": [[(43, 17), (39, 25), (43, 30), (40, 37)], [(39, 25), (31, 24)], [(20, 36), (25, 45)]],
        "soot": [(40, 36, 10), (30, 26, 6)],
    },
    # the top cell and its terminal knocked askew, the cell under it burst and the bottom one split
    "cell_stack": {
        "pieces": [{"of": [(12, 0), (66, 0), (66, 24), (48, 29), (30, 25), (12, 28)], "turn": 19, "about": (56, 27),
                    "shift": (6, 2)}],
        "holes": [{"of": [(17, 36), (30, 33), (35, 43), (28, 50), (17, 48)], "lies": (-5, 20), "turn": 30}],
        "cracks": [[(46, 30), (42, 40), (47, 50), (43, 60), (46, 70)], [(42, 40), (35, 43)], [(47, 50), (56, 54)]],
        "soot": [(38, 30, 9), (25, 44, 8)],
    },
    # the ring broken open, the star dead and split
    "star_compass": {
        "pieces": [{"of": [(40, 10), (66, 14), (66, 40), (52, 36), (46, 24)], "turn": 30, "about": (62, 40),
                    "shift": (4, 4)}],
        "holes": [{"of": [(17, 40), (30, 43), (33, 55), (24, 60), (16, 52)], "lies": (-7, 12), "turn": -40}],
        "cracks": [[(30, 24), (36, 34), (33, 43), (41, 52), (39, 63)], [(36, 34), (46, 38)], [(41, 52), (51, 50)]],
        "soot": [(40, 40, 10)],
    },
    # the shell stove in on one side, the eye starred and dark
    "range_eye": {
        "pieces": [{"of": [(44, 6), (74, 10), (74, 44), (58, 40), (50, 26)], "turn": 22, "about": (64, 42),
                    "shift": (5, 4)}],
        "holes": [{"of": [(40, 54), (52, 50), (58, 60), (50, 70), (40, 66)], "lies": (8, 6), "turn": 35}],
        "cracks": [[(33, 43), (24, 34), (22, 26)], [(33, 43), (44, 38), (49, 30)], [(33, 43), (27, 54), (30, 62)],
                   [(33, 43), (42, 50)], [(31, 41), (22, 45)]],
        "soot": [(34, 43, 9), (52, 30, 7)],
    },
    # the glass starred from the dot, a hair snapped off and hanging, a bite out of the rim
    "gun_mind": {
        "pieces": [{"of": [(42, 8), (70, 12), (72, 38), (56, 36), (48, 24)], "turn": 28, "about": (62, 38),
                    "shift": (5, 4)}],
        "holes": [{"of": [(14, 34), (26, 30), (31, 41), (24, 50), (14, 46)], "lies": (-4, 18), "turn": -35}],
        "cracks": [[(38, 41), (30, 32), (27, 22)], [(38, 41), (48, 36), (54, 27)], [(38, 41), (33, 52), (36, 62)],
                   [(38, 41), (48, 49), (52, 58)]],
        "soot": [(38, 41, 10), (56, 28, 7)],
    },
    # the slate cracked across the hornet's shape, a corner of the case broken off and the shape dark
    "wing_mind": {
        "pieces": [{"of": [(42, 6), (72, 10), (72, 36), (58, 34), (50, 20)], "turn": 24, "about": (64, 36),
                    "shift": (5, 3)}],
        "holes": [{"of": [(16, 48), (28, 46), (32, 58), (24, 66), (15, 60)], "lies": (-5, 10), "turn": 40}],
        "cracks": [[(24, 24), (33, 33), (31, 44), (40, 52), (38, 64)], [(33, 33), (44, 30)], [(40, 52), (50, 55)]],
        "soot": [(36, 42, 10), (52, 24, 7)],
    },
}
# (one break for the four outlines: a corner of the module broken off with the end of its label, the housing burst
# under it, and the label split)
WRECKS.update({part: {
    "pieces": [{"of": [(44, 2), (76, 2), (76, 44), (56, 42), (47, 30)], "turn": 21, "about": (60, 40),
                "shift": (-1, 5)}],
    "holes": [{"of": [(18, 50), (31, 47), (36, 57), (29, 66), (17, 62)], "lies": (1, 6), "turn": -35}],
    "cracks": [[(46, 40), (38, 44), (31, 40), (22, 45)], [(38, 44), (41, 55), (37, 68)], [(31, 40), (28, 28)]],
    "soot": [(48, 38, 10), (27, 55, 8)],
} for part in unpictured_art.NAMES})


def ramp(name, step):
    first, count = P["ramps"][name]
    return first + max(0, min(count - 1, step))


def ragged(points, rng, closed, by=1.3):
    """The line through `points` with each stretch broken into short ones that step off it to either side."""
    out = []
    ends = list(zip(points, points[1:] + points[:1])) if closed else list(zip(points, points[1:]))
    for (x0, y0), (x1, y1) in ends:
        far = math.hypot(x1 - x0, y1 - y0)
        steps = max(1, int(far / 4))
        nx, ny = (y0 - y1) / max(far, 1e-6), (x1 - x0) / max(far, 1e-6)
        for k in range(steps):
            t = k / steps
            off = 0.0 if k == 0 else (rng.random() * 2 - 1) * by
            out.append((x0 + (x1 - x0) * t + nx * off, y0 + (y1 - y0) * t + ny * off))
    if not closed:
        out.append(points[-1])
    return out


def inside(points):
    """The pixels inside the corners given."""
    im = Image.new("1", (SIDE, SIDE), 0)
    ImageDraw.Draw(im).polygon([(float(x), float(y)) for x, y in points], fill=1)
    return np.array(im, dtype=bool)


def along(points):
    """The pixels of the line through the points, one wide."""
    im = Image.new("1", (SIDE, SIDE), 0)
    ImageDraw.Draw(im).line([(float(x), float(y)) for x, y in points], fill=1, width=1)
    return np.array(im, dtype=bool)


def moved(colour, mask, turn, about, shift):
    """What is drawn in `mask`, turned `turn` degrees clockwise about `about` and shifted: its colours and
    where it now lies (no blending: a pixel is one of the picture's own)."""
    a = math.radians(turn)
    cos, sin = math.cos(a), math.sin(a)
    # (row, column) of the source for a (row, column) of the result
    matrix = np.array([[cos, -sin], [sin, cos]])
    centre = np.array([about[1], about[0]], dtype=np.float64)
    offset = centre - matrix @ (centre + np.array([shift[1], shift[0]], dtype=np.float64))
    lies = affine_transform(mask.astype(np.uint8), matrix, offset=offset, order=0) != 0
    out = np.stack([affine_transform(colour[..., c], matrix, offset=offset, order=0) for c in range(3)], axis=-1)
    return out, lies


def dulled(rgb, keep, light):
    """Colours brought `keep` of the way from grey to themselves and to `light` of their brightness."""
    grey = (rgb * np.array([0.3, 0.55, 0.15], dtype=np.float32)).sum(axis=-1, keepdims=True)
    return (grey + (rgb - grey) * keep) * light


def wreck(part, whole, seat):
    """A part's picture on its seat (palette entries) as its wreck."""
    spec = WRECKS[part]
    rng = np.random.default_rng(1000 + PARTS.index(part))
    colours = np.array(P["colours"], dtype=np.float32) / 255.0
    # what is drawn of the part itself: where the picture is not its seat's, and what that closes round
    body = binary_fill_holes(whole != seat) & (whole != 0)
    lit = np.zeros(whole.shape, dtype=bool)
    for name in LIT:
        first, count = P["ramps"][name]
        lit |= (whole >= first) & (whole < first + count)
    # (the brass's brightest steps are light caught on it: gone too)
    lit |= (whole >= ramp("glow", 22)) & (whole <= ramp("glow", 31)) & body
    rgb = colours[whole]
    dead = dulled(rgb, 0.7, 0.8)
    dead[lit & body] = dulled(rgb, 0.55, 0.5)[lit & body]
    under = dulled(colours[seat], 0.75, 0.5)
    black = colours[ramp("grey", 0)]

    canvas = under.copy()
    drawn = seat != 0
    stays = body.copy()
    apart = []
    for piece in spec["pieces"]:
        cut = inside(ragged(piece["of"], rng, True)) & stays
        stays &= ~cut
        apart.append((cut, piece["turn"], piece["about"], piece["shift"]))
    lying = []
    gone = np.zeros(whole.shape, dtype=bool)
    for hole in spec["holes"]:
        cut = inside(ragged(hole["of"], rng, True, 1.6)) & stays
        stays &= ~cut
        gone |= cut
        if "lies" in hole:
            ys, xs = np.nonzero(cut)
            lying.append((cut, hole["turn"], (float(xs.mean()), float(ys.mean())), hole["lies"]))
    # what stays, with the dark of what was knocked out of it
    canvas[stays] = dead[stays]
    canvas[gone] = dulled(under, 1.0, 0.45)[gone]
    canvas[gone & binary_dilation(stays)] = black
    drawn |= stays
    # the cracks, a little heat left where they start
    lines = np.zeros(whole.shape, dtype=bool)
    hot = np.zeros(whole.shape, dtype=bool)
    for crack in spec["cracks"]:
        line = along(ragged(crack, rng, False, 1.1))
        lines |= line
        x, y = crack[0]
        hot |= line & (np.hypot(np.mgrid[0:SIDE, 0:SIDE][1] - x, np.mgrid[0:SIDE, 0:SIDE][0] - y) < 5)
    lines &= stays
    below = np.roll(lines, 1, axis=0) & stays & ~lines
    canvas[below] = np.clip(canvas[below] * 1.5 + 0.04, 0, 1)
    canvas[lines] = black
    canvas[lines & hot] = colours[ramp("stop", 3)]
    # soot round the breaks, thinning outwards
    yy, xx = np.mgrid[0:SIDE, 0:SIDE]
    for x, y, r in spec["soot"]:
        far = np.hypot(xx - x, yy - y) / r
        burnt = drawn & ~lines & (rng.random(whole.shape) < np.clip(1.1 - far, 0, 1) * 0.5)
        canvas[burnt] = canvas[burnt] * 0.55
    # the pieces that came away, and what lies loose, over all of it, each with a dark edge under it
    for cut, turn, about, shift in apart + lying:
        colour, lies = moved(dead, cut, turn, about, shift)
        shade = np.roll(np.roll(lies, 1, axis=0), 1, axis=1) & ~lies
        canvas[shade] = canvas[shade] * 0.4
        drawn |= shade
        canvas[lies] = colour[lies]
        rim = lies & ~np.roll(lies, 1, axis=0) & ~np.roll(lies, -1, axis=1)
        canvas[rim] = np.clip(canvas[rim] * 1.35, 0, 1)
        drawn |= lies
    out = Q.quantise(np.clip(canvas, 0, 1), dither=0.0, p=P)
    out[~drawn] = 0
    return out


def seats():
    """The seat of each part, as tools/sheets.py draws it: none for a part that has no picture of its own."""
    import sheets
    return {part: sheets.seat(SEATS[part]) if part in SEATS else np.zeros((SIDE, SIDE), dtype=np.uint8) for part in PARTS}


def pieces(sheet, cuts, lists):
    """The wrecks by their cuts' names, from the sheet's entries, its cuts and its lists of frames."""
    made = {}
    cycled = [n for name in P["cycled"] for n in range(P["ramps"][name][0], P["ramps"][name][0] + P["ramps"][name][1])]
    yy, xx = np.mgrid[0:SIDE, 0:SIDE]
    far = np.hypot(xx - (SIDE - 1) / 2, yy - (SIDE - 1) / 2)
    for part, seat in seats().items():
        x, y, w, h = cuts[lists[part]["still"] if part in lists else part]
        assert (w, h) == (SIDE, SIDE), part
        whole = sheet[y:y + h, x:x + w]
        a = wreck(part, whole, seat)
        assert a.max() <= P["last"] and not np.isin(a, cycled).any(), part
        assert np.count_nonzero(a) > SIDE * SIDE // 4, part + " is too slight to read"
        assert seat.any() or not a[far > 43].any(), part + " lies on the ring of its socket"
        assert np.count_nonzero(a != whole) > SIDE * SIDE // 4, part + " is too like the part whole"
        made["broken." + part] = a
    return {"broken." + part: made["broken." + part] for part in PARTS}


def laid(sheet, record):
    """The sheet's entries and its record (`sheets.room_parts` of sheets.cuts.json) with the wrecks laid in,
    the sheet made taller for their row if it was not."""
    grown = np.zeros((max(HEIGHT + SIDE, sheet.shape[0]), sheet.shape[1]), dtype=np.uint8)
    grown[:sheet.shape[0]] = sheet
    record = json.loads(json.dumps(record))
    record["size"] = [grown.shape[1], grown.shape[0]]
    for name, piece in pieces(sheet, record["cuts"], record["lists"]).items():
        x, y = PLACES[name]
        had = record["cuts"].get(name)
        assert had in (None, [x, y, SIDE, SIDE]), name + " is somewhere else on the sheet"
        assert had is not None or not grown[y:y + SIDE, x:x + SIDE].any(), "something else lies at " + name
        grown[y:y + SIDE, x:x + SIDE] = piece
        record["cuts"][name] = [x, y, SIDE, SIDE]
        if name not in record["order"]:
            record["order"].append(name)
    assert record["order"][-len(PLACES):] == list(PLACES), "these come last, in their order"
    # (which wreck is which part's, where tools/sheets.py says it: before the sheet's units)
    units = record.pop("drawn_in", None)
    record["broken"] = {part: "broken." + part for part in PARTS}
    if units is not None:
        record["drawn_in"] = units
    return grown, record


def preview(sheet, record, path, grow=5):
    """Each part whole and wrecked side by side, `grow` times its size, on the dark of a socket's well."""
    well = np.array(P["colours"][ramp("steel", 1)], dtype=np.uint8)
    gap = 8
    out = np.zeros(((len(PARTS) + 2) // 3 * (SIDE + gap) + gap, 3 * (2 * SIDE + 2 * gap) + gap, 3), dtype=np.uint8)
    out[:] = well
    for k, part in enumerate(PARTS):
        ox, oy = gap + (k % 3) * (2 * SIDE + 2 * gap), gap + (k // 3) * (SIDE + gap)
        for i, name in enumerate((record["lists"][part]["still"] if part in record["lists"] else part,
                                  "broken." + part)):
            x, y, w, h = record["cuts"][name]
            cut = sheet[y:y + h, x:x + w]
            rgb = Q.to_rgb(cut, P)
            rgb[cut == 0] = well
            out[oy:oy + SIDE, ox + i * (SIDE + 2):ox + i * (SIDE + 2) + SIDE] = rgb
    im = Image.fromarray(out)
    im.resize((im.width * grow, im.height * grow), Image.NEAREST).save(path)


def main():
    game = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
    args = sys.argv[1:]
    shown = None
    if "--preview" in args:
        shown = args[args.index("--preview") + 1]
        del args[args.index("--preview"):args.index("--preview") + 2]
    args = [a for a in args if not a.startswith("--")]
    if args:
        game = args[0]
    picture = os.path.join(game, "pictures", "room_parts.png")
    cuts = os.path.join(game, "pictures", "sheets.cuts.json")
    with open(cuts) as f:
        was = f.read()
    doc = json.loads(was)
    old = Q.read_indexed(picture)
    sheet, doc["sheets"]["room_parts"] = laid(old, doc["sheets"]["room_parts"])
    if shown:
        preview(sheet, doc["sheets"]["room_parts"], shown)
        return
    text = json.dumps(doc, indent=1) + "\n"
    if "--check" in sys.argv:
        bad = False
        if not np.array_equal(sheet, old):
            print("pictures/room_parts.png does not hold what broken_art.py draws")
            bad = True
        if text != was:
            print("pictures/sheets.cuts.json does not name what broken_art.py draws")
            bad = True
        sys.exit(1 if bad else 0)
    Q.write_indexed(picture, sheet, P)
    with open(cuts, "w") as f:
        f.write(text)


if __name__ == "__main__":
    main()
