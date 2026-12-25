"""Renders the Warden's frames for the bridge as a room, in the bridge's own camera and light, as bridge_pilots.py does.

    blender --background --factory-startup --python bridge_warden.py -- <out dir> <frames|name,...> [eyes=<kind>] [samples=<n>]

Every frame is <out dir>/<frame>.png, twice as large as in the sprite. The cloth goes on from pose to pose, so a movement
is always gone through whole; frames there already are not rendered again. bridge_warden_sheet.py makes the sprite."""
import os
import sys

sys.dont_write_bytecode = True
HERE = os.path.dirname(os.path.abspath(__file__))
sys.path[:0] = [HERE, os.path.join(HERE, "lib"), os.path.dirname(HERE)]
import bpy  # noqa: E402

import warden  # noqa: E402,F401  (lib's own, before bridge_room.py asks for the calls' one)
import blend as B  # noqa: E402
import bridge_room as room  # noqa: E402
from blend import pal  # noqa: E402
from warden_frames import FRAMES, KINDS, SIZE, TURN, TURNS, movement, turning  # noqa: E402

R = room.R
OVER, BOX, FEET = 2, (300, 450), (150, 385)


def main():
    a = sys.argv[sys.argv.index("--") + 1:]
    out, names = os.path.abspath(a[0]), a[1]
    opt = dict(v.split("=") for v in a[2:])
    names = FRAMES if names == "frames" else names.split(",")
    os.makedirs(out, exist_ok=True)
    B.reset(1)
    import figure as F
    from shots import gpu
    F.EYES = opt.get("eyes", F.EYES)
    B.world(pal("warden", 8), 0.35)
    floor = B.box((0, 0, -0.05), (30, 34, 0.1), B.mat("floor", pal("steel", 5), 0.6, 0.3))
    floor.visible_camera = False
    room.light()
    B.lamp((-3.0, room.NEAR - 5.0, 5.0), 110, pal("glow", 29), kind="AREA", size=3.0, rot=(R(55), 0, R(-30)))
    B.camera(room.EYE, rot=(R(90 - room.DOWN), 0, 0), lens=room.LENS)
    W = F.Warden()
    for o in W.desk:
        bpy.data.objects.remove(o)
    W.root.scale, W.root.location = (SIZE,) * 3, (0, room.NEAR, 0)
    s = bpy.context.scene
    gpu(int(opt.get("samples", 96)))
    s.render.resolution_x, s.render.resolution_y = room.WIDTH * OVER, room.HEIGHT * OVER
    fx, fy = room.at(0, room.NEAR)
    x, y = fx - FEET[0], fy - FEET[1]
    s.render.use_border = s.render.use_crop_to_border = True
    s.render.border_min_x, s.render.border_max_x = x / room.WIDTH, (x + BOX[0]) / room.WIDTH
    s.render.border_min_y, s.render.border_max_y = max(0, 1 - (y + BOX[1]) / room.HEIGHT), 1 - y / room.HEIGHT
    s.render.film_transparent = True
    s.render.image_settings.color_mode = "RGBA"
    W.settle(movement("stand", 0), steps=12)
    for what, ticks in KINDS.items():
        want = [n for n in names if n.split("_")[0] == what and not os.path.exists(os.path.join(out, n + ".png"))]
        if not want:
            continue
        n = len(ticks)
        if what == "walk":
            from warden_frames import walk
            first = walk(0)
            for i in range(8):
                W.pose(F.mix(dict(movement("stand", 0), stance=W.STANCE), first, i / 7) | {"stance": first["stance"]})
            for i in range(4 * n):                                    # two rounds, so that the cloth's swing closes on itself
                W.pose(walk((i + 1) / (2 * n)))
        for k in range(n):
            if what == "walk" and k:
                W.pose(walk((k - .5) / n))
            W.pose(movement(what, k))
            for way, turn in TURN.items():
                name = "%s_%s_%d" % (what, way, k)
                if name in want:
                    W.root.rotation_euler = (0, 0, R(turn))
                    W.lift(.16 if way == "s" else 0.0)
                    s.render.filepath = os.path.join(out, name + ".part.png")
                    bpy.ops.render.render(write_still=True)
                    os.replace(s.render.filepath, os.path.join(out, name + ".png"))
        for i in range(8):                                            # and back to standing, before the next
            W.pose(F.mix(movement(what, n - 1), movement("stand", 0), i / 7))
    for k in range(3):                                                # the quarter turns
        W.pose(turning(k))
        for t, angles in TURNS.items():
            name = "turn_%s_%d" % (t, k)
            if name in names and not os.path.exists(os.path.join(out, name + ".png")):
                W.root.rotation_euler = (0, 0, R(angles[k]))
                W.lift(max(0.0, .16 * (1 - angles[k] / 90)))
                s.render.filepath = os.path.join(out, name + ".part.png")
                bpy.ops.render.render(write_still=True)
                os.replace(s.render.filepath, os.path.join(out, name + ".png"))


if __name__ == "__main__":
    main()
