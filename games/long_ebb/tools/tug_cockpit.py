"""The two sprites of the tug's bridge as the pilot goes about in it (rooms/tug_cockpit.json), laid over its picture.

    blender --background --factory-startup --python tools/tug_cockpit.py -- tools/build/tug_cockpit all # its renders
    python3 tools/tug_cockpit.py tools/build/tug_cockpit .                                              # its sprites

The room is boarding_rooms.py's, in the same camera and light, and pictures/tug_bridge_room.png stays as it is.

    sprites/tug_chair     the pilot's seat, cut out of that picture: whoever stands beyond it is hidden by it
    sprites/tug_adrift    what is seen through the windows where the tug is not docked at the ark: the sky alone

The renders are the views without the ark (`out_*.png`), the room with them (`adrift.png`), and how much of each pixel is
the seat's (`chair.png`) and the windows' (`panes.png`)."""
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
        made = way.outside(name, ark=False)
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
    B.render(os.path.join(out, "adrift.png"), room.WIDTH, room.HEIGHT, made["samples"], False)
    panes = {o for o in bpy.data.objects if o.name.split(".")[0] in VIEWS}
    for name, shown in (("chair", seat), ("panes", panes)):
        for o in bpy.data.objects:                    # (what stands before it still hides it)
            o.is_holdout = o not in shown
        B.render(os.path.join(out, name + ".png"), room.WIDTH, room.HEIGHT, 64, True)


def draw(src, game):
    import numpy as np

    import boarding_clip as clip
    import quantise as Q
    P = Q.pal()
    have = Q.read_indexed(os.path.join(game, "pictures", "tug_bridge_room.png"))
    # (Named as the room's own render is, so that it is brought to the palette as that was.)
    adrift = clip.picture(src, "adrift", room_of="tug_bridge")[0]
    # (Of the windows whatever shows any of what is outside, or a line of the ark would be left along their edges.)
    for name, mask, picture, least in (("tug_chair", "chair", have, 0.5), ("tug_adrift", "panes", adrift, 0.02)):
        mask = Q.read_rgba(os.path.join(src, mask + ".png"))[..., 3] >= least
        ys, xs = np.nonzero(mask)
        x0, x1, y0, y1 = xs.min(), xs.max() + 1, ys.min(), ys.max() + 1
        cut = np.where(mask, picture, 0)[y0:y1, x0:x1].astype(np.uint8)
        Q.write_indexed(os.path.join(game, "sprites", name + ".png"), cut, P)
        sheet = {"format": 1, "sheet": name + ".png",
                 "frames": [{"cut": [0, 0, int(x1 - x0), int(y1 - y0)], "origin": [-int(x0), -int(y0)], "ticks": 70}],
                 "tags": {"idle": {"from": 0, "to": 0}}, "hit": "box"}
        with open(os.path.join(game, "sprites", name + ".json"), "w", encoding="utf-8") as f:
            f.write(room.text(sheet) + "\n")
        print(name, cut.shape[::-1], "at", (int(x0), int(y0)))


if __name__ == "__main__":
    if "--" in sys.argv:
        render(sys.argv[sys.argv.index("--") + 1])
    else:
        draw(sys.argv[1], sys.argv[2])
