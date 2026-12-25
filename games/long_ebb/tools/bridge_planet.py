"""The world the ark is bound for, shown in light over a desk at the right of her bridge once the tide chart is home,
in both pictures of the bridge: a conversation's terrain and the room walked about.

    blender --background --factory-startup --python tools/bridge_planet.py -- tools/build
    python3 tools/bridge_planet.py tools/build .

The first renders models/far_world.glb (tools/far_world.py) as a picture in light, clear round it, with two thin rings
about it, to <build>/bridge_planet.png. The second lays that into the bridge as it is (scenes/2d/bridge.png): scan
lines across it, a glow about it, and a cone of light up to it from the desk, below the picture. It writes scenes/2d/bridge_planet.png, on the shared palette's steady colours, and
scenes/2d/bridge_planet.json, the bridge's own terrain scene with that picture. Every pixel the light does not reach
keeps the entry it has in the bridge, so the colours that turn there turn here too. It also lays the world, smaller, into
the room's picture (pictures/bridge_room.png) as pictures/bridge_room_planet.png, on none of the entries that the
pilots' colour schemes change (tools/pilot_schemes.json), and takes what the light reaches out of the mask of the window's
glass (pictures/bridge_glass.png) as pictures/bridge_glass_planet.png, so that the world in light stands before what the
game shows in the window. content/stand_ins.json says when each is shown.
"""
import json
import os
import sys

sys.dont_write_bytecode = True
HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import bridge_room  # noqa: E402

# The middle of the world in the picture behind the Warden, its radius, and where the cone of light starts: on the desk's
# glass, which is below the picture.
MIDDLE, RADIUS = (1650, 430), 84
GLASS = (1650, 900)
# The same in the room's picture, where the cone of light ends above the chairs that stand before the desk.
ROOM_MIDDLE, ROOM_RADIUS, ROOM_GLASS = (1376, 275), 70, (1376, 424)
# How many of the world's radii the render is across.
LIGHT_HIDES = 96       # how bright the light is (of 255) that hides what is outside the window behind it
ACROSS = 3.0


def render(out):
    import bpy

    import blend as B
    import far_world
    B.reset(1)
    scene = bpy.context.scene
    bpy.ops.import_scene.gltf(filepath=os.path.join(os.path.dirname(HERE), "models", "far_world.glb"))
    world = [o for o in bpy.context.selected_objects if o.type == "MESH"][0]
    world.scale = (1 / far_world.RADIUS,) * 3
    world.rotation_euler = (0.2, 0, 0.5)
    for slot in world.material_slots:
        # each ground gives light of its own colour, drawn towards blue, and turns to a bright edge
        tree = slot.material.node_tree
        r, g, b = tree.nodes["Principled BSDF"].inputs["Base Color"].default_value[:3]
        tree.nodes.clear()
        facing = tree.nodes.new("ShaderNodeLayerWeight")
        facing.inputs[0].default_value = 0.35
        edge = tree.nodes.new("ShaderNodeMath")
        edge.operation = "POWER"
        edge.inputs[1].default_value = 4
        mix = tree.nodes.new("ShaderNodeMix")
        mix.data_type = "RGBA"
        mix.inputs[6].default_value = (0.62 * r + 0.01, 0.80 * g + 0.02, 0.85 * b + 0.045, 1)
        mix.inputs[7].default_value = (0.06, 0.62, 0.75, 1)
        light = tree.nodes.new("ShaderNodeEmission")
        light.inputs[1].default_value = 0.95
        end = tree.nodes.new("ShaderNodeOutputMaterial")
        tree.links.new(facing.outputs["Facing"], edge.inputs[0])
        tree.links.new(edge.outputs[0], mix.inputs[0])
        tree.links.new(mix.outputs[2], light.inputs[0])
        tree.links.new(light.outputs[0], end.inputs[0])
    ring = B.glow("ring", (90, 230, 240), 0.9)
    B.torus((0, 0, 0), 1.28, 0.012, ring, rot=(0.35, 0.12, 0))
    B.torus((0, 0, 0), 1.40, 0.006, ring, rot=(0.35, 0.12, 0))
    B.world((0, 0, 0), 0.0)
    B.camera((0, -10, 1.6), look=(0, 0, 0), ortho=ACROSS)
    scene.render.engine = "CYCLES"
    scene.view_settings.view_transform = "Standard"
    scene.cycles.samples = 64
    scene.render.film_transparent = True
    scene.render.resolution_x = scene.render.resolution_y = 1200
    scene.render.resolution_percentage = 100
    scene.render.filepath = os.path.join(os.path.abspath(out), "bridge_planet.png")
    bpy.ops.render.render(write_still=True)


def lit_world(src, base, middle, radius, glass):
    """`base` with the rendered world in light about `middle`, its cone of light up from `glass`; and where it is."""
    import numpy as np
    from PIL import Image, ImageFilter
    high, wide = base.shape[:2]
    (cx, cy), (gx, gy) = middle, glass
    size = int(radius * ACROSS)
    shown = Image.open(os.path.join(src, "bridge_planet.png")).convert("RGBA").resize((size, size), Image.LANCZOS)
    shown = np.asarray(shown).astype(float) / 255
    world, cover = np.zeros((high, wide, 3)), np.zeros((high, wide, 1))
    x0, y0 = cx - size // 2, cy - size // 2
    world[y0:y0 + size, x0:x0 + size] = shown[..., :3] * shown[..., 3:]
    cover[y0:y0 + size, x0:x0 + size] = shown[..., 3:]
    yy, xx = np.mgrid[0:high, 0:wide]
    lines = (0.72 + 0.28 * (yy // 3 % 2))[..., None]
    glow = Image.fromarray((world * 255).astype("uint8")).filter(ImageFilter.GaussianBlur(26 * radius / RADIUS))
    glow = np.asarray(glow).astype(float) / 255
    up = np.clip((gy - yy) / (gy - cy), 0, 1)
    across = 10 + (radius * 0.95 - 10) * up
    cone = np.clip(1 - np.abs(xx - (gx + (cx - gx) * up)) / across, 0, 1) ** 0.6 * 0.42 * (1 - 0.7 * up)
    cone = (cone * ((yy < gy) & (yy > cy)))[..., None]
    made = base * (1 - 0.88 * cover) + world * lines + glow * 0.35 + cone * np.array([0.3, 0.9, 1.0]) * (1 - cover)
    return made, cover


def on_steady_colours(of, made, without=()):
    """The indexed picture `of` with what `made` changes of it, on the shared palette's steady colours."""
    import numpy as np
    from PIL import Image
    with open(os.path.join(HERE, "palette.json"), encoding="utf-8") as f:
        palette = json.load(f)
    # the steady colours: not the clear entry, nor those that turn, nor what lies past the ramps
    turning = {e for name in ("shimmer_warm", "shimmer_cool") for e in range(palette["ramps"][name][0], sum(palette["ramps"][name]))}
    steady = [e for e in range(1, 225) if e not in turning and e not in without]
    chosen = Image.new("P", (1, 1))
    colours = [tuple(of.getpalette()[3 * e:3 * e + 3]) for e in steady]
    chosen.putpalette([v for c in colours + [colours[0]] * (256 - len(colours)) for v in c])
    base = np.asarray(of.convert("RGB")).astype(float) / 255
    made = Image.fromarray((np.clip(made, 0, 1) * 255).astype("uint8"))
    near_to = np.asarray(made.quantize(palette=chosen, dither=Image.FLOYDSTEINBERG))
    near_to = np.array(steady + [steady[0]] * (256 - len(steady)), dtype=np.uint8)[near_to]
    entries = np.asarray(of).copy()
    lit = np.abs(np.asarray(made).astype(float) / 255 - base).max(2) > 0.02
    entries[lit] = near_to[lit]
    out = Image.fromarray(entries, "P")
    out.putpalette(of.getpalette())
    return out


def terrain(src, game):
    import numpy as np
    from PIL import Image
    scenes = os.path.join(game, "scenes", "2d")
    bridge = Image.open(os.path.join(scenes, "bridge.png"))
    base = np.asarray(bridge.convert("RGB")).astype(float) / 255
    made, _ = lit_world(src, base, MIDDLE, RADIUS, GLASS)
    kept = {"transparency": bridge.info["transparency"]} if "transparency" in bridge.info else {}
    on_steady_colours(bridge, made).save(os.path.join(scenes, "bridge_planet.png"), optimize=True, **kept)
    with open(os.path.join(scenes, "bridge.json"), encoding="utf-8") as f:
        text = f.read()
    with open(os.path.join(scenes, "bridge_planet.json"), "w", encoding="utf-8", newline="\n") as f:
        f.write(text.replace('"bridge.png"', '"bridge_planet.png"'))


def room(src, game):
    import numpy as np
    from PIL import Image
    back = Image.open(os.path.join(game, "pictures", "bridge_room.png"))
    made, _ = lit_world(src, np.asarray(back.convert("RGB")).astype(float) / 255, ROOM_MIDDLE, ROOM_RADIUS, ROOM_GLASS)
    with open(os.path.join(HERE, "pilot_schemes.json"), encoding="utf-8") as f:
        ranges = json.load(f)["ranges"]
    worn = {e for first in ranges.values() for e in range(first, first + 16)}
    shown = on_steady_colours(back, made, worn)
    shown.save(os.path.join(game, "pictures", "bridge_room_planet.png"), optimize=True)
    x0, y0, x1, y1 = bridge_room.ark_window()[1]
    glass = np.zeros(made.shape[:2])
    glass[y0:y1, x0:x1] = np.asarray(Image.open(os.path.join(game, "pictures", "bridge_glass.png"))) / 255
    # (It is light: what is outside is seen through it as far as it is faint.)
    light = np.abs(np.asarray(shown.convert("RGB"), dtype=int) - np.asarray(back.convert("RGB"), dtype=int)).max(axis=2)
    glass *= 1 - np.clip(light / LIGHT_HIDES, 0, 1)
    bridge_room.write_glass(os.path.join(game, "pictures", "bridge_glass_planet.png"), glass, (x0, y0, x1, y1))


if __name__ == "__main__":
    if "--" in sys.argv:
        render(sys.argv[sys.argv.index("--") + 1])
    else:
        terrain(sys.argv[1], sys.argv[2])
        room(sys.argv[1], sys.argv[2])
