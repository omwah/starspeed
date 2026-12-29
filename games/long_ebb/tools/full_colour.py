"""What the pictures in full colour have in common: the soft shadow under a figure, the things of a room cut out of its
render with soft edges, and the picture written.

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


def between(v, a, b):
    """0 below `a`, 1 above `b`, and smooth between them."""
    t = np.clip((v - a) / (b - a), 0, 1)
    return t * t * (3 - 2 * t)


def cut_out(rgb, a, behind=None):
    """A thing cut out of a room's picture: its colours (0 to 1) where it covers `a` of each pixel. What the pixels of its
    edge show of the room is taken out of them, where the room without it is known (`behind`); or else they take the colour
    of the nearest pixel that is all its own."""
    from scipy.ndimage import distance_transform_edt
    if behind is not None:
        own = (rgb - behind * (1 - a[..., None])) / np.maximum(a, .25)[..., None]
        rgb = np.where((a > .25)[..., None], np.clip(own, 0, 1), rgb)
        solid = a > .25
    else:
        solid = a > .97
    if solid.any():
        near = distance_transform_edt(~solid, return_distances=False, return_indices=True)
        rgb = rgb[tuple(near)]
    return over(rgb, a)


def trimmed(rgba):
    """The part of the picture that is not clear, and its left and top (a clear pixel where all of it is)."""
    ys, xs = np.nonzero(rgba[..., 3])
    if not len(ys):
        return np.zeros((1, 1, 4), dtype=np.uint8), 0, 0
    y0, y1, x0, x1 = ys.min(), ys.max() + 1, xs.min(), xs.max() + 1
    return rgba[y0:y1, x0:x1], int(x0), int(y0)


def write_room(path, rgb):
    """A room's picture, its colours 0 to 1."""
    os.makedirs(os.path.dirname(os.path.abspath(path)), exist_ok=True)
    Image.fromarray(np.rint(np.clip(rgb, 0, 1) * 255).astype(np.uint8), "RGB").save(path, optimize=True)


def read_room(path):
    return np.asarray(Image.open(path).convert("RGB"), np.float32) / 255


def write(path, rgba):
    os.makedirs(os.path.dirname(os.path.abspath(path)), exist_ok=True)
    Image.fromarray(rgba, "RGBA").save(path, optimize=True)
