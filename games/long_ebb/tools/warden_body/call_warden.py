"""Renders the Warden's frames for a talk or a call: the whole figure behind its desk, lit by the bridge of views.py.

    blender --background --factory-startup --python call_warden.py -- <out dir> <frames|name,...> [samples=<n>]

Harbour's world and sun must be in <out dir> first (harbour_world.py --page, system_bodies.py harbour --suns), as for the
bridge's own picture. Every frame of warden_call.py is <out dir>/warden.<name>.png, the place of a talk's figure at twice
its size; frames there already are not rendered again. call_warden_sheet.py makes the sprite."""
import os
import sys

sys.dont_write_bytecode = True
HERE = os.path.dirname(os.path.abspath(__file__))
sys.path[:0] = [HERE, os.path.join(HERE, "lib"), os.path.dirname(HERE)]
import bpy  # noqa: E402

import blend as B  # noqa: E402
import bridge_room as room  # noqa: E402
import warden  # noqa: E402
import warden_call as call  # noqa: E402

OVER = 2
TALL = 1.85                      # the figure's metres, cap and all
NEAR, BACK = 1.32, .25
REST = dict(breath=.5, lamp=1.25, lean=.05, bow=-.06, lids=.18, keys=0)
# The keys that are lit, by the frames' `keys`.
LIT = {0: (2, 9, 17), 1: (2, 9, 18, 25), 2: (3, 9, 18, 25), 3: (3, 11, 18), 4: (5, 11, 20), 7: (2, 9, 13, 17, 22)}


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
    from shots import SIZE, gpu
    B.reset(sum(b"bridge"))
    views.bridge_terrain()
    for o in bpy.data.objects:
        if o.type in ("MESH", "CURVE"):
            o.visible_camera = False
    W = Warden()
    warden.lamps()
    for o in W.desk:
        o.hide_render = False
        o.parent = None
    # As tall behind its desk as in the room (whose desk is this one brought down by STEWARD), then NEAR times larger from
    # the cap's top down, as if it sat: the face is what is looked at.
    size, top = SIZE / room.STEWARD, (.06 + TALL * SIZE - room.STEWARD_UP) / room.STEWARD
    size *= NEAR
    at = (0, .31 / room.STEWARD + BACK, top - TALL * size)
    W.root.location, W.root.scale = at, (size,) * 3
    hands = desk_arms(size, at, (0, -.13 / room.STEWARD, (room.DESK_TOP + .005 - room.STEWARD_UP) / room.STEWARD))
    for parts in W.legs.values():                                 # (they would show under the desk)
        for o in parts.values():
            for part in [o] + list(o.children_recursive):
                part.hide_render = True
    void = bpy.data.materials.new("void")                         # (nor its coat: behind the desk's foot nothing is drawn)
    void.use_nodes = True
    nt = void.node_tree
    nt.nodes.clear()
    nt.links.new(nt.nodes.new("ShaderNodeHoldout").outputs[0], nt.nodes.new("ShaderNodeOutputMaterial").inputs[0])
    foot = B.box((0, -.40, -.60), (4.0, .02, 1.8), void)
    foot.visible_shadow = foot.visible_diffuse = foot.visible_glossy = False
    keys = {k: [m for m in bpy.data.materials if m.name.split(".")[0] == "key%d" % k][-1].node_tree.nodes["Emission"] for k in range(27)}

    # (the work lamp is large and near here: in the eyes' glaze it would lie over the pupils as a haze)
    eye = next(n for n in bpy.data.materials["eye_paint"].node_tree.nodes if n.type == "BSDF_PRINCIPLED")
    eye.inputs["Specular IOR Level"].default_value = eye.inputs["Coat Weight"].default_value = 0.0
    # (its open hands are higher than when it stands in the room, or the desk would hide them)
    arms = dict(ARMS, offer=dict(ARMS["offer"], w=(.275, -.335, 1.290)))

    def pose(what):
        p = dict(STAND, **REST)
        p.update(what, turn=what.get("turn", 0.0))
        lit = LIT[p.pop("keys")]
        for k, e in keys.items():
            e.inputs[1].default_value = 5.0 if k in lit else .35
        for side in ("left", "right"):
            name, far = what.get(side, ("half", 0.0))
            p[side] = blend_arm(hands, arms[name], far)
        return p
    gpu(int(opt.get("samples", 128)))
    s = bpy.context.scene
    x, y, w, h = views.FIGURE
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
