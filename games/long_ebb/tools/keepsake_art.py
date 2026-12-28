"""Draws the three loans as the engine room shows them while they are aboard: `keepsake.tide_chart`,
`keepsake.keel_weld` and `keepsake.wake_line`, 28 x 28 each, for the left square of a loan's box at the
right of the tip's bar.

    keepsake_art.py <game dir>           # lays the three into pictures/room_parts.png and names them in sheets.cuts.json
    keepsake_art.py <game dir> --check   # exits 1 if the sheet and its cuts do not hold what this would draw

Each is drawn here, in code, as flat shapes of the palette's own entries at eight times the size, and a
pixel of the picture takes the entry most of its 64 hold (clear where most are clear), so two runs give
the same bytes and no colour is made up between two entries. The box behind them is black, so they are lit
shapes with their own dark sides and no outline:

  the tide chart   a chart half unrolled from its brass-capped roll: the Ebb's swells across the sheet in
                   the dust's violet, and the way out marked in yellow
  the keel weld    two plates of the ark's keel and the bead along their seam, its ripples cooling from the
                   white of the torch to a dull red, the seam still open above it
  the wake line    a line of the Sesh's green coiled three turns high, its end run up to a pale float with a
                   red band

tools/sheets.py lays the same three when it packs the sheet anew (it asks this script for them); they come
after every other cut of `room_parts`, so no cut's number changes. Needs numpy and Pillow.
"""
import json
import math
import os
import sys

sys.dont_write_bytecode = True

import numpy as np
from PIL import Image, ImageDraw

import quantise as Q

P = Q.pal()
SIDE, UP = 28, 8
# The cuts and where they lie on the sheet: the row of the two lamps, to their right.
NAMES = ("keepsake.tide_chart", "keepsake.keel_weld", "keepsake.wake_line")
PLACES = {"keepsake.tide_chart": (64, 304), "keepsake.keel_weld": (96, 304), "keepsake.wake_line": (128, 304)}


def e(name, step):
    first, count = P["ramps"][name]
    return first + max(0, min(count - 1, step))


class Canvas:
    """A square drawn in the picture's own units (0 to 28) at eight times the size, in palette entries.
    `grow` makes the picture that many times 28 pixels (held_art.py draws the loans at twice the size)."""

    def __init__(self, grow=1):
        self.grow, self.up = grow, UP * grow
        self.im = Image.new("L", (SIDE * self.up, SIDE * self.up), 0)
        self.d = ImageDraw.Draw(self.im)

    def poly(self, points, entry):
        self.d.polygon([(x * self.up, y * self.up) for x, y in points], fill=entry)

    def disc(self, x, y, rx, entry, ry=None):
        ry = rx if ry is None else ry
        u = self.up
        self.d.ellipse([(x - rx) * u, (y - ry) * u, (x + rx) * u, (y + ry) * u], fill=entry)

    def line(self, points, width, entry):
        pts = [(x * self.up, y * self.up) for x, y in points]
        self.d.line(pts, fill=entry, width=int(round(width * self.up)), joint="curve")
        for x, y in (points[0], points[-1]):
            self.disc(x, y, width / 2.0, entry)

    def reduced(self):
        big = np.array(self.im)
        side = SIDE * self.grow
        out = np.zeros((side, side), dtype=np.uint8)
        for y in range(side):
            for x in range(side):
                out[y, x] = np.bincount(big[y * UP:(y + 1) * UP, x * UP:(x + 1) * UP].ravel()).argmax()
        return out


def tide_chart(grow=1):
    c = Canvas(grow)
    # the sheet, unrolled to the right, its lower edge in shade and its far corner curled
    c.poly([(6.0, 6.2), (25.0, 4.2), (26.2, 20.6), (8.0, 23.6)], e("grey", 12))
    c.poly([(7.6, 21.6), (26.0, 18.6), (26.2, 20.6), (8.0, 23.6)], e("grey", 9))
    c.poly([(23.2, 4.4), (25.0, 4.2), (25.2, 6.6)], e("grey", 14))
    # the Ebb's swells across it
    for k, (y0, entry) in enumerate(((9.2, e("dust", 8)), (13.4, e("dust", 6)), (17.6, e("dust", 8)))):
        c.line([(9.0 + i * 0.5, y0 - (9.0 + i * 0.5 - 9.0) * 0.12 + 1.2 * math.sin((i * 0.5) * 0.85 + k * 1.9))
                for i in range(31)], 1.5, entry)
    # the way out
    c.disc(21.2, 11.4, 1.7, e("mark", 0))
    # the roll it comes off, with its brass caps
    c.poly([(3.0, 5.4), (7.2, 4.8), (9.2, 24.0), (5.0, 24.8)], e("vellid", 9))
    c.poly([(3.0, 5.4), (4.8, 5.1), (6.8, 24.5), (5.0, 24.8)], e("vellid", 13))
    c.poly([(6.2, 4.9), (7.2, 4.8), (9.2, 24.0), (8.2, 24.2)], e("vellid", 5))
    c.disc(5.1, 4.6, 2.5, e("glow", 17), 1.5)
    c.disc(4.7, 4.3, 1.3, e("glow", 25), 0.7)
    c.disc(7.1, 24.6, 2.5, e("glow", 14), 1.5)
    c.disc(6.6, 24.2, 1.2, e("glow", 21), 0.6)
    return c.reduced()


def keel_weld(grow=1):
    c = Canvas(grow)
    # two plates of the keel with the seam open between them, each with its lit upper edge and its thickness in
    # rust below
    for plate, lit, face, under in (
            ([(1.6, 5.4), (14.4, 3.0), (11.2, 24.0), (1.6, 23.0)], [(1.6, 5.4), (14.4, 3.0), (14.2, 4.6), (1.6, 7.0)],
             e("steel", 6), [(1.6, 23.0), (11.2, 24.0), (11.0, 26.4), (1.6, 25.2)]),
            ([(17.0, 3.0), (26.4, 5.0), (26.4, 22.4), (13.8, 24.2)], [(17.0, 3.0), (26.4, 5.0), (26.4, 6.6), (16.8, 4.6)],
             e("steel", 3), [(13.8, 24.2), (26.4, 22.4), (26.4, 24.8), (13.6, 26.6)])):
        c.poly(plate, face)
        c.poly(lit, e("steel", 10))
        c.poly(under, e("orrow", 4))
    # the torch's glow on the plates round the hot end
    c.disc(14.9, 9.6, 4.6, e("glow", 8))
    c.disc(14.9, 9.6, 3.2, e("glow", 13))
    # the bead: ripples laid one over another from the cold end up to the torch, a dark line between each two
    beads = 6
    for k in range(beads):
        t = k / float(beads - 1)
        x, y = 12.6 + 2.2 * t, 24.4 - 14.0 * t
        heat = (6, 10, 14, 18, 22, 27)[k]
        c.disc(x, y + 0.9, 2.2, e("glow", max(1, heat - 6)), 1.7)
        c.disc(x, y - 0.1, 2.0, e("glow", heat), 1.25)
        c.disc(x - 0.5, y - 0.5, 0.9, e("glow", min(31, heat + 4)), 0.55)
    c.disc(14.9, 9.4, 1.35, e("grey", 15))
    # sparks off the torch
    for x, y in ((19.4, 6.6), (10.2, 7.4), (20.6, 11.6), (18.2, 2.6), (11.6, 2.2)):
        c.disc(x, y, 0.56, e("glow", 27))
    return c.reduced()


def wake_line(grow=1):
    c = Canvas(grow)
    green = lambda s: e("sesh", s)  # noqa: E731
    # the end of the line, run up behind the coil to its float
    c.line([(20.0, 13.0), (23.6, 10.6), (23.4, 7.2), (21.4, 5.6)], 1.5, green(8))
    # three turns, laid one on another: each its dark under side, its face and the light along its top
    for k, y in enumerate((20.6, 16.4, 12.2)):
        c.disc(12.0, y + 1.5, 10.2, green(4), 4.8)
        c.disc(12.0, y, 10.2, green(8 + k), 4.6)
        c.line([(4.4 + i * 0.5, y - 4.6 * math.sqrt(max(0.0, 1.0 - ((4.4 + i * 0.5 - 12.0) / 10.2) ** 2)) + 1.1)
                for i in range(25)], 1.2, green(12 + k))
    # the eye of the coil
    c.disc(12.0, 12.6, 5.4, green(2), 1.8)
    # the float: pale, lit from the upper left, a red band round it
    c.disc(20.4, 5.2, 3.9, e("ice", 11))
    c.disc(19.9, 4.7, 3.2, e("ice", 14))
    c.poly([(16.9, 5.0), (24.1, 6.2), (23.9, 7.6), (16.8, 6.4)], e("stop", 4))
    c.disc(19.0, 3.6, 1.1, e("grey", 15), 0.8)
    return c.reduced()


MAKERS = {"keepsake.tide_chart": tide_chart, "keepsake.keel_weld": keel_weld, "keepsake.wake_line": wake_line}


def pieces():
    """The three pictures by their cuts' names, in the order the cuts are numbered in."""
    made = {}
    cycled = [n for name in P["cycled"] for n in range(P["ramps"][name][0], P["ramps"][name][0] + P["ramps"][name][1])]
    for name in NAMES:
        a = MAKERS[name]()
        assert a.shape == (SIDE, SIDE) and a.max() <= P["last"] and not np.isin(a, cycled).any(), name
        assert np.count_nonzero(a) > SIDE * SIDE // 4, name + " is too slight to read"
        made[name] = a
    return made


def laid(sheet, record):
    """The sheet's entries and its record (`sheets.room_parts` of sheets.cuts.json) with the three laid in."""
    sheet = sheet.copy()
    record = json.loads(json.dumps(record))
    for name, piece in pieces().items():
        x, y = PLACES[name]
        had = record["cuts"].get(name)
        assert had in (None, [x, y, SIDE, SIDE]), name + " is somewhere else on the sheet"
        assert had is not None or not sheet[y:y + SIDE, x:x + SIDE].any(), "something else lies at " + name
        sheet[y:y + SIDE, x:x + SIDE] = piece
        record["cuts"][name] = [x, y, SIDE, SIDE]
        if name not in record["order"]:
            record["order"].append(name)
    # (held_art.py's pictures, "held.*", come after them)
    # (and broken_art.py's, "broken.*", after those, and mind_art.py's, of the two minds, after all)
    own = [n for n in record["order"] if not n.startswith(("held.", "broken.")) and not n.endswith("_mind")
           and "unpictured" not in n]
    assert own[-len(NAMES):] == list(NAMES), "the three come last of the room's own, in their order"
    return sheet, record


def main():
    game = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
    args = [a for a in sys.argv[1:] if not a.startswith("--")]
    if args:
        game = args[0]
    picture = os.path.join(game, "pictures", "room_parts.png")
    cuts = os.path.join(game, "pictures", "sheets.cuts.json")
    with open(cuts) as f:
        was = f.read()
    doc = json.loads(was)
    old = Q.read_indexed(picture)
    sheet, doc["sheets"]["room_parts"] = laid(old, doc["sheets"]["room_parts"])
    text = json.dumps(doc, indent=1) + "\n"
    if "--check" in sys.argv:
        bad = False
        if not np.array_equal(sheet, old):
            print("pictures/room_parts.png does not hold what keepsake_art.py draws")
            bad = True
        if text != was:
            print("pictures/sheets.cuts.json does not name what keepsake_art.py draws")
            bad = True
        sys.exit(1 if bad else 0)
    Q.write_indexed(picture, sheet, P)
    with open(cuts, "w") as f:
        f.write(text)


if __name__ == "__main__":
    main()
