"""Draws the people of Small Rooms on the pack's palette, with the Python standard library alone.

    python3 tools/figures.py [<out folder: the pack's directory>]

    sprites/captain.png, .json     the captain, the player's actor in both rooms: a courier in a blue pea coat over a
                                   cream shirt, grey trousers, black boots, a red scarf. Frames 40 by 100, the origin
                                   between the boots at the bottom and the point "head" over the cap. Seen from the
                                   front (s), the back (n) and the side walking east (e). Tags of an actor's costume:
                                   stand_s, stand_n, stand_e (each with a blink, or a turn of the head from behind),
                                   walk_s, walk_n, walk_e (four frames each, a leg and the other arm forward),
                                   talk_s, talk_e (the mouth) and talk_n (a nod); each _e tag makes its _w by mirror_as
    sprites/maren.png, .json       Maren, who keeps the chandlery: behind her counter, so only the top of her shows
                                   over it. Frames 56 by 124, the origin at her feet, the point "head". Tags idle (she
                                   stands, blinks now and then), talk (her mouth and a hand), shelf (her back turned,
                                   reaching up to the shelves: the trade page is open) and nod (she nods once, firing
                                   "pleased" on its last frame). The same sprite is her speaker in a talk shown on its
                                   own page (scenes/2d/maren.json), which plays idle and talk
    sprites/harbourmaster.ase      Tamsin Reed, Hollin's harbour-master, from the chest up for the talk on the page of
                                   the system: an oilskin coat and sou'wester, a lamp's glow on her face. Eight 80 by
                                   96 frames of indexed colour: 0-3 at rest (a breath, a blink), 4-7 talking; tags
                                   "idle" and "talk"; a slice "origin" at the middle of the bottom row. The game reads
                                   this file as it is (no JSON beside it)

Every part is a shape in a ramp of the palette, lit from the upper left (a lighter edge on that side, a darker one on
the other), the figure outlined in the palette's ink (entry 1). Entries 1 to 239 only. Nothing here is random: the
same files come out on every run.
"""
import json
import math
import os
import sys

sys.dont_write_bytecode = True

import aseio
import palette
import pngio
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


# ---- the captain ------------------------------------------------------------------------------------------------

CW, CH, CFOOT = 40, 100, 97
COAT, SHIRT, SKIN = tones("coat", 6), tones("rope", 12), tones("skin", 9)
TROUSERS, BOOTS, SCARF = tones("stone", 6), tones("stone", 3), tones("rust", 8)
CAP, HAIR = tones("coat", 4), tones("wood", 4)


def captain(view, phase=0, mouth=False, blink=False, nod=0):
    """One frame of the captain. `phase` 0-3 of a walk (-1 standing)."""
    f = Figure(CW, CH, CFOOT)
    cx = 20
    swing = [0, 1, 0, -1][phase] if phase >= 0 else 0
    bob = 1 if phase in (1, 3) else 0
    if view in ("s", "n"):
        for side in (-1, 1):
            step_up = 3 if swing == side else 0
            f.limb([(cx + side * 4, 44 + bob), (cx + side * 4, 10 + step_up)], 6, TROUSERS)
            f.poly([(cx + side * 4 - 4, 10 + step_up), (cx + side * 4 + 4, 10 + step_up), (cx + side * 4 + 4 + side, step_up),
                    (cx + side * 4 - 4 + side, step_up)], BOOTS)
        f.poly([(cx - 10, 76 + bob), (cx + 10, 76 + bob), (cx + 12, 34 + bob), (cx - 12, 34 + bob)], COAT)
        if view == "s":
            f.poly([(cx - 3, 76 + bob), (cx + 3, 76 + bob), (cx + 1, 56 + bob), (cx - 1, 56 + bob)], SHIRT)
            for u in (66, 58, 50):
                f.dots([(cx - 5, u + bob), (cx + 4, u + bob)], S("brass", 12))
        for side in (-1, 1):
            arm = side * swing * 2
            f.limb([(cx + side * 11, 74 + bob), (cx + side * 13 + arm, 58 + bob), (cx + side * 12 + arm, 46 + bob)],
                   5, COAT)
            f.oval(cx + side * 12 + arm, 43 + bob, 2.5, 3, SKIN)
        f.poly([(cx - 7, 80 + bob), (cx + 7, 80 + bob), (cx + 6, 74 + bob), (cx - 6, 74 + bob)], SCARF)
        head = 86 + bob - nod
        f.oval(cx, head, 6.5, 7.5, SKIN if view == "s" else HAIR)
        f.poly([(cx - 8, head + 5), (cx + 8, head + 5), (cx + 7, head + 10), (cx - 7, head + 10)], CAP)
        f.poly([(cx - 9, head + 5), (cx + 9, head + 5), (cx + 9, head + 3), (cx - 9, head + 3)], tones("coat", 2))
        if view == "s":
            f.dots([(cx - 6, head + 2), (cx + 6, head + 2)], S("hair", 2))
            if not blink:
                f.dots([(cx - 3, head), (cx + 2, head)], S("hair", 0))
            else:
                f.dots([(cx - 4, head), (cx - 3, head), (cx + 2, head), (cx + 3, head)], S("skin", 5))
            if mouth:
                f.dots([(cx - 1, head - 4), (cx, head - 4), (cx - 1, head - 5), (cx, head - 5)], S("rust", 3))
            else:
                f.dots([(cx - 1, head - 4), (cx, head - 4)], S("skin", 4))
    else:  # side view, facing east
        back, front = -swing * 7, swing * 7
        for offset, shade in ((back, -2), (front, 0)):
            col = tuple(max(0, v + shade) for v in TROUSERS)
            knee = (cx + offset // 2 + (1 if offset < 0 else 0), 26 + bob)
            f.limb([(cx, 44 + bob), knee, (cx + offset, 10 + (2 if offset < 0 else 0))], 6, col)
            f.poly([(cx + offset - 3, 10), (cx + offset + 5, 10), (cx + offset + 7, 1), (cx + offset - 3, 1)], BOOTS)
        f.limb([(cx - 1, 74 + bob), (cx - 2 - front // 2, 58 + bob), (cx - 1 - front, 46 + bob)], 5,
               tones("coat", 4))
        f.poly([(cx - 7, 76 + bob), (cx + 6, 76 + bob), (cx + 8, 34 + bob), (cx - 9, 34 + bob)], COAT)
        f.limb([(cx + 1, 74 + bob), (cx + 2 + front // 2, 58 + bob), (cx + 1 + front, 46 + bob)], 5, COAT)
        f.oval(cx + 1 + front, 43 + bob, 2.5, 3, SKIN)
        f.poly([(cx - 5, 80 + bob), (cx + 6, 80 + bob), (cx + 5, 74 + bob), (cx - 5, 74 + bob)], SCARF)
        head = 86 + bob - nod
        f.oval(cx + 1, head, 6.5, 7.5, SKIN)
        f.oval(cx - 3, head + 1, 3.5, 5.5, HAIR)
        f.poly([(cx - 7, head + 5), (cx + 7, head + 5), (cx + 6, head + 10), (cx - 6, head + 10)], CAP)
        f.poly([(cx - 3, head + 5), (cx + 11, head + 5), (cx + 11, head + 3), (cx - 3, head + 3)], tones("coat", 2))
        f.dots([(cx + 4, head)] if not blink else [(cx + 4, head), (cx + 5, head)],
               S("hair", 0) if not blink else S("skin", 5))
        f.dots([(cx + 7, head - 1)], S("skin", 6))
        if mouth:
            f.dots([(cx + 5, head - 4), (cx + 6, head - 4), (cx + 5, head - 5)], S("rust", 3))
        else:
            f.dots([(cx + 5, head - 4), (cx + 6, head - 4)], S("skin", 4))
    return f.draw()


def captain_sprite():
    frames, tags = [], {}

    def run(name, made, ticks, **tag):
        first = len(frames)
        for canvas, t in zip(made, ticks):
            frames.append((canvas, t))
        tags[name] = dict({"from": first, "to": len(frames) - 1}, **tag)

    run("stand_s", [captain("s"), captain("s", blink=True)], [210, 8])
    run("stand_n", [captain("n"), captain("n", nod=1)], [240, 40])
    run("stand_e", [captain("e"), captain("e", blink=True)], [190, 8], mirror_as="stand_w")
    run("walk_s", [captain("s", p) for p in range(4)], [9] * 4)
    run("walk_n", [captain("n", p) for p in range(4)], [9] * 4)
    run("walk_e", [captain("e", p) for p in range(4)], [9] * 4, mirror_as="walk_w")
    run("talk_s", [captain("s", mouth=True), captain("s")], [7, 6])
    run("talk_n", [captain("n", nod=1), captain("n")], [12, 12])
    run("talk_e", [captain("e", mouth=True), captain("e")], [7, 6], mirror_as="talk_w")
    return frames, tags, {"head": {"at": [CW // 2, CFOOT - 98 + 1]}}, CFOOT


# ---- Maren ------------------------------------------------------------------------------------------------------

MW, MH, MFOOT = 56, 124, 121
APRON, DRESS, MSKIN = tones("rope", 11), tones("rust", 7), tones("skin", 10)
MHAIR = tones("hair", 5)


def maren(pose="front", mouth=False, blink=False, hand=False, nod=0):
    f = Figure(MW, MH, MFOOT)
    cx = 28
    # (Her legs and the foot of her skirt are behind the counter: drawn all the same, for the hit test's sake.)
    f.poly([(cx - 12, 80), (cx + 12, 80), (cx + 10, 56), (cx + 17, 0), (cx - 17, 0), (cx - 10, 56)], DRESS)
    if pose == "front":
        f.poly([(cx - 6, 74), (cx + 6, 74), (cx + 7, 56), (cx + 12, 10), (cx - 12, 10), (cx - 7, 56)], APRON)
        f.poly([(cx - 10, 58), (cx + 10, 58), (cx + 10, 55), (cx - 10, 55)], tones("rope", 8))
        f.limb([(cx - 13, 78), (cx - 16, 62), (cx - 10, 52)], 5, DRESS)
        f.oval(cx - 9, 51, 3, 3, MSKIN)
        if hand:
            f.limb([(cx + 13, 78), (cx + 18, 66), (cx + 16, 58)], 5, DRESS)
            f.oval(cx + 16, 56, 3, 3, MSKIN)
        else:
            f.limb([(cx + 13, 78), (cx + 16, 62), (cx + 10, 52)], 5, DRESS)
            f.oval(cx + 9, 51, 3, 3, MSKIN)
        f.poly([(cx - 3, 84), (cx + 3, 84), (cx + 3, 78), (cx - 3, 78)], MSKIN)
        head = 92 - nod
        f.oval(cx, head + 2, 9, 7, MHAIR)
        f.oval(cx + 7, head + 8, 4, 4, MHAIR)                       # the bun
        f.oval(cx, head, 6.5, 8, MSKIN)
        f.poly([(cx - 7, head + 8), (cx + 7, head + 8), (cx + 6, head + 4), (cx - 7, head + 3)], MHAIR)
        if blink:
            f.dots([(cx - 3, head + 1), (cx - 2, head + 1), (cx + 2, head + 1), (cx + 3, head + 1)], S("skin", 5))
        else:
            f.dots([(cx - 3, head + 1), (cx + 3, head + 1)], S("hair", 0))
        f.dots([(cx - 4, head - 2), (cx + 4, head - 2)], S("rust", 9))
        if mouth:
            f.dots([(cx - 1, head - 4), (cx, head - 4), (cx + 1, head - 4), (cx, head - 5)], S("rust", 2))
        else:
            f.dots([(cx - 1, head - 4), (cx, head - 4), (cx + 1, head - 4)], S("rust", 5))
    else:  # her back turned, a hand up to the shelf
        f.poly([(cx - 4, 74), (cx + 4, 74), (cx + 4, 40), (cx - 4, 40)], tones("rope", 9))   # the apron's ties
        f.limb([(cx - 13, 78), (cx - 15, 60), (cx - 12, 50)], 5, DRESS)
        f.limb([(cx + 13, 78), (cx + 18, 96), (cx + 18, 112)], 5, DRESS)
        f.oval(cx + 18, 114, 3, 3, MSKIN)
        f.oval(cx, 94, 9, 9, MHAIR)
        f.oval(cx, 100, 4, 4, tones("hair", 6))
    return f.draw()


def maren_sprite():
    frames, tags, events = [], {}, {}

    def run(name, made, ticks, **tag):
        first = len(frames)
        for canvas, t in zip(made, ticks):
            frames.append((canvas, t))
        tags[name] = dict({"from": first, "to": len(frames) - 1}, **tag)

    run("idle", [maren(), maren(blink=True), maren()], [180, 8, 120])
    run("talk", [maren(mouth=True), maren(), maren(mouth=True, hand=True), maren(hand=True)], [7, 6, 7, 8])
    run("shelf", [maren("back")], [70])
    run("nod", [maren(nod=1), maren(nod=2), maren(nod=1), maren()], [6, 8, 6, 10], repeat=1)
    events["nod"] = {str(tags["nod"]["to"]): "pleased"}
    return frames, tags, {"head": {"at": [MW // 2, MFOOT - 104]}}, MFOOT, events


# ---- writing a sprite of JSON and a sheet -----------------------------------------------------------------------

def write_sprite(out, name, frames, tags, points, foot, events=None, hit="pixels"):
    w, h = frames[0][0].width, frames[0][0].height
    across = min(len(frames), 4096 // w)
    rows_of = (len(frames) + across - 1) // across
    sheet = Canvas(w * across, h * rows_of)
    listed = []
    for i, (canvas, ticks) in enumerate(frames):
        x, y = (i % across) * w, (i // across) * h
        sheet.blit(canvas, x, y)
        listed.append({"cut": [x, y, w, h], "origin": [w // 2, foot], "ticks": ticks})
    for row in sheet.rows:
        assert all(v < 240 for v in row), name
    pngio.write_indexed(os.path.join(out, "sprites", name + ".png"), sheet.width, sheet.height, sheet.rows,
                        palette.table())
    doc = {"format": 1, "sheet": name + ".png", "frames": listed, "tags": tags, "points": points, "hit": hit}
    if events:
        doc["events"] = events
    text = "{\n"
    text += '  "format": 1,\n  "sheet": %s,\n  "frames": [\n' % json.dumps(doc["sheet"])
    text += ",\n".join("    " + json.dumps(f) for f in listed) + "\n  ],\n"
    text += '  "tags": {\n' + ",\n".join("    %s: %s" % (json.dumps(k), json.dumps(v)) for k, v in tags.items())
    text += "\n  },\n"
    if events:
        text += '  "events": %s,\n' % json.dumps(events)
    text += '  "points": %s,\n  "hit": %s\n}\n' % (json.dumps(points), json.dumps(hit))
    assert json.loads(text) == doc
    with open(os.path.join(out, "sprites", name + ".json"), "w", encoding="utf-8", newline="\n") as f:
        f.write(text)
    print("wrote sprites/%s.json and its sheet" % name)


# ---- the harbour-master, an Aseprite file -----------------------------------------------------------------------

AW, AH = 80, 96
OILSKIN, HSKIN, HAIR_GREY = tones("oilskin", 7), tones("skin", 8), tones("hair", 5)


def harbourmaster(breath=0, blink=False, mouth=0, tilt=0):
    f = Figure(AW, AH, AH - 1)
    cx = 40
    f.poly([(cx - 34, 0), (cx + 34, 0), (cx + 28, 34 + breath), (cx + 14, 42 + breath), (cx - 14, 42 + breath),
            (cx - 28, 34 + breath)], OILSKIN)
    f.poly([(cx - 2, 40 + breath), (cx + 2, 40 + breath), (cx + 2, 0), (cx - 2, 0)], tones("oilskin", 3))
    for u in (30, 20, 10):
        f.dots([(cx - 6, u + breath), (cx + 6, u + breath)], S("brass", 12))
    f.poly([(cx - 8, 46 + breath), (cx + 8, 46 + breath), (cx + 7, 38 + breath), (cx - 7, 38 + breath)], HSKIN)
    head = 60 + tilt
    for side in (-1, 1):                                                # her grey hair, down to her collar
        f.oval(cx + side * 11, head - 4, 6, 12, HAIR_GREY)
    f.oval(cx, head, 12, 14, HSKIN)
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
    frames, tags, points, foot = captain_sprite()
    write_sprite(out, "captain", frames, tags, points, foot)
    frames, tags, points, foot, events = maren_sprite()
    write_sprite(out, "maren", frames, tags, points, foot, events)
    write_harbourmaster(out)


if __name__ == "__main__":
    main()
