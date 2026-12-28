"""The one palette of Small Rooms, shared by its sprites, its title and the page of Hollin.

The game shows one palette at a time, that of the picture behind its menus (pictures/title.png), and every sprite and
palette picture must hold the same 256 entries. (The two rooms' backdrops are in full colour and hold none.)

    0          black; index 0 of a sprite is clear, so nothing drawn uses it
    1-215      made for this pack's own sprites and pictures by tools/sheets.py, from dark to light, and kept in
               tools/palette.json (entry 1, the darkest, is the ink of every drawn outline)
    216-239    the drawn parts of the menu and the system page: ink, frames, words
    240-255    left to the toolkit: a room puts its own colours there (rooms.md), so nothing of a room uses them

The pictures that a script draws (tools/backdrops.py, tools/figures.py) are drawn in ramps of up to sixteen colours,
each from a dark colour to a light one and named for what is drawn in it (RAMPS); `shade` gives the entry of the palette
nearest to a colour of a ramp. Standard library only.
"""
import json
import os
import sys

sys.dont_write_bytecode = True


def _ramp(dark, light, count=16, bend=(0, 0, 0)):
    """`count` colours from `dark` to `light`, the middle pushed by `bend` (a warmer or cooler middle)."""
    out = []
    for i in range(count):
        t = i / (count - 1)
        middle = 4 * t * (1 - t)
        out.append(tuple(max(0, min(255, round(d + (l - d) * t + b * middle))) for d, l, b in zip(dark, light, bend)))
    return out


RAMPS = {
    # name: (first entry, colours)
    "wood": (1, [(14, 9, 8)] + _ramp((36, 22, 14), (214, 160, 100), 14, (16, 4, -10))),
    "plaster": (16, _ramp((70, 52, 40), (246, 228, 190), 16, (10, 6, -8))),
    "sea": (32, _ramp((6, 14, 34), (150, 196, 220), 16, (-10, 10, 20))),
    "brass": (48, _ramp((60, 36, 10), (255, 236, 160), 16, (30, 10, -30))),
    "stone": (64, _ramp((22, 22, 26), (200, 198, 196), 16)),
    "glass": (80, _ramp((8, 30, 20), (170, 240, 180), 16, (-10, 20, -10))),
    "rust": (96, _ramp((40, 12, 10), (236, 140, 110), 16, (30, -6, -16))),
    "skin": (112, _ramp((80, 44, 30), (250, 208, 172), 16, (10, 0, -10))),
    "coat": (128, _ramp((10, 20, 44), (150, 180, 230), 16, (-10, 0, 20))),
    "lamp": (144, _ramp((120, 50, 10), (255, 250, 220), 16, (40, 30, -40))),
    "dusk": (160, _ramp((20, 14, 40), (230, 170, 150), 16, (20, -20, 30))),
    "rope": (176, _ramp((60, 44, 26), (236, 220, 180), 16, (10, 6, -10))),
    "oilskin": (192, _ramp((8, 36, 30), (150, 220, 180), 16, (-6, 16, 0))),
    "hair": (208, _ramp((18, 12, 10), (200, 196, 190), 8)),
}

# The drawn parts of the menu and of the system page (the menus' colours name these entries).
UI = {
    "ink": (216, 10, 12, 22),
    "panel": (217, 22, 26, 44),
    "panel_lit": (218, 40, 48, 78),
    "frame": (219, 110, 120, 160),
    "white": (220, 244, 238, 224),
    "dim": (221, 150, 150, 160),
    "amber": (222, 246, 184, 84),
    "amber_dark": (223, 150, 96, 34),
    "title": (224, 255, 222, 150),
    "red": (225, 132, 49, 29),
}
ENTRY = {name: value[0] for name, value in UI.items()}

# What the toolkit puts in 240-255 on its own pages; a room puts its own colours there as it is drawn. Written into
# the pictures so that a picture shown elsewhere has sensible colours there too.
TOOLKIT = _ramp((16, 18, 30), (250, 246, 236), 16)


MADE = os.path.join(os.path.dirname(os.path.abspath(__file__)), "palette.json")
BY_RAMP = False     # sheets.py sets it while it makes the palette: `shade` then gives the ramps' own numbers
_near = {}


def ramps():
    """The colours of the ramps by the ramps' own numbers (1 to 215), what the drawn pictures would have if they could."""
    out = [(0, 0, 0)] * 256
    for start, colours in RAMPS.values():
        out[start:start + len(colours)] = colours
    return out


def made():
    """The 215 colours of tools/palette.json, entries 1 to 215."""
    with open(MADE, encoding="utf-8") as f:
        return [tuple(int(c[i:i + 2], 16) for i in (0, 2, 4)) for c in json.load(f)]


def shade(name, level):
    """The entry nearest to `name`'s ramp at `level` (0 the darkest; 15, or 13 for wood, or 7 for hair, the lightest)."""
    start, colours = RAMPS[name]
    level = max(0, min(len(colours) - 1, level))
    if BY_RAMP:
        return start + level
    if not _near:
        table_ = made()
        for ramp, (_, shades) in RAMPS.items():
            for i, (r, g, b) in enumerate(shades):
                _near[ramp, i] = 1 + min(range(len(table_)), key=lambda k: (
                    3 * (table_[k][0] - r) ** 2 + 6 * (table_[k][1] - g) ** 2 + 2 * (table_[k][2] - b) ** 2))
    return _near[name, level]


def table():
    """The whole palette: 256 (r, g, b) entries."""
    out = [(0, 0, 0)] + made() + [(0, 0, 0)] * 40
    for entry, r, g, b in UI.values():
        out[entry] = (r, g, b)
    for i, colour in enumerate(TOOLKIT):
        out[240 + i] = colour
    return out


if __name__ == "__main__":
    for i, c in enumerate(table()):
        print(i, c)
