"""Draws the pictures of Small Rooms that are not sprites, on the pack's palette, with the Python standard library alone.

    python3 tools/backdrops.py [<out folder: the pack's directory>]

    pictures/chandlery.png         640 x 360: Maren's chandlery on Hollin's quay at night. Plaster walls warm under two
                                   hanging lamps, a wainscot and floorboards; the door to the quay (left), the window on
                                   the harbour (a moon over the swell, masts, a far lamp), a pale patch where the tide
                                   clock hangs, the curtained way to the workshop, shelves of jars, rope and tins behind
                                   the counter (a ship in a bottle on the middle one), the counter with a bell and a
                                   ledger, and a stack of three barrels on the floor
    pictures/workshop.png          640 x 360: the workshop behind it. Stone walls, flagstones, the way back to the shop
                                   (lit beyond), a pegboard of tools with an empty peg, a small high window, the stove
                                   (its door open: the fire is a sprite), a shelf of crates, and the workbench across
                                   the foreground with a vice and shavings
    pictures/title.png             640 x 360: the quay at night from the water, the chandlery's lit window and sign
    pictures/systems/hollin.png    320 x 180: Hollin's harbour, for the page of the system

Where things stand is tools/layout.py's, so that the rooms' hotspots and floors (tools/tiled_rooms.py) lie over what
is drawn. Every picture uses entries 1 to 239 of the palette (tools/palette.py) and none of 240 to 255, which a room
gives the toolkit. Nothing here is random: the same files come out on every run.
"""
import math
import os
import sys

sys.dont_write_bytecode = True

import layout
import palette
import pngio
from draw import Canvas, dither, grain

P = palette
S = P.shade
W, H = layout.SPACE


def lit(canvas, x, y, w, h, name, base, lamps, low=0, high=15, speck=0):
    """A rectangle in a ramp, its level `base` raised near each lamp (x, y, strength, reach) and dithered."""
    for yy in range(max(0, y), min(canvas.height, y + h)):
        for xx in range(max(0, x), min(canvas.width, x + w)):
            level = base(yy) if callable(base) else base
            for lx, ly, strength, reach in lamps:
                d = math.hypot(xx - lx, (yy - ly) * 1.2)
                level += strength * max(0.0, 1 - d / reach) ** 1.6
            if speck and grain(xx, yy, speck) < 10:
                level -= 1
            canvas.dot(xx, yy, S(name, max(low, min(high, dither(xx, yy, level)))))


def frame_box(c, x, y, w, h, wood=6, width=5):
    """A wooden frame round a rectangle: lit on its top and left, shaded on its bottom and right."""
    c.rect(x - width, y - width, w + 2 * width, width, S("wood", wood + 3))
    c.rect(x - width, y, width, h, S("wood", wood + 1))
    c.rect(x + w, y, width, h, S("wood", wood - 2))
    c.rect(x - width, y + h, w + 2 * width, width, S("wood", wood - 3))
    c.rect(x - width - 1, y - width - 1, w + 2 * width + 2, 1, 1)
    c.rect(x - width - 1, y + h + width, w + 2 * width + 2, 1, 1)
    c.rect(x - width - 1, y - width, 1, h + 2 * width, 1)
    c.rect(x + w + width, y - width, 1, h + 2 * width, 1)


def harbour_view(c, x, y, w, h, moon=True, seed=1):
    """The harbour at night through an opening: dusk over the sea, a moon, its path on the swell, masts and a lamp."""
    horizon = y + h * 11 // 20
    c.ramp(x, y, w, horizon - y, "dusk", 1, 6)
    for i in range(18):
        sx, sy = x + grain(i, 1, seed) * w // 256, y + grain(i, 2, seed) * (horizon - y) // 300
        c.dot(sx, sy, S("lamp", 14))
    if moon:
        mx, my = x + w * 7 // 10, y + (horizon - y) // 3
        c.ellipse(mx, my, 9, 9, S("lamp", 13))
        c.ellipse(mx - 3, my - 2, 3, 3, S("lamp", 15))
    c.rect(x, horizon - 4, w, 4, S("stone", 2))   # the far shore
    for i in range(0, w, 7):
        c.rect(x + i, horizon - 4 - grain(i, 3, seed) % 5, 5, 4, S("stone", 2 + grain(i, 4, seed) % 2))
    c.ramp(x, horizon, w, y + h - horizon, "sea", 3, 7)
    for yy in range(horizon + 2, y + h, 3):                           # the swell
        for xx in range(x, x + w):
            if grain(xx // 3, yy, seed) < 40:
                c.dot(xx, yy, S("sea", 9))
    if moon:
        mx = x + w * 7 // 10
        for yy in range(horizon + 1, y + h, 2):                       # the moon's path
            spread = 2 + (yy - horizon) // 3
            for xx in range(mx - spread, mx + spread):
                if grain(xx, yy, seed + 7) < 120:
                    c.dot(xx, yy, S("sea", 13 + (grain(xx, yy, 3) & 1)))
    for i, (mx, top) in enumerate([(x + w // 5, y + h // 6), (x + w // 2 - 6, y + h // 4)]):   # two masts
        c.line(mx, top, mx, horizon + 6, S("dusk", 0), 2)
        c.line(mx - 12, top + 14, mx + 12, top + 14, S("dusk", 0))
        c.polygon([(mx - 26, horizon + 6), (mx + 22, horizon + 6), (mx + 16, horizon + 12), (mx - 20, horizon + 12)],
                  S("dusk", 0))
    lx = x + w - w // 6                                               # a lamp on a far post
    c.line(lx, horizon - 22, lx, horizon, S("stone", 1))
    c.ellipse(lx, horizon - 24, 2, 2, S("lamp", 13))
    for yy in range(horizon + 2, y + h, 3):
        c.dot(lx + (grain(lx, yy, 2) % 3) - 1, yy, S("lamp", 9))


def barrel(c, x, y, w, h, light=0):
    """A barrel standing, (x, y) its top left corner: a cylinder of staves, brass hoops, lit from the left."""
    for yy in range(y, y + h):
        bulge = 2 * math.sin(math.pi * (yy - y) / h)
        left, right = x - bulge, x + w + bulge
        for xx in range(int(left), int(right) + 1):
            t = (xx - left) / max(1, right - left)
            level = 9 + light - 9 * abs(t - 0.32) - (2 if (xx - x) % 7 == 0 else 0)
            c.dot(xx, yy, S("wood", max(1, min(13, dither(xx, yy, level)))))
    for hoop in (y + 3, y + h // 2 - 2, y + h - 6):
        for xx in range(x - 2, x + w + 3):
            t = (xx - x) / max(1, w)
            c.dot(xx, hoop, S("brass", max(2, min(14, int(11 - 9 * abs(t - 0.3))))))
            c.dot(xx, hoop + 1, S("brass", max(1, min(14, int(7 - 7 * abs(t - 0.3))))))
    c.ellipse(x + w / 2, y + 1, w / 2, 3, S("wood", 11 + light))
    c.ellipse(x + w / 2, y + 1, w / 2 - 3, 2, S("wood", 7 + light))


def jar(c, x, y, w, h, ramp, fill):
    c.rect(x, y + h // 5, w, h - h // 5, S(ramp, fill))
    c.rect(x, y + h // 5, 2, h - h // 5, S(ramp, fill + 4))
    c.rect(x + w - 2, y + h // 5, 2, h - h // 5, S(ramp, max(0, fill - 4)))
    c.rect(x + 1, y, w - 2, h // 5, S("rust", 6))
    c.rect(x + 2, y + h // 2, w - 4, h // 4, S("rope", 12))   # a label


def coil(c, cx, cy, r):
    for i in range(r, 2, -3):
        c.ellipse(cx, cy, i, i * 3 // 4, S("rope", 4 + (r - i) % 6 + (i == r) * 2))
    c.ellipse(cx, cy, 2, 2, S("rope", 2))


def hanging_lamp(c, x, y, chain):
    for yy in range(0, chain, 3):
        c.rect(x, yy, 1, 2, S("stone", 6))
    c.polygon([(x - 8, chain), (x + 9, chain), (x + 5, chain + 6), (x - 4, chain + 6)], S("brass", 8))
    c.rect(x - 5, chain + 6, 11, 10, S("lamp", 14))
    c.rect(x - 2, chain + 8, 5, 6, S("lamp", 15))
    c.rect(x - 6, chain + 16, 13, 3, S("brass", 6))


def chandlery():
    L = layout.SHOP
    c = Canvas(W, H)
    floor = L["floor_top"]
    lamps = [(200, 40, 4.5, 260), (520, 40, 5.0, 240)]
    lit(c, 0, 0, W, 196, "plaster", lambda y: 4 + y / 60, lamps, high=14, speck=5)
    # The wainscot: panels of wood under a rail.
    lit(c, 0, 196, W, floor - 196, "wood", 4, [(l[0], l[1], l[2] * 0.6, l[3]) for l in lamps], low=2, high=10)
    c.rect(0, 194, W, 3, S("wood", 10))
    c.rect(0, 197, W, 1, S("wood", 3))
    for px in range(8, W, 46):
        c.rect(px, 202, 38, floor - 208, S("wood", 4))
        c.rect(px, 202, 38, 1, S("wood", 2))
        c.rect(px, floor - 7, 38, 1, S("wood", 7))
    c.rect(0, floor - 2, W, 2, S("wood", 2))
    # The floorboards, running toward the back wall.
    vanish = (320, -260)
    for yy in range(floor, H):
        for xx in range(W):
            t = (yy - floor) / (H - floor)
            # Which board: the line from the vanishing point through (xx, yy), where it meets the bottom.
            u = vanish[0] + (xx - vanish[0]) * (H - vanish[1]) / (yy - vanish[1])
            board = int((u + 2000) // 34)
            edge = (u + 2000) % 34 < 1.6
            level = 4 + t * 4 + (board % 3) * 0.6
            for lx, ly, strength, reach in lamps:
                level += strength * 0.5 * max(0.0, 1 - math.hypot(xx - lx, (yy - 250) * 2.2) / reach)
            if grain(int(u // 3), yy // 2, board) < 30:
                level -= 1
            c.dot(xx, yy, 1 if edge else S("wood", max(2, min(12, dither(xx, yy, level)))))
    # The door to the quay: a frame, a panelled door, a pane of night glass, a brass handle.
    x, y, w, h = L["front_door"]
    frame_box(c, x, y, w, h)
    lit(c, x, y, w, h, "wood", 5, [(x + 10, y + 20, 2, 90)], low=2, high=10)
    harbour_view(c, x + 12, y + 12, w - 24, 50, moon=False, seed=3)
    frame_box(c, x + 12, y + 12, w - 24, 50, 7, 2)
    for py in (y + 76, y + 118):
        c.rect(x + 12, py, w - 24, 34, S("wood", 4))
        c.rect(x + 12, py, w - 24, 1, S("wood", 2))
        c.rect(x + 12, py + 33, w - 24, 1, S("wood", 8))
    c.ellipse(x + w - 12, y + h // 2 + 8, 4, 4, S("brass", 12))
    c.dot(x + w - 13, y + h // 2 + 7, S("brass", 15))
    # The window on the harbour, with its sill.
    x, y, w, h = L["window"]
    harbour_view(c, x, y, w, h, seed=1)
    frame_box(c, x, y, w, h, 7, 6)
    c.rect(x + w // 2 - 2, y, 4, h, S("wood", 6))
    c.rect(x, y + h // 2 - 2, w, 4, S("wood", 7))
    c.rect(x - 12, y + h + 6, w + 24, 6, S("wood", 11))
    c.rect(x - 12, y + h + 12, w + 24, 2, S("wood", 3))
    # Where the tide clock hangs: a nail, and the clock's faint shadow on the plaster to its right.
    cx, cy = L["clock_at"]
    for yy in range(cy - 118, cy + 2):
        for xx in range(cx + 20, cx + 26):
            if (xx + yy) % 2 == 0 and c.get(xx, yy) >= P.first("plaster") + 2:
                c.dot(xx, yy, c.get(xx, yy) - 2)
    c.rect(cx - 1, cy - 130, 2, 3, S("stone", 3))
    # The curtained way to the workshop: a dark doorway, the curtain drawn half across.
    x, y, w, h = L["doorway"]
    frame_box(c, x, y, w, h, 6, 5)
    c.ramp(x, y, w, h, "wood", 1, 3)
    c.rect(x, y, w, 4, S("stone", 6))
    # (The curtain hangs straight from its rail, gathered at the left, and is tied back at the height of a hand.)
    tie = y + h * 3 // 5
    for yy in range(y + 4, y + h):
        reach = w * 2 // 3 if yy < tie - 30 else (w // 4 if yy < tie + 6 else w // 4 + (yy - tie - 6) // 3)
        if tie - 30 <= yy < tie:
            reach = w * 2 // 3 - (w * 2 // 3 - w // 4) * (yy - (tie - 30)) // 30
        for xx in range(x, x + min(w, reach)):
            fold = math.sin((xx - x) / 3.2)
            c.dot(xx, yy, S("rust", max(1, min(12, dither(xx, yy, 6 + fold * 2.5 - (xx - x) / 30)))))
    c.rect(x + w // 4 - 3, tie - 2, 6, 5, S("brass", 9))
    # The shelves behind the counter: jars, coils of rope, tins, and the ship in a bottle.
    x, y, w, h = L["shelves"]
    for i, sy in enumerate((y + 38, y + 82, y + 126)):
        c.rect(x, sy, w, 5, S("wood", 10))
        c.rect(x, sy + 5, w, 2, S("wood", 3))
        for b in range(x + 4, x + w - 4, 24):
            kind = (b // 24 + i) % 4
            if i == 1 and L["bottle"][0] - 8 <= b <= L["bottle"][0] + L["bottle"][2]:
                continue
            if kind == 0:
                jar(c, b, sy - 26, 16, 26, "glass", 7)
            elif kind == 1:
                coil(c, b + 9, sy - 9, 10)
            elif kind == 2:
                jar(c, b + 1, sy - 20, 14, 20, "brass", 8)
            else:
                jar(c, b, sy - 30, 18, 30, "sea", 9)
    bx, by, bw, bh = L["bottle"]
    c.ellipse(bx + bw // 2, by + bh // 2, bw // 2, bh // 2, S("glass", 10))
    c.ellipse(bx + bw // 2, by + bh // 2 - 2, bw // 2 - 3, bh // 2 - 4, S("glass", 6))
    c.rect(bx + bw - 2, by + bh // 2 - 3, 7, 6, S("rope", 9))
    c.polygon([(bx + 12, by + 15), (bx + 36, by + 15), (bx + 32, by + 19), (bx + 15, by + 19)], S("wood", 5))
    c.line(bx + 24, by + 4, bx + 24, by + 15, S("wood", 3))
    c.polygon([(bx + 25, by + 5), (bx + 33, by + 13), (bx + 25, by + 13)], S("rope", 15))
    c.polygon([(bx + 23, by + 6), (bx + 17, by + 13), (bx + 23, by + 13)], S("rope", 13))
    c.rect(bx + bw // 2 - 12, by + 3, 8, 2, S("glass", 15))
    # The counter: its top lit, its front in panels, a bell and a ledger on it.
    x, y, w, h = L["counter"]
    lit(c, x, y + 8, w, h - 8, "wood", lambda yy: 7 - (yy - y) / 30, [(520, 140, 3, 200)], low=2, high=11)
    for px in range(x + 10, x + w - 10, 52):
        c.rect(px, y + 18, 44, h - 26, S("wood", 4))
        c.rect(px, y + 18, 44, 1, S("wood", 2))
        c.rect(px, y + h - 9, 44, 1, S("wood", 8))
        c.rect(px, y + 18, 1, h - 26, S("wood", 3))
    c.rect(x - 4, y, w + 8, 8, S("wood", 12))
    c.rect(x - 4, y + 8, w + 8, 2, S("wood", 2))
    c.rect(x - 4, y - 1, w + 8, 1, S("wood", 13))
    c.ellipse(x + 30, y - 6, 8, 6, S("brass", 10))
    c.rect(x + 22, y - 1, 17, 2, S("brass", 6))
    c.dot(x + 27, y - 9, S("brass", 15))
    c.rect(x + 150, y - 4, 40, 4, S("rust", 4))       # the ledger
    c.rect(x + 152, y - 5, 36, 2, S("rope", 14))
    c.rect(x + 169, y - 5, 2, 2, S("rust", 3))
    # Three barrels: two on the floor, one on them.
    x, y, w, h = L["barrels"]
    barrel(c, x + 2, y + 34, 38, 40)
    barrel(c, x + 44, y + 36, 38, 38, -1)
    barrel(c, x + 22, y - 2, 38, 38, 1)
    c.ellipse(x + w // 2, y + h - 1, w // 2 + 4, 4, S("wood", 2))
    barrel(c, x + 2, y + 34, 38, 40)
    barrel(c, x + 44, y + 36, 38, 38, -1)
    # The two lamps that hang from the ceiling.
    hanging_lamp(c, 200, 0, 22)
    hanging_lamp(c, 520, 0, 18)
    return c


def BAYER_LIT(x, y, amount):
    """Whether a pixel is lit, so that a fraction `amount` of the pixels of a place are (ordered dither)."""
    return dither(x, y, amount * 0.75) >= 1


def stone_wall(c, x, y, w, h, base, lamps, seed):
    """Courses of stone blocks, each its own shade, with dark joints."""
    for yy in range(y, y + h):
        course = (yy - y) // 18
        for xx in range(x, x + w):
            offset = (course % 2) * 17
            block = (xx - x + offset) // 34
            joint = (yy - y) % 18 == 0 or (xx - x + offset) % 34 == 0
            level = base + (grain(block, course, seed) % 3) * 0.7 - (yy - y) / 400
            for lx, ly, strength, reach in lamps:
                level += strength * max(0.0, 1 - math.hypot(xx - lx, (yy - ly) * 1.2) / reach) ** 1.5
            c.dot(xx, yy, S("stone", 1 if joint else max(2, min(13, dither(xx, yy, level)))))


def workshop():
    L = layout.WORKSHOP
    c = Canvas(W, H)
    floor = L["floor_top"]
    lamps = [(550, 200, 5, 200), (64, 160, 3, 120), (320, 30, 2.5, 220)]
    lit(c, 0, 0, W, 170, "plaster", lambda y: 0.5 + y / 60, lamps, high=11, speck=3)
    stone_wall(c, 0, 170, W, floor - 170, 2.5, lamps, 2)
    c.rect(0, 168, W, 3, S("wood", 6))
    c.rect(0, 171, W, 1, S("wood", 2))
    # Flagstones, lit by the stove and the doorway.
    for yy in range(floor, H):
        t = (yy - floor) / (H - floor)
        row = int((yy - floor) ** 0.8 // 9)
        for xx in range(W):
            span = 60 + row * 14
            joint = (yy - floor) ** 0.8 % 9 < 0.8 or (xx + row * 31) % span < 1.5
            level = 2 + t * 3 + grain((xx + row * 31) // span, row, 5) % 3 * 0.5
            for lx, ly, strength, reach in lamps:
                level += strength * 0.6 * max(0.0, 1 - math.hypot(xx - lx, (yy - 260) * 2) / reach)
            c.dot(xx, yy, S("stone", 1 if joint else max(2, min(12, dither(xx, yy, level)))))
    c.rect(0, floor - 2, W, 2, S("stone", 1))
    # The way back to the shop: lamplit plaster beyond, the curtain drawn back.
    x, y, w, h = L["doorway"]
    lit(c, x, y, w, h, "plaster", 9, [(x + w // 2, y + 40, 3, 80)], high=14)
    c.rect(x, y + h - 20, w, 20, S("wood", 7))
    frame_box(c, x, y, w, h, 5, 5)
    for xx in range(x + w - 14, x + w):
        for yy in range(y, y + h):
            c.dot(xx, yy, S("rust", max(1, min(12, dither(xx, yy, 6 + math.sin(xx / 2.0) * 2)))))
    # The pegboard: a board of holes, a hammer, a saw, a spanner, a coil, and the peg where the key hangs.
    x, y, w, h = L["pegboard"]
    lit(c, x, y, w, h, "wood", 7, [(x + 20, y + 10, 2, 120)], low=3, high=11)
    frame_box(c, x, y, w, h, 5, 3)
    for py in range(y + 6, y + h - 2, 10):
        for px in range(x + 6, x + w - 2, 10):
            c.dot(px, py, S("wood", 2))
    c.rect(x + 10, y + 16, 4, 36, S("wood", 11))                    # the hammer
    c.rect(x + 4, y + 12, 16, 8, S("stone", 6))
    c.rect(x + 4, y + 12, 16, 2, S("stone", 10))
    c.polygon([(x + 28, y + 14), (x + 60, y + 14), (x + 60, y + 30), (x + 28, y + 22)], S("stone", 9))   # the saw
    for tx in range(x + 30, x + 60, 3):
        c.dot(tx, y + 23 + (tx - x - 30) // 4, S("stone", 3))
    c.rect(x + 60, y + 12, 10, 20, S("wood", 10))
    c.line(x + 26, y + 60, x + 50, y + 90, S("stone", 8), 4)       # the spanner
    c.ellipse(x + 26, y + 60, 6, 6, S("stone", 8))
    c.ellipse(x + 26, y + 60, 2, 2, S("wood", 7))
    coil(c, x + 92, y + 78, 14)
    kx, ky = L["key_at"]
    c.rect(kx - 1, ky - 3, 3, 4, S("brass", 4))                     # the peg
    c.rect(kx, ky - 4, 2, 1, S("brass", 9))
    # A small high window, moonlight in it.
    harbour_view(c, 286, 40, 64, 40, moon=True, seed=9)
    frame_box(c, 286, 40, 64, 40, 5, 4)
    c.rect(317, 40, 3, 40, S("wood", 5))
    # A shelf of crates over the lantern.
    c.rect(330, 120, 120, 5, S("wood", 9))
    c.rect(330, 125, 120, 2, S("wood", 2))
    for i, cx in enumerate((336, 372, 410)):
        ch = 26 + (i % 2) * 8
        lit(c, cx, 120 - ch, 32, ch, "wood", 7 - i, [(550, 200, 2, 260)], low=3, high=11)
        c.rect(cx, 120 - ch, 32, 1, S("wood", 11))
        c.line(cx, 120 - ch, cx + 31, 119, S("wood", 3))
    # The stove: an iron box on legs, its pipe up the wall, its door open on the fire.
    x, y, w, h = L["stove"]
    c.rect(x + w // 2 - 7, 0, 14, y + 20, S("stone", 3))
    c.rect(x + w // 2 - 7, 0, 3, y + 20, S("stone", 6))
    for py in range(10, y + 20, 30):
        c.rect(x + w // 2 - 9, py, 18, 3, S("stone", 5))
    by = y + 40
    lit(c, x, by, w, h - 56, "stone", 3, [(x + 20, by + 10, 3, 80)], low=1, high=8)
    c.rect(x - 4, by - 6, w + 8, 6, S("stone", 6))
    c.rect(x - 4, by - 6, w + 8, 1, S("stone", 9))
    fx, fy = L["fire_at"]
    c.rect(fx - 26, fy - 36, 52, 38, S("stone", 1))               # the open door's mouth
    c.rect(fx - 28, fy - 38, 56, 2, S("stone", 6))
    c.polygon([(fx + 28, fy - 38), (fx + 46, fy - 30), (fx + 46, fy + 6), (fx + 28, fy + 2)], S("stone", 4))
    for lx in (x + 6, x + w - 12):
        c.rect(lx, y + h - 16, 6, 16, S("stone", 2))
    for yy in range(y + h, y + h + 26):                              # the fire's glow on the flags before it
        for xx in range(fx - 50, fx + 50):
            reach = 1 - math.hypot(xx - fx, (yy - y - h) * 2.4) / 52
            if reach > 0 and c.get(xx, yy) != S("stone", 1) and BAYER_LIT(xx, yy, reach):
                c.dot(xx, yy, S("lamp", 1 + int(reach * 4)))
    # The workbench across the foreground: a thick top, a vice, shavings, two trestles.
    x, y, w, h = L["bench"]
    for lx in (x + 16, x + w - 30):
        c.rect(lx, y + 14, 14, h - 14, S("wood", 4))
        c.rect(lx, y + 14, 3, h - 14, S("wood", 7))
        c.rect(lx - 6, y + h - 4, 26, 4, S("wood", 3))
    c.rect(x + 16, y + 38, w - 32, 6, S("wood", 5))
    lit(c, x, y, w, 16, "wood", lambda yy: 11 - (yy - y) / 3, [(550, 200, 2, 300)], low=3, high=13)
    c.rect(x, y, w, 1, S("wood", 13))
    c.rect(x, y + 16, w, 1, 1)
    c.rect(x + 18, y - 12, 26, 12, S("stone", 7))                  # the vice
    c.rect(x + 18, y - 12, 26, 2, S("stone", 11))
    c.line(x + 12, y - 6, x + 50, y - 6, S("stone", 10), 2)
    for i in range(16):                                               # shavings
        sx = x + 90 + grain(i, 5, 2) % 110
        c.ellipse(sx, y + 1, 3, 1.5, S("rope", 11 + i % 4))
    return c


def title():
    c = Canvas(W, H)
    harbour_view(c, 0, 0, W, 210, seed=4)
    # The quay: a stone wall along the water, the chandlery on it with its lit window and sign.
    stone_wall(c, 0, 200, W, 72, 3, [(420, 160, 5, 260)], 6)
    c.rect(0, 200, W, 2, S("stone", 9))
    c.ramp(0, 272, W, 88, "sea", 2, 6)
    for yy in range(274, H, 3):
        for xx in range(W):
            if grain(xx // 3, yy, 4) < 50:
                c.dot(xx, yy, S("sea", 8))
    for yy in range(276, H, 2):                                      # the window's light on the water
        spread = 20 + (yy - 276) // 2
        for xx in range(390 - spread, 390 + spread):
            if grain(xx, yy, 5) < 70 - abs(xx - 390):
                c.dot(xx, yy, S("lamp", 6 + (grain(xx, yy, 6) & 3)))
    for px in (150, 560):                                            # lamp posts on the quay
        c.rect(px, 150, 3, 50, S("stone", 2))
        c.rect(px - 3, 144, 9, 7, S("lamp", 14))
        c.rect(px - 4, 142, 11, 2, S("stone", 3))
    c.polygon([(320, 210), (520, 210), (520, 92), (420, 52), (320, 92)], S("wood", 4))
    lit(c, 324, 96, 192, 112, "wood", 4, [(420, 150, 3, 140)], low=2, high=9)
    c.polygon([(310, 96), (420, 46), (530, 96), (520, 100), (420, 56), (320, 100)], S("rust", 4))
    c.rect(360, 120, 60, 50, S("lamp", 11))
    lit(c, 362, 122, 56, 46, "lamp", 10, [(390, 140, 5, 50)], high=15)
    frame_box(c, 362, 122, 56, 46, 6, 3)
    c.rect(389, 122, 2, 46, S("wood", 5))
    c.rect(440, 130, 40, 78, S("wood", 3))                           # the door
    c.ellipse(474, 170, 2, 2, S("brass", 12))
    c.rect(352, 100, 136, 14, S("wood", 10))                         # the sign board
    c.rect(352, 100, 136, 1, S("wood", 13))
    for i in range(9):
        c.rect(362 + i * 14, 104, 8, 6, S("brass", 9 + (i & 1)))
    return c


def hollin():
    big = title()
    out = Canvas(320, 180)
    for y in range(180):
        for x in range(320):
            out.rows[y][x] = big.rows[y * 2 + (x + y) % 2][x * 2]
    return out


def write(out, name, canvas):
    path = os.path.join(out, name)
    os.makedirs(os.path.dirname(path), exist_ok=True)
    for row in canvas.rows:
        assert all(v < 240 for v in row), name + " uses an entry the toolkit keeps"
    pngio.write_indexed(path, canvas.width, canvas.height, canvas.rows, P.table())
    print("wrote", name)


def main():
    out = sys.argv[1] if len(sys.argv) > 1 else os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
    write(out, "pictures/chandlery.png", chandlery())
    write(out, "pictures/workshop.png", workshop())
    write(out, "pictures/title.png", title())
    write(out, "pictures/systems/hollin.png", hollin())


if __name__ == "__main__":
    main()
