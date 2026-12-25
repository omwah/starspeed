"""The pilots' frames on the bridge: <what>_<way>_<step>, in the order of the sheet."""
TURN = {"s": 0.0, "e": 90.0, "n": 180.0}
STEPS = 8
# what: (frames, ticks of each)
KINDS = {"stand": (150, 90), "walk": (8,) * STEPS,
         # the movements while words are chosen: quick strokes in short frames, holds in long ones
         "talk": (10, 10, 10, 10, 14, 7, 7, 18, 12, 12, 14, 16), "open": (12, 12, 12, 7, 7, 8, 20, 14, 16, 18),
         "weigh": (14, 14, 16, 8, 8, 20, 8, 8, 16, 18, 20), "nod": (10, 8, 8, 12, 10, 12, 16, 20)}
REST = 350       # ticks a pilot stands still after a movement of its hands or head, before it begins again
TURNS = ("se", "en")    # the quarter turns drawn, from one way to the next (back: the same frames, last to first)
TURNING = (6,) * 3       # a turn's frames in ticks; the views it begins and ends at are not among them
FRAMES = ["%s_%s_%d" % (what, way, k) for way in "sne" for what in KINDS for k in range(len(KINDS[what]))]
FRAMES += ["turn_%s_%d" % (turn, k) for turn in TURNS for k in range(len(TURNING))]
# A walk's step in ticks where it is not the above, so that the feet do not slide at a speed of 290 (each has its stride).
WALK = {"A": 7, "B": 6, "C": 7}


def heading(way, step):
    """The way a frame's pilot faces, in degrees from the front."""
    if way in TURN:
        return TURN[way]
    a, b = (TURN[w] for w in way)
    return a + (b - a) * (step + 1) / (len(TURNING) + 1)
