"""Draws the harbour-master of Small Rooms on the pack's palette, with the Python standard library alone.

    python3 tools/figures.py [<out folder: the pack's directory>]

    sprites/harbourmaster.ase      Tamsin Reed, Hollin's harbour-master, from the chest up for the talk on the page of
                                   the system: an oilskin coat and sou'wester, a lamp's glow on her face. Eight 80 by
                                   96 frames of indexed colour: 0-3 at rest (a breath, a blink), 4-7 talking; tags
                                   "idle" and "talk"; a slice "origin" at the middle of the bottom row. The game reads
                                   this file as it is (no JSON beside it)

(The people seen in the rooms are rendered: tools/render/ and tools/sheets.py.) Every part is a shape in a ramp of the
palette, lit from the upper left (a lighter edge on that side, a darker one on the other), the figure outlined in the
palette's ink (entry 1). Entries 1 to 239 only. Nothing here is random: the same file comes out on every run.
"""
import os
import sys

sys.dont_write_bytecode = True

import aseio
import palette
from draw import Canvas

S = palette.shade
INK = 1


class Figure:
    """Parts laid over each other in the order drawn, each shaded as a whole, then outlined."""

    def __init__(self, w, h, foot):
        self.w, self.h, self.foot = w, h, foot
        self.parts = []

    def y(self, u):
        return self.foot - u

    def _part(self, colours):
        c = Canvas(self.w, self.h)
        self.parts.append((c, colours))
        return c

    def poly(self, points, colours):
        self._part(colours).polygon([(x, self.y(u)) for x, u in points], 1)

    def limb(self, points, width, colours):
        c = self._part(colours)
        for (x0, u0), (x1, u1) in zip(points, points[1:]):
            c.line(round(x0), self.y(round(u0)), round(x1), self.y(round(u1)), 1, width)

    def oval(self, cx, cu, rx, ru, colours):
        self._part(colours).ellipse(cx, self.y(cu) + 0.5, rx, ru, 1)

    def dots(self, points, colour):
        c = self._part((colour, colour, colour))
        for x, u in points:
            c.dot(x, self.y(u), 1)

    def draw(self, outline=True):
        out = Canvas(self.w, self.h)
        for c, (dark, base, light) in self.parts:
            for y in range(self.h):
                for x in range(self.w):
                    if not c.rows[y][x]:
                        continue
                    if dark == base == light:
                        colour = base
                    elif not c.get(x + 1, y) or (not c.get(x, y + 1) and not c.get(x + 1, y + 1)):
                        colour = dark
                    elif not c.get(x - 1, y) or not c.get(x, y - 1):
                        colour = light
                    else:
                        colour = base
                    out.dot(x, y, colour)
        if outline:
            out.outline(INK)
        return out


def tones(name, at):
    """dark, base, light of a ramp, around its level `at`."""
    return (S(name, at - 3), S(name, at), S(name, at + 3))


# ---- the harbour-master, an Aseprite file -----------------------------------------------------------------------

AW, AH = 80, 96


def harbourmaster(breath=0, blink=False, mouth=0, tilt=0):
    oilskin, skin, grey = tones("oilskin", 7), tones("skin", 8), tones("hair", 5)
    f = Figure(AW, AH, AH - 1)
    cx = 40
    f.poly([(cx - 34, 0), (cx + 34, 0), (cx + 28, 34 + breath), (cx + 14, 42 + breath), (cx - 14, 42 + breath),
            (cx - 28, 34 + breath)], oilskin)
    f.poly([(cx - 2, 40 + breath), (cx + 2, 40 + breath), (cx + 2, 0), (cx - 2, 0)], tones("oilskin", 3))
    for u in (30, 20, 10):
        f.dots([(cx - 6, u + breath), (cx + 6, u + breath)], S("brass", 12))
    f.poly([(cx - 8, 46 + breath), (cx + 8, 46 + breath), (cx + 7, 38 + breath), (cx - 7, 38 + breath)], skin)
    head = 60 + tilt
    for side in (-1, 1):                                                # her grey hair, down to her collar
        f.oval(cx + side * 11, head - 4, 6, 12, grey)
    f.oval(cx, head, 12, 14, skin)
    f.poly([(cx - 24, head + 9), (cx + 24, head + 9), (cx + 20, head + 5), (cx - 20, head + 5)], tones("oilskin", 9))
    f.oval(cx, head + 14, 15, 8, tones("oilskin", 9))                    # the sou'wester
    if blink:
        f.dots([(cx - 6 + i, head + 1) for i in range(3)] + [(cx + 4 + i, head + 1) for i in range(3)],
               S("skin", 4))
    else:
        f.dots([(cx - 5, head + 1), (cx - 5, head + 2), (cx + 5, head + 1), (cx + 5, head + 2)], S("hair", 0))
        f.dots([(cx - 6, head + 2), (cx + 4, head + 2)], S("lamp", 15))
    f.dots([(cx - 7 + i, head + 5) for i in range(4)] + [(cx + 3 + i, head + 5) for i in range(4)], S("hair", 2))
    f.dots([(cx, head - 2), (cx + 1, head - 3)], S("skin", 5))
    width = [3, 4, 5][mouth]
    lip = [(cx - width // 2 + i, head - 7) for i in range(width)]
    if mouth:
        lip += [(cx - width // 2 + 1 + i, head - 8) for i in range(width - 2)]
    f.dots(lip, S("rust", 3 if mouth else 5))
    f.dots([(cx - 9, head - 4), (cx + 9, head - 4)], S("rust", 8))
    return f.draw()


def write_harbourmaster(out):
    shown = [harbourmaster(), harbourmaster(breath=1), harbourmaster(), harbourmaster(blink=True),
             harbourmaster(mouth=1), harbourmaster(mouth=2, tilt=-1), harbourmaster(mouth=1), harbourmaster(tilt=-1)]
    ticks = [150, 60, 150, 6, 7, 8, 7, 8]
    # (Milliseconds that come to the ticks: the game counts 70 a second and rounds each frame's end.)
    ms, total, made = [], 0, 0
    for t in ticks:
        total += t
        end = round(total * 1000 / 70)
        ms.append(end - made)
        made = end
    frames = [(m, c.rows) for m, c in zip(ms, shown)]
    for _, rows in frames:
        assert all(v < 240 for row in rows for v in row)
    tags = [("idle", 0, 3, 0, 0), ("talk", 4, 7, 0, 0)]
    slices = [("origin", [(0, AW // 2, AH - 1, 1, 1, None)])]
    aseio.write_indexed(os.path.join(out, "sprites", "harbourmaster.ase"), AW, AH, frames, palette.table(),
                        tags=tags, slices=slices)
    print("wrote sprites/harbourmaster.ase")


def main():
    out = sys.argv[1] if len(sys.argv) > 1 else os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
    os.makedirs(os.path.join(out, "sprites"), exist_ok=True)
    write_harbourmaster(out)


if __name__ == "__main__":
    main()
