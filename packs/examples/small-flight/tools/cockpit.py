"""What is drawn by hand on the painted cockpit (tools/pictures.py calls decorate() on it).

The cockpit's picture is a painted picture with nothing on its panels: the painted frame, the window left
black and three plain recessed panels. The game draws the ship's live instruments over it from
layouts/cockpit.json, but some of them are made of pieces of the picture itself, so the picture must hold
those pieces and the places they sit in:

    the speed slider   a piece cut from [100, 100] (slider.cut), 8 x 14, moved up and down column x 198
    the fuel gauge     a piece cut from [110, 100] (fuel.cut_x, and the slider's cut y), 8 x 14, in column x 212
    the gun's meter    x 432, y 262, 8 x 56: seven segments in the colour of an unlit light (226), which the
                       game turns to the colour of a light that works (237) as the gun charges
    the message bar    x 150, y 236, 340 x 12 (message.clear): the game clears it to black and prints in it

The two pieces are cut from under the window: the live view is drawn over the whole window box, so the
pieces never show where they are cut from. All the colours are entries of the pack's palette
(tools/palette.py), so nothing here changes the palette.
"""
import sys

sys.dont_write_bytecode = True

import palette

E = palette.ENTRY


def fill(rows, x, y, w, h, colour):
    for yy in range(y, y + h):
        for xx in range(x, x + w):
            rows[yy][xx] = colour


def frame(rows, x, y, w, h, colour):
    fill(rows, x, y, w, 1, colour)
    fill(rows, x, y + h - 1, w, 1, colour)
    fill(rows, x, y, 1, h, colour)
    fill(rows, x + w - 1, y, 1, h, colour)


def well(rows, x, y, w, h):
    """A dark recess with a thin lit rim: where an instrument sits."""
    fill(rows, x, y, w, h, E["ink"])
    frame(rows, x, y, w, h, E["navy_3"])


def decorate(rows):
    # the message bar: black inside (the game clears it to black), a rim round it
    frame(rows, 149, 235, 342, 14, E["navy_3"])
    fill(rows, 150, 236, 340, 12, 0)
    # the speed slider's column and its piece
    well(rows, 195, 259, 14, 78)
    fill(rows, 100, 100, 8, 14, E["amber"])
    frame(rows, 100, 100, 8, 14, E["amber_dark"])
    fill(rows, 101, 106, 6, 2, E["amber_light"])
    # the fuel gauge's column and its piece (the game draws a line beside it)
    well(rows, 209, 259, 14, 78)
    fill(rows, 110, 100, 8, 14, E["teal"])
    frame(rows, 110, 100, 8, 14, E["teal_dark"])
    fill(rows, 111, 106, 6, 2, E["white"])
    # the gun's meter: seven segments of the unlit colour with a gap of two rows between
    well(rows, 429, 259, 14, 62)
    for segment in range(7):
        fill(rows, 432, 262 + segment * 8, 8, 6, E["grey_1"])
