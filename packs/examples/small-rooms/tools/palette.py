"""The one palette of Small Rooms, shared by every picture and sprite of the pack.

The game puts up the palette of the picture it shows, so every picture carries the same 256 entries. They are
ramps of sixteen, each from a dark colour to a light one, named for what is drawn in them:

    0          black; index 0 of a sprite or a backdrop's walk-behind is clear, so nothing drawn uses it
    1-15       wood: floorboards, the counter, shelves, barrels (entry 1 is the darkest ink of every outline)
    16-31      plaster: the walls, warm cream under lamplight
    32-47      sea: the harbour at night, from the deep to the moonlit swell
    48-63      brass: the tide clock, lamps, a key
    64-79      stone and iron: the stove, the hearth, tools
    80-95      bottle glass and the lantern's green
    96-111     rust: Maren's coat, a red shutter, roof tiles
    112-127    skin
    128-143    the captain's blue coat
    144-159    lamplight, from amber to the white of a flame
    160-175    dusk: the sky over the harbour
    176-191    rope and canvas
    192-207    the harbour-master's oilskin (sea green)
    208-215    hair, from black to grey
    216-239    the drawn parts of the menu and the system page: ink, frames, words
    240-255    left to the toolkit: a room puts its own colours there (rooms.md), so nothing of a room uses them

Nothing here is random: the same table comes out on every run. Standard library only.
"""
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
}
ENTRY = {name: value[0] for name, value in UI.items()}

# What the toolkit puts in 240-255 on its own pages; a room puts its own colours there as it is drawn. Written into
# the pictures so that a picture shown elsewhere has sensible colours there too.
TOOLKIT = _ramp((16, 18, 30), (250, 246, 236), 16)


def first(name):
    return RAMPS[name][0]


def shade(name, level):
    """The entry of `name`'s ramp at `level` (0 the darkest; 15, or 13 for wood, or 7 for hair, the lightest)."""
    start, colours = RAMPS[name]
    return start + max(0, min(len(colours) - 1, level))


def table():
    """The whole palette: 256 (r, g, b) entries."""
    out = [(0, 0, 0)] * 256
    for start, colours in RAMPS.values():
        for i, colour in enumerate(colours):
            out[start + i] = colour
    for entry, r, g, b in UI.values():
        out[entry] = (r, g, b)
    for i, colour in enumerate(TOOLKIT):
        out[240 + i] = colour
    return out


if __name__ == "__main__":
    for i, c in enumerate(table()):
        print(i, c)
