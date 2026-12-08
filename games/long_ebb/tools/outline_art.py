"""Paints the coloured outlines of the engine room's sockets: `outline.<part>`, 104 x 104 each, one for each
kind of part that goes in a socket, so that a socket says by its colour which part it is for.

    outline_art.py <game dir>                    # lays them into pictures/room_marks.png and names them in sheets.cuts.json
    outline_art.py <game dir> --check            # exits 1 if the sheet and its cuts do not hold what this would draw
    outline_art.py <game dir> --preview out.png  # writes the room with every socket outlined as places.ROOM_KINDS fits it, and no more
    outline_art.py --colours                     # prints each kind's colour and how far apart the colours are

An outline is a band round the socket's well, outside the 80 x 80 picture of the part that stands in it: a ring
for the round wells of the drive, the screens and the eyes, a square frame for the lance's and the cell bank's.
It is five pixels of the kind's colour between two dark lines, shaded a step lighter towards the top left and a
step darker towards the bottom right as the room is lit, and clear everywhere else, so it hides nothing but the
rim of the mounting it lies on. Only the outline tells the kind: no part, seat, cell of the rack or piece of the
room is recoloured.

COLOURS gives each kind its colour, an entry of the shared palette (ramp and step). They are chosen to be told
from one another, most of all where two kinds stand side by side (coil and bell round the drive, fore and aft
round the screens, the four of the eyes, emitters beside lenses), to stand out from the room's blue-grey steel,
its brass and copper and its lit orange and cyan lines, and to keep clear of the colours the room marks things
with: the yellow of the pointer's mark (`mark`), the green of a part chosen in the rack (`go`) and the red of
harm (`stop`). `--colours` prints the distances (in Oklab, hue weighed as quantise.py weighs it); the least
between two kinds, and between a kind and a mark, is checked whenever the outlines are laid.

They take two rows of their own under every other cut of `room_marks`, which grows to hold them, and come last
in its order, so no cut's number changes. tools/sheets.py lays the same when it packs the sheets anew. Nothing
here is left to chance, so two runs give the same bytes. Needs numpy and Pillow.
"""
import json
import os
import sys

sys.dont_write_bytecode = True

import numpy as np

import places
import quantise as Q

P = Q.pal()
SIDE = 104
# Every kind of part a socket takes, in the order of rules/items.json (the two minds last), and the shape of the
# well each stands in.
KINDS = ("spin_coil", "thrust_bell", "lance_emitter", "lance_lens", "fore_screen", "aft_screen", "cell_stack",
         "star_compass", "range_eye", "gun_mind", "wing_mind")
ROUND = {"spin_coil": True, "thrust_bell": True, "lance_emitter": False, "lance_lens": False, "fore_screen": True,
         "aft_screen": True, "cell_stack": False, "star_compass": True, "range_eye": True, "gun_mind": True,
         "wing_mind": True}
# Each kind's colour: a ramp of tools/palette.json and the step of it the band is drawn in (the lit side a step
# over it, the shaded side a step under).
COLOURS = {
    "spin_coil": ("signal", 13),      # cyan
    "thrust_bell": ("dust", 13),      # pink
    "lance_emitter": ("warden", 11),  # blue
    "lance_lens": ("grey", 15),       # white
    "fore_screen": ("sesh", 12),      # sea green
    "aft_screen": ("dust", 10),       # violet
    "cell_stack": ("go", 6),          # pale green
    "star_compass": ("glow", 29),     # cream
    "range_eye": ("stop", 7),         # salmon
    "gun_mind": ("warden", 14),       # sky blue
    "wing_mind": ("signal", 9),       # teal
}
# The band: from INNER to OUTER pixels from the socket's middle (a round well is 44 pixels in radius, a square one
# 42 from its middle to its side), a dark line a pixel wide inside and outside it.
BAND = {True: (44.0, 51.0), False: (42.5, 49.5)}
EDGE = 1.0
# The room's own marks, which no outline may be taken for, and the least distances that are held to.
MARKS = {"the pointer's mark": ("mark", 0), "a part chosen in the rack": ("go", 4), "harm": ("stop", 4)}
LEAST_BETWEEN, LEAST_FROM_MARK = 0.11, 0.15
# Two rows of their own under the sheet's other cuts.
TOP, ACROSS = 160, 6
WIDTH, HEIGHT = ACROSS * SIDE, TOP + 2 * SIDE
PLACES = {"outline." + kind: ((k % ACROSS) * SIDE, TOP + (k // ACROSS) * SIDE) for k, kind in enumerate(KINDS)}


def ramp(name, step):
    first, count = P["ramps"][name]
    return first + max(0, min(count - 1, step))


def outline(kind):
    """The outline of a kind's socket: SIDE x SIDE entries, clear but for the band."""
    name, mid = COLOURS[kind]
    inner, outer = BAND[ROUND[kind]]
    y, x = np.mgrid[0:SIDE, 0:SIDE]
    c = (SIDE - 1) / 2
    if ROUND[kind]:
        d = np.hypot(x - c, y - c)
    else:
        d = np.maximum(np.abs(x - c), np.abs(y - c))
        # (the frame's corners are cut, as the room's plates are)
        d = np.maximum(d, (np.abs(x - c) + np.abs(y - c)) - outer + 5)
    lit = ((c - x) + (c - y)) / (2 * c)  # 1 at the top left, -1 at the bottom right
    band = (d > inner) & (d <= outer)
    out = np.zeros((SIDE, SIDE), dtype=np.uint8)
    out[band] = ramp("grey", 0)
    step = np.clip(np.round(mid + lit * 1.2), 0, P["ramps"][name][1] - 1).astype(np.int32)
    colour = band & (d > inner + EDGE) & (d <= outer - EDGE)
    out[colour] = (P["ramps"][name][0] + step)[colour]
    return out


def pieces():
    return {"outline." + kind: outline(kind) for kind in KINDS}


def distances():
    """How far apart the colours are: {(a, b): distance} for every two kinds and every kind and mark."""
    scale = np.array([1.0, 1.6, 1.6], dtype=np.float32)

    def lab(pair):
        return Q.oklab(np.array(P["colours"][ramp(*pair)], dtype=np.float32) / 255.0) * scale

    out = {}
    for i, a in enumerate(KINDS):
        for b in KINDS[i + 1:]:
            out[(a, b)] = float(np.linalg.norm(lab(COLOURS[a]) - lab(COLOURS[b])))
        for mark, pair in MARKS.items():
            out[(a, mark)] = float(np.linalg.norm(lab(COLOURS[a]) - lab(pair)))
    return out


def problems():
    """Why the colours would not do (none: they do)."""
    out = []
    for (a, b), d in distances().items():
        least = LEAST_FROM_MARK if b in MARKS else LEAST_BETWEEN
        if d < least:
            out.append("%s is too near %s (%.3f, at least %.3f)" % (a, b, d, least))
    if len({COLOURS[k] for k in KINDS}) != len(KINDS):
        out.append("two kinds have one colour")
    return out


def laid(sheet, record):
    """The sheet with the outlines laid into it and its record naming them."""
    wrong = problems()
    assert not wrong, "; ".join(wrong)
    record = json.loads(json.dumps(record))
    units = record.pop("drawn_in", None)
    grown = np.zeros((max(HEIGHT, sheet.shape[0]), max(WIDTH, sheet.shape[1])), dtype=np.uint8)
    grown[:sheet.shape[0], :sheet.shape[1]] = sheet
    for name in PLACES:
        if name in record["cuts"]:
            x, y, w, h = record["cuts"][name]
            grown[y:y + h, x:x + w] = 0
    for name, piece in pieces().items():
        x, y = PLACES[name]
        box = grown[y:y + SIDE, x:x + SIDE]
        assert not box.any(), "something is already where %s goes" % name
        box[:] = piece
        record["cuts"][name] = [x, y, SIDE, SIDE]
    record["size"] = [grown.shape[1], grown.shape[0]]
    record["order"] = [n for n in record["order"] if n not in PLACES] + list(PLACES)
    record["outlines"] = {kind: "outline." + kind for kind in KINDS}
    if units is not None:
        record["drawn_in"] = units
    return grown, record


def over(canvas, piece, x, y):
    part = canvas[y:y + piece.shape[0], x:x + piece.shape[1]]
    part[piece != 0] = piece[piece != 0]


def outlined(room):
    """The room's picture with every socket outlined as places.ROOM_KINDS fits it."""
    room = room.copy()
    for bay, kinds in zip(places.ROOM["sockets"], places.ROOM_KINDS):
        for (x, y), kind in zip(bay, kinds):
            over(room, outline(kind), *places.room_centre(x, y, 40, 40, SIDE))
    return room


def main():
    args = sys.argv[1:]
    if "--colours" in args:
        for kind in KINDS:
            print("%-14s %-7s %2d  entry %3d  %s" % ((kind,) + COLOURS[kind] + (ramp(*COLOURS[kind]),
                                                     tuple(P["colours"][ramp(*COLOURS[kind])]))))
        for (a, b), d in sorted(distances().items(), key=lambda item: item[1])[:14]:
            print("%.3f  %s - %s" % (d, a, b))
        for line in problems():
            print("FAIL", line)
        return
    game = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
    shown = None
    if "--preview" in args:
        shown = args[args.index("--preview") + 1]
        del args[args.index("--preview"):args.index("--preview") + 2]
    names = [a for a in args if not a.startswith("--")]
    if names:
        game = names[0]
    if shown:
        from PIL import Image
        room = Q.read_indexed(os.path.join(game, "pictures", "room_back.png"))
        Image.fromarray(Q.to_rgb(outlined(room), P)).save(shown)
        return
    picture = os.path.join(game, "pictures", "room_marks.png")
    cuts = os.path.join(game, "pictures", "sheets.cuts.json")
    with open(cuts) as f:
        was = f.read()
    doc = json.loads(was)
    old = Q.read_indexed(picture)
    sheet, doc["sheets"]["room_marks"] = laid(old, doc["sheets"]["room_marks"])
    text = json.dumps(doc, indent=1) + "\n"
    if "--check" in sys.argv:
        bad = False
        if old.shape != sheet.shape or not np.array_equal(sheet, old):
            print("pictures/room_marks.png does not hold what outline_art.py draws")
            bad = True
        if text != was:
            print("pictures/sheets.cuts.json does not name what outline_art.py draws")
            bad = True
        sys.exit(1 if bad else 0)
    Q.write_indexed(picture, sheet, P)
    with open(cuts, "w") as f:
        f.write(text)


if __name__ == "__main__":
    main()
