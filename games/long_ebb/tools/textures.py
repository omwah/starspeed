"""Draws the surface textures of the ships, the ark and the stations (textures/): greys from the plates' relief
(tools/plates.py, rendered in Blender) with wear and stains over them, and the markings, from simple shapes and the
game's own stroke letters (the tug's number). content/model_looks.json says which model wears what.

    python3 tools/textures.py tools/build/plates .

Needs numpy and Pillow. The same files each time.
"""
import json
import os
import sys

sys.dont_write_bytecode = True

import numpy as np
from PIL import Image, ImageDraw, ImageFilter

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import font  # noqa: E402

SIDE = 256


def ease(t):
    return t * t * t * (t * (6 * t - 15) + 10)


def noise(seed, cells, across=None, side=SIDE):
    """Smooth noise from -1 to 1 that joins at its edges, `cells` down and `across` across."""
    across = across or cells
    corner = np.random.default_rng(seed).uniform(-1, 1, (cells, across))
    v, u = np.meshgrid(np.arange(side) * cells / side, np.arange(side) * across / side, indexing="ij")
    y, x = v.astype(int), u.astype(int)
    b, a = ease(v - y), ease(u - x)
    y1, x1 = (y + 1) % cells, (x + 1) % across
    return ((corner[y, x] * (1 - a) + corner[y, x1] * a) * (1 - b) + (corner[y1, x] * (1 - a) + corner[y1, x1] * a) * b)


def clouds(seed, cells, octaves=4):
    return sum(noise(seed + i, cells * 2 ** i) / 2 ** i for i in range(octaves)) / 1.5


def relief(name):
    a = np.asarray(Image.open(os.path.join(sys.argv[1], name + ".png"))).astype(float)[::-1]
    return (a - a.mean()) / a.std()


def scratches(seed, count, lean, longest):
    """Fine light strokes that run nearly one way."""
    rng = np.random.default_rng(seed)
    big = Image.new("L", (SIDE * 6, SIDE * 6))
    pen = ImageDraw.Draw(big)
    for _ in range(count):
        x, y = rng.uniform(0, SIDE * 2, 2)
        way, long = rng.normal(lean, 0.15), rng.uniform(0.2, 1) * longest
        for i in (0, 2, 4):
            for j in (0, 2, 4):
                at = (x + i * SIDE, y + j * SIDE)
                pen.line([at, (at[0] + 2 * long * np.cos(way), at[1] + 2 * long * np.sin(way))],
                         fill=int(rng.uniform(90, 255)) if (i, j) == (0, 0) else 200, width=2)
    part = big.crop((SIDE * 2, SIDE * 2, SIDE * 4, SIDE * 4)).resize((SIDE, SIDE), Image.BOX)
    return np.asarray(part).astype(float) / 255


def grey(field, spread=34):
    """A field as greys about 128 (their mean, exactly to the rounding), `spread` one standard deviation."""
    field = field - field.mean()
    field = field / field.std() * spread
    for _ in range(4):
        field = np.clip(field, -112, 112)
        field -= field.mean()
    return np.clip(np.round(field + 128), 0, 255).astype(np.uint8)


def streaks(seed):
    """Stains drawn out along the way a ship goes."""
    return noise(seed, 24, 3) * 0.7 + noise(seed + 1, 48, 6) * 0.3


def details():
    return {
        "tug_plate": grey(0.85 * relief("tug_plate") + 1.1 * clouds(3, 3) + 0.8 * streaks(5) + 0.9 * scratches(8, 26, 0.1, 40)),
        "steel": grey(0.9 * noise(21, 64, 2) + 0.5 * noise(22, 128, 4) + 1.1 * clouds(23, 3), 30),
        "large_plate": grey(0.9 * relief("large_plate") + 0.9 * clouds(31, 4) + 0.5 * streaks(33)),
        "hammered": grey(0.9 * relief("hammered") + 1.2 * clouds(41, 3)),
        "soot_plate": grey(0.8 * relief("tug_plate").T + 0.35 * relief("hammered") + 1.7 * np.minimum(clouds(45, 3), 0.15)),
        "cloth": grey(0.95 * relief("cloth") + 0.7 * clouds(51, 3)),
        "paper": grey(np.clip(relief("paper"), -1.8, 1.8) + 0.35 * clouds(61, 6), 30),
    }


# ---- markings: drawn eight times as large, worn away a little, then made small ----

BIG = 8


def worn(shape, colour, seed, w, h, how=0.55):
    """`shape` (a mask eight times as large) in one colour, its paint thin in places."""
    a = np.asarray(shape.resize((w, h), Image.LANCZOS)).astype(float) / 255
    side = max(w, h)
    wear = np.clip(0.95 - how * np.clip(clouds(seed, 7, 5) - 0.3, 0, 1) * 1.6, 0, 1)
    if side != SIDE:
        wear = np.asarray(Image.fromarray((wear * 255).astype(np.uint8)).resize((side, side), Image.LANCZOS)) / 255.0
    a = a * wear[:h, :w]
    out = np.zeros((h, w, 4), np.uint8)
    out[..., :3] = colour
    out[..., 3] = np.round(a * 255)
    return Image.fromarray(out)


def letters(words, w, h, reach=0.86, pen=0.62):
    """Words across a mask in the game's stroke letters, with a square pen; stretched to fill it."""
    glyphs = font.strokes()
    gap = 1.5
    long = sum(glyphs[c][0] + gap for c in words) - gap
    shape = Image.new("L", (w * BIG, h * BIG))
    draw = ImageDraw.Draw(shape)
    kx, ky = w * BIG * reach / (long + 2 * pen), h * BIG * reach / (6 + 2 * pen)
    left, foot = (w * BIG - kx * long) / 2, (h * BIG + ky * 6) / 2
    x = 0
    for c in words:
        for path in font.paths(glyphs[c], 0):
            at = [(left + kx * (x + px), foot - ky * py) for px, py in path]
            for a, b in zip(at, at[1:]):
                for t in np.linspace(0, 1, 60):
                    cx, cy = a[0] + (b[0] - a[0]) * t, a[1] + (b[1] - a[1]) * t
                    draw.rectangle([cx - pen * kx, cy - pen * ky, cx + pen * kx, cy + pen * ky], fill=255)
        x += glyphs[c][0] + gap
    return shape


def square():
    shape = Image.new("L", (SIDE * BIG, SIDE * BIG))
    return shape, ImageDraw.Draw(shape), lambda *p: [v / 100 * SIDE * BIG for v in p]


def ring(draw, at, r0, r1):
    s = SIDE * BIG / 100
    draw.ellipse([(50 - r1) * s, (50 - r1) * s, (50 + r1) * s, (50 + r1) * s], fill=255)
    draw.ellipse([(50 - r0) * s, (50 - r0) * s, (50 + r0) * s, (50 + r0) * s], fill=0)


def orrow():
    """A hammer upright on an anvil's foot, in a broken ring."""
    shape, draw, at = square()
    ring(draw, at, 40, 46)
    draw.polygon(at(50, 50, 38, 100, 62, 100), fill=0)
    draw.rectangle(at(28, 24, 72, 43), fill=255)
    draw.polygon(at(28, 24, 20, 33.5, 28, 43), fill=255)
    draw.rectangle(at(46, 43, 54, 78), fill=255)
    draw.polygon(at(34, 86, 66, 86, 60, 78, 40, 78), fill=255)
    return shape


def sesh():
    """Three riders' crescents, one behind another: waves, or fins."""
    shape, draw, at = square()
    for i in range(3):
        x, y, r = 34 + 17 * i, 62 - 9 * i, 25 - 3 * i
        layer = Image.new("L", shape.size)
        pen = ImageDraw.Draw(layer)
        pen.ellipse(at(x - r, y - r, x + r, y + r), fill=255)
        pen.ellipse(at(x - r + 11, y - r - 5, x + r + 11, y + r - 5), fill=0)
        shape.paste(255, (0, 0), layer)
    return shape


def vellid():
    """A sheet folded to a kite's four corners, an eye in it."""
    shape, draw, at = square()
    draw.polygon(at(50, 6, 90, 44, 50, 94, 10, 44), fill=255)
    for x0, y0, x1, y1 in ((50, 6, 50, 26), (90, 44, 74, 44), (50, 94, 50, 62), (10, 44, 26, 44)):
        draw.line(at(x0, y0, x1, y1), fill=0, width=SIDE * BIG // 40)
    draw.polygon([v / 100 * SIDE * BIG for t in np.linspace(0, 2 * np.pi, 80)
                  for v in (50 + 24 * np.cos(t), 44 + 15 * np.sin(t) * abs(np.sin(t)) ** 0.4)], fill=0)
    draw.ellipse(at(42, 36, 58, 52), fill=255)
    return shape


def ark():
    """An open hand in a ring: the Patient Hand's four sails are its fingers."""
    shape, draw, at = square()
    ring(draw, at, 41, 46)
    for x, top in ((32, 32), (42, 23), (52, 21), (62, 27)):
        draw.rounded_rectangle(at(x - 1, top, x + 6.5, 60), radius=3.5 * SIDE * BIG / 100, fill=255)
    draw.rounded_rectangle(at(31, 52, 68.5, 78), radius=9 * SIDE * BIG / 100, fill=255)
    draw.polygon(at(62, 66, 76, 47, 81, 51, 69, 74), fill=255)
    return shape


def dock():
    """A berth's sign: a ring, and an arrow into it from below."""
    shape, draw, at = square()
    ring(draw, at, 36, 45)
    draw.polygon(at(50, 28, 70, 54, 57, 54, 57, 98, 43, 98, 43, 54, 30, 54), fill=0)
    draw.polygon(at(50, 34, 65, 54, 54, 54, 54, 96, 46, 96, 46, 54, 35, 54), fill=255)
    return shape


def markings():
    white, cream = (214, 212, 204), (236, 222, 190)
    return {
        "tug_number": worn(letters("07", 128, 128), cream, 203, 128, 128),
        "ark_emblem": worn(ark(), white, 207, 256, 256),
        "orrow_emblem": worn(orrow(), (232, 140, 40), 211, 256, 256),
        "sesh_emblem": worn(sesh(), (20, 92, 82), 213, 256, 256, 0.4),
        "vellid_emblem": worn(vellid(), (110, 70, 140), 215, 256, 256, 0.4),
        "dock_sign": worn(dock(), (250, 200, 110), 217, 256, 256),
    }


TITLES = {"tug_plate": "Worn riveted plate", "steel": "Brushed steel", "large_plate": "Large hull plates",
          "hammered": "Hammered iron", "soot_plate": "Hammered plate with rivets", "cloth": "Battened cloth",
          "paper": "Creased paper", "tug_number": "The tug's number", "ark_emblem": "The ark's emblem",
          "orrow_emblem": "The Orrow's emblem", "sesh_emblem": "The Sesh's emblem", "vellid_emblem": "The Vellid's emblem",
          "dock_sign": "A docking sign"}
# The round ones, which tools/round_textures.py draws.
ROUND = {"ground": "Cratered ground", "sun_grain": "Boiling sun"}


def main():
    if len(sys.argv) != 3:
        sys.exit("Give the folder tools/plates.py wrote and the game's folder: python3 tools/textures.py tools/build/plates .")
    out = os.path.join(sys.argv[2], "textures")
    os.makedirs(out, exist_ok=True)
    greys = details()
    pictures = {**{name: Image.fromarray(a) for name, a in greys.items()}, **markings()}
    for name, picture in pictures.items():
        picture.save(os.path.join(out, name + ".png"), optimize=True)
    lines = ["  %s: %s" % (json.dumps(name), json.dumps({"kind": "detail" if name in greys else "mark", "title": TITLES[name]}))
             for name in pictures]
    lines += ["  %s: %s" % (json.dumps(name), json.dumps({"kind": "detail", "title": title})) for name, title in ROUND.items()]
    with open(os.path.join(out, "textures.json"), "w", encoding="utf-8", newline="\n") as f:
        f.write('{"textures": {\n%s\n}}\n' % ",\n".join(lines))


main()
