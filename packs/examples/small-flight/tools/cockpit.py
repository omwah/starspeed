"""What is drawn by hand on the painted cockpit (tools/pictures.py calls decorate() on it).

The cockpit's picture is a painted picture with nothing on its panels: the painted frame, the window left
black and three plain recessed panels. The game draws the ship's live instruments over it from
layouts/cockpit.json, but some of them are made of pieces of the picture itself, so the picture must hold
those pieces and the places they sit in:

    the speed slider   a piece cut from [100, 100] (slider.cut), 8 x 14, moved up and down column x 207
    the fuel gauge     a piece cut from [110, 100] (fuel.cut_x, and the slider's cut y), 8 x 14, in column x 221
    the gun's meter    x 424, y 265, 8 x 46: six segments in the colour of an unlit light (226), which the
                       game turns to the colour of a light that works (237) as the gun charges
    the message bar    x 170, y 214, 300 x 12 (message.clear): the game clears it to black and prints in it

Each of these sits inside the middle console's recess, or (the message bar) inside the window's opening, with
a few units to spare from the frame all round. The recess is the dark panel of the painted picture, y 256 to
318, and its sides slant in towards the top (x 200 to 441 at the top, 190 to 451 at the foot), so the columns
and the meter are short and set in from the sides; the window's bottom edge is at y 232.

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


def column(rows, x, y, w, h):
    """A well that is black inside, for a column whose top the game blanks before it draws the piece."""
    fill(rows, x, y, w, h, 0)
    frame(rows, x, y, w, h, E["navy_3"])


def decorate(rows):
    # (the message bar needs nothing drawn: the game clears it to black inside the window, where the
    # picture is black already)
    # the speed slider's column and its piece. The game blanks the top piece of a column to black before it
    # draws the slider, so the column is black inside (colour 0) and shows no seam.
    column(rows, 204, 259, 14, 58)
    fill(rows, 100, 100, 8, 14, E["amber"])
    frame(rows, 100, 100, 8, 14, E["amber_dark"])
    fill(rows, 101, 106, 6, 2, E["amber_light"])
    # the fuel gauge's column and its piece (the game draws a line beside it)
    column(rows, 218, 259, 14, 58)
    fill(rows, 110, 100, 8, 14, E["teal"])
    frame(rows, 110, 100, 8, 14, E["teal_dark"])
    fill(rows, 111, 106, 6, 2, E["white"])
    # the gun's meter: six segments of the unlit colour with a gap of two rows between
    well(rows, 421, 259, 14, 58)
    for segment in range(6):
        fill(rows, 424, 265 + segment * 8, 8, 6, E["grey_1"])
