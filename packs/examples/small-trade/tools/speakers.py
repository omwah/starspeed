"""Paints the two people of the talks in full colour, with the Python standard library alone (tools/soft.py).

    python3 tools/speakers.py [<out folder: the pack's directory>]

    sprites/quayfolk.png, .json     Pell of Quay, four frames of 192 x 300: the mouth shut, a little open, open; a blink
    sprites/wickers.png, .json      Ila of Wick, the same four
    scenes/2d/quayfolk.json, wickers.json    the speakers the talks name: `idle` (at rest, a blink now and then) is played
                                             while they are silent, `talk` while their words come up

They are drawn in the units of the talk's page, 640 by 360, two pixels to one, so they are as fine as the game's
picture. Nothing here is random: the same files come out on every run.
"""
import json
import os
import sys

sys.dont_write_bytecode = True

import palette
import pngio
import soft

HERE = os.path.dirname(os.path.abspath(__file__))
C = {name: value[1:4] for name, value in palette.UI.items()}
SCALE = 2
WIDE, HIGH = 96, 150
AT = (190, 30)                  # where the figure is on the page
FRAMES = ((0, False), (1, False), (2, False), (0, True))
# The tags: frames and the ticks each is shown, of 70 to a second.
IDLE = ((0, 210), (3, 9), (0, 320), (3, 9), (0, 150))
TALK = ((1, 9), (2, 11), (1, 8), (0, 9), (1, 9), (2, 9), (0, 12), (2, 10), (1, 9), (0, 8))


def skin(split, down=0.0):
    """Lit on the left, in shade past `split` across."""
    return lambda x, y: soft.mixed(C["skin"], C["skin_dark"], soft.between(x + y * down, split - .4, split + .45))


def eye(p, x, y, rx, ry, white, iris, blink, lid):
    if blink:
        p.line([(x - rx + .5, y), (x, y + 1.2), (x + rx - .5, y)], C["ink"], 1.3)
        return
    p.ellipse(x, y, rx, ry, white, .5)
    p.ellipse(x + (1 if iris > 2.2 else 0), y, iris, 3, C["ink"], 0)
    p.ellipse(x - .2, y - 1.1, .8, .8, C["white"], 0)
    p.line([(x - rx, y - .4), (x - rx * .5, y - ry * .85), (x + rx * .5, y - ry * .85), (x + rx, y - .4)], lid, 1.0)


def pell(mouth, blink):
    p = soft.Paint(WIDE, HIGH, SCALE)
    p.polygon([(8, 154), (14, 96), (30, 84), (66, 84), (82, 96), (88, 154)], C["cloth"], .8, round_=3)       # coat
    for a, b in (((22, 100), (20, 150)), ((74, 100), (76, 150))):                                             # its sleeves' folds
        p.line([a, b], C["cloth_dark"], 1.0, soft=.9)
    p.rect(41, 74, 14, 16, C["skin_dark"], .8)                                                                # neck
    p.polygon([(30, 85), (66, 85), (58, 100), (38, 100)], C["navy_4"], .9, .35)                               # collar
    p.line([(48, 86), (48, 99)], C["navy_3"], 1.0, soft=.4)
    p.rect(28, 100, 40, 54, C["amber_dark"], .9, .35, round_=2)                                               # apron
    p.rect(30, 102, 36, 3, C["amber"], .5, round_=1)
    p.ellipse(24, 58, 4, 7, C["skin_dark"], 1)                                                                # ears
    p.ellipse(72, 58, 4, 7, C["skin_dark"], 1)
    p.ellipse(48, 56, 24, 28, skin(.45, .5), 1.0, .4)
    p.ellipse(36, 65, 5, 3.4, soft.mixed(C["skin"], C["cloth"], .35), 0, soft=2)                              # cheeks
    p.ellipse(60, 65, 5, 3.4, soft.mixed(C["skin_dark"], C["cloth"], .35), 0, soft=2)
    for x in (38, 58):
        eye(p, x, 54, 6, 4, C["white"], 2.5, blink, C["skin_dark"])
    p.ellipse(48.4, 61, 3.6, 5, skin(.2), .9, .25)                                                            # nose
    p.line([(32, 47), (44, 49)], C["ink"], 2)                                                                 # brows
    p.line([(52, 49), (64, 47)], C["ink"], 2)
    if mouth == 0:
        p.line([(41, 78), (48, 78.8), (55, 78)], C["red_dark"], 1.7)
    elif mouth == 1:
        p.ellipse(48, 79, 7, 3, C["red_dark"], .4)
    else:
        p.ellipse(48, 80, 8, 6, C["red_dark"], .4)
        p.rect(43, 75.6, 10, 2.2, C["white"], .2, round_=1)
    p.polygon([(32, 70), (48, 66), (64, 70), (60, 74), (48, 72), (36, 74)], C["cloth_dark"], .9, .3, round_=1)  # moustache
    p.polygon([(23, 41), (73, 41), (70, 25), (53, 17), (43, 17), (26, 25)], C["navy_3"], 1.3, .3, round_=2)   # cap
    p.rect(18, 37.5, 60, 7, C["navy_4"], 1.0, .4, round_=3)
    return p


def ila(mouth, blink):
    p = soft.Paint(WIDE, HIGH, SCALE)
    p.polygon([(4, 154), (16, 88), (34, 70), (62, 70), (80, 88), (92, 154)], C["violet_dark"], .8, round_=2.5)   # cloak
    p.polygon([(31, 81), (65, 81), (73, 154), (23, 154)], C["violet"], .7, round_=1.5)
    for a, b in (((38, 92), (33, 150)), ((59, 92), (64, 150))):                                               # its folds
        p.line([a, b], C["violet_dark"], 1.0, soft=1.1)
    p.line([(48, 82), (48, 152)], C["violet_dark"], 1.6, soft=.3)
    p.ellipse(48, 52, 30, 36, C["violet_dark"], 1.2, .45)                                                     # hood
    p.ellipse(48, 56, 21, 27, soft.mixed(C["violet_dark"], C["ink"], .55), .3, soft=.5)
    p.ellipse(47.4, 55.4, 18.8, 24.8, skin(.3), .9)
    for x in (40, 56):
        eye(p, x, 52, 5, 4, C["amber_light"], 2, blink, C["skin_dark"])
    p.line([(46.4, 56), (49.6, 63), (46.8, 64.4)], C["skin_dark"], 1.1, soft=.3)                              # nose
    if mouth == 0:
        p.line([(42, 72), (48, 72.7), (54, 72)], C["red_dark"], 1.3)
    elif mouth == 1:
        p.ellipse(48, 72, 5, 2, C["red_dark"], .4)
    else:
        p.ellipse(48, 73, 6, 4, C["red_dark"], .4)
    p.line([(76, 98), (76, 114)], C["grey_3"], 1.4)                                                           # the lamp
    p.ellipse(76, 124, 11, 13, C["amber_dark"], 1.1, .3)
    p.ellipse(76, 124, 8, 10, C["amber"], .4, soft=.4)
    p.ellipse(76, 123, 4, 5, C["amber_light"], 0, soft=1.4)
    return p


def write(out, draw, name, spoken, species, terrain):
    w, h = WIDE * SCALE, HIGH * SCALE
    rows = soft.side_by_side([draw(*f).pixels() for f in FRAMES])
    pngio.write_rgba(os.path.join(out, "sprites", name + ".png"), w * len(FRAMES), h, rows)
    turn = IDLE + TALK
    lines = ["{", '  "format": 1,', '  "sheet": "%s.png",' % name, '  "frames": [']
    lines += ['    {"cut": [%d, 0, %d, %d], "ticks": %d}%s' % (f * w, w, h, ticks, "," if i + 1 < len(turn) else "")
              for i, (f, ticks) in enumerate(turn)]
    lines += ["  ],", '  "tags": {', '    "idle": {"from": 0, "to": %d},' % (len(IDLE) - 1),
              '    "talk": {"from": %d, "to": %d}' % (len(IDLE), len(turn) - 1), "  }", "}"]
    with open(os.path.join(out, "sprites", name + ".json"), "w", encoding="utf-8", newline="\n") as f:
        f.write("\n".join(lines) + "\n")
    scene = [("kind", "sprite"), ("speaker", spoken), ("species", species), ("sprite", name), ("terrain", terrain),
             ("space", [320 * SCALE, 180 * SCALE]), ("at", [AT[0] * SCALE, AT[1] * SCALE]), ("idle", "idle"), ("talk", "talk"),
             ("talk_ticks", {"least": 70, "per_letter": 3, "most": 700})]
    with open(os.path.join(out, "scenes/2d", name + ".json"), "w", encoding="utf-8", newline="\n") as f:
        f.write("{\n" + ",\n".join("  %s: %s" % (json.dumps(k), json.dumps(v)) for k, v in scene) + "\n}\n")
    print("wrote", name)


def main():
    out = os.path.abspath(sys.argv[1]) if len(sys.argv) > 1 else os.path.dirname(HERE)
    write(out, pell, "quayfolk", "Pell", 2, "quay")
    write(out, ila, "wickers", "Ila", 3, "wick")


if __name__ == "__main__":
    main()
