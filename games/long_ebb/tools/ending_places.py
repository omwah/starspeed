"""Where the ending puts what it shows, in the pixels of its 1920 x 1080 space: one composition for
its three parts. The ark stands in the right-hand third (in the scene, and again as what rises at
the end), and the words keep to the left: a line set over the scene, the page on its ground under
the outcome's title, the closing title and line. layouts.py writes the layout from these,
ending_art.py and pictures.py draw to them, and the checks measure the words against them. Data
only."""

SPACE = (1920, 1080)
# The three outcomes, in the order the story numbers them, and the layout's names for them.
OUTCOMES = ("winter", "cast", "fair")
NAMES = {"winter": "wintering", "cast": "cast_off", "fair": "fair_wind"}

# The part of a frame the ark is kept inside (x, y, width, height). What rises at the end is this
# part of the ark's own render, so it stops exactly where the scene showed her.
SAIL = (1160, 60, 740, 860)
RISE = 240  # how far below that it comes in

# The scene goes dark to the left of the ark, between these two columns, for the words.
DARK, LIT = 940, 1200

# The page: its ground and frame, the title that heads it, and its lines (x, y, width).
PANEL = (96, 60, 1054, 960)
PANEL_EDGE = 2
PANEL_FOOT = 40  # the ground ends this far under a short page's last line
HEADING = (136, 92)
PAGE = (136, 184, 980)
PAGE_ROWS = (PANEL[1] + PANEL[3] - PAGE[1]) // 42  # lines of 42 pixels, the blank ones counted

# The line set over the scene (x, y, width), and the closing words under what has risen.
NARRATION = (136, 498, 980)
CLOSING_TITLE = (136, 884)
CLOSING_LINE = (136, 968)
CLOSING_WIDTH = SPACE[0] - CLOSING_LINE[0] - 96  # the closing line is not broken: it must fit
