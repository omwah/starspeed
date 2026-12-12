"""Draws each place's world and sun large, for the system page's pictures.

    system_bodies.py <game dir> <out dir> [place ...] [--suns]

Writes <out dir>/body_<place>.png and <out dir>/sun_<place>.png for the six places whose page shows
the world as the cockpit shows it (all but Harbour, whose world systems.py builds itself): the same
sums as bodies.py and suns.py, so the same world and the same sun, worked out at a larger size and
kept as colour with a cover (nothing put on the palette, no pattern of drawn and clear points).
systems.py stands them in its scenes as flat pictures facing the eye; pictures.py puts the whole
scene on the palette. With --suns only the suns are written, and with no place named all seven,
Harbour's among them: what the title's sky is made of (views.py). The files are not shipped. Needs
numpy, scipy and Pillow.
"""
import os
import sys

sys.dont_write_bytecode = True

import numpy as np
from PIL import Image

import bodies as B
import suns as S

PLACES = ("margin", "lectern", "anvil", "slag", "shepherd", "lowwater")
BODY_SIZE = 1200     # the side of a world's picture; its circle touches the four sides
SUN_SIZE = 384


def save(path, rgb, cover):
    out = np.concatenate([np.clip(rgb, 0, 1), np.clip(cover, 0, 1)[..., None]], axis=-1)
    Image.fromarray((out * 255 + 0.5).astype(np.uint8), "RGBA").save(path)


def body(name, size=BODY_SIZE):
    """A world as colour and cover, `size` square."""
    B.set_grid(size)
    cv = B.Canvas()
    B.MAKERS[name](cv, B.SEEDS[name])
    c = cv.c.reshape(size, B.OVER, size, B.OVER, 3).mean(axis=(1, 3))
    a = cv.a.reshape(size, B.OVER, size, B.OVER).mean(axis=(1, 3))
    B.set_grid(B.SIZE)
    return c / np.maximum(a, 1e-4)[..., None], a


def sun(name, size=SUN_SIZE):
    """A sun as colour and cover, `size` square."""
    kept = {k: getattr(S, k) for k in ("N", "PX", "X", "Y", "D", "ANGLE")}
    S.N = size * S.OVER
    S.PX = 2.0 / S.N
    axis = (np.arange(S.N, dtype=np.float32) + 0.5) / S.N * 2 - 1
    S.X, S.Y = np.meshgrid(axis, -axis)
    S.D = np.sqrt(S.X * S.X + S.Y * S.Y)
    S.ANGLE = np.arctan2(S.Y, S.X)
    rgb, on = S.drawn(name)
    for k, v in kept.items():
        setattr(S, k, v)
    c = (rgb * on[..., None]).reshape(size, S.OVER, size, S.OVER, 3).mean(axis=(1, 3))
    a = on.reshape(size, S.OVER, size, S.OVER).mean(axis=(1, 3))
    return c / np.maximum(a, 1e-4)[..., None], a


def main():
    game, out = sys.argv[1], sys.argv[2]
    os.makedirs(out, exist_ok=True)
    suns_only = "--suns" in sys.argv
    named = [a for a in sys.argv[3:] if a != "--suns"]
    for name in named or (B.PLACES if suns_only else PLACES):
        if not suns_only:
            save(os.path.join(out, "body_%s.png" % name), *body(name))
        save(os.path.join(out, "sun_%s.png" % name), *sun(name))
        print(name)


if __name__ == "__main__":
    main()
