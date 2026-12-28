"""Draws the two pictures of Small Rooms that no room shows, on the pack's palette (Python standard library alone).

    python3 tools/backdrops.py [<out folder: the pack's directory>]

    pictures/title.png             640 x 360: the quay at night from the water, the chandlery's lit window and sign. Its
                                   palette is the game's
    pictures/systems/hollin.png    320 x 180: Hollin's harbour, for the page of the system

(The rooms' backdrops, pictures/chandlery.png and pictures/workshop.png, are drawn by `starspeed-pack room import`
from the maps in rooms/.) Every picture uses entries 1 to 239 of the palette (tools/palette.py) and none of 240 to 255,
which a room gives the toolkit. Nothing here is random: the same files come out on every run.
"""
import math
import os
import sys

sys.dont_write_bytecode = True

import palette
import pngio
from draw import Canvas, dither, grain

P = palette
S = P.shade
W, H = 640, 360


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
    write(out, "pictures/title.png", title())
    write(out, "pictures/systems/hollin.png", hollin())


if __name__ == "__main__":
    main()
