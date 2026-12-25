"""Renders the Warden's frames for a talk or a call: the figure that walks about the bridge, at the same size, standing at its
desk there and seen from near (views.py's bridge_terrain, whose picture lies behind it).

    blender --background --factory-startup --python call_warden.py -- <out dir> <frames|name,...> [samples=<n>]

Harbour's world and sun must be in <out dir> first (harbour_world.py --page, system_bodies.py harbour --suns), as for the
bridge's own picture. Every frame of warden_call.py is <out dir>/warden.<name>.png, warden_call.PLACE of the picture at
twice its size; frames there already are not rendered again. call_warden_sheet.py makes the sprite."""
import os
import sys

sys.dont_write_bytecode = True
HERE = os.path.dirname(os.path.abspath(__file__))
sys.path[:0] = [HERE, os.path.join(HERE, "lib"), os.path.dirname(HERE)]
import bpy  # noqa: E402

import blend as B  # noqa: E402
import bridge_room as room  # noqa: E402
import warden_call as call  # noqa: E402

OVER = 2
REST = dict(breath=.5, lamp=1.25, lean=.05, turn=0.0, bow=-.06, lids=.18)


def main():
    a = sys.argv[sys.argv.index("--") + 1:]
    out = os.path.abspath(a[0])
    opt = dict(v.split("=") for v in a[2:])
    names = [n for n, _ in call.FRAMES] if a[1] == "frames" else a[1].split(",")
    os.makedirs(out, exist_ok=True)
    import systems
    systems.BUILD = out
    import views
    from figure import ARMS, Warden, blend_arm, mix
    from poses import STAND, desk_arms
    from shots import gpu
    B.reset(sum(b"bridge"))
    views.bridge_terrain()
    for o in bpy.data.objects:
        if o.type in ("MESH", "CURVE"):
            o.visible_camera = False
    W = Warden()
    for o in W.desk:
        bpy.data.objects.remove(o)
    W.root.location, W.root.scale = views.WARDEN_AT, (views.METRE,) * 3
    # (in the eyes' glaze the work lamp would lie over the pupils as a haze, which the palette makes blots of)
    eye = next(n for n in bpy.data.materials["eye_paint"].node_tree.nodes if n.type == "BSDF_PRINCIPLED")
    eye.inputs["Specular IOR Level"].default_value = eye.inputs["Coat Weight"].default_value = 0.0
    hands = desk_arms(views.METRE, views.WARDEN_AT, (0, -.13, room.DESK_TOP + .005))

    def pose(what):
        p = dict(STAND, **REST)
        p.update(what)
        name, far = what.get("right", ("half", 0.0))
        p["left"], p["right"] = hands, blend_arm(hands, ARMS[name], far)
        return p
    gpu(int(opt.get("samples", 128)))
    s = bpy.context.scene
    x, y, w, h = call.PLACE
    wide, high = views.TERRAIN
    s.render.resolution_x, s.render.resolution_y, s.render.resolution_percentage = wide * OVER, high * OVER, 100
    s.render.use_border = s.render.use_crop_to_border = True
    s.render.border_min_x, s.render.border_max_x = x / wide, (x + w) / wide
    s.render.border_min_y, s.render.border_max_y = 1 - (y + h) / high, 1 - y / high
    s.render.film_transparent = True
    s.render.image_settings.color_mode = "RGBA"
    still = pose({})
    W.settle(still, steps=16)
    for name, what in call.FRAMES:
        path = os.path.join(out, "warden.%s.png" % name)
        if name not in names or os.path.exists(path):
            continue
        p = pose(what)
        for i in range(12):                                       # from standing, so that the mantle lies as it would
            W.pose(mix(still, p, min(1.0, (i + 1) / 8)))
        s.render.filepath = path[:-4] + ".part.png"
        bpy.ops.render.render(write_still=True)
        os.replace(s.render.filepath, path)


if __name__ == "__main__":
    main()
