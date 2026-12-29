"""The seat of the tug's bridge as the pilot goes about in it (rooms/tug_cockpit.json), and the glass of its windows.

    blender --background --factory-startup --python tools/tug_cockpit.py -- tools/build/tug_cockpit all # its renders
    python3 tools/tug_cockpit.py tools/build/tug_cockpit .                                              # its pictures

The room is boarding_rooms.py's, in the same camera and light.

    sprites/tug_chair             the pilot's seat, cut out of pictures/tug_bridge_room.png: whoever stands beyond it is
                                  hidden by it
    pictures/tug_glass_<window>   the masks of the glass of its windows, ahead, left and right, through which the game
                                  shows what is outside (`windows` of the two rooms that have that picture)
    pictures/tug_bridge_room.png  its windows alone are painted anew, black; the rest of it stays as it is

The renders are what the windows throw into the room (`out_*.png`), the room (`dark.png`), and how much of each pixel is
the seat's (`chair.png`) and each window's (`glass_*.png`)."""
import os
import sys

sys.dont_write_bytecode = True
HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import boarding_rooms as way  # noqa: E402
import bridge_room as room  # noqa: E402

VIEWS = ("out_ahead", "out_left", "out_right")


def render(out):
    import blend as B
    import bpy
    import rooms
    way.OUT["dir"] = out = os.path.abspath(out)
    for name in VIEWS:
        B.reset(seed=sum(name.encode()))
        rooms.use_gpu()
        made = way.outside(name)
        B.render(os.path.join(out, name + ".png"), made["width"], made["height"], made["samples"], False)
    B.reset(seed=sum(b"tug_bridge"))
    rooms.use_gpu()
    seat, put = set(), way.chair

    def chair(*args):
        before = set(bpy.data.objects)
        put(*args)
        seat.update(set(bpy.data.objects) - before)
    way.chair = chair
    made = way.tug_bridge()
    B.render(os.path.join(out, "dark.png"), room.WIDTH, room.HEIGHT, made["samples"], False)
    shown = {"chair": seat}
    for view in VIEWS:
        shown["glass_" + view[4:]] = {o for o in bpy.data.objects if o.name.split(".")[0] == view}
    for name, these in shown.items():
        for o in bpy.data.objects:                    # (what stands before it still hides it)
            o.is_holdout = o not in these
        B.render(os.path.join(out, name + ".png"), room.WIDTH, room.HEIGHT, 64, True)


def draw(src, game):
    import numpy as np

    import boarding_clip as clip
    import full_colour as F
    import quantise as Q

    def cover(name):
        return Q.read_rgba(os.path.join(src, name + ".png"))[..., 3]
    path = os.path.join(game, "pictures", "tug_bridge_room.png")
    have = F.read_room(path)
    # (Named as the room's own render is, so that it is brought to the colours that one was.)
    dark = clip.picture(src, "dark", room_of="tug_bridge")[0]
    for view, (window, box) in way.windows().items():
        glass = cover("glass_" + view[4:])
        # (A side's pane is larger than its opening, and its near end shows as a hair past the wall's outer edge: that
        # is not glass.)
        if view != "out_ahead":
            near = room.at(way.SIDE if view == "out_right" else -way.SIDE, way.SIDE_PANE[0], way.SIDE_PANE[3])[0]
            glass = np.where((np.arange(room.WIDTH) > near) == (view == "out_left"), glass, 0)
        # (Whatever shows any of what is outside, or a line of what was painted there would be left along the edges.)
        have = np.where((glass >= 0.02)[..., None], dark, have)
        room.write_glass(os.path.join(game, "pictures", window["glass"] + ".png"), glass, box)
        print(window["glass"], "%d x %d" % (box[2] - box[0], box[3] - box[1]))
    F.write_room(path, have)
    cut, x0, y0 = F.trimmed(F.cut_out(have, cover("chair")))
    y1, x1 = y0 + cut.shape[0], x0 + cut.shape[1]
    F.write(os.path.join(game, "sprites", "tug_chair.png"), cut)
    sheet = {"format": 1, "sheet": "tug_chair.png",
             "frames": [{"cut": [0, 0, int(x1 - x0), int(y1 - y0)], "origin": [-int(x0), -int(y0)], "ticks": 70}],
             "tags": {"idle": {"from": 0, "to": 0}}, "hit": "box"}
    with open(os.path.join(game, "sprites", "tug_chair.json"), "w", encoding="utf-8") as f:
        f.write(room.text(sheet) + "\n")
    print("tug_chair", cut.shape[1::-1], "at", (int(x0), int(y0)))


if __name__ == "__main__":
    if "--" in sys.argv:
        render(sys.argv[sys.argv.index("--") + 1])
    else:
        draw(sys.argv[1], sys.argv[2])
