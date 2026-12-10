"""The one palette of the game, shared by every picture of the pack.

The game puts up the palette of a picture when it shows one, so every picture of the pack carries
the same 256 entries and the colours do not change from screen to screen:

    0          black; a picture's index 0 is clear, so no scenic pixel uses it
    1-63       scenic colours (the painted pictures)
    64-95      the planet's ramp, which the ending fades in (layouts/ending.json: glow, fades)
    96-215     scenic colours
    216-255    the colours of the drawn parts: frames, buttons, icons, words

The scenic colours are made from the seven painted pictures by tools/pictures.py and kept in
tools/palette.json (a list of [r, g, b] for the 183 scenic slots, in slot order).
"""
import json
import os
import sys

sys.dont_write_bytecode = True

HERE = os.path.dirname(os.path.abspath(__file__))

PLANET_FIRST, PLANET_LAST = 64, 95
SCENIC_SLOTS = list(range(1, 64)) + list(range(96, 216))

# name: (entry, red, green, blue)
UI = {
    "ink": (216, 8, 10, 24),          # the darkest ground
    "navy_1": (217, 14, 20, 44),
    "navy_2": (218, 22, 32, 66),
    "navy_3": (219, 32, 46, 92),
    "navy_4": (220, 46, 64, 120),
    "navy_5": (221, 66, 88, 152),
    "edge": (222, 110, 136, 196),     # light frame edge
    "edge_dim": (223, 72, 92, 140),
    "white": (224, 244, 242, 232),
    "closing": (225, 250, 226, 170),  # the closing words, which fade in
    "grey_1": (226, 60, 64, 78),
    "grey_2": (227, 96, 100, 116),
    "grey_3": (228, 140, 144, 158),
    "grey_4": (229, 188, 190, 200),
    "amber": (230, 244, 176, 66),
    "amber_dark": (231, 156, 94, 30),
    "amber_light": (232, 255, 214, 130),
    "teal": (233, 70, 196, 184),
    "teal_dark": (234, 24, 96, 104),
    "red": (235, 214, 78, 62),
    "red_dark": (236, 120, 38, 36),
    "green": (237, 100, 200, 116),
    "green_dark": (238, 44, 104, 66),
    "violet": (239, 150, 120, 210),
    "violet_dark": (240, 70, 54, 124),
    "skin": (241, 232, 188, 150),
    "skin_dark": (242, 170, 120, 96),
    "cloth": (243, 196, 96, 60),
    "cloth_dark": (244, 120, 56, 40),
    "dust": (245, 190, 170, 130),
    "dust_dark": (246, 120, 104, 84),
    "button": (247, 40, 54, 108),
    "button_lit": (248, 72, 94, 168),
    "shadow": (249, 2, 4, 12),
    "gold": (250, 255, 232, 150),
    "sky": (251, 120, 170, 230),
    "mist": (252, 90, 120, 180),
    "spare_1": (253, 128, 128, 128),
    "spare_2": (254, 200, 200, 200),
    "spare_3": (255, 255, 255, 255),
}
ENTRY = {name: value[0] for name, value in UI.items()}

# The planet's ramp: 32 entries from a dark blue-grey to a light one, which tools/art.py draws the
# planet's bands in. The ending fades the last entry to a colour of the outcome and the ones
# before it to a gradient, so these values show only before the fade.
PLANET = [(24 + i * 3, 30 + i * 3, 52 + i * 3) for i in range(32)]


def scenic():
    path = os.path.join(HERE, "palette.json")
    if not os.path.exists(path):
        return [(0, 0, 0)] * len(SCENIC_SLOTS)
    with open(path) as source:
        return [tuple(c) for c in json.load(source)]


def table():
    """The whole palette: 256 (r, g, b) entries."""
    out = [(0, 0, 0)] * 256
    for slot, colour in zip(SCENIC_SLOTS, scenic()):
        out[slot] = colour
    for i, colour in enumerate(PLANET):
        out[PLANET_FIRST + i] = colour
    for entry, r, g, b in UI.values():
        out[entry] = (r, g, b)
    return out
