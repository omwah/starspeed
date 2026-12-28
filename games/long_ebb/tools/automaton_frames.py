"""Renders the automatons' frames for the bridge as a room, in the bridge's own camera and light.

    blender --background --factory-startup --python tools/automaton_frames.py -- <kind> <out dir> [frame,frame,...]

Every frame is written as <out dir>/<kind>/<what>_<way>_<step>.png, OVER times larger than the sprite, and beside it its
shadow on the floor, <what>_<way>_<step>.shadow.png (a picture that is there already is left). automaton_sheets.py makes the sprites of them."""
import math
import os
import sys

sys.dont_write_bytecode = True
sys.path[:0] = [os.path.dirname(os.path.abspath(__file__))] + os.environ.get("TOOLS", "").split(":")
import bpy  # noqa: E402

import bridge_pilots as pilots  # noqa: E402  (the stage and its light are the pilots')
import bridge_room as room  # noqa: E402
from floor_shadow import FloorShadow  # noqa: E402
from automaton_poses import TURN, Actor, frames  # noqa: E402

BOX, FEET = (560, 500), (280, 410)
OVER = pilots.OVER
METRES = 1.67          # the top of every head: the pilots' eyes


def setup():
    from pilots import gpu
    s = bpy.context.scene
    gpu(int(os.environ.get("SAMPLES") or 96))
    s.render.resolution_x, s.render.resolution_y, s.render.resolution_percentage = room.WIDTH * OVER, room.HEIGHT * OVER, 100
    fx, fy = room.at(0, room.NEAR)
    down = fy + BOX[1] - FEET[1] - room.HEIGHT      # the picture is moved down, not the eye, to have what is below the feet
    s.camera.data.shift_y = -down / room.WIDTH
    x, y = fx - FEET[0], fy - down - FEET[1]
    s.render.use_border = s.render.use_crop_to_border = True
    s.render.border_min_x, s.render.border_max_x = x / room.WIDTH, (x + BOX[0]) / room.WIDTH
    s.render.border_min_y, s.render.border_max_y = 1 - (y + BOX[1]) / room.HEIGHT, 1 - y / room.HEIGHT
    s.render.film_transparent = True
    s.render.image_settings.compression = 40
    s.render.image_settings.file_format, s.render.image_settings.color_mode = "PNG", "RGBA"


def main():
    import blend as B
    kind, out = sys.argv[sys.argv.index("--") + 1:][:2]
    only = sys.argv[sys.argv.index("--") + 3:]
    B.reset(1)
    shadow = FloorShadow(pilots.stage())
    actor = Actor(kind)
    actor.a.size = pilots.SIZE * METRES / actor.tall()
    print("SIZE", kind, round(actor.a.size, 4))
    setup()
    for what, way, i in frames(kind):
        name = "%s_%s_%d" % (what, way, i)
        path = os.path.join(os.path.abspath(out), kind, name + ".png")
        under = path[:-4] + ".shadow.png"
        if (only and name not in only[0].split(",")) or (os.path.exists(path) and os.path.exists(under)):
            continue
        actor.pose(what, i, math.radians(TURN[way]), (0, room.NEAR))
        if not os.path.exists(under):
            shadow.render(under)
        if os.path.exists(path):
            continue
        bpy.context.scene.render.filepath = path
        bpy.ops.render.render(write_still=True)
        print("FRAME", name, flush=True)


if __name__ == "__main__":
    main()
