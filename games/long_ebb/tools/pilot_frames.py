"""The pilots' frames on the bridge: <what>_<way>_<step>, in the order of the sheet."""
TURN = {"s": 0.0, "e": 90.0, "n": 180.0}
STEPS = 8
# what: (frames, ticks of each)
KINDS = {"stand": (150, 90), "walk": (8,) * STEPS, "talk": (10,) * 4 + (15,) * 4 + (10,) * 4}
REST = 350       # ticks a pilot stands still after a talk's movement, before it begins again
FRAMES = ["%s_%s_%d" % (what, way, k) for way in "sne" for what in KINDS for k in range(len(KINDS[what]))]
# A walk's step in ticks where it is not the above, so that the feet do not slide at a speed of 290 (each has its stride).
WALK = {"A": 7, "B": 6, "C": 7}
