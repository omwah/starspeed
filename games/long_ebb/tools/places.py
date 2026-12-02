"""Where the panels' wells are, in units of a 960 x 540 screen (x, y, width, height from the top
left). The Blender rooms sink their wells here, the picture tools blacken them, and sheets.py writes
them out beside the sheets' cuts, so a layout record can put its instruments where the art expects
them. Screens laid out in 1920 x 1080 double every number."""

COCKPIT = {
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
ROOM = {
    "zones": tuple((30 + 170 * i, 60, 170, 360) for i in range(5)),
    "zone_names": ("DRIVE", "LANCE", "SCREENS", "POWER", "EYES"),
    "bay_sockets": _BAYS,
    # a socket is 40 x 40; two across, 48 apart
    "sockets": tuple(tuple((30 + 170 * i + 41 + 48 * (k % 2), 96 + 48 * (k // 2)) for k in range(n))
                     for i, n in enumerate(_BAYS)),
    "lights": tuple((112 + 100 * i, 40) for i in range(8)),
    "light_size": (16, 16),
    "spares": (890, 60, 40, 356),
    "spare_cells": tuple((890, 60 + 36 * i) for i in range(10)),
    "text_bed": (30, 438, 850, 96),
    "zone_name": (30, 440, 850),
    "listing": (330, 470, 20),
}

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

ENDING = {"sail_cut": (0, 0, 600, 540), "page": (160, 110, 640), "narration": (160, 400, 640)}


def as_dict():
    return {"space": [960, 540], "cockpit": COCKPIT, "hornet_panel": HORNET, "trade": TRADE, "engine_room": ROOM,
            "window_pages": FRAME, "talk": TALK, "ending": ENDING}
