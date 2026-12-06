"""Where the panels' wells are, in units of a 960 x 540 screen (x, y, width, height from the top
left). The Blender rooms sink their wells here, the picture tools blacken them, and sheets.py writes
them out beside the sheets' cuts, so a layout record can put its instruments where the art expects
them. Screens laid out in 1920 x 1080 double every number."""
import math as _math

# The cockpit has two sets of places. `COCKPIT_NEXT` is the live one, the redesigned console: large displays, no
# stick and no throttle levers, the lance's meter and a power bar at the far right, a star compass with its plate
# and two gauge dials at the left. Its pieces are cut from inside the view (the game clears the view each frame,
# so a piece there is never seen), which leaves the far right to the meter and the bar. The picture
# (pictures/cockpit.png) and the layout (layouts/cockpit.json) are made for it. `COCKPIT_NOW` is the console it
# replaced, kept as a record of where things were: its room is no longer built, and its layout is not written.
# layouts.py still writes the live layout to tools/cockpit_next.json as well, which the tests of the dials read,
# and the tests hold the places to the rules `cockpit_problems` (below) names. Nothing but this file, the room
# (tools/cockpit_art.py), pictures.py and layouts.py names a place of the cockpit.
NEXT_IS_LIVE = True

COCKPIT_NOW = {
    "window": (64, 12, 832, 330),
    "message": (180, 352, 600, 18),
    "hull_bar": (300, 385, 360, 7),
    "display": (300, 404, 100, 75),
    "radar": (560, 404, 100, 75),
    "meter": (884, 380, 36, 60),
    "crosses": (420, 492, 120, 20),
    "slider": (28, 380, 24, 120),
    "fuel": (60, 380, 28, 120),
    # the throttle's and the tank's pieces are cut from here: the tank's at 922 (12 wide), the
    # throttle's at 936 (24 wide), both from row 384, 120 high
    "pieces": (922, 384, 38, 120),
    "fuel_piece": (922, 384, 12, 120),
    "slider_piece": (936, 384, 24, 120),
}

COCKPIT_NEXT = {
    "window": (64, 12, 832, 330),
    "message": (150, 354, 660, 20),
    "hull_bar": (300, 380, 360, 7),
    "display": (200, 398, 200, 120),
    "radar": (560, 398, 200, 120),
    "meter": (888, 380, 24, 120),
    "power_bar": (918, 380, 18, 120),
    "crosses": (420, 492, 120, 20),
    "slider": (28, 380, 24, 120),
    "fuel": (60, 380, 28, 120),
    # the pieces are cut from inside the view
    "fuel_piece": (100, 210, 12, 120),
    "slider_piece": (72, 210, 24, 120),
    # the star compass: its dial (64 x 64), its plate for words, and the two gauge dials (36 x 36) under them
    "compass": (112, 386, 64, 64),
    "compass_plate": (100, 452, 88, 22),
    "gauge_speed": (104, 482, 36, 36),
    "gauge_integrity": (148, 482, 36, 36),
}

# The cockpit's ship lights and bars are laid over its picture as fills of palette colours (no art is made
# for them, so they are not in `as_dict`). The lights are the sockets of the five bays, one column of the
# dash's keypad for each bay (the keys are 19 wide, 23 apart, from x 424), two to a row and 10 down a row, from
# y 419. The bars of the console that was: the vent's five (power, the drive, the fore and aft screens and the
# plating, 50 wide, from x 686) and the three craft the tug carries (36 wide, from x 690, under the vent).
PANEL_LIGHTS = tuple((424 + 23 * bay + 10 * (socket % 2), 419 + 10 * (socket // 2), 9, 9)
                     for bay, count in enumerate((8, 6, 6, 4, 4)) for socket in range(count))
# The cockpit's picture has five round lamps in a row at the top of the centre panel, over the keys the part
# lights are painted on (each 6 pixels across at y 404 to 409, x 429, 453, 477, 501 and 525). Nothing reads
# them: the first four show which window of the tug's cabin the view looks out of (the fifth, red, is left as
# rendered). Each of the four is a box of 6 x 6 whose corner pixels are the lamp's mount (pictures.py paints
# them, and the glass dark, on the picture), and the layout's `indicators` paint the round glass in the box
# from the pieces of LAMP_PIECES.
INDICATOR_LAMPS = tuple((cx - 3, 404, 6, 6) for cx in (432, 456, 480, 504))
# A lamp's glass, as rectangles in its box (x, y, width, height from the box's corner) in the order they are
# painted, each with the part of the lamp it is: the body (an upright and a level rectangle make the disc), the
# shade along its lower edge, and the glint at its upper left.
LAMP_PIECES = (((1, 0, 4, 6), "body"), ((0, 1, 6, 4), "body"), ((1, 5, 4, 1), "shade"), ((1, 1, 2, 1), "glint"))
# The palette entries of each part, dark and lit: dark amber glass, and a warm amber glow.
LAMP_OFF = {"body": 35, "shade": 33, "glint": 38}
LAMP_ON = {"body": 87, "shade": 83, "glint": 94}
# The mount's entries at the box's four corners (left top, right top, left bottom, right bottom), as the
# rendered mount is round the fifth lamp.
LAMP_CORNERS = (8, 8, 7, 7)
LAMP_UNDER = 6  # the lamp's shadow on the mount, in the row under the box
VENT_BARS_NOW = tuple((686, 384 + 9 * k, 50, 7) for k in range(5))
CRAFT_BARS_NOW = tuple((690, 431 + 7 * k, 36, 6) for k in range(3))
# (the live console: power is an upright bar of its own, so the four others are the drive, the fore and aft
# screens and the plating, in a well of the panel to the right of the radar, with the three craft in a well under it)
VENT_BARS_NEXT = tuple((780, 398 + 11 * k, 72, 8) for k in range(4))
CRAFT_BARS_NEXT = tuple((780, 452 + 9 * k, 72, 7) for k in range(3))

COCKPIT, VENT_BARS, CRAFT_BARS = ((COCKPIT_NEXT, VENT_BARS_NEXT, CRAFT_BARS_NEXT) if NEXT_IS_LIVE
                                  else (COCKPIT_NOW, VENT_BARS_NOW, CRAFT_BARS_NOW))
# The runtime places of a cockpit: the ones the game draws in or reads each frame, which must lie apart. (The
# pieces `slider_piece` and `fuel_piece` are only cut from, and the lights are a sheet of their own.)
RUNTIME = ("message", "hull_bar", "display", "radar", "meter", "power_bar", "crosses", "slider", "fuel", "compass",
           "compass_plate", "gauge_speed", "gauge_integrity")


def cockpit_problems(c, vent, craft):
    """What is wrong with a cockpit's places (a dict like COCKPIT_NEXT, its vent bars and its craft bars): a
    runtime place outside the 960 x 540 space, in the view, or over another (the bars, the lights and the crosses
    included), or a piece cut from outside the view that stays clear of the others. Empty if nothing is."""
    problems = []
    window = c["window"]
    named = [(k, c[k]) for k in RUNTIME if k in c]
    named += [("vent bar %d" % i, r) for i, r in enumerate(vent)] + [("craft bar %d" % i, r) for i, r in enumerate(craft)]
    named += [("light %d" % i, r) for i, r in enumerate(PANEL_LIGHTS)]
    named += [("lamp %d" % i, r) for i, r in enumerate(INDICATOR_LAMPS)]

    def apart(a, b):
        return a[0] >= b[0] + b[2] or b[0] >= a[0] + a[2] or a[1] >= b[1] + b[3] or b[1] >= a[1] + a[3]

    for name, r in named:
        x, y, w, h = r
        if x < 0 or y < 0 or x + w > 960 or y + h > 540:
            problems.append("%s %s is outside the space" % (name, r))
        if not apart(r, window):
            problems.append("%s %s is in the view" % (name, r))
    for i, (na, ra) in enumerate(named):
        for nb, rb in named[:i]:
            if na.startswith("light") and nb.startswith("light"):
                continue
            if not apart(ra, rb):
                problems.append("%s %s overlaps %s %s" % (na, ra, nb, rb))
    # (the pieces are cut from the picture where nothing is read at run time: inside the view they cannot be seen)
    pieces = [(k, c[k]) for k in ("slider_piece", "fuel_piece")]
    for name, r in pieces:
        inside = (window[0] <= r[0] and r[0] + r[2] <= window[0] + window[2] and
                  window[1] <= r[1] and r[1] + r[3] <= window[1] + window[3])
        if "pieces" not in c and not inside:
            problems.append("%s %s is not cut from inside the view" % (name, r))
    if not apart(pieces[0][1], pieces[1][1]):
        problems.append("the slider's and the tank's pieces overlap")
    return problems


if __name__ == "__main__":
    import sys
    bad = []
    for label, c, vent, craft in (("COCKPIT_NOW", COCKPIT_NOW, VENT_BARS_NOW, CRAFT_BARS_NOW),
                                  ("COCKPIT_NEXT", COCKPIT_NEXT, VENT_BARS_NEXT, CRAFT_BARS_NEXT)):
        for p in cockpit_problems(c, vent, craft):
            bad.append("%s: %s" % (label, p))
    print("\n".join(bad) if bad else "the places of both cockpits lie inside the space, outside the view and apart")
    sys.exit(1 if bad else 0)

HORNET = {
    "view_h": 330,
    "radar": (430, 424, 100, 75),
    "gauges": (720, 420, 100, 80),
    "system_name": (130, 452, 200, 16),
    # the three gauges' pieces lie under the radar's field: charge, speed, hull, each 30 x 72
    "piece": (30, 72),
    "piece_cuts": ((432, 426), (464, 426), (496, 426)),
    "piece_base": 496,
}

# What the craft the tug carries are flown from (craft_art.py draws the pictures, layouts.py writes the places into the
# cockpit's layout as `crafts`). `craft` is the kind: the number of its entry in rules/fight_shape.json's launch_types
# (0 the maul, 2 the hornet). Both have the view across the top, 330 rows, with a frame laid over it, and a panel
# under it. `radar` is the radar's rectangle (the drawing of 100 x 75 is put on it), `gauges` the room of the
# instruments (cleared each frame), `columns` the x of the charge's, the speed's and the hull's piece, `cuts` where
# the three pieces are cut from in the panel's picture (inside a place the game clears, so nothing shows them),
# `rise` how many rows a piece rises at a full reading, `base` the row they rise from and `gauges_max_y` the row
# they stop at.
CRAFTS = {
    # The fighter: a bigger radar than the tug's (240 x 180 against 200 x 120), and bigger instruments for the speed,
    # the hull and the blasters' charge.
    "hornet": {
        "craft": 2, "view_h": 330,
        "radar": (360, 352, 240, 180), "name": (360, 334, 240, 16),
        "gauges": (40, 352, 256, 160), "gauges_max_y": 512, "piece": (56, 140), "rise": 140, "base": 506,
        "columns": (48, 126, 204), "cuts": ((372, 360), (438, 360), (504, 360)),
        # The canopy (craft_art.py): the bow's lower edge is at y = bow[0] + bow[1] * u * u and the glare
        # shield's top at sill[0] - sill[1] * u * u (u from -1 at the left to 1 at the right), the rails' inner
        # edge at x = rail[0] + rail[1] * y / view_h from each side, the opening's corners rounded by `round`;
        # each strut a tube `strut[2]` wide from strut[0] up to strut[1] (and its mirror at the right), close
        # beside the rail.
        "bow": (9, 8), "sill": (324, 2), "rail": (4, 2), "round": 14, "strut": ((20, 324), (50, 6), 8),
        "panel": "craft_hornet", "frame": "craft_hornet_frame",
    },
    # The kamikaze craft: a shell with a wide slit to see through, a radar in the middle of its console (200 x 150,
    # twice its drawing) and two readings either side of it, the hull's integrity at its left and the speed at its
    # right; no blasters, no part lights and no name of a system hit. The game clears the radar's field (and the
    # `gauges`, here the same rectangle), so the pieces are cut from inside it; the two readings' wells are painted
    # black in the panel and the pieces are laid over them. `wells` are the wells' rectangles.
    "maul": {
        "craft": 0, "view_h": 330,
        "radar": (380, 352, 200, 150),
        "gauges": (380, 352, 200, 150), "gauges_max_y": 512, "piece": (72, 140), "rise": 140, "base": 506,
        "columns": (272, 616, 272), "cuts": ((392, 358), (496, 358), (392, 358)), "skip": "signal",
        "wells": ((266, 352, 84, 161), (610, 352, 84, 161)),
        "slit": ((90, 165), (126, 103), (834, 103), (870, 165), (834, 227), (126, 227)),
        "seams_x": (40, 920), "seams_y": (30, 300), "hazard_x": (140, 820), "hazard_y": ((38, 56), (274, 292)),
        "bolts": ((150, 79), (810, 79), (150, 251), (810, 251), (330, 79), (630, 79), (330, 251), (630, 251)),
        "panel": "craft_maul", "frame": "craft_maul_frame",
    },
}

TRADE = {
    "title": (280, 14, 400, 56),
    "left_list": (40, 96, 260, 306),
    "right_list": (660, 96, 260, 306),
    "rows": 9,
    "row_step": 34,
    "offer": (330, 110, 140, 270),
    "request": (490, 110, 140, 270),
    "table_line_x": 480,
    "value_bar": (330, 400, 300, 16),
    "marker_places": 9,
    "marker_step": 34,
    "marker_first_x": 336,
    "marker_y": 396,
    "button_shelf": (130, 446, 656, 56),
    "buttons": tuple((150 + 130 * i, 456, 96, 36) for i in range(5)),
    "arrows": ((156, 70, 28, 20), (156, 408, 28, 20), (776, 70, 28, 20), (776, 408, 28, 20)),
    "caption": (280, 506, 400, 20),
}

_BAYS = (8, 6, 6, 4, 4)
# The engine room is one machine seen from above: the drive's coil ring aft (left), the cell bank beside
# it, the lance's bench along the top towards the bow, the screens' six-sided frame amidships and the
# eyes' mount forward of it. A socket is 40 x 40 and is given by its top left corner; `socket_round`
# says which bays' wells are round (a disc of `socket_radius` about the socket's middle), not square.
_DRIVE_AT, _DRIVE_R = (182, 226), 112
_SCREENS_AT, _SCREENS_R = (590, 262), 80
_EYES_AT, _EYES_R = (795, 262), 50
_LANCE_X, _LANCE_Y, _LANCE_STEP = 470, 36, 62
_BANK_X, _BANK_Y, _BANK_STEP = 380, 130, 48


def _about(at, radius, count, first, half=20):
    """Places (top left corners of squares of 2 x half) spaced evenly about `at`, the first at `first`
    degrees clockwise from straight up."""
    out = []
    for k in range(count):
        a = _math.radians(first + 360.0 * k / count)
        out.append((round(at[0] + radius * _math.sin(a)) - half, round(at[1] - radius * _math.cos(a)) - half))
    return tuple(out)


ROOM = {
    # where the pointer names a bay: the drive, the lance, the screens, the cell bank, the eyes
    "zones": ((30, 74, 304, 304), (440, 22, 440, 72), (482, 165, 216, 194), (358, 108, 84, 228),
              (716, 184, 158, 156)),
    "zone_names": ("DRIVE", "LANCE", "SCREENS", "POWER", "EYES"),
    "bay_sockets": _BAYS,
    "sockets": (_about(_DRIVE_AT, _DRIVE_R, 8, 22.5),
                tuple((_LANCE_X + _LANCE_STEP * k, _LANCE_Y) for k in range(6)),
                _about(_SCREENS_AT, _SCREENS_R, 6, 30.0),
                tuple((_BANK_X, _BANK_Y + _BANK_STEP * k) for k in range(4)),
                _about(_EYES_AT, _EYES_R, 4, 0.0)),
    "socket_round": (True, False, True, False, True),
    "socket_radius": 21,
    "drive": {"at": _DRIVE_AT, "radius": _DRIVE_R},
    "screens": {"at": _SCREENS_AT, "radius": _SCREENS_R},
    "eyes": {"at": _EYES_AT, "radius": _EYES_R},
    # eight lights of 16 x 16 in a ring round the drive's hub: lit one at a time, they chase round it
    "lights": _about(_DRIVE_AT, 64, 8, 0.0, 8),
    "light_size": (16, 16),
    "spares": (890, 60, 40, 356),
    "spare_cells": tuple((890, 60 + 36 * i) for i in range(10)),
    # the tip's bed, in panel units: under the machines, as high as the tip's three lines of words
    "text_bed": (44, 443, 840, 60),
    # the tip, in screen pixels: its first line's corner, the width its lines are wrapped to, the step
    # between lines and how many lines of words the bed holds under the name
    "tip": {"x": 64, "y": 936, "width": 1700, "step": 40, "lines": 2},
}

# The engine room is rendered a little larger than its 960 x 540 sheet of places, so that the machines take
# the room a small tip bed leaves: a place (x, y) of the sheet is at (2 * zoom * x + ox, 2 * zoom * y + oy)
# in the 1920 x 1080 picture, and a length of the sheet is `room_len` long there. The parts' pictures keep
# their size, and are set in the middle of their wells.
ROOM_ZOOM = 1.05
ROOM_ORIGIN = (-60, 0)


def room_px(x, y):
    """A place of the engine room's sheet of places, in pixels of its 1920 x 1080 picture."""
    return (round(2 * ROOM_ZOOM * x + ROOM_ORIGIN[0]), round(2 * ROOM_ZOOM * y + ROOM_ORIGIN[1]))


def room_len(n):
    """A length of the engine room's sheet of places, in pixels of its picture."""
    return round(2 * ROOM_ZOOM * n)


def room_centre(x, y, w, h, size):
    """The corner of a `size` x `size` picture set in the middle of the w x h box at (x, y) of the sheet."""
    px, py = room_px(x + w / 2, y + h / 2)
    return (px - size // 2, py - size // 2)

FRAME = {"window": (180, 80, 600, 380)}

TALK = {
    "scene": (0, 0, 960, 340),
    "window": (40, 356, 540, 160),
    "scroll": ((588, 356, 28, 32), (588, 484, 28, 32)),
    "choices": tuple((640, 356 + 26 * i, 300, 24) for i in range(5)),
    "buttons": ((640, 492, 144, 24), (796, 492, 144, 24)),
    # the speaker's frames are 320 x 320 units, put here over the terrain
    "figure": (320, 10, 320, 320),
}

# The system page: the words in a frame at the left (x up to 900 in 1920 units), the deposits in one column, and
# at the right the system's picture (x, y, width, height in 1920 units: the artist's pictures/systems/<name>.png are
# made exactly this size) with the menu (x, y, width, step) under it. The description comes under the frame's
# facts (x, y, width, lines, step), inside the frame.
SYSTEM = {
    "title_y": 24,
    "frame": (36, 60, 414, 344),
    "words_x": 60,
    "owner_y": 84,
    "status_y": 106,
    "position_y": 128,
    "heading_y": 156,
    "deposit_x": 78,
    "deposit_y": 180,
    "deposit_down": 22,
    "message_y": 300,
    "description": (60, 332, 366, 3, 20),
    "menu": (484, 372, 192, 22),
    "picture": (960, 144, 864, 552),  # (in 1920 units already)
    "picture_folder": "systems",
}

# The star chart (in 1920 units already): a navigator's table whose glass is the chart's view, drawn as a
# map seen from straight above. `eye` is the layout's: the view's turn, how far back the eye is, how many
# times what it sees is magnified, and the point of the cluster in the view's `centre`. The title, the bar
# (the chosen system's name), the two fuel lines and the help line are wells (x, y, width, height) the game
# writes in; the legend is a card the picture is drawn with. `name_rise` is how far over its star a
# system's name is written, `box_half` half the side of the mark round the chosen one.
CHART = {
    "view": (64, 104, 1432, 836),
    "centre": (716, 436),
    "eye": {"yaw": 0, "pitch": 49152, "zoom": -4000, "lens": 200, "at": (157, 102, 20)},
    "title": (112, 16, 520, 56),
    "bar": (364, 984, 832, 56),
    "help": (1224, 984, 648, 56),
    "legend": (1544, 120, 328, 420),
    "fuel": ((1544, 580, 328, 52), (1544, 648, 328, 52)),
    "name_rise": 76,
    "box_half": 32,
}


def chart_point(x, y, z):
    """Where the chart's view shows the point (x, y, z) of the cluster, from the view's top left: the
    program's own sums (whole numbers, a turn of a quarter the other way about the x axis, the eye's lens),
    which a test of the game compares with what it draws."""
    eye = CHART["eye"]
    assert (eye["yaw"], eye["pitch"]) == (0, 49152), "the sums below are for the view from straight above"
    x, y, z = x - eye["at"][0], y - eye["at"][1], z - eye["at"][2]
    one = 32767

    def whole(a, b):  # (division towards nothing, as the program divides)
        q = abs(a) // abs(b)
        return q if (a < 0) == (b < 0) else -q

    across, down = (x * one * 2) >> 8, (-y * one * 2) >> 8
    depth = ((z * one * 2) - (eye["zoom"] << 16)) >> 16
    cx, cy = CHART["centre"]
    return (whole(across * eye["lens"], 2 * depth) + cx,
            whole(((down >> 2) - down) * eye["lens"], 2 * depth) + cy)


ENDING = {"sail_cut": (0, 0, 600, 540), "page": (160, 110, 640), "narration": (160, 400, 640)}


def as_dict():
    return {"space": [960, 540], "cockpit": COCKPIT, "hornet_panel": HORNET, "trade": TRADE, "engine_room": ROOM,
            "window_pages": FRAME, "talk": TALK, "ending": ENDING}
