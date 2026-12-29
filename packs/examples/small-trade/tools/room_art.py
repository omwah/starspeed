"""Draws the lamp wheel's room and Pell's store room with the Python standard library alone: their backdrops
and the wheel's sprite.

    python3 tools/room_art.py [<out folder: the pack's directory>]

    pictures/lamp_hall.png     the back room of Pell's stall at Quay, 640 by 360: a plank wall with a beam, a
                               hanging lamp, a door to the quay on the left, the wheel's rules on a plate and a
                               window on the night on the right, and the floor
    pictures/store_room.png    Pell's store room, behind the lamp hall, 640 by 360: the same wall lit by a
                               lantern, a doorway back to the hall on the left, shelves of crates, tea, lamp
                               oil and wire on the back wall, and the counter on the right with a ledger on it
    sprites/lamp_wheel.png     the wheel's nine frames, 112 by 150 each, in a row, in full colour with soft edges
                               (tools/soft.py): a cabinet with three lamps on its top, a window of three reels and a
                               lever on its right side, a soft shadow on the floor under it
    sprites/lamp_wheel.json    the sprite: its frames, their ticks, and the tags idle (its lamps chase), spin (the
                               reels turn, the lever down), win (three lamps, the lights flashing, firing
                               "chime") and lose (the reels stopped on no match, the lights dark)

The backdrops use the pack's one palette (tools/palette.py), and only entries below 240: in a room the game puts the
toolkit's colours in entries 240 to 255 (the names it shows over what is pointed at are drawn in them). The
wood and the plaster are the scenic entries nearest the colours asked for. Nothing here is random: the same
files come out on every run.
"""
import json
import os
import sys

sys.dont_write_bytecode = True

import palette
import pngio
import soft
from art import Canvas

HERE = os.path.dirname(os.path.abspath(__file__))
E = palette.ENTRY
TABLE = palette.table()
# (The entries a room may draw in: not 0, which is clear, and not the toolkit's.)
USABLE = [i for i in range(1, 240)]


def near(r, g, b):
    """The usable entry nearest the colour (r, g, b)."""
    return min(USABLE, key=lambda i: ((TABLE[i][0] - r) * 3) ** 2 + ((TABLE[i][1] - g) * 4) ** 2 +
               ((TABLE[i][2] - b) * 2) ** 2)


WOOD = [near(52, 32, 22), near(78, 48, 30), near(104, 66, 38), near(132, 86, 50), near(160, 110, 66)]
FLOOR = [near(50, 34, 26), near(84, 58, 40), near(108, 76, 52)]
BAYER = [[0, 8, 2, 10], [12, 4, 14, 6], [3, 11, 1, 9], [15, 7, 13, 5]]
BRASS = [near(110, 82, 30), near(176, 132, 54), near(226, 186, 96)]

# ------------------------------------------------------------------------------------------------ backdrop


def backdrop():
    c = Canvas(640, 360)
    # The wall: planks 32 wide, a seam between each, the grain a fixed pattern; lighter near the lamp.
    for y in range(280):
        for x in range(640):
            plank = x // 32
            seam = x % 32 == 0
            grain = ((x * 7 + plank * 13) // 5 + y // 9 + plank * 3) % 11 == 0
            # (The lamp's light: whole within 100, falling off to nothing at 200, dithered.)
            dx, dy = x - 320, y - 90
            far = (dx * dx + dy * dy * 2) ** 0.5
            glow = far < 100 or (far < 200 and (200 - far) * 16 / 100 > BAYER[y % 4][x % 4])
            shade = 1 + (1 if glow else 0) - (1 if grain else 0) - (1 if seam else 0)
            c.dot(x, y, WOOD[max(0, min(4, shade))])
    c.rect(0, 56, 640, 10, WOOD[0])                       # the beam
    c.rect(0, 58, 640, 6, WOOD[2])
    for x in range(8, 640, 64):
        c.rect(x, 59, 3, 3, BRASS[0])                     # its pegs
    # The floor: boards running across, the joints staggered.
    for y in range(280, 360):
        row = (y - 280) // 12
        for x in range(640):
            joint = (x + row * 97) % 160 == 0 or (y - 280) % 12 == 0
            c.dot(x, y, FLOOR[0] if joint else FLOOR[1 + (row + x // 160) % 2])
    c.rect(0, 278, 640, 3, WOOD[0])                       # the skirting
    # The door to the quay, on the left.
    c.rect(36, 92, 104, 190, WOOD[0])
    for i in range(4):
        c.rect(44 + i * 23, 100, 21, 180, WOOD[2 + i % 2])
        c.rect(44 + i * 23, 100, 1, 180, WOOD[1])
    c.rect(44, 140, 92, 6, WOOD[1])
    c.rect(44, 230, 92, 6, WOOD[1])
    c.ellipse(124, 190, 4, 4, BRASS[1])
    c.dot(123, 189, BRASS[2])
    # The wheel's rules: a brass plate with lines of words, too small to read (pointing at it reads them).
    c.rect(186, 106, 98, 58, BRASS[0])
    c.rect(189, 109, 92, 52, BRASS[1])
    for i, width in enumerate((70, 80, 60, 76, 50)):
        c.rect(196, 116 + i * 9, width, 2, BRASS[0])
    for x, y in ((190, 110), (278, 110), (190, 158), (278, 158)):
        c.dot(x, y, BRASS[2])
    # A window on the night, on the right.
    c.rect(470, 80, 134, 104, WOOD[0])
    c.rect(476, 86, 122, 92, E["navy_1"])
    for i in range(14):
        c.dot(478 + (i * 53) % 118, 88 + (i * 29) % 86, E["edge_dim"] if i % 3 else E["white"])
    c.rect(535, 86, 4, 92, WOOD[0])
    c.rect(476, 130, 122, 4, WOOD[0])
    # The hanging lamp, over the wheel.
    c.rect(319, 0, 2, 70, WOOD[0])
    c.polygon([(304, 70), (336, 70), (342, 96), (298, 96)], BRASS[0])
    c.ellipse(320, 92, 16, 9, E["amber"])
    c.ellipse(320, 92, 10, 5, E["amber_light"])
    c.rect(300, 96, 40, 4, BRASS[0])
    # The wheel's shadow on the floor (the wheel stands with its feet at y 296).
    c.ellipse(320, 298, 54, 6, FLOOR[0])
    c.save(os.path.join(OUT, "pictures/lamp_hall.png"))


# ---------------------------------------------------------------------------------------------- store room


def store_backdrop():
    """Pell's store room, behind the lamp hall: the same plank wall lit by a lantern over the
    counter, a doorway back to the hall on the left, shelves of goods on the back wall, and the
    counter on the right, a ledger lying open on it (the keeper stands behind it)."""
    c = Canvas(640, 360)
    for y in range(280):
        for x in range(640):
            plank = x // 32
            seam = x % 32 == 0
            grain = ((x * 5 + plank * 11) // 5 + y // 7 + plank * 5) % 13 == 0
            dx, dy = x - 490, y - 80
            far = (dx * dx + dy * dy * 2) ** 0.5
            glow = far < 80 or (far < 190 and (190 - far) * 16 / 110 > BAYER[y % 4][x % 4])
            shade = (1 if glow else 0) - (1 if grain else 0) - (1 if seam else 0)
            c.dot(x, y, WOOD[max(0, min(4, 1 + shade))] if shade >= 0 else WOOD[0])
    c.rect(0, 56, 640, 10, WOOD[0])                       # the beam
    c.rect(0, 58, 640, 6, WOOD[2])
    for x in range(8, 640, 64):
        c.rect(x, 59, 3, 3, BRASS[0])
    for y in range(280, 360):                             # the floor
        row = (y - 280) // 12
        for x in range(640):
            joint = (x + row * 61) % 160 == 0 or (y - 280) % 12 == 0
            c.dot(x, y, FLOOR[0] if joint else FLOOR[1 + (row + x // 160) % 2])
    c.rect(0, 278, 640, 3, WOOD[0])                       # the skirting
    # The doorway back to the hall, on the left: the hall's lamplight beyond it.
    c.rect(36, 92, 104, 190, WOOD[0])
    for y in range(100, 280):
        for x in range(44, 132):
            lit = (x - 44) * 16 // 88 > BAYER[y % 4][x % 4] + 2
            c.dot(x, y, E["amber_dark"] if lit and y > 180 else WOOD[0] if lit else E["ink"])
    c.rect(44, 100, 88, 3, WOOD[1])
    # The shelves on the back wall, with the goods on them.
    for i, y in enumerate((112, 162, 212)):
        c.rect(186, y, 172, 6, WOOD[3])
        c.rect(186, y + 6, 172, 2, WOOD[0])
        for k in range(7):
            x = 192 + k * 24
            kind = (k + i * 3) % 4
            if kind == 0:                                 # a crate
                c.rect(x, y - 22, 20, 22, WOOD[3])
                c.frame(x, y - 22, 20, 22, WOOD[1])
                c.line(x, y - 22, x + 19, y - 1, WOOD[1])
            elif kind == 1:                               # a jar of tea
                c.rect(x + 4, y - 18, 12, 18, E["teal_dark"])
                c.rect(x + 4, y - 20, 12, 3, E["grey_3"])
                c.rect(x + 6, y - 14, 2, 10, E["teal"])
            elif kind == 2:                               # bottles of lamp oil
                for b in range(2):
                    c.rect(x + 3 + b * 8, y - 16, 6, 16, E["green_dark"])
                    c.rect(x + 5 + b * 8, y - 20, 2, 4, E["green_dark"])
                    c.dot(x + 4 + b * 8, y - 13, E["green"])
            else:                                         # a coil of wire
                c.ellipse(x + 10, y - 8, 9, 8, E["grey_2"])
                c.ellipse(x + 10, y - 8, 5, 4, WOOD[1])
                c.ellipse(x + 10, y - 9, 8, 6, E["grey_3"], None)
    # The lantern over the counter.
    c.rect(489, 0, 2, 60, WOOD[0])
    c.rect(480, 60, 20, 4, BRASS[0])
    c.rect(482, 64, 16, 22, E["amber"])
    c.rect(486, 68, 8, 14, E["amber_light"])
    c.frame(482, 64, 16, 22, BRASS[0])
    c.rect(480, 86, 20, 3, BRASS[0])
    # The counter, on the right: its top at 254, its front down to the floor at 300.
    c.rect(392, 254, 216, 8, WOOD[4])
    c.rect(392, 262, 216, 4, WOOD[1])
    c.rect(400, 266, 200, 34, WOOD[2])
    for x in range(400, 600, 40):
        c.rect(x, 266, 2, 34, WOOD[1])
    c.rect(400, 296, 200, 4, WOOD[0])
    # The ledger lying open on the counter.
    c.rect(420, 246, 44, 9, E["white"])
    c.rect(441, 246, 2, 9, E["grey_3"])
    for i in range(3):
        c.rect(424, 248 + i * 2, 14, 1, E["grey_2"])
        c.rect(446, 248 + i * 2, 14, 1, E["grey_2"])
    c.rect(418, 254, 48, 1, E["red_dark"])
    # The counter's shadow on the floor.
    c.rect(400, 300, 200, 3, FLOOR[0])
    c.save(os.path.join(OUT, "pictures/store_room.png"))


# --------------------------------------------------------------------------------------------------- wheel

FW, FH = 112, 150
ORIGIN = (56, 143)
FINER = 4  # painted so many times finer each way than the sheet
LAMP, CUP, LEAF = 0, 1, 2
C = {name: value[1:4] for name, value in palette.UI.items()}
# (Dark to light, as the backdrops' wood is.)
PLANK = ((52, 32, 22), (78, 48, 30), (104, 66, 38), (132, 86, 50), (160, 110, 66))
METAL = ((110, 82, 30), (176, 132, 54), (226, 186, 96))


def symbol(p, kind, x, y):
    """A reel's symbol, 16 by 20, its top left corner at (x, y)."""
    if kind == LAMP:
        p.rect(x + 5, y + 14, 6, 4, C["grey_3"], .9)
        p.ellipse(x + 8, y + 9, 5, 6, C["amber"], .9)
        p.ellipse(x + 8, y + 10, 2.5, 3.5, C["amber_light"], 0, soft=.6)
    elif kind == CUP:
        p.rect(x + 4, y + 17, 8, 2, C["teal"], .7)
        p.rect(x + 6, y + 14.5, 4, 3, C["teal_dark"], .7)
        p.polygon([(x + 2.5, y + 4.5), (x + 13.5, y + 4.5), (x + 11, y + 15), (x + 5, y + 15)], C["teal"], .9, round_=.6)
        p.line([(x + 5, y + 6.5), (x + 6.2, y + 12)], C["white"], 1.2, .4)
    else:
        p.polygon([(x + 8, y + 2), (x + 12.4, y + 6), (x + 13.6, y + 10), (x + 8, y + 18), (x + 2.4, y + 10), (x + 3.6, y + 6)],
                  C["green"], .9, round_=.5)
        p.line([(x + 8, y + 4), (x + 8, y + 18)], C["green_dark"], .9)
        for down in (8, 12):
            p.line([(x + 8, y + down + 2), (x + 11, y + down - .5)], C["green_dark"], .6)
            p.line([(x + 8, y + down + 2), (x + 5, y + down - .5)], C["green_dark"], .6)


def wheel(lamps, reels, offset=0, lever_down=False, dim=False):
    """A frame: which of the three top lamps are lit, the three reels' symbols (each turned on by
    `offset` of a symbol's height, in sixths), the lever, and all its lights dark."""
    p = soft.Paint(FW, FH, FINER)
    # The lever's mount and its rod, behind the cabinet's side; up, or pulled down.
    p.rect(96, 73, 8, 12, METAL[0], .9)
    end = 106 if lever_down else 44
    p.limb([(102.5, 79), (102.5, end)], 3, C["grey_3"], .9)
    p.ellipse(102.5, end, 5, 5, C["red"], 1.1)
    p.ellipse(100.9, end - 1.8, 1.3, 1.1, C["white"], 0, soft=.5)
    # The cabinet, with an arched top and feet.
    for x in (18, 84):
        p.rect(x, 133, 10, 10.5, PLANK[0], .8)
    p.ellipse(56, 40, 42, 22, PLANK[2], .8)
    p.rect(14, 38, 84, 98, lambda nx, ny: soft.mixed(PLANK[3], PLANK[1], soft.between(nx, -1.1, 1.3)), .25, round_=1)
    p.ellipse(56, 41, 39, 19, PLANK[3], .5, soft=.8)
    p.rect(17, 41, 78, 92, lambda nx, ny: soft.mixed(PLANK[2], PLANK[1], soft.between(nx + ny * .4, -.4, 1.6)), 0, round_=1)
    for i in range(1, 6):                                   # the boards' seams and their grain
        p.line([(17 + i * 13, 86), (17 + i * 13, 132)], PLANK[1], .7, .3)
        p.line([(12 + i * 13, 90 + i * 5 % 9), (12.6 + i * 13, 126 - i * 7 % 11)], PLANK[1], .4, .5)
    p.rect(14, 131, 84, 5, PLANK[0], .8, .3)
    # The three lamps on its top.
    for i, x in enumerate((36, 56, 76)):
        lit = lamps[i] and not dim
        if lit:
            p.ellipse(x, 30, 8, 8, soft.mixed(PLANK[3], C["amber"], .5), 0, soft=2.5)
        p.ellipse(x, 30, 6, 6, METAL[1], 1.1, .35)
        p.ellipse(x, 30, 4.2, 4.2, C["amber_light"] if lit else soft.mixed(C["amber_dark"], C["ink"], .35), .3 if lit else .9)
        p.ellipse(x - 1.2, 28.6, 1.5 if lit else .8, 1.2 if lit else .6, C["white"] if lit else C["amber"], 0, soft=.5)
    # The window of the reels.
    p.rect(22, 50, 68, 34, METAL[1], .9, .4, round_=1.5)
    p.rect(25, 53, 62, 28, C["ink"], 0, round_=.8)
    paper = C["grey_4"] if not dim else C["grey_2"]
    for i in range(3):
        # (Each reel painted by itself and laid in its place, so that a symbol turning past the
        # window's edge is cut there. It is round: darker at its top and its bottom.)
        reel = soft.Paint(18, 26, FINER)
        reel.rect(-2, -2, 22, 30, lambda nx, ny: soft.mixed(paper, C["ink"], .55 * soft.between(abs(ny), .35, 1.0)), 0)
        kind = reels[i]
        if offset:
            shift = offset * 4
            symbol(reel, kind, 1, 2 - shift)
            symbol(reel, (kind + 1) % 3, 1, 26 - shift)
        else:
            symbol(reel, kind, 1, 3)
        p.put(reel, 27 + i * 20, 54)
    # The brass plate under it, and the tray the tokens fall into.
    p.rect(26, 92, 60, 12, METAL[0], .9, .35, round_=1.2)
    p.rect(28, 94, 56, 8, METAL[1], .6, round_=.8)
    for x in range(32, 82, 8):
        p.ellipse(x + .5, 98, 1.3, 1.3, METAL[2] if not dim else METAL[0], .8)
    p.rect(33, 111, 46, 14, PLANK[0], .5, .2, round_=1.2)
    p.rect(34.5, 113, 43, 11, C["ink"], 0, round_=1)
    p.line([(36, 123.4), (76, 123.4)], PLANK[2], .8, .4)
    return soft.on_floor(soft.smaller(p.pixels(), FINER), 57, 142, 54, 7.5, .6)


def sprite():
    frames = [
        ("idle", wheel((1, 0, 0), (LAMP, CUP, LEAF)), 21),
        ("idle", wheel((0, 1, 0), (LAMP, CUP, LEAF)), 21),
        ("idle", wheel((0, 0, 1), (LAMP, CUP, LEAF)), 21),
        ("spin", wheel((1, 1, 1), (CUP, LEAF, LAMP), 1, True), 3),
        ("spin", wheel((1, 1, 1), (LEAF, LAMP, CUP), 3, True), 3),
        ("spin", wheel((1, 1, 1), (LAMP, CUP, LEAF), 5, True), 3),
        ("win", wheel((1, 1, 1), (LAMP, LAMP, LAMP)), 9),
        ("win", wheel((0, 0, 0), (LAMP, LAMP, LAMP)), 9),
        ("lose", wheel((0, 0, 0), (CUP, LAMP, LEAF), 0, False, True), 70),
    ]
    pngio.write_rgba(os.path.join(OUT, "sprites/lamp_wheel.png"), FW * len(frames), FH,
                     soft.side_by_side([frame for _, frame, _ in frames]))
    tags = {}
    for i, (tag, _, _) in enumerate(frames):
        tags.setdefault(tag, [i, i])[1] = i
    doc = {
        "format": 1,
        "sheet": "lamp_wheel.png",
        "frames": [{"cut": [i * FW, 0, FW, FH], "origin": list(ORIGIN), "ticks": ticks}
                   for i, (_, _, ticks) in enumerate(frames)],
        "tags": {
            "idle": {"from": tags["idle"][0], "to": tags["idle"][1]},
            "spin": {"from": tags["spin"][0], "to": tags["spin"][1]},
            "win": {"from": tags["win"][0], "to": tags["win"][1], "repeat": 6},
            "lose": {"from": tags["lose"][0], "to": tags["lose"][1], "repeat": 1},
        },
        "events": {"win": {str(tags["win"][0]): "chime"}},
        "hit": "pixels",
    }
    path = os.path.join(OUT, "sprites/lamp_wheel.json")
    with open(path, "w", encoding="utf-8") as out:
        out.write(json.dumps(doc, indent=1) + "\n")
    print(os.path.relpath(path), os.path.getsize(path), "bytes")


def main(argv):
    global OUT
    OUT = os.path.abspath(argv[1]) if len(argv) > 1 else os.path.abspath(os.path.join(HERE, ".."))
    backdrop()
    store_backdrop()
    sprite()
    return 0


OUT = None

if __name__ == "__main__":
    sys.exit(main(sys.argv))
