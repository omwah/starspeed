"""The one palette of Small Rooms, that of its menus and the words in its rooms.

The game shows one palette at a time, that of the palette picture behind its menus (pictures/title.png). (What is seen
in full colour, the rooms, the sprites and the pictures over that one, holds none.)

    0          black; index 0 of a sprite is clear, so nothing drawn uses it
    1-215      the colours of pictures/title.png, which tools/backdrops.py picks and keeps in tools/palette.json
    216-239    the drawn parts of the menus and the pages: ink, frames, words
    240-255    left to the toolkit: a room puts its own colours there (rooms.md), so nothing of a room uses them

Standard library only.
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


def made():
    """The 215 colours of tools/palette.json, entries 1 to 215."""
    with open(MADE, encoding="utf-8") as f:
        return [tuple(int(c[i:i + 2], 16) for i in (0, 2, 4)) for c in json.load(f)]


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
