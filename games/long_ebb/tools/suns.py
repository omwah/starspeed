"""Draws the sun of each system of the Shoal: a small disc for the cockpit's window, beside the world.

    suns.py <game dir> [name ...] [--sheet <picture.png>]

Writes <game dir>/pictures/suns/<place>.png for the seven places (or the named ones) and
<game dir>/pictures/suns/suns.cuts.json, which says what they are. A picture is 114 x 114, on the
shared palette, clear (entry 0) wherever there is no sun, with nothing outside the circle that
touches its four sides: the cockpit's disc draws only that circle, as it does a world's
(bodies.py). With --sheet it also writes a contact sheet of the pictures as the disc samples them,
whole and part faded, from the resting size down to a speck; that sheet is not shipped.

The size is twice the width the disc rests at (a radius of 28, a third of a world's 83), so that at
rest the disc takes every second pixel. A sun is darker to its limb, grained and spotted, and has a
corona. The corona is not a pattern of drawn and clear pixels, as a world's soft edges are: it is
solid, in steps of the sun's own ramp that darken outward, and it ends in rays with a hard edge.
The cockpit opens and closes a disc by an ordered pattern of its own, and a pattern under a pattern
comes and goes in blocks; a solid shape opens evenly. For the same reason nothing here is dithered.

Nothing is rendered: a sun is worked out point by point at three times the size and reduced, with
bodies.py's noise (a hash of whole numbers, a seed for each place), so a run gives the same files
again. The colours are a choice, listed in tools/bodies_pair.md. Needs numpy, scipy and Pillow.
"""
import json
import os
import sys

sys.dont_write_bytecode = True

import numpy as np
from scipy import ndimage

import bodies as B
import quantise as Q

P = B.P
PLACES = B.PLACES
REST = 28            # the radius the sun's disc rests at, in the cockpit's units
SIZE = 2 * (2 * REST + 1)
OVER = 3
EDGE = 0.97          # nothing is drawn farther than this from the middle (1 is the picture's side)
# Each place's sun. `ramp`, `dark` and `bright`: the ramp it is drawn in and the places on it of its
# limb and of its middle. `disc`: the radius of the sun itself, as a share of the picture's circle.
# `rays`: how many, how far the longest reach (the same share), how far the corona reaches between
# them, and how pointed they are. `ragged`: how much the rays differ from each other. `spots`: (x,
# y, size) on the face. `ring`: a halo standing off the sun, from and to (shares), or None.
SUNS = {
    "harbour": {"ramp": "glow", "dark": 0.42, "bright": 1.0, "disc": 0.44, "rays": (12, 0.96, 0.66, 2.2), "ragged": 0.55,
                "spots": ((-0.28, 0.2, 0.12), (0.36, -0.3, 0.09)), "ring": None, "busy": 1.0},
    "margin": {"ramp": "vellid", "dark": 0.58, "bright": 1.0, "disc": 0.3, "rays": (4, 0.96, 0.5, 5.0), "ragged": 0.0,
               "spots": (), "ring": None, "busy": 0.7},
    "lectern": {"ramp": "dust", "dark": 0.5, "bright": 1.0, "disc": 0.42, "rays": (6, 0.9, 0.7, 1.0), "ragged": 0.1,
                "spots": ((0.2, 0.3, 0.1),), "ring": None, "busy": 0.8},
    "anvil": {"ramp": "orrow", "dark": 0.42, "bright": 1.0, "disc": 0.5, "rays": (9, 0.94, 0.68, 1.6), "ragged": 0.9,
              "spots": ((-0.3, -0.2, 0.13), (0.25, 0.35, 0.1), (0.4, -0.3, 0.08)), "ring": None, "busy": 1.2},
    "slag": {"ramp": "glow", "dark": 0.1, "bright": 0.5, "disc": 0.6, "rays": (17, 0.84, 0.74, 1.4), "ragged": 1.0,
             "spots": ((-0.3, -0.25, 0.18), (0.3, 0.32, 0.15), (-0.12, 0.45, 0.1), (0.45, -0.2, 0.12), (0.02, -0.02, 0.09)),
             "ring": None, "busy": 1.3},
    "shepherd": {"ramp": "sesh", "dark": 0.45, "bright": 1.0, "disc": 0.38, "rays": (2, 0.96, 0.62, 7.0), "ragged": 0.0,
                 "spots": ((0.3, 0.1, 0.1),), "ring": None, "busy": 0.9},
    "lowwater": {"ramp": "ice", "dark": 0.5, "bright": 1.0, "disc": 0.32, "rays": (16, 0.6, 0.5, 1.2), "ragged": 0.3,
                 "spots": (), "ring": (0.76, 0.86), "busy": 0.8},
}
# The seed of each sun's noise.
SEEDS = {name: 503 + 29 * at for at, name in enumerate(PLACES)}

N = SIZE * OVER
PX = 2.0 / N
_axis = (np.arange(N, dtype=np.float32) + 0.5) / N * 2 - 1
X, Y = np.meshgrid(_axis, -_axis)
D = np.sqrt(X * X + Y * Y)
ANGLE = np.arctan2(Y, X)


def drawn(name):
    """A sun as colour (N x N x 3, 0 to 1) and where it is drawn (N x N, true or false)."""
    look, seed = SUNS[name], SEEDS[name]
    ramp, dark, bright, r = look["ramp"], look["dark"], look["bright"], look["disc"]
    count, longest, between, pointed = look["rays"]
    # how far the corona reaches at each angle: rays, each of its own length
    wave = np.abs(np.cos(count * (ANGLE - 0.3) / 2)) ** pointed
    own = 1 - look["ragged"] * 0.6 * B.round_noise(ANGLE, seed + 9, count / 3.2, 2)
    reach = between + (longest - between) * wave * own
    reach = np.minimum(reach, EDGE)
    out = np.clip((D - r) / np.maximum(reach - r, 1e-6), 0, 1)
    # the corona: its ramp's dark at the rays' ends, the limb's colour at the sun
    glow = (1 - out) ** 1.5
    rgb = B.ramp(ramp, dark * (0.22 + 0.74 * glow))
    on = D < reach
    if look["ring"]:
        lo, hi = look["ring"]
        halo = (D > lo) & (D < hi)
        rgb = np.where(halo[..., None] & ~on[..., None], B.ramp(ramp, dark * 0.5), rgb)
        on |= halo
    # the face: darker to its limb, grained, spotted
    mu = np.sqrt(np.clip(1 - (D / r) ** 2, 0, 1))
    n = B.unit(np.stack([X, Y, np.sqrt(np.clip(r * r - D * D, 1e-6, None))], -1))
    f1, f2, _ = B.cells(n * 5.0 * look["busy"] + seed, seed + 1)
    grain = B.smooth(0.02, 0.24, f2 - f1)
    wash = B.fbm(n * 2.2 + seed, seed + 2, 3)
    face = (0.12 + 0.88 * mu ** 0.6) * (0.84 + 0.16 * grain) + 0.22 * (wash - 0.5)
    for sx, sy, size in look["spots"]:
        c = B.unit((sx, sy, np.sqrt(max(0.0, 1 - sx * sx - sy * sy))))
        away = np.sqrt(((n - c) ** 2).sum(-1)) * (1 + 0.4 * (B.fbm(n * 7.0, seed + 3, 2) - 0.5))
        face = face * (1 - 0.4 * B.smooth(size * 1.8, size * 1.2, away)) * (1 - 0.7 * B.smooth(size, size * 0.7, away))
    rgb = np.where((D < r)[..., None], B.ramp(ramp, dark + (bright - dark) * np.clip(face, 0, 1)), rgb)
    return rgb, on & (D < EDGE)


def indexed(name):
    """A sun as palette entries, SIZE x SIZE: entry 0 where there is none."""
    rgb, on = drawn(name)
    c = (rgb * on[..., None]).reshape(SIZE, OVER, SIZE, OVER, 3).sum(axis=(1, 3))
    a = on.reshape(SIZE, OVER, SIZE, OVER).mean(axis=(1, 3))
    idx = Q.quantise(np.clip(c / np.maximum(a * OVER * OVER, 1e-4)[..., None], 0, 1), Q.entries(P, (SUNS[name]["ramp"],)),
                     dither=0, p=P)
    # (nothing thinner than three pixels is kept: at rest the disc takes every second pixel)
    keep = ndimage.binary_opening(a > 0.5, structure=np.ones((3, 3), dtype=bool))
    idx[~keep] = 0
    return idx


def cuts():
    """pictures/suns/suns.cuts.json: what the pictures are."""
    rows = ["  \"%s\": {\"file\": \"%s.png\", \"ramp\": \"%s\", \"disc\": %.2f}" % (
        name, name, SUNS[name]["ramp"], SUNS[name]["disc"]) for name in PLACES]
    return ("{\n \"size\": [%d, %d],\n \"rest_radius\": %d,\n \"suns\": {\n" % (SIZE, SIZE, REST)) + ",\n".join(rows) + "\n }\n}\n"


def sheet(game, path):
    """A contact sheet: each sun as the disc shows it at rest, at rest three quarters, half and a
    quarter faded, and at the radii it passes through on the way in, twice the size, over a dark sky."""
    from PIL import Image
    shows = ((REST, 16), (REST, 12), (REST, 8), (REST, 4), (18, 16), (10, 16), (5, 16), (2, 16))
    cell = 2 * REST + 13
    sky = np.zeros((cell * len(shows), cell * len(PLACES), 3), dtype=np.uint8)
    sky[...] = (5, 6, 14)
    for at, name in enumerate(PLACES):
        picture = Q.read_indexed(os.path.join(game, "pictures", "suns", name + ".png"))
        for row, (radius, fade) in enumerate(shows):
            d = B.disc(picture, radius, fade)
            x, y = at * cell + (cell - d.shape[1]) // 2, row * cell + (cell - d.shape[0]) // 2
            part = sky[y:y + d.shape[0], x:x + d.shape[1]]
            part[d != 0] = Q.to_rgb(d)[d != 0]
    os.makedirs(os.path.dirname(os.path.abspath(path)), exist_ok=True)
    Image.fromarray(np.kron(sky, np.ones((2, 2, 1), dtype=np.uint8))).save(path)


def main():
    args = sys.argv[1:]
    out = None
    if "--sheet" in args:
        at = args.index("--sheet")
        out = args[at + 1]
        del args[at:at + 2]
    game = args[0]
    for name in args[1:] or PLACES:
        Q.write_indexed(os.path.join(game, "pictures", "suns", name + ".png"), indexed(name), P)
        print(name)
    with open(os.path.join(game, "pictures", "suns", "suns.cuts.json"), "w", encoding="utf-8", newline="\n") as f:
        f.write(cuts())
    if out:
        sheet(game, out)
        print(out)


if __name__ == "__main__":
    main()
