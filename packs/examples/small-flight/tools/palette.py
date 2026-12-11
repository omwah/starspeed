"""The one palette of the game, shared by every picture of the pack.

The game puts up the palette of a picture when it shows one, so every picture of the pack carries
the same 256 entries and the colours do not change from screen to screen:

    0          black; a picture's index 0 is clear, so no scenic pixel uses it
    1-15       the radar's: the radar draws its rings, blips and boxes in entries 2, 9, 10, 13 and 15 (the
               numbers of the original games' 16-colour radar, fixed in the program), so a pack that has a cockpit
               sets those five and keeps the rest of 1-15 unused
    16-215     scenic colours (the four painted pictures)
    216-255    the colours of the drawn parts: the menu's words, the chart's marks, the cockpit's bars and
               lights, the stars of the cockpit's view

The scenic colours are made from the four painted pictures by tools/pictures.py and kept in
tools/palette.json (a list of [r, g, b] for the 200 scenic slots, in slot order).
"""
import json
import os
import sys

sys.dont_write_bytecode = True

HERE = os.path.dirname(os.path.abspath(__file__))

SCENIC_SLOTS = list(range(16, 216))

# name: (entry, red, green, blue)
UI = {
    # The radar's five entries (fixed numbers: see the head of this file).
    "radar_ring": (2, 44, 92, 112),     # its rings, and the stem of a near blip
    "radar_friend": (9, 100, 200, 116), # a ship of the player's side
    "radar_far": (10, 170, 120, 56),    # the stem of a blip that is far below the ship
    "radar_shot": (13, 255, 214, 130),  # a missile
    "radar_bright": (15, 255, 96, 72),  # a blip, and the box round the chosen target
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
    # The cockpit's own entries. The stars of its view (layouts/cockpit.json: sky) take these five, dim to bright.
    "star_1": (241, 62, 68, 92),
    "star_2": (242, 104, 112, 140),
    "star_3": (243, 150, 158, 184),
    "star_4": (244, 204, 210, 228),
    "star_5": (245, 252, 250, 244),
    # The five entries the red glow of a hit animates (glow_first): the engine sets them from `glow_shades`.
    "glow_1": (246, 120, 38, 36),
    "glow_2": (247, 120, 38, 36),
    "glow_3": (248, 120, 38, 36),
    "glow_4": (249, 120, 38, 36),
    "glow_5": (250, 120, 38, 36),
    # The four entries that blink (blink_entries): the engine steps their colours.
    "blink_flash": (251, 255, 255, 255),
    "blink_pulse": (252, 90, 120, 255),
    "blink_amber": (253, 244, 176, 66),
    "blink_blue": (254, 70, 120, 255),
    "spare": (255, 255, 255, 255),
}
ENTRY = {name: value[0] for name, value in UI.items()}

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
    for entry, r, g, b in UI.values():
        out[entry] = (r, g, b)
    return out
