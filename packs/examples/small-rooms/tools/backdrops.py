"""Makes the pictures behind the menus from a render of the whole quay (tools/render/overview.py). Needs numpy and Pillow.

    python3 tools/backdrops.py <renders>            (the folder render.py was given)

    pictures/title_full.png     1280 x 720, in full colour: behind the first menu. The water at the left, where the menu's
                                words are, is a little darker than the render
    pictures/pause_full.png     the same place, dark and out of focus: behind Pause, Settings and the save and load window,
                                whose words stand in the middle
    pictures/title.png          640 x 360, on the pack's palette (tools/palette.py): what a display of 256 colours shows
                                instead, and the picture the menus' colours come from
    tools/palette.json          its colours, the entries 1 to 215 of the palette

VIEW is the render they are made of. The same render gives the same files.
"""
import json
import os
import sys

sys.dont_write_bytecode = True

import numpy as np
from PIL import Image, ImageFilter

import palette as P
import pngio

VIEW = "overview_30"             # or overview_40, overview_52: the eye higher
W, H = 640, 360                  # the menus' page
ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))


def smooth(v, a, b):
    t = np.clip((v - a) / (b - a), 0, 1)
    return t * t * (3 - 2 * t)


def title(a):
    """The view, darker toward its left side and its corners."""
    y, x = np.mgrid[0:a.shape[0], 0:a.shape[1]]
    x, y = x / a.shape[1], y / a.shape[0]
    left = 1 - .38 * (1 - smooth(x, .10, .46)) * (1 - smooth(y, .62, .95))
    rim = 1 - .25 * smooth(np.hypot((x - .5) * 1.25, y - .5), .5, .85)
    return a * (left * rim)[..., None]


def pause(a):
    """The view dark and out of focus, and darkest in the middle."""
    soft = Image.fromarray((np.clip(a, 0, 1) * 255).astype("u1")).filter(ImageFilter.GaussianBlur(5))
    y, x = np.mgrid[0:a.shape[0], 0:a.shape[1]]
    out = np.hypot((x / a.shape[1] - .5) / .42, (y / a.shape[0] - .45) / .48)
    return np.asarray(soft).astype("f4") / 255 * (.27 + .28 * smooth(out, .45, 1.3))[..., None]


def on_palette(picture):
    """The picture in 215 colours of its own, kept in tools/palette.json as the entries 1 to 215: its rows of entries."""
    few = picture.quantize(215, Image.Quantize.MEDIANCUT, dither=Image.Dither.NONE)
    few = picture.quantize(palette=few, dither=Image.Dither.FLOYDSTEINBERG)
    colours = (few.getpalette() + [0] * 645)[:645]
    with open(P.MADE, "w", encoding="utf-8") as f:
        f.write(json.dumps(["%02x%02x%02x" % tuple(colours[i:i + 3]) for i in range(0, 645, 3)], indent=0) + "\n")
    return (np.asarray(few).astype(int) + 1).tolist()


def main():
    if len(sys.argv) != 2:
        sys.exit(__doc__)
    view = Image.open(os.path.join(sys.argv[1], VIEW + ".png")).convert("RGB")
    a = np.asarray(view).astype("f4") / 255
    first = title(a)
    for name, made in (("title_full", first), ("pause_full", pause(a))):
        Image.fromarray((np.clip(made, 0, 1) * 255 + .5).astype("u1")).save(os.path.join(ROOT, "pictures", name + ".png"), optimize=True)
        print("wrote pictures/%s.png" % name)
    small = Image.fromarray((np.clip(first, 0, 1) * 255 + .5).astype("u1")).resize((W, H), Image.BOX)
    rows = on_palette(small)
    pngio.write_indexed(os.path.join(ROOT, "pictures", "title.png"), W, H, rows, P.table())
    print("wrote pictures/title.png")


if __name__ == "__main__":
    main()
