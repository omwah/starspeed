"""Paints the captain, the player's actor in the lamp wheel's room, and Dobb, the keeper of Pell's store room,
in full colour with the Python standard library alone (tools/soft.py).

    python3 tools/actor_art.py [<out folder: the pack's directory>]

    sprites/captain.png    the captain's frames, 56 by 108 each, in a row: a trader in a long teal coat over a
                           cream shirt, dark trousers and boots, dark hair; seen from the front (s), from the
                           back (n) and from the side, walking east (e)
    sprites/captain.json   the sprite: its frames, their ticks, the point "head" (the top of the head, where
                           words said stand over) and the tags of an actor's costume: stand_s, stand_n,
                           stand_e (two frames: the captain blinks), walk_s, walk_n, walk_e (six frames
                           each, the arms swinging against the legs), talk_s, talk_e (four frames of the
                           mouth) and talk_n (two, the head nodding); each _e tag makes its _w by mirror_as
    sprites/keeper.png     Dobb, the keeper of the store room: the same frames, in a rust coat over a grey
    sprites/keeper.json    shirt, brown trousers, grey hair; the same tags

The captain stands about 92 units tall at the room's full scale: the frame's origin is between the boots,
and the rows below it hold the soft shadow on the floor. A pixel is a unit of the room, as in its backdrop. Every
part is a shape shaded as if it were round, lit from the upper left, painted finer than the sheet and made smaller,
so that its edges are soft. Nothing here is random: the same files come out on every run.
"""
import json
import math
import os
import sys

sys.dont_write_bytecode = True

import pngio
import soft

HERE = os.path.dirname(os.path.abspath(__file__))


# Each material: its colour in the shade, its own colour, its colour in the light.
COAT = ((22, 56, 62), (36, 88, 92), (62, 124, 122))
SLEEVE = ((20, 50, 56), (32, 80, 86), (56, 114, 114))
SHIRT = ((168, 150, 112), (214, 196, 154), (240, 226, 190))
SKIN = ((150, 96, 66), (206, 150, 110), (226, 176, 132))
HAIR = ((34, 24, 20), (62, 42, 30), (96, 66, 44))
TROUSERS = ((34, 32, 44), (52, 50, 66), (76, 74, 92))
BOOTS = ((40, 26, 20), (70, 46, 30), (104, 72, 46))
BRASS = ((110, 82, 30), (176, 132, 54), (226, 186, 96))
EYE = (24, 20, 28)
MOUTH = (96, 40, 36)

FW, FH = 56, 108
OX, FOOT = 28, 101  # the origin: between the boots, at the soles (the shadow reaches below)
LEFT = OX - 24      # the figure is told with the place between its boots at 24 across
FINER = 4           # painted so many times finer each way than the sheet


class Figure:
    """The parts of one frame, laid one over another. Places are (x, u): across (24 is the middle), and up from the soles."""

    def __init__(self):
        self.paint = soft.Paint(FW, FH, FINER)

    def poly(self, points, colours, shadow=.25, round_=.7):
        self.paint.polygon([(x + LEFT, FOOT - u) for x, u in points], self._turned(colours), .9, shadow, round_=round_)

    def limb(self, points, width, colours, shadow=.3):
        """A round limb through the points."""
        self.paint.limb([(x + LEFT, FOOT - u) for x, u in points], width, self._turned(colours), .9, shadow)

    def oval(self, cx, cu, rx, ru, colours, shadow=.25):
        self.paint.ellipse(cx + LEFT, FOOT - cu, rx, ru, self._turned(colours), .9, shadow)

    def line(self, points, colour, thick=1.0, soften=.2):
        self.paint.line([(x + LEFT, FOOT - u) for x, u in points], colour, thick, soften)

    def spot(self, cx, cu, rx, ru, colour):
        self.paint.ellipse(cx + LEFT, FOOT - cu, rx, ru, colour, 0)

    @staticmethod
    def _turned(colours):
        """A material's colour by where on the part it is: from its light, upper left, to its shade."""
        dark, base, light = colours

        def colour(nx, ny):
            t = nx * .75 + ny * .35
            return soft.mixed(base, light, soft.between(-t, .15, 1.1)) if t < 0 else soft.mixed(base, dark, soft.between(t, .1, 1.1))
        return colour

    def draw(self):
        return soft.on_floor(soft.smaller(self.paint.pixels(), FINER), OX + .8, FOOT, 16, 5, .5)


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
        f.poly([(19, 73 + b), (22, 73 + b), (24, 57 + b), (21, 64 + b)], COAT, .35, .3)
        f.poly([(29, 73 + b), (26, 73 + b), (24, 57 + b), (27, 64 + b)], COAT, .35, .3)
        f.poly([(14, 48 + b), (34, 48 + b), (34, 45 + b), (14, 45 + b)], BOOTS)
        f.poly([(22, 49 + b), (26, 49 + b), (26, 44 + b), (22, 44 + b)], BRASS)
        f.line([(24, 43 + b), (24, 30 + b)], COAT[0], .8)
        for u in (32, 38):
            f.spot(25.8, u + b, .9, .9, BRASS[2])
    else:
        # The seam down its back, and the vent.
        f.line([(24, 70 + b), (24, 38 + b)], COAT[0], .8)
        f.line([(24, 38 + b), (24, 29 + b)], (12, 30, 34), 1.2)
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
        for x in (-3, 0, 3):
            f.line([(24 + x * .6, 92 + h), (24 + x, 80 + h)], HAIR[0], .7, .4)
    else:
        # The hair over the top, short at the sides, a fringe.
        f.poly([(16, 86 + h), (17, 92 + h), (21, 95 + h), (28, 95 + h), (31, 92 + h), (32, 86 + h), (30, 89 + h),
                (26, 90 + h), (20, 90 + h), (18, 88 + h)], HAIR)
        if blink:
            for x in (21.2, 26.8):
                f.line([(x - 1.1, 85.4 + h), (x + 1.1, 85.4 + h)], SKIN[0], .8)
        else:
            for x in (21.2, 26.8):
                f.spot(x, 85.6 + h, 1.0, 1.25, EYE)
        f.line([(24.3, 84.4 + h), (24.6, 82.6 + h)], SKIN[0], .8)
        if mouth == 0:
            f.line([(22.6, 80 + h), (25.4, 80 + h)], SKIN[0], .9)
        else:
            wide = {1: 1, 2: 2, 3: 2}[mouth]
            tall = {1: 1, 2: 1, 3: 2}[mouth]
            f.spot(24, 80.2 + h - tall * .4, wide + .4, tall * .55 + .3, MOUTH)
    return f.draw()


def shaded(colours):
    """A material on the figure's far side."""
    return tuple(soft.mixed(c, (14, 12, 22), .32) for c in colours)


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
    leg(-angle, far_lifting, shaded(TROUSERS), shaded(BOOTS))
    f.limb([(24, 70 + bob), (24 + 12 * swing, 40 + bob)], 5, shaded(SLEEVE))
    f.oval(24 + 12 * swing + 0.5, 37 + bob, 2.4, 3.0, shaded(SKIN))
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
        f.line([(28.4, 86.2 + b), (30.2, 86.2 + b)], SKIN[0], .8)
    else:
        f.spot(29.4, 86.4 + b, .9, 1.25, EYE)
    if mouth == 0:
        f.line([(29.4, 80.2 + b), (31, 80.2 + b)], SKIN[0], .9)
    else:
        tall = {1: 1, 2: 1, 3: 2}[mouth]
        wide = {1: 1, 2: 2, 3: 2}[mouth]
        f.spot(31 - wide * .4, 80.2 + b - tall * .4, wide * .6 + .3, tall * .55 + .3, MOUTH)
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
    pngio.write_rgba(os.path.join(OUT, "sprites/" + name + ".png"), FW * len(made), FH,
                     soft.side_by_side([picture for _, picture, _ in made]))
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
    COAT = ((70, 34, 22), (112, 56, 34), (150, 86, 52))
    SLEEVE = ((62, 30, 20), (100, 50, 30), (138, 78, 46))
    SHIRT = ((110, 110, 112), (150, 150, 152), (190, 190, 192))
    HAIR = ((110, 106, 100), (150, 146, 140), (196, 192, 186))
    TROUSERS = ((52, 38, 26), (80, 60, 40), (108, 84, 58))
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
