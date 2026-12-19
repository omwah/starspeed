"""Where things stand in the two rooms, in the rooms' units (640 by 360, a pixel of a backdrop to a unit), shared by
the script that draws the backdrops (tools/backdrops.py) and the one that writes the rooms' maps (tools/tiled_rooms.py),
so that a hotspot lies over what is drawn for it and the floor under the feet. Standard library only.
"""
import sys

sys.dont_write_bytecode = True

SPACE = (640, 360)

# ---- Maren's chandlery, on the quay -------------------------------------------------------------------------------
SHOP = {
    "floor_top": 236,                     # where the back wall meets the floorboards
    "front_door": (24, 70, 76, 166),      # x, y, w, h: the door to the quay
    "window": (124, 56, 134, 112),        # the window on the harbour
    "clock_at": (292, 194),               # the tide clock's origin: the foot of its case
    "doorway": (330, 82, 72, 154),        # the curtained way to the workshop
    "counter": (418, 196, 222, 66),       # its top at y, its front down to y + h
    "shelves": (424, 36, 200, 130),       # behind the counter
    "bottle": (556, 112, 50, 22),         # the ship in a bottle, on the middle shelf
    "maren_at": (520, 236),               # her feet, behind the counter
    "barrels": (184, 248, 86, 76),        # the stack on the floor: its box, its foot at y + h
    "walkable": [(14, 252), (414, 252), (418, 270), (630, 270), (636, 354), (4, 354)],
    "hole": [(180, 298), (274, 298), (274, 324), (180, 324)],
    "scale": ((252, 84), (354, 108)),
}

# ---- the workshop behind it ---------------------------------------------------------------------------------------
WORKSHOP = {
    "floor_top": 244,
    "doorway": (28, 88, 72, 156),         # back to the shop
    "pegboard": (136, 64, 120, 104),      # tools on pegs; the key hangs on it
    "key_at": (200, 134),                 # the winding key's origin: the peg it hangs from
    "lantern_at": (382, 232),             # the signal lantern's origin: the foot of its stand
    "stove": (498, 104, 104, 140),        # the stove, its pipe up the wall
    "fire_at": (550, 214),                # the fire in its open door
    "bench": (214, 282, 232, 64),         # the workbench in the foreground: its top at y, its feet at y + h
    "walkable": [(14, 258), (626, 258), (636, 354), (4, 354)],
    "hole": [(222, 326), (438, 326), (438, 346), (222, 346)],
    "scale": ((258, 86), (354, 108)),
}
