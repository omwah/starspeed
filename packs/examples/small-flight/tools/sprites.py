"""Paints the wardens' speaker, a sprite, in full colour (tools/soft.py), as Aseprite files.

    python3 tools/sprites.py

    sprites/warden.ase        the warden from the chest up, eight 320 x 384 frames, her head in the upper third and her
                              coat running off the bottom of the frame (so that its lower edge never shows): 0-3 at
                              rest (0 and 2 as she is, 1 a breath: her shoulders a little higher, 3 a short blink,
                              once in five seconds), 4-7 talking (her head a little lower on 5 and 7, no more); tags
                              "idle" (0-3) and "talk" (4-7); a slice "origin" whose pivot is the middle of the
                              frame's bottom row, and a slice "mouth" of one pixel where her mouth goes, keyed
                              where it moves
    sprites/warden_mouth.ase  her mouth, three 48 x 20 frames, each a little more open than the last: shut, parted,
                              open; tags "idle" (0) and "talk" (0-2, to and fro); a slice "origin" at the middle of
                              the lip

scenes/2d/warden.json places her origin at the middle of the bottom of a scene of 320 by 384, the frame's own size: the
plain talk page fits that to its scene frame by its height, so her coat reaches the frame's bottom.

The game reads warden_mouth.ase as it is. warden.ase is brought in as sprites/warden.json and sprites/warden.png by

    starspeed-pack sprite import sprites/warden.ase

which keeps the JSON's mouth layer and its "hit" (an Aseprite file has neither); the game reads that JSON. Each
frame's milliseconds are those that come to the ticks in TICKS and MOUTH_TICKS (the game counts 70 ticks a second).
She is drawn in units of four pixels, 80 by 96 of them. The same run writes the same files.
"""
import math
import os
import sys

sys.dont_write_bytecode = True

import aseio
import palette
import soft

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(HERE)
C = {name: value[1:4] for name, value in palette.UI.items()}
SCALE = 4          # pixels to a unit

FRAME = (80, 96)   # a frame of the warden, in units
MOUTH = (12, 5)    # a frame of her mouth
# Each frame of the warden: how far her head is moved down, whether her shoulders are raised (a breath),
# and whether her eyes are shut. No part of her moves more than a unit from one frame to the next.
HEAD = [
    (0, False, False),  # 0 at rest
    (0, True, False),   # 1 a breath: her shoulders a pixel higher
    (0, False, False),  # 2 at rest
    (0, False, True),   # 3 a blink
    (0, False, False),  # 4-7 talking: her head a pixel lower on 5 and 7
    (.6, False, False),
    (0, False, False),
    (.6, False, False),
]
HEAD_X, HEAD_Y = 40, 34   # the head's middle in a frame at rest: the upper third of the frame
COAT_TOP = 55             # the top of her shoulders at rest
ORIGIN = (160, 383)       # the point of a frame of the warden that is put where she is placed, in pixels
MOUTH_AT = [(HEAD_X * SCALE, int((HEAD_Y + dy + 10) * SCALE)) for dy, _, _ in HEAD]   # her mouth, by frame, in pixels
TICKS = [150, 60, 150, 6, 12, 12, 12, 12]   # each frame of the warden, in ticks of the game's clock
MOUTH_ORIGIN = (24, 9)
MOUTH_TICKS = [4, 5, 6]


def warden(dy, breath, blink):
    w, h = FRAME
    p = soft.Paint(w, h, SCALE)
    # The coat over her shoulders, wider as it goes down and on past the frame's bottom, a lighter edge to the
    # collar and the left side, and its clasps.
    top = COAT_TOP - (.6 if breath else 0)
    p.rect(HEAD_X - 6, HEAD_Y + 12, 13, 14, C["teal_dark"], 1.0)                                  # the neck
    p.polygon([(HEAD_X - 20, top + 1), (HEAD_X + 20, top + 1), (HEAD_X + 38, h + 4), (HEAD_X - 38, h + 4)], C["navy_3"], .9, .3, round_=1)
    p.line([(HEAD_X - 20.4, top + 1), (HEAD_X - 38, h + 2)], C["navy_4"], 1.0, soft=.4)
    for side in (-1, 1):                                                                          # the sleeves' folds
        p.line([(HEAD_X + side * 17, top + 9), (HEAD_X + side * 24, h + 2)], C["navy_2"], .9, soft=1.0)
    p.line([(HEAD_X, top + 2), (HEAD_X, h + 2)], C["navy_2"], .8, soft=.4)
    p.line([(HEAD_X - 10, top + .5), (HEAD_X + 10, top + .5)], C["edge"], 1.3)
    for y in range(COAT_TOP + 4, h, 5):
        p.ellipse(HEAD_X, y + .5, .95, .95, C["amber"], .9, .3)
    # The head, lit from the left.
    cx, cy = HEAD_X, HEAD_Y + dy
    p.ellipse(cx, cy, 15.2, 18.2, lambda x, y: soft.mixed(C["teal"], C["teal_dark"], soft.between(x + y * .2, .3, 1.05)), .9, .4)
    p.ellipse(cx - 7.5, cy + 6, 3.4, 2.4, soft.mixed(C["teal"], C["white"], .18), 0, soft=1.6)
    p.line([(cx - .4, cy + 2.5), (cx + 1.0, cy + 5.6), (cx - .5, cy + 6.2)], C["teal_dark"], .7, soft=.25)
    # The eyes.
    for ex in (cx - 6, cx + 6):
        if blink:
            p.line([(ex - 1.9, cy - .3), (ex, cy + .3), (ex + 1.9, cy - .3)], C["ink"], .6)
            continue
        p.ellipse(ex, cy - .4, 2.1, 1.45, C["white"], .4)
        p.ellipse(ex, cy - .3, .85, 1.1, C["ink"], 0)
        p.ellipse(ex - .3, cy - .8, .28, .28, C["white"], 0)
        p.line([(ex - 2.1, cy - .8), (ex - .8, cy - 1.9), (ex + .8, cy - 1.9), (ex + 2.1, cy - .8)], C["teal_dark"], .5)
    # The helmet over the top of it, with its band.
    dome = [(cx + 16.4 * math.cos(math.radians(a)), cy - 7 - 13 * math.sin(math.radians(a))) for a in range(0, 181, 12)]
    p.polygon(dome, lambda x, y: soft.mixed(C["grey_3"], C["grey_2"], soft.between(x, .1, .7)), 1.3, .4, round_=.3)
    p.line([(cx - 10, cy - 13.4), (cx - 8.6, cy - 15.4), (cx - 6.4, cy - 16.8)], C["grey_4"], 1.1, soft=.4)
    p.rect(cx - 16.7, cy - 8, 33.4, 2.2, C["violet"], 1.0, .3, round_=1)
    return p.pixels()


def mouth(shape):
    """Shut: a line. Parted: the line, a little dark under its middle. Open: lips round a dark opening."""
    p = soft.Paint(*MOUTH, SCALE)
    if shape == 0:
        p.line([(3.2, 2.2), (6, 2.5), (8.8, 2.2)], C["ink"], .6)
    elif shape == 1:
        p.ellipse(6, 2.7, 2.5, .9, C["red_dark"], .3)
        p.line([(3.2, 2.2), (6, 2.3), (8.8, 2.2)], C["ink"], .6)
    else:
        p.ellipse(6, 2.7, 3.0, 1.95, C["ink"], 0)
        p.ellipse(6, 2.8, 2.4, 1.35, C["red_dark"], .3)
    return p.pixels()


def milliseconds(ticks):
    """Each frame's milliseconds, so that the game, which ends each frame at the tick nearest the moment it ends
    (counted from the first frame's start, a half rounded up), shows it for its ticks."""
    out, total, ms_total = [], 0, 0
    for t in ticks:
        total += t
        end = (total * 1000 * 2 + 70) // (70 * 2)   # the millisecond nearest the frame's last tick's end
        out.append(end - ms_total)
        ms_total = end
    given, so_far = 0, 0
    for t, ms in zip(ticks, out):   # (the game's own sum, to be sure)
        so_far += ms
        assert (so_far * 70 + 500) // 1000 - given == t
        given += t
    return out


def keys_of(points):
    """A slice of one pixel at each point, keyed on the frames where it moves."""
    keys = []
    for frame, (x, y) in enumerate(points):
        if frame == 0 or points[frame - 1] != (x, y):
            keys.append((frame, x, y, 1, 1, None))
    return keys


def flat(rows):
    """The rows as the Aseprite writer has them: each pixel's red, green, blue and how solid it is, one after the other."""
    return [[v for pixel in row for v in pixel] for row in rows]


def write():
    folder = os.path.join(ROOT, "sprites")
    os.makedirs(folder, exist_ok=True)
    w, h = (v * SCALE for v in FRAME)
    aseio.write_rgba(
        os.path.join(folder, "warden.ase"), w, h,
        list(zip(milliseconds(TICKS), [flat(warden(*f)) for f in HEAD])),
        tags=[("idle", 0, 3, 0, 0), ("talk", 4, 7, 0, 0)],
        slices=[("origin", [(0, 0, 0, w, h, ORIGIN)]), ("mouth", keys_of(MOUTH_AT))], layer="warden")
    w, h = (v * SCALE for v in MOUTH)
    aseio.write_rgba(
        os.path.join(folder, "warden_mouth.ase"), w, h,
        list(zip(milliseconds(MOUTH_TICKS), [flat(mouth(s)) for s in range(3)])),
        tags=[("idle", 0, 0, 0, 0), ("talk", 0, 2, 2, 0)],
        slices=[("origin", [(0, 0, 0, w, h, MOUTH_ORIGIN)])], layer="mouth")


if __name__ == "__main__":
    write()
