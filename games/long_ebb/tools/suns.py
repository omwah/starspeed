"""The suns of the Shoal's systems, worked out point by point: a library.

The suns' models (bodies3d.py), the system pages' pictures and the title's sky (system_bodies.py)
take their looks from here (drawn: a sun's colour and cover on a grid of SIZE x OVER points a side,
which system_bodies.py sets to the size it wants). A sun is darker to its limb, grained and
spotted, and has a corona, solid, in steps of the sun's own ramp that darken outward, ending in
rays with a hard edge. Nothing is rendered: a sun is worked out with bodies.py's noise (a hash of
whole numbers, a seed for each place), so a run gives the same numbers again. The colours are a
choice, listed in tools/bodies_pair.md. Needs numpy, scipy and Pillow.
"""
import sys

sys.dont_write_bytecode = True

import numpy as np

import bodies as B
import quantise as Q

P = B.P
PLACES = B.PLACES
REST = 28            # the radius of the grid a sun is drawn on, before system_bodies.py sets its own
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
