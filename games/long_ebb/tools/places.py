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
    # the window of the number that says how sound the hull is: a well of the bars' panel as wide as the bars' two
    # and under them, at the panel's foot, with the word painted on the panel over it (HULL_LABEL)
    "hull_window": (778, 504, 76, 17),
}
# The word painted on the bars' panel for the hull's window: its letters, five pixels high with two between them,
# and their left top corner (as far under the craft's bars' well as over the hull's window). HULL_WORDS_DOWN is where a line of the cockpit's small font starts in the window, from
# its top, so that its capitals and numerals (eleven units high, from two under the line's top) stand in the
# window's middle.
HULL_LABEL = ("HULL", (807, 489))
LABEL_LETTERS = {
    "H": ("# #", "# #", "###", "# #", "# #"),
    "U": ("# #", "# #", "# #", "# #", "###"),
    "L": ("#  ", "#  ", "#  ", "#  ", "###"),
}
LABEL_GAP = 2
HULL_WORDS_DOWN = 1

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
# The hoist's call plate on the left pillar, under the pipe's second clamp: what the free pointer clicks to go down to the
# room under the bridge (cockpit_art.py models it, cockpit_hoist.py paints it on the picture, the layout has its place).
HOIST = (18, 236, 20, 48)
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
           "compass_plate", "gauge_speed", "gauge_integrity", "hull_window")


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
# (0 the maul, 2 the hornet). Both have the view across the top, 400 rows, with a frame laid over it, and a panel
# of 140 rows under it. `radar` is the radar's rectangle (the drawing of 100 x 75 is put on it), `gauges` the room
# the game clears each frame, `columns` the x of the charge's, the speed's and the hull's piece, `cuts` where the
# three pieces are cut from in the panel's picture (inside a place the game clears, so nothing shows them).
# A piece is as high as its well: `gauges_max_y` is the well's last row, `base` the row a piece's top is at when the
# reading is nothing (CRAFT_PIECE_REST rows above the well's floor, so that its cap still shows, standing on the
# floor), and `rise` the rest of the well's rows, so that a whole reading takes the piece's top to the well's top
# and the piece still stands on the floor. `speed_full` is the craft's best speed (rules/fight_shape.json), at which
# the speed's piece is whole.
CRAFT_PIECE_REST = 4
CRAFTS = {
    # The fighter: a radar wider than the tug's (216 x 116 against 200 x 120), and big instruments for the speed,
    # the hull and the blasters' charge, in one well (`gauges`), the three columns evenly across it; the pieces are
    # cut from the well itself, each from where it stands when whole.
    "hornet": {
        "craft": 2, "view_h": 400,
        "radar": (372, 420, 216, 116), "name": (372, 401, 216, 16),
        "gauges": (40, 424, 264, 96), "gauges_max_y": 519, "piece": (60, 96), "rise": 92, "base": 516,
        "columns": (58, 142, 226), "cuts": ((58, 424), (142, 424), (226, 424)), "speed_full": 150,
        # The canopy (craft_art.py): the bow's lower edge is at y = bow[0] + bow[1] * u * u and the glare
        # shield's top at sill[0] - sill[1] * u * u (u from -1 at the left to 1 at the right), the rails' inner
        # edge at x = rail[0] + rail[1] * y / view_h from each side, the opening's corners rounded by `round`;
        # the shield's padding comes up the rails to the row `pad`; each strut is a thick tube `strut[2]` wide
        # from strut[0] up to strut[1] (and its mirror at the right), leaning a little, close beside the rail.
        "bow": (22, 22), "sill": (368, 8), "rail": (14, 5), "round": 36, "pad": 326,
        "strut": ((40, 358), (76, 34), 22),
        "panel": "craft_hornet", "frame": "craft_hornet_frame",
    },
    # The kamikaze craft: a shell with a tall eight-sided window to see through, a radar in the middle of its
    # console (200 x 104) and two readings either side of it, the hull's integrity at its left and the speed at its
    # right; no blasters, no part lights and no name of a system hit. The game clears the radar's field (and the
    # `gauges`, here the same rectangle), so the pieces are cut from inside it; the two readings' wells are painted
    # black in the panel and the pieces are laid over them. `wells` are the wells' rectangles (as high as the
    # radar's field, so that a piece as high as its well can be cut from the field).
    "maul": {
        "craft": 0, "view_h": 400,
        "radar": (380, 414, 200, 104),
        "gauges": (380, 414, 200, 104), "gauges_max_y": 517, "piece": (72, 104), "rise": 100, "base": 514,
        "columns": (272, 616, 272), "cuts": ((392, 414), (496, 414), (392, 414)), "skip": "signal", "speed_full": 250,
        "wells": ((266, 414, 84, 104), (610, 414, 84, 104)),
        "slit": ((126, 72), (834, 72), (870, 126), (870, 266), (834, 320), (126, 320), (90, 266), (90, 126)),
        "seams_x": (40, 920), "seams_y": (0, 378), "hazard_x": (140, 820), "hazard_y": ((12, 28), (357, 369)),
        "bolts": ((150, 51), (810, 51), (150, 341), (810, 341), (330, 51), (630, 51), (330, 341), (630, 341)),
        "panel": "craft_maul", "frame": "craft_maul_frame",
    },
}


def craft_problems():
    """What is wrong with CRAFTS: a piece must stand on its well's floor at every reading and reach its top at a
    whole one, and the pieces must be evenly across their well (or each in the middle of its own)."""
    bad = []
    for name, c in CRAFTS.items():
        pw, ph = c["piece"]
        wells = c.get("wells", (c["gauges"],))
        for x, y, w, h in wells:
            if ph != h or c["gauges_max_y"] != y + h - 1:
                bad.append("%s: a piece is as high as its well and stops at the well's last row" % name)
            if c["base"] != y + h - CRAFT_PIECE_REST or c["base"] - c["rise"] != y:
                bad.append("%s: a piece rests %d rows above the floor and rises to the well's top"
                           % (name, CRAFT_PIECE_REST))
        shown = sorted(set(x for x, kind in zip(c["columns"], ("signal", "go", "stop")) if c.get("skip") != kind))
        if len(wells) == 1:
            x, _, w, _ = wells[0]
            gap, edge = shown[1] - shown[0] - pw, shown[0] - x
            if any(b - a - pw != gap for a, b in zip(shown, shown[1:])) or x + w - shown[-1] - pw != edge:
                bad.append("%s: the columns are evenly across the well" % name)
        else:
            for col, (x, _, w, _) in zip(shown, sorted(wells)):
                if col - x != x + w - col - pw:
                    bad.append("%s: a piece is in the middle of its well" % name)
    return bad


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


# The outlines that the pictures of a part without its own come in (unpictured_art.py), in the order the studio offers
# them, and the one of an item that names none in rules/items.json.
PLAIN_OUTLINES = ("round", "square", "octagon", "hexagon")
PLAIN_USUAL = "square"
# The one kind of part each socket of the engine room is for, bay by bay in the order of ROOM["sockets"]: coil and
# bell by turns round the drive and fore and aft screen by turns round the screens, as a new tug has them; three
# emitters at the breech end of the lance's bench and three lenses at the muzzle end; four cells; and on the eyes'
# gimbal the range eye at the top, the gunner to the right, the Ebb clock at the bottom and the wingman to the
# left. A socket is outlined in its kind's colour (tools/outline_art.py); tools/layouts.py takes the kind from
# rules/ship.json where a socket there takes one part only, and holds this table to it.
ROOM_KINDS = (("spin_coil", "thrust_bell") * 4,
              ("lance_emitter",) * 3 + ("lance_lens",) * 3,
              ("fore_screen", "aft_screen") * 3,
              ("cell_stack",) * 4,
              ("range_eye", "gun_mind", "star_compass", "wing_mind"))

# The engine room's gauge of the hull, under the cell bank, where the room's sheet of places is concerned one box:
# the bed the game draws it in (x, y, width, height, in the sheet's units). Everything else of it follows from the
# bed: the case machines.py builds round it, the black the picture has in it, and (room_hull(), in the picture's
# pixels) the row of lamps, the number under them and the box that is pointed at and clicked. Move the bed and all
# of it moves; the pipes that come to the case are machines.py's (its plumbing() says which).
ROOM_HULL = (_BANK_X + 20 - 33, 368, 66, 50)  # (in the middle under the cell bank and its line)
ROOM_HULL_CASE = 5       # how far the case stands out round the bed, in units
ROOM_HULL_LAMPS = 10     # lamps in the row
ROOM_HULL_LOW = 30       # the hundredths at which, and under which, the gauge warns


def room_hull():
    """The gauge of the hull in pixels of the room's picture: `bed` (x, y, w, h), `area` (the bed and the two
    pixels of frame the game draws just inside it; both corners), `bar` (the row of lamps; both corners), `gap`
    between two lamps, and `number` (x, width, y: the number is centred across the bed under the lamps)."""
    x, y, w, h = ROOM_HULL
    x0, y0 = room_px(x, y)
    pw, ph = room_len(w), room_len(h)
    gap, inset = 2, 8
    each = (pw - 2 * inset - gap * (ROOM_HULL_LAMPS - 1)) // ROOM_HULL_LAMPS
    wide = each * ROOM_HULL_LAMPS + gap * (ROOM_HULL_LAMPS - 1)
    bx = x0 + (pw - wide) // 2
    tall = 34
    return {"bed": (x0, y0, pw, ph), "area": (x0, y0, x0 + pw - 1, y0 + ph - 1),
            "bar": (bx, y0 + inset + 2, bx + wide - 1, y0 + inset + 2 + tall - 1), "gap": gap,
            "number": (x0, pw, y0 + inset + 2 + tall + 10)}


# The engine room's three vent fans (machines.py builds them, in the after corners and by the eyes): each one's
# middle and the radius of its shroud's bore, in the sheet's units, and how its five blades stand in the room's
# still picture (degrees clockwise). They turn in the game: ROOM_FAN_TURNS gives, fan by fan, how many pictures
# take a blade to where the next one was (a fifth of a turn, after which the fan looks as it did), how many ticks
# of the game's clock each is shown, which picture it starts at and which way it goes (1 clockwise, -1 the other
# way). At 70 ticks a second that is a turn in 1.7, 2.0 and 1.3 seconds; the three are not in step.
ROOM_FANS = ((60, 58, 30, 8), (60, 392, 28, 34), (_EYES_AT[0] + 51, 152, 16, 20))
ROOM_FAN_TURNS = ((12, 2, 0, 1), (14, 2, 5, -1), (9, 2, 3, 1))
ROOM_FAN_BLADES = 5
ROOM_FAN_SHEET = 1024  # how wide the sheet of their pictures is


def room_fan_disc(k):
    """What turns of fan k, in pixels of the room's picture: the middle and the radius of the disc inside its
    shroud (a pixel short of the bore, so that the shroud is never drawn over)."""
    x, y, r, _ = ROOM_FANS[k]
    return room_px(x, y) + (room_len(r) - 1,)


def room_fan_box(k):
    """The square of the room's picture that fan k's pictures are (x, y, side): its disc and no more."""
    cx, cy, radius = room_fan_disc(k)
    return (cx - radius, cy - radius, 2 * radius)


def room_fan_rendered(k, margin=48):
    """The part of the room's picture rendered for fan k's pictures (x, y, w, h): its square and `margin` pixels
    round it, as far as the picture goes, so that the light that spills from what is bright is the room's."""
    x, y, side = room_fan_box(k)
    x0, y0 = max(0, x - margin), max(0, y - margin)
    return (x0, y0, min(1920, x + side + margin) - x0, min(1080, y + side + margin) - y0)


def room_fan_angle(k, frame):
    """How fan k's blades stand in its picture `frame`."""
    count, _, _, way = ROOM_FAN_TURNS[k]
    return ROOM_FANS[k][3] + way * frame * (360.0 / ROOM_FAN_BLADES) / count


def room_fan_cuts():
    """Where each fan's pictures are on the sheet `room_fans`, fan by fan and in turn ([x, y, w, h]), and the
    sheet's size: they are laid in rows, each fan starting a row."""
    cuts, x, y = [], 0, 0
    for k in range(len(ROOM_FANS)):
        side = room_fan_box(k)[2]
        if x:
            x, y = 0, y + tall
        tall, mine = side, []
        for _ in range(ROOM_FAN_TURNS[k][0]):
            if x + side > ROOM_FAN_SHEET:
                x, y = 0, y + side
            mine.append([x, y, side, side])
            x += side
        cuts.append(mine)
    return cuts, (ROOM_FAN_SHEET, y + tall)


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
