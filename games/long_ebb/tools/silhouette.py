"""Holds a flat render of the cockpit against its places, and marks them on it to look at.

    silhouette.py <flat render> <out png> [now|next]

The flat render is the one `rooms.py -- cockpit <dir> --flat` writes: the room in
one grey, its wells' floors black, clear where the view is. This checks what can be told from shapes
alone: that the view is clear all through and the room solid everywhere else (as pictures.py asks of
the picture), that the places lie in the space, outside the view and apart (places.cockpit_problems),
and that every place the game draws in is a well of the room, dark right across, so that no housing,
lip or fastener stands in it. Then it writes the render at twice the places' size with the view and
every place outlined and named. `now` and `next` choose the set of places (by default the live one; `now`
is the console that was, whose room is no longer built).
Exits 1 if anything is wrong. Needs numpy and Pillow.
"""
import sys

sys.dont_write_bytecode = True

import numpy as np
from PIL import Image, ImageDraw

import places
import quantise as Q

DARK = 0.2        # a well's floor is darker than this (0 to 1) in a flat render
COLOURS = {"view": (255, 255, 255), "well": (0, 220, 255), "seat": (255, 200, 0), "bar": (120, 255, 120),
           "light": (255, 120, 220), "piece": (255, 90, 90)}


def chosen(which):
    if which == "next" or (which is None and places.NEXT_IS_LIVE):
        return places.COCKPIT_NEXT, places.VENT_BARS_NEXT, places.CRAFT_BARS_NEXT
    return places.COCKPIT_NOW, places.VENT_BARS_NOW, places.CRAFT_BARS_NOW


def wells_of(c, vent, craft):
    """The places that are wells of the room: (name, kind, rectangle). A seat is round: the disc in its
    square. The bars of the console lie in wells of their own; those of the console that was were painted
    over a vent, which is no well."""
    out = [(k, "well", c[k]) for k in ("message", "hull_bar", "display", "radar", "meter", "power_bar", "crosses",
                                       "slider", "fuel", "compass_plate", "hull_window") if k in c]
    out += [(k, "seat", c[k]) for k in ("compass", "gauge_speed", "gauge_integrity") if k in c]
    if "power_bar" in c:
        out += [("bar %d" % i, "bar", r) for i, r in enumerate(tuple(vent) + tuple(craft))]
    return out


def problems(rgba, c, vent, craft):
    bad = ["places: " + p for p in places.cockpit_problems(c, vent, craft)]
    x, y, w, h = c["window"]
    alpha = rgba[..., 3]
    if alpha[y + 1:y + h - 1, x + 1:x + w - 1].max() >= 0.02:
        bad.append("something stands in the view")
    solid = alpha > 0.5
    solid[y:y + h, x:x + w] = True
    if not solid.all():
        bad.append("the room is open outside its view")
    light = rgba[..., :3].mean(axis=-1)
    yy, xx = np.mgrid[0:rgba.shape[0], 0:rgba.shape[1]]
    for name, kind, (x, y, w, h) in wells_of(c, vent, craft):
        if kind == "seat":
            part = np.hypot(xx - (x + w / 2 - 0.5), yy - (y + h / 2 - 0.5)) <= w / 2 - 1.5
        else:
            part = (xx >= x) & (xx < x + w) & (yy >= y) & (yy < y + h)
        if light[part].max() >= DARK:
            bad.append("%s %s is not a well right across: something of the room stands in it" % (name, (x, y, w, h)))
    return bad


def marked(rgba, c, vent, craft):
    """The render at twice its size on a dark ground, the view and the places outlined and named."""
    rgb = rgba[..., :3] * rgba[..., 3:] + (1 - rgba[..., 3:]) * np.array([0.04, 0.03, 0.09])
    im = Image.fromarray((np.clip(rgb, 0, 1) * 255).astype(np.uint8)).resize((1920, 1080), Image.NEAREST)
    d = ImageDraw.Draw(im)

    def box(r, kind, name=None, round_=False):
        x, y, w, h = (2 * v for v in r)
        (d.ellipse if round_ else d.rectangle)([x, y, x + w - 1, y + h - 1], outline=COLOURS[kind], width=2)
        if name:
            d.text((x + 5, y + 4), name, fill=COLOURS[kind])

    box(c["window"], "view", "view %s" % (c["window"],))
    for name, kind, r in wells_of(c, vent, craft):
        box(r, kind, name if kind != "bar" else None, kind == "seat")
    if "power_bar" not in c:
        for r in tuple(vent) + tuple(craft):
            box(r, "bar")
    for r in places.PANEL_LIGHTS:
        box(r, "light")
    for key in ("slider_piece", "fuel_piece"):
        box(c[key], "piece", key.split("_")[0])
    return im


def main():
    src, out = sys.argv[1], sys.argv[2]
    c, vent, craft = chosen(sys.argv[3] if len(sys.argv) > 3 else None)
    rgba = Q.read_rgba(src, (960, 540))
    bad = problems(rgba, c, vent, craft)
    marked(rgba, c, vent, craft).save(out)
    for b in bad:
        print("silhouette: " + b)
    print("silhouette: %d places held against the room, %s" % (len(wells_of(c, vent, craft)),
                                                              "%d faults" % len(bad) if bad else "all as placed"))
    sys.exit(1 if bad else 0)


if __name__ == "__main__":
    main()
