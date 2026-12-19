"""Draws the captain, the player's actor in the lamp wheel's room, and Dobb, the keeper of Pell's store room,
with the Python standard library alone.

    python3 tools/actor_art.py [<out folder: the pack's directory>]

    sprites/captain.png    the captain's frames, 48 by 104 each, in a row: a trader in a long teal coat over a
                           cream shirt, dark trousers and boots, dark hair; seen from the front (s), from the
                           back (n) and from the side, walking east (e)
    sprites/captain.json   the sprite: its frames, their ticks, the point "head" (the top of the head, where
                           words said stand over) and the tags of an actor's costume: stand_s, stand_n,
                           stand_e (two frames: the captain blinks), walk_s, walk_n, walk_e (six frames
                           each, the arms swinging against the legs), talk_s, talk_e (four frames of the
                           mouth) and talk_n (two, the head nodding); each _e tag makes its _w by mirror_as
    sprites/keeper.png     Dobb, the keeper of the store room: the same frames, in a rust coat over a grey
    sprites/keeper.json    shirt, brown trousers, grey hair; the same tags

The captain stands about 92 units tall at the room's full scale: the frame's origin is between the boots, at
the bottom. Every part is a shape filled in its colour, lit from the upper left (a light edge on that side, a
dark one on the other), and the whole figure is outlined in the darkest ink, a shadow on the floor under it. All on the pack's one palette
(tools/palette.py), entries below 240 only. Nothing here is random: the same files come out on every run.
"""
import json
import math
import os
import sys

sys.dont_write_bytecode = True

import palette
from art import Canvas

HERE = os.path.dirname(os.path.abspath(__file__))
TABLE = palette.table()
USABLE = [i for i in range(1, 240)]


def near(r, g, b):
    """The usable entry nearest the colour (r, g, b)."""
    return min(USABLE, key=lambda i: ((TABLE[i][0] - r) * 3) ** 2 + ((TABLE[i][1] - g) * 4) ** 2 +
               ((TABLE[i][2] - b) * 2) ** 2)


def ramp(*colours):
    return [near(*c) for c in colours]


# Each material: dark, base, light.
COAT = ramp((22, 56, 62), (36, 88, 92), (62, 124, 122))
SLEEVE = ramp((20, 50, 56), (32, 80, 86), (56, 114, 114))
SHIRT = ramp((168, 150, 112), (214, 196, 154), (240, 226, 190))
SKIN = ramp((150, 96, 66), (196, 140, 100), (226, 176, 132))
HAIR = ramp((34, 24, 20), (62, 42, 30), (96, 66, 44))
TROUSERS = ramp((34, 32, 44), (52, 50, 66), (76, 74, 92))
BOOTS = ramp((40, 26, 20), (70, 46, 30), (104, 72, 46))
BRASS = ramp((110, 82, 30), (176, 132, 54), (226, 186, 96))
INK = near(16, 14, 20)
EYE = near(24, 20, 28)
MOUTH = near(96, 40, 36)
SHADOW = near(38, 26, 20)

FW, FH = 48, 104
OX, FOOT = 24, 101  # the origin: between the boots, at the bottom (a shadow reaches two rows below)


def y_of(u):
    """The row of a height `u` above the soles."""
    return FOOT - u


class Figure:
    """The parts of one frame, laid one over another, then lit and outlined."""

    def __init__(self):
        self.parts = []  # (pixels, ramp)

    def poly(self, points, colours):
        """A polygon of (x, u) points."""
        c = Canvas(FW, FH)
        c.polygon([(x, y_of(u)) for x, u in points], 1)
        self.parts.append((self._pixels(c), colours))

    def limb(self, points, width, colours):
        """A thick line through (x, u) points."""
        c = Canvas(FW, FH)
        for (x0, u0), (x1, u1) in zip(points, points[1:]):
            c.line(int(round(x0)), y_of(int(round(u0))), int(round(x1)), y_of(int(round(u1))), 1, width)
        self.parts.append((self._pixels(c), colours))

    def oval(self, cx, cu, rx, ru, colours):
        c = Canvas(FW, FH)
        c.ellipse(cx, y_of(cu) + 0.5, rx, ru, 1)
        self.parts.append((self._pixels(c), colours))

    def dots(self, points, colour):
        """Single pixels of one colour, laid over the rest as they are (eyes, a mouth)."""
        self.parts.append((set((x, y_of(u)) for x, u in points), [colour] * 3))

    @staticmethod
    def _pixels(c):
        return set((x, y) for y in range(FH) for x in range(FW) if c.rows[y][x])

    def draw(self):
        c = Canvas(FW, FH)
        for pixels, (dark, base, light) in self.parts:
            for (x, y) in pixels:
                # (Lit from the upper left: the edge of the part on that side light, on the other
                # dark.)
                if (x + 1, y) not in pixels or (x, y + 1) not in pixels and (x + 1, y + 1) not in pixels:
                    colour = dark
                elif (x - 1, y) not in pixels or (x, y - 1) not in pixels:
                    colour = light
                else:
                    colour = base
                c.dot(x, y, colour)
        # The outline: every clear pixel beside the figure.
        rows = [row[:] for row in c.rows]
        for y in range(FH):
            for x in range(FW):
                if rows[y][x]:
                    continue
                if any(0 <= x + dx < FW and 0 <= y + dy < FH and rows[y + dy][x + dx]
                       for dx, dy in ((1, 0), (-1, 0), (0, 1), (0, -1))):
                    c.dot(x, y, INK)
        # A shadow on the floor under the boots, where nothing of the figure is.
        for y in range(FOOT - 3, FOOT + 2):
            for x in range(FW):
                dx, dy = (x + 0.5 - OX) / 13.0, (y + 0.5 - FOOT) / 2.6
                if dx * dx + dy * dy <= 1.0 and 0 <= y < FH and not c.rows[y][x]:
                    c.dot(x, y, SHADOW)
        return c


# ---------------------------------------------------------------------------------------------- the figure

def front(back=False, step=None, mouth=0, blink=False, nod=0):
    """The captain from the front (or, with `back`, from behind). `step` is the walk's phase (0 to 5),
    none for standing; `mouth` 0 shut to 3 wide; `nod` lowers the head by that many units."""
    f = Figure()
    rise = [0, 0]
    bob = 0
    swing = 0.0
    if step is not None:
        a = 2 * math.pi * step / 6
        rise = [max(0, round(3 * math.sin(a))), max(0, round(-3 * math.sin(a)))]
        bob = 1 if step in (1, 4) else 0
        swing = math.sin(a)
    # Legs: two columns, the lifted one shorter, its boot off the ground.
    for side, (x0, x1) in enumerate(((18, 23), (25, 30))):
        up = rise[side]
        f.poly([(x0, 44 + bob), (x1 + 1, 44 + bob), (x1 + 1, 8 + up), (x0, 8 + up)], TROUSERS)
        toe = -1 if side == 0 else 1
        f.poly([(x0 - (1 if toe < 0 else 0), 9 + up), (x1 + 1 + (1 if toe > 0 else 0), 9 + up),
                (x1 + 1 + (1 if toe > 0 else 0), up), (x0 - (1 if toe < 0 else 0), up)], BOOTS)
    b = bob
    # The coat: shoulders to a hem below the hips, a little flared.
    f.poly([(12, 71 + b), (15, 74 + b), (33, 74 + b), (36, 71 + b), (35, 56 + b), (34, 46 + b), (36, 29 + b),
            (12, 29 + b), (14, 46 + b), (13, 56 + b)], COAT)
    if not back:
        # The shirt in the open front, the collar, the lapels, the belt and its buckle.
        f.poly([(21, 73 + b), (27, 73 + b), (25, 58 + b), (23, 58 + b)], SHIRT)
        f.poly([(19, 73 + b), (22, 73 + b), (24, 57 + b), (21, 64 + b)], COAT[0:1] * 3)
        f.poly([(29, 73 + b), (26, 73 + b), (24, 57 + b), (27, 64 + b)], COAT[0:1] * 3)
        f.poly([(14, 48 + b), (34, 48 + b), (34, 45 + b), (14, 45 + b)], BOOTS)
        f.poly([(22, 49 + b), (26, 49 + b), (26, 44 + b), (22, 44 + b)], BRASS)
        f.dots([(24, 32 + b), (24, 38 + b)], BRASS[1])
    else:
        # The seam down its back, and the vent.
        f.dots([(24, u + b) for u in range(30, 70)], COAT[0])
        f.dots([(24, u + b) for u in range(29, 38)], INK)
    # Arms: sleeves to the wrists, the hands below; one swings forward as the other goes back (seen
    # from the front: a little longer, a little shorter).
    for side, x in enumerate((11, 37)):
        reach = round((swing if side == 0 else -swing) * 2)
        f.limb([(x, 71 + b), (x - (1 if side == 0 else -1), 54 + b), (x - (1 if side == 0 else -1), 39 + b + reach)],
               5, SLEEVE)
        f.oval(x - (1 if side == 0 else -1), 35 + b + reach, 2.6, 3.2, SKIN)
    # The neck, the head and the hair.
    h = b - nod
    f.poly([(21, 78 + h), (27, 78 + h), (27, 73 + h), (21, 73 + h)], SKIN)
    f.oval(24, 85 + h, 7.2, 8.4, SKIN if not back else HAIR)
    if back:
        f.oval(24, 86 + h, 7.6, 8.4, HAIR)
        f.dots([(24, u + h) for u in range(80, 92)], HAIR[0])
    else:
        # The hair over the top, short at the sides, a fringe.
        f.poly([(16, 86 + h), (17, 92 + h), (21, 95 + h), (28, 95 + h), (31, 92 + h), (32, 86 + h), (30, 89 + h),
                (26, 90 + h), (20, 90 + h), (18, 88 + h)], HAIR)
        if blink:
            f.dots([(20, 85 + h), (21, 85 + h), (27, 85 + h), (28, 85 + h)], SKIN[0])
        else:
            f.dots([(21, 86 + h), (21, 85 + h), (27, 86 + h), (27, 85 + h)], EYE)
        f.dots([(24, 83 + h)], SKIN[0])
        if mouth == 0:
            f.dots([(23, 80 + h), (24, 80 + h), (25, 80 + h)], SKIN[0])
        else:
            wide = {1: 1, 2: 2, 3: 2}[mouth]
            tall = {1: 1, 2: 1, 3: 2}[mouth]
            f.dots([(x, u + h) for x in range(24 - wide, 25 + wide) for u in range(81 - tall, 81)], MOUTH)
    return f.draw()


def side(step=None, mouth=0, blink=False):
    """The captain from the side, facing east. `step` is the walk's phase (0 to 5), none for standing."""
    f = Figure()
    hip_x, hip_u = 24, 44
    a = 2 * math.pi * (step or 0) / 6
    swing = math.sin(a) if step is not None else 0.0
    bob = 1 if step in (1, 4) else 0

    def leg(angle, lifting, colours, boot_colours):
        # (From the hip to the knee to the ankle; a leg swung forward bends at the knee.)
        thigh, shin = 22, 22
        knee_x = hip_x + thigh * math.sin(angle)
        knee_u = hip_u + bob - thigh * math.cos(angle)
        bend = 0.5 if lifting else 0.0
        ankle_x = knee_x + shin * math.sin(angle - bend)
        ankle_u = max(8.0, knee_u - shin * math.cos(angle - bend))
        f.limb([(hip_x, hip_u + bob), (knee_x, knee_u), (ankle_x, ankle_u)], 6, colours)
        foot = ankle_u - 8
        f.poly([(ankle_x - 4, foot + 9), (ankle_x + 2, foot + 9), (ankle_x + 7, foot + 3), (ankle_x + 7, foot),
                (ankle_x - 4, foot)], boot_colours)

    angle = 0.42 * swing
    far_lifting = step is not None and math.cos(a) > 0.3
    near_lifting = step is not None and math.cos(a) < -0.3
    # The far leg and arm, behind the body, darker.
    leg(-angle, far_lifting, [TROUSERS[0]] * 2 + [TROUSERS[1]], [BOOTS[0]] * 2 + [BOOTS[1]])
    f.limb([(24, 70 + bob), (24 + 12 * swing, 40 + bob)], 5, [SLEEVE[0]] * 3)
    f.oval(24 + 12 * swing + 0.5, 37 + bob, 2.4, 3.0, [SKIN[0]] * 3)
    leg(angle, near_lifting, TROUSERS, BOOTS)
    b = bob
    # The coat from the side: the chest forward, the hem flaring back as it walks.
    flare = round(2 * abs(swing))
    f.poly([(16, 70 + b), (20, 74 + b), (29, 74 + b), (33, 69 + b), (33, 54 + b), (31, 46 + b), (33, 30 + b),
            (14 - flare, 29 + b + flare), (16, 46 + b), (15, 56 + b)], COAT)
    f.poly([(29, 73 + b), (33, 69 + b), (32, 60 + b), (30, 64 + b)], SHIRT)
    f.poly([(16, 48 + b), (32, 48 + b), (32, 45 + b), (16, 45 + b)], BOOTS)
    f.poly([(30, 49 + b), (33, 49 + b), (33, 44 + b), (30, 44 + b)], BRASS)
    # The near arm, swinging against the near leg.
    hand_x = 24 - 12 * swing
    f.limb([(24, 71 + b), (24 - 5 * swing, 55 + b), (hand_x, 41 + b)], 5, SLEEVE)
    f.oval(hand_x + 0.5, 37 + b, 2.6, 3.2, SKIN)
    # The neck and the head in profile: the nose, an eye, the hair over the back.
    f.poly([(22, 78 + b), (28, 78 + b), (28, 73 + b), (22, 73 + b)], SKIN)
    f.oval(25, 85 + b, 6.6, 8.4, SKIN)
    f.poly([(31, 86 + b), (34, 83 + b), (31, 82 + b)], SKIN)
    f.poly([(18, 82 + b), (18, 91 + b), (22, 95 + b), (29, 95 + b), (32, 91 + b), (31, 89 + b), (26, 90 + b),
            (24, 86 + b), (23, 80 + b), (20, 78 + b)], HAIR)
    if blink:
        f.dots([(28, 86 + b), (29, 86 + b)], SKIN[0])
    else:
        f.dots([(29, 87 + b), (29, 86 + b)], EYE)
    if mouth == 0:
        f.dots([(30, 80 + b), (31, 80 + b)], SKIN[0])
    else:
        tall = {1: 1, 2: 1, 3: 2}[mouth]
        wide = {1: 1, 2: 2, 3: 2}[mouth]
        f.dots([(x, u + b) for x in range(32 - wide, 32) for u in range(81 - tall, 81)], MOUTH)
    return f.draw()


# ---------------------------------------------------------------------------------------------- the sprite

def frames():
    """(tag, picture, ticks) in sheet order."""
    out = []
    out += [("stand_s", front(), 150), ("stand_s", front(blink=True), 8)]
    out += [("stand_n", front(back=True), 60)]
    out += [("stand_e", side(), 170), ("stand_e", side(blink=True), 8)]
    for p in range(6):
        out.append(("walk_s", front(step=p), 8))
    for p in range(6):
        out.append(("walk_n", front(back=True, step=p), 8))
    for p in range(6):
        out.append(("walk_e", side(step=p), 8))
    for m in (0, 2, 1, 3):
        out.append(("talk_s", front(mouth=m), 6))
    for n in (0, 1):
        out.append(("talk_n", front(back=True, nod=n), 10))
    for m in (0, 2, 1, 3):
        out.append(("talk_e", side(mouth=m), 6))
    return out


def sprite(name="captain"):
    made = frames()
    sheet = Canvas(FW * len(made), FH)
    for i, (_, picture, _) in enumerate(made):
        sheet.paste(picture, i * FW, 0)
    sheet.save(os.path.join(OUT, "sprites/" + name + ".png"))
    tags = {}
    for i, (tag, _, _) in enumerate(made):
        tags.setdefault(tag, [i, i])[1] = i
    order = ["stand_s", "stand_n", "stand_e", "walk_s", "walk_n", "walk_e", "talk_s", "talk_n", "talk_e"]
    doc = {
        "format": 1,
        "sheet": name + ".png",
        "frames": [{"cut": [i * FW, 0, FW, FH], "origin": [OX, FOOT], "ticks": ticks}
                   for i, (_, _, ticks) in enumerate(made)],
        "tags": {},
        "points": {"head": {"at": [OX, FOOT - 95]}},
        "hit": "pixels",
    }
    for tag_name in order:
        tag = {"from": tags[tag_name][0], "to": tags[tag_name][1]}
        if tag_name.endswith("_e"):
            tag["mirror_as"] = tag_name[:-1] + "w"
        doc["tags"][tag_name] = tag
    path = os.path.join(OUT, "sprites/" + name + ".json")
    with open(path, "w", encoding="utf-8") as out:
        out.write(json.dumps(doc, indent=1) + "\n")
    print(os.path.relpath(path), os.path.getsize(path), "bytes")


def keeper():
    """Dobb, the keeper of Pell's store room: the same figure in a rust coat over a grey shirt, brown
    trousers, grey hair."""
    global COAT, SLEEVE, SHIRT, HAIR, TROUSERS
    COAT = ramp((70, 34, 22), (112, 56, 34), (150, 86, 52))
    SLEEVE = ramp((62, 30, 20), (100, 50, 30), (138, 78, 46))
    SHIRT = ramp((110, 110, 112), (150, 150, 152), (190, 190, 192))
    HAIR = ramp((110, 106, 100), (150, 146, 140), (196, 192, 186))
    TROUSERS = ramp((52, 38, 26), (80, 60, 40), (108, 84, 58))
    sprite("keeper")


def main(argv):
    global OUT
    OUT = os.path.abspath(argv[1]) if len(argv) > 1 else os.path.abspath(os.path.join(HERE, ".."))
    sprite()
    keeper()
    return 0


OUT = None

if __name__ == "__main__":
    sys.exit(main(sys.argv))
