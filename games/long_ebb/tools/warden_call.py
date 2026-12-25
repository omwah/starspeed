"""What the Warden does in a talk or a call: the frames of its sprite, and the turns its two tags are.

warden_body/call_warden.py renders FRAMES, warden_body/call_warden_sheet.py packs them COLUMNS to a row, and
speaker_sprites.py writes the tags: `idle` is `idle()`, breathing, blinking, glancing about; `talk` is `talk()`, whose
mouth goes through the shapes of LINES (mouth_track.py finds them letter by letter), a gesture to a line. The words said
in the game are not known to the sprite: LINES are only there for a rhythm like speech. Standard library only."""
import os
import sys

sys.path.insert(1, os.path.join(os.path.dirname(os.path.abspath(__file__)), "warden_body", "lib"))
import mouth_track  # noqa: E402

COLUMNS = 6     # how many frames lie side by side in sprites/warden.png
HOLD = 5        # ticks a shape of the mouth stays at the least

# A frame is what differs from the figure standing at its desk, both hands on it, half breathed in (call_warden.py's
# REST). An arm is a place of figure.ARMS and how far it has gone there from the desk.
_HAND = dict(yaw=-.10, roll=.045, breath=.7, right=("three", 1.0), keys=2)
_SIDE = dict(yaw=.11, bow=.02, roll=-.03, breath=.4, look=(.35, -.1), keys=4)
_OPEN = dict(bow=-.13, breath=.9, lamp=1.4, lids=.08, keys=7, left=("offer", .62), right=("offer", .72))
STILL = {
    "rest": dict(breath=0.0, lamp=1.0),
    "half": dict(),
    "full": dict(breath=1.0, lamp=1.5, keys=1),
    "lids": dict(lids=.62),
    "blink": dict(lids=1.0),
    "left": dict(look=(-.8, -.1), yaw=-.04),
    "right": dict(look=(.8, 0.0), yaw=.04, keys=1),
    "turn": dict(yaw=-.26, turn=-.03, look=(-.6, 0.0), keys=4),
    "window": dict(yaw=-.50, turn=-.07, look=(-.4, .1), lids=.24, brow=.2, lamp=.8, keys=4),
    "grave": dict(bow=.12, lids=.46, brow=.35, lamp=.6, breath=.1, keys=3),
    "heart_up": dict(left=("heart", .5), breath=.8, lamp=1.5, lids=.24, keys=7),
    "heart": dict(left=("heart", 1.0), breath=1.0, lamp=1.9, lids=.40, brow=.25, roll=.08, yaw=.04, keys=7),
    "hand_up": dict(yaw=-.05, roll=.02, right=("three", .45), keys=2),
    "open_up": dict(bow=-.09, lids=.12, breath=.8, left=("offer", .3), right=("offer", .4), keys=7),
}
WAYS = {"front": dict(keys=1), "hand": _HAND, "side": _SIDE, "open": _OPEN}
# The mouth in each way: how far the jaw is open, how far the mouth is narrowed. (Shut, the front is `half`.)
MOUTHS = {
    "front": [(.2, 0), (.45, 0), (.7, 0), (1, 0), (.16, .55), (.58, 1)],
    "hand": [(0, 0), (.2, 0), (.45, 0), (.75, 0), (1, 0), (.5, .9)],
    "side": [(0, 0), (.22, 0), (.5, 0), (.85, 0), (.5, .9)],
    "open": [(0, 0), (.25, 0), (.6, 0), (1, 0), (.5, .9)],
}
FRAMES = list(STILL.items()) + [("%s_%d" % (way, k), dict(WAYS[way], jaw=jaw, purse=purse))
                                for way, shapes in MOUTHS.items() for k, (jaw, purse) in enumerate(shapes)]
NUMBER = {name: k for k, (name, _) in enumerate(FRAMES)}

IDLE = [("rest", 60), ("half", 26), ("full", 74), ("half", 26), ("rest", 50), ("half", 20), ("blink", 9), ("half", 14), ("full", 70),
        ("left", 78), ("half", 30), ("rest", 54), ("half", 18), ("blink", 9), ("right", 84), ("blink", 8), ("half", 24), ("full", 66), ("half", 24), ("rest", 40),
        ("turn", 14), ("window", 210), ("turn", 12), ("blink", 9), ("half", 40), ("rest", 56), ("lids", 7), ("grave", 170), ("lids", 7),
        ("half", 26), ("full", 60), ("heart_up", 10), ("heart", 190), ("heart_up", 10), ("full", 50), ("half", 18), ("blink", 9), ("half", 24)]
LINES = [("front", "Good, you made it up from the airlock."), ("hand", "Three things, each from one people."),
         ("side", "The days are few and the way is long."), ("open", "Go well, and come home.")]
# What is shown for a moment on the way into a line and out of it.
BETWEEN = {"front": ("blink", 9), "hand": ("hand_up", 10), "side": ("half", 12), "open": ("open_up", 10)}


def idle():
    """[(frame, ticks)] of the tag played while it is silent."""
    return [(NUMBER[name], ticks) for name, ticks in IDLE]


def _shape(way, jaw, purse):
    """The frame of `way` whose mouth is the nearest."""
    have = [(NUMBER["%s_%d" % (way, k)], m) for k, m in enumerate(MOUTHS[way])]
    if way == "front":
        have.append((NUMBER["half"], (0, 0)))
    return min(have, key=lambda f: (f[1][0] - jaw) ** 2 + .18 * (f[1][1] - purse) ** 2)[0]


def talk():
    """[(frame, ticks)] of the tag played while it speaks."""
    out = []
    for way, line in LINES:
        shapes, _ = mouth_track.track(line)
        said = [_shape(way, *mouth_track.SHAPES[s]) for s in shapes]
        run = []
        for at in range(0, len(said), HOLD):
            here = said[at:at + HOLD]
            frame = max(here, key=here.count)
            if run and run[-1][0] == frame:
                run[-1] = (frame, run[-1][1] + len(here))
            else:
                run.append((frame, len(here)))
        step = (NUMBER[BETWEEN[way][0]], BETWEEN[way][1])
        out += ([] if way == "front" else [step]) + run + [step]
    return out


if __name__ == "__main__":
    print(len(FRAMES), "frames; idle", len(idle()), "of", sum(t for _, t in idle()), "ticks; talk", len(talk()), "of", sum(t for _, t in talk()))
