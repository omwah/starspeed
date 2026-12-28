"""The one setting of the pictures: the angle the rooms are seen from, in degrees above level.

ANGLE in the environment gives another (`ANGLE=25 blender ...`); render every piece, and run tools/sheets.py and
tools/tiled_rooms.py, with the same one. A unit of floor going away from the eye is drawn sin(ANGLE) as tall as a unit
going across is wide; upright things keep their full height. Standard library only.
"""
import math
import os

ANGLE = float(os.environ.get("ANGLE") or 12)
DEPTH = math.sin(math.radians(ANGLE))
# The wall's height in rows of 48 pixels, of the picture's 15: the lower the eye, the less floor and the more wall.
WALL = next(rows for above, rows in ((42, 6), (29, 7), (21, 8), (14, 9), (0, 10)) if ANGLE > above)
UNIT = 64          # pixels to a unit; a person is three units
TILE = (64, 48)    # a tile of the sheets and of the maps
ROOM = (20, 15)    # a room in tiles: 1280 by 720 pixels
