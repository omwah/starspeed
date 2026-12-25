"""The Warden's frames on the bridge: <what>_<way>_<step>, in the order of the sheet, and how it moves in each."""
import math

TURN = {"s": 0.0, "e": 90.0, "n": 180.0}
# what: the ticks of each frame (70 a second)
KINDS = {"stand": (50, 58, 62, 7, 60), "walk": (6,) * 12, "look": (14, 16, 66, 12, 12, 16, 70, 16),
         "talk": (12, 12, 12, 12, 22, 9, 9, 24, 12, 14, 14, 16), "open": (12, 12, 14, 14, 9, 30, 14, 14, 16, 16),
         "nod": (10, 9, 12, 12, 10, 14, 16, 20)}
REST = 350                       # ticks it stands still after a movement, before the movement begins again
SIZE = 1.30                      # units of the bridge to a metre, as the pilots
STRIDE = .92                     # metres in a whole walk of 12 frames (two steps)
# A quarter turn on the spot, <from>_<to>: the views between, by the body's angle. The way back shows them in reverse; the
# turns to the west are these mirrored. The game plays a turn once.
TURNS = {"s_e": (22.5, 45.0, 67.5), "e_n": (112.5, 135.0, 157.5)}
TURN_TICKS = 6
FRAMES = ["%s_%s_%d" % (what, way, k) for way in "sne" for what in KINDS for k in range(len(KINDS[what]))] + [
    "turn_%s_%d" % (t, k) for t in TURNS for k in range(len(TURNS[t]))]


def walk(u):
    """The walk at `u` of its round (0 to 1): the picture's right leg touches down at 0. The standing foot moves back as the
    floor does, so that it does not slide; the toe rises 14 degrees at the heel's touch, the heel 24 as the foot leaves."""
    from figure import ANKLE, ARMS, FORE, SHOULDER, UPPER
    from poses import ease, track
    HEEL, TIP, DOWN = .060, -.185, .62

    def planted(v):
        a = track(v, [(0, 14), (.10, 0), (.36, 0)]) if v < .36 else -24 * ((v - .36) / (DOWN - .36)) ** 1.6
        y, z = (v - DOWN / 2) * STRIDE + .012, ANKLE
        p, r = (HEEL if a > 0 else TIP), math.radians(a)
        # the ankle turns about the heel or the toe's tip, which stays on the floor
        return y + p + (-p) * math.cos(r) + z * math.sin(r), abs(p * math.sin(r)) + z * math.cos(r), a

    def foot(v, side):
        if v < DOWN:
            y, z, a = planted(v)
        else:
            w = (v - DOWN) / (1 - DOWN)
            (y0, z0, _), (y1, z1, _) = planted(DOWN), planted(0.0)
            y, z = y0 + (y1 - y0) * (.45 * w + .55 * ease(w)), z0 + (z1 - z0) * ease(w) + .030 * math.sin(math.pi * w)
            a = track(w, [(0, -24), (.55, 4), (1.0, 14)])
        return (side * .088, y, z), side * 9, a

    def arm(v, wide):
        a = math.radians(-wide * math.cos(2 * math.pi * v - .30) + 2)
        e = a + math.radians(15 + .5 * wide * -math.cos(2 * math.pi * v - .55))
        x, y, z = SHOULDER
        w = (x + .080, y - UPPER * .985 * math.sin(a) - FORE * .985 * math.sin(e), z - UPPER * .985 * math.cos(a) - FORE * .985 * math.cos(e))
        return dict(ARMS["hang"], w=w, f=(-.03, -math.sin(e + .10), -math.cos(e + .10)), n=(-1, .30, 0), e=(.30, 1.0, 0), c=(.22, .30, .38, .46), s=.15)
    t = 2 * math.pi * u
    return dict(stance={1: foot(u % 1, 1), -1: foot((u + .5) % 1, -1)}, left=arm(u % 1, 11), right=arm((u + .5) % 1, 15),
                hips=(.013 * math.sin(t), 0, -.019 - .012 * math.cos(2 * t)), tilt=.012 * math.sin(t), turn=.050 * math.cos(t - .15), lean=.035,
                yaw=-.040 * math.cos(t - .15), bow=-.16 + .012 * math.cos(2 * t), roll=-.010 * math.sin(t), breath=.5 + .3 * math.sin(t))


def turning(k):
    """A frame of a quarter turn to its left: the head goes first, then one foot, then the other after it."""
    from figure import ANKLE, ARMS, blend_arm
    from poses import STAND
    feet = [{1: ((.120, -.030, ANKLE + .022), 26, -6), -1: ((-.100, .020, ANKLE), -22, 0)},
            {1: ((.105, -.012, ANKLE), 12, 0), -1: ((-.070, .010, ANKLE + .040), -18, -14)},
            {1: ((.112, -.010, ANKLE), 16, 0), -1: ((-.095, -.030, ANKLE + .010), -6, 8)}][k]
    return dict(STAND, stance=feet, hips=((-.022, .016, .006)[k], 0, (-.006, -.010, -.006)[k]), tilt=(.012, -.010, -.006)[k],
                turn=(.10, .07, .03)[k], yaw=(.24, .20, .08)[k], bow=-.17, lean=.015, breath=.4, lids=(.5, .18, .18)[k],
                left=blend_arm(ARMS["hang"], ARMS["low"], (.03, .07, .04)[k]), right=blend_arm(ARMS["hang"], ARMS["low"], (.05, .10, .06)[k]))


def movement(what, k):
    """The pose of a frame. In each movement one hand leads and the other has its own small business at its own time, or
    none; every way from place to place is of the least jerk (poses.ease)."""
    from figure import ARMS, blend_arm
    from poses import STAND, track
    ticks = KINDS[what]
    if what == "walk":
        return walk(k / len(ticks))
    still = dict(STAND, bow=-.17, breath=0.0)
    if what == "stand":
        return dict(still, breath=(0, .55, 1, 1, .5)[k], hips=(.010 + .002 * k / 4, 0, 0), lids=1.0 if k == 3 else .18)
    t = sum(ticks[:k]) + ticks[k] / 2

    def hand(to, *keys):
        a = track(t, list(keys))
        late = track(t - 5, list(keys))                               # the fingers come after the wrist
        return blend_arm(ARMS["hang"], ARMS[to], a, late)

    def way(*keys):
        return track(t, list(keys))
    if what == "look":                                                # it looks to one side, then to the other
        return dict(still, yaw=.03 + way((0, 0), (40, -.42), (92, -.42), (140, .30), (196, .30), (222, 0)), turn=.03 + way((14, 0), (52, -.07), (100, -.07), (150, .05), (222, 0)),
                    hips=(.010 + way((90, 0), (150, -.020), (222, 0)), 0, 0), tilt=-.012 + way((90, 0), (150, .022), (222, 0)),
                    lids=1.0 if k in (0, 4) else .18, breath=way((0, 0), (110, .8), (222, 0)))
    if what == "talk":                                                # the bare hand offers a word, low; the sleeved hand hardly stirs
        jaw = (.1, .5, .2, .6, .35, .7, .15, .5, .3, .6, .2, 0)[k]
        return dict(still, right=hand("offer", (4, 0), (46, .74), (64, .74), (80, .60), (104, .62), (168, 0)),
                    left=hand("low", (70, 0), (112, .16), (166, 0)), jaw=jaw, purse=.2 * (k % 3 == 1), lean=way((10, 0), (76, .035), (100, .03), (166, 0)),
                    yaw=.03 + way((0, 0), (50, -.10), (110, -.05), (168, 0)), bow=-.17 + way((56, 0), (80, .09), (112, .01), (168, 0)),
                    turn=.03 + way((0, 0), (60, -.05), (168, 0)), breath=way((0, 0), (60, .7), (168, 0)))
    if what == "open":                                                # the sleeved hand turns outward, low, and waits
        return dict(still, left=hand("offer", (6, 0), (52, .56), (62, .62), (100, .58), (151, 0)), right=hand("low", (24, 0), (90, .10), (150, 0)),
                    roll=way((20, 0), (62, -.05), (104, -.04), (151, 0)), turn=.03 + way((0, 0), (60, .05), (151, 0)), bow=-.17 + way((30, 0), (62, .04), (151, 0)),
                    lids=1.0 if k == 6 else .18, breath=way((0, 0), (70, .8), (151, 0)))
    if what == "nod":                                                 # a nod and a smaller one after it
        return dict(still, bow=-.17 + way((0, 0), (24, .20), (46, .03), (64, .11), (103, 0)), lean=way((0, 0), (28, .018), (103, 0)),
                    right=hand("low", (10, 0), (40, .13), (100, 0)), lids=1.0 if k == 2 else .18)
    raise KeyError(what)
