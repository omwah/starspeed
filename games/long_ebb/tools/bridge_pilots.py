"""Renders the three pilots' frames for the bridge as a room, in the bridge's own camera and light.

    blender --background --factory-startup --python tools/bridge_pilots.py -- <A|B|C> <out dir> <frames|name,...>

Every frame is written as <out dir>/<pilot>/<frame>.npz: `rgb` (sRGB, 0 to 1), `alpha`, and `slots`, how much of each
pixel is of the suit's first, second and third colour: what a colour scheme changes; and beside it <frame>.shadow.png, the
shadow on the floor. A picture that is there already is left. bridge_pilot_sheets.py makes the sprites of them."""
import os
import sys

sys.dont_write_bytecode = True
HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import bpy  # noqa: E402
import numpy as np  # noqa: E402

import blend as B  # noqa: E402
import bridge_room as room  # noqa: E402
from blend import pal  # noqa: E402
from floor_shadow import FloorShadow  # noqa: E402
from pilot_frames import FRAMES, heading  # noqa: E402

R = room.R
SIZE = 1.30        # units of the bridge to a metre of the pilot
OVER = 2           # rendered so many times larger than the sprite
BOX, FEET = room.PILOT_BOX, room.PILOT_FEET

# Which colour of the scheme a material takes (1 to 3; 0 keeps its own), and its painted zones' where they differ.
SLOTS = {
    "a_suit": (1, dict(side=0, yoke=2, ribbed=0)), "a_pack": (1, dict(lid=2)), "a_pocket": (1, {}), "a_shell": (3, dict(band=2, line=0)),
    "b_plate": (1, dict(mark=0)), "b_suit": (2, dict(bellows=0)), "b_iron": (3, {}),
    "b_glove-1": (0, dict(back=1)), "b_glove1": (0, dict(back=1)),
    "c_coat": (1, dict(p1=3, p2=0, p3=2, p4=0, flap=1, lace=0)), "c_bands": (1, {}), "c_hood": (2, {}), "c_glove-1": (2, {}),
    "c_bottle": (3, {}),
    # (4: leather, kept to the palette's browns, which it is drawn in patches of grey and rust without)
    "b_pouch": (4, {}), "b_web": (4, {}), "c_leather": (4, {}), "c_boot-1": (4, {}), "c_boot1": (4, {}),
}


def colour_of(slot):
    if slot == 4:
        return (.33, .33, .33, 1.0)
    return tuple(1.0 if slot == k else 0.0 for k in (1, 2, 3)) + (1.0,)


def mark_slots():
    """Has every material say, beside its colour, which of the scheme's colours it is painted with."""
    layer = bpy.context.scene.view_layers[0]
    a = layer.aovs.add()
    a.name, a.type = "slots", "COLOR"
    for m in bpy.data.materials:
        if not m.node_tree:
            continue
        nt = m.node_tree
        base, zones = SLOTS.get(m.name, (0, {}))
        out = nt.nodes.new("ShaderNodeOutputAOV")
        out.aov_name = "slots"
        sock = None
        for z, slot in zones.items():
            at = nt.nodes.new("ShaderNodeAttribute")
            at.attribute_name = z
            inside = nt.nodes.new("ShaderNodeMapRange")
            for k, v in (("From Min", .35), ("From Max", -.35), ("To Min", 0.0), ("To Max", 1.0)):
                inside.inputs[k].default_value = v
            nt.links.new(at.outputs["Fac"], inside.inputs["Value"])
            mix = nt.nodes.new("ShaderNodeMix")
            mix.data_type = "RGBA"
            a_, b_ = [s for s in mix.inputs if s.name in "AB" and s.type == "RGBA"]
            nt.links.new(inside.outputs[0], mix.inputs[0])
            if sock is None:
                a_.default_value = colour_of(base)
            else:
                nt.links.new(sock, a_)
            b_.default_value = colour_of(slot)
            sock = [s for s in mix.outputs if s.type == "RGBA"][0]
        if sock is None:
            out.inputs["Color"].default_value = colour_of(base)
        else:
            nt.links.new(sock, out.inputs["Color"])


def stage():
    """The bridge's floor, camera and light, as its own figures have them."""
    B.world(pal("warden", 8), 0.35)
    floor = B.box((0, 0, -0.05), (30, 34, 0.1), B.mat("floor", pal("steel", 5), 0.6, 0.3))
    room.light()
    B.lamp((-3.0, room.NEAR - 5.0, 5.0), 110, pal("glow", 29), kind="AREA", size=3.0, rot=(R(55), 0, R(-30)))
    B.camera(room.EYE, rot=(R(90 - room.DOWN), 0, 0), lens=room.LENS)
    floor.visible_camera = False
    return floor


def setup(gpu):
    s = bpy.context.scene
    gpu(96)
    s.render.resolution_x, s.render.resolution_y = room.WIDTH * OVER, room.HEIGHT * OVER
    s.render.resolution_percentage = 100
    fx, fy = room.at(0, room.NEAR)
    x, y = fx - FEET[0], fy - FEET[1]
    s.render.use_border = s.render.use_crop_to_border = True
    s.render.border_min_x, s.render.border_max_x = x / room.WIDTH, (x + BOX[0]) / room.WIDTH
    s.render.border_min_y, s.render.border_max_y = 1 - (y + BOX[1]) / room.HEIGHT, 1 - y / room.HEIGHT
    s.render.film_transparent = True
    s.render.image_settings.media_type = "MULTI_LAYER_IMAGE"
    s.render.image_settings.file_format = "OPEN_EXR_MULTILAYER"
    s.render.image_settings.color_depth = "32"


def shrink(a):
    h, w = a.shape[0] // OVER, a.shape[1] // OVER
    return a[:h * OVER, :w * OVER].reshape(h, OVER, w, OVER, -1).mean(axis=(1, 3))


def keep(exr, path):
    import OpenImageIO as oiio
    f = oiio.ImageInput.open(exr)
    want, found = {}, []
    sub = 0
    while f.seek_subimage(sub, 0):
        sp = f.spec()
        a = f.read_image(sub, 0, 0, sp.nchannels, "float").reshape(sp.height, sp.width, sp.nchannels)
        for i, n in enumerate(sp.channelnames):
            full = (sp.getattribute("oiio:subimagename") or sp.getattribute("name") or "") + "." + n
            found.append(full)
            for k in ("Combined", "slots"):
                if k in full:
                    want[k, n[-1]] = a[..., i]
        sub += 1
    f.close()
    try:
        rgba = np.stack([want["Combined", c] for c in "RGBA"], -1)
        slots = np.stack([want["slots", c] for c in "RGB"], -1)
    except KeyError:
        raise SystemExit("the render has only %s" % found)
    rgba, slots = shrink(rgba), shrink(slots)
    a = rgba[..., 3:]
    lin = np.clip(rgba[..., :3] / np.maximum(a, 1e-4), 0, 1)
    rgb = np.where(lin <= .0031308, lin * 12.92, 1.055 * np.maximum(lin, 1e-6) ** (1 / 2.4) - .055)
    rows = BOX[1] - rgb.shape[0]          # (the picture's edge cuts the box's empty foot off)
    rgb, a, slots = [np.pad(v, ((0, rows), (0, 0), (0, 0))) for v in (rgb, a, slots)]
    np.savez_compressed(path, rgb=rgb.astype(np.float32), alpha=a[..., 0].astype(np.float32), slots=slots.astype(np.float32))


def main():
    import pilot_rig                 # (first: it watches the suit's skeleton)
    from pilots import figure, gpu
    which, out, names = sys.argv[sys.argv.index("--") + 1:][:3]
    B.reset(1)
    shadow = FloorShadow(stage())
    was = set(bpy.data.objects)
    root = figure(which)
    rig = pilot_rig.Rig(which, [o for o in bpy.data.objects if o not in was and o is not root])
    for o in bpy.data.objects:                 # (a plain plate has no hazard stripes: it says so)
        if o.type == "MESH" and "b_plate" in o.data.materials and "mark" not in o.data.attributes:
            o.data.attributes.new("mark", "FLOAT", "POINT").data.foreach_set("value", [1.0] * len(o.data.vertices))
    mark_slots()
    root.scale = (SIZE,) * 3
    root.location = (0, room.NEAR, 0)
    setup(gpu)
    d = os.path.join(os.path.abspath(out), which)
    os.makedirs(d, exist_ok=True)
    for name in (FRAMES if names == "frames" else names.split(",")):
        path, under = os.path.join(d, name + ".npz"), os.path.join(d, name + ".shadow.png")
        if os.path.exists(path) and os.path.exists(under):
            continue
        _, way, step = name.split("_")
        rig.pose(name)
        root.rotation_euler = (0, 0, R(heading(way, int(step))))
        if not os.path.exists(under):
            shadow.render(under)
        if os.path.exists(path):
            continue
        bpy.context.scene.render.filepath = os.path.join(d, "frame.exr")
        bpy.ops.render.render(write_still=True)
        keep(os.path.join(d, "frame.exr"), path)


if __name__ == "__main__":
    main()
