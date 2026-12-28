"""What the figures' sheets in full colour have in common: the soft shadow under a figure, and the picture written.

A figure's picture is laid over its shadow (floor_shadow.py) once, here, and the sheet holds the two as one picture with
its own transparency: the game lays it on whatever floor is behind it."""
import os

import numpy as np
from PIL import Image

LEAST = 10 / 255         # what the open light leaves of a shadow far from the figure: taken off, so that it ends


def shadow(path, size, feet, reach):
    """The shadow's darkness (0 to 1), `size` wide and high, brought to nothing on an ellipse of `reach` about the feet."""
    a = np.asarray(Image.open(path).convert("RGBA"), np.float32)[..., 3] / 255
    a = a[:size[1], :size[0]]
    a = np.pad(a, ((0, size[1] - a.shape[0]), (0, size[0] - a.shape[1])))
    y, x = np.mgrid[0:size[1], 0:size[0]]
    out = np.hypot((x - feet[0]) / reach[0], (y - feet[1]) / reach[1])
    end = np.clip((1 - out) / .45, 0, 1)
    return np.clip((a - LEAST) / (1 - LEAST), 0, 1) * end * end * (3 - 2 * end)


def over(rgb, a, under=None):
    """A figure (its colours and how much of each pixel it covers, 0 to 1) laid over its shadow: RGBA of bytes."""
    under = np.zeros_like(a) if under is None else under
    whole = a + under * (1 - a)
    rgb = np.clip(rgb, 0, 1) * (a / np.maximum(whole, 1e-6))[..., None]
    out = np.rint(np.concatenate([rgb, whole[..., None]], -1) * 255).astype(np.uint8)
    out[out[..., 3] < 3] = 0
    return out


def write(path, rgba):
    os.makedirs(os.path.dirname(os.path.abspath(path)), exist_ok=True)
    Image.fromarray(rgba, "RGBA").save(path, optimize=True)
