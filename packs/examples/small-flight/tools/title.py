"""Renders the picture behind the menus, pictures/title.png, with Blender: a fight over a field of stars.

    blender --background --factory-startup --python tools/title.py

The craft are the game's own: the courier, the raider, the dart (the small launched craft) and the missile of models/,
wearing the textures and the marks that content/model_looks.json gives them. What shines (the engines' fires, the shots,
the blast) is made here. Blender draws the craft on a clear ground, twice as large as the picture; the stars are then
laid behind them, and the picture is written at 640 by 360 on the pack's palette (tools/palette.py), each pixel's error
handed on to the next ones. The left side is kept dark, for the menu's words.

Run tools/models.py and tools/textures.py first if they have changed: this reads what they write.
"""
import json
import math
import os
import random
import sys
import tempfile

import bpy
import numpy
from mathutils import Matrix, Vector

sys.dont_write_bytecode = True
HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(HERE)
sys.path.insert(0, HERE)

import palette
import pngio

WIDTH, HEIGHT = 640, 360
LARGER = 2        # the render is this many times as large as the picture
SAMPLES = 96
SPREAD = 0.466    # half the width of the view, at a distance of one
DICE = random.Random(5)

with open(os.path.join(ROOT, "content", "model_looks.json"), encoding="utf-8") as f:
    LOOKS = json.load(f)
with open(os.path.join(ROOT, "textures", "textures.json"), encoding="utf-8") as f:
    TEXTURES = json.load(f)["textures"]


def linear(colour):
    """A display colour (0 to 1) as the linear light Blender reckons in."""
    return tuple(c / 12.92 if c <= 0.04045 else ((c + 0.055) / 1.055) ** 2.4 for c in colour)


def picture(name):
    return bpy.data.images.load(os.path.join(ROOT, "textures", name + ".png"), check_existing=True)


# ---- What things are made of ----

def shining(name, colour, strength, fade=None):
    """Light that is laid over what is behind it. `fade`: "round" (a glow, strongest in the middle of its square) or
    "along" (a flame, which thins towards its far end and its edges)."""
    key = "%s %s" % (name, fade)
    if key in bpy.data.materials:
        return bpy.data.materials[key]
    made = bpy.data.materials.new(key)
    made.use_nodes = True
    nodes, links = made.node_tree.nodes, made.node_tree.links
    nodes.clear()
    light, clear = nodes.new("ShaderNodeEmission"), nodes.new("ShaderNodeBsdfTransparent")
    light.inputs["Color"].default_value = (*linear(colour), 1)
    light.inputs["Strength"].default_value = strength
    both, out = nodes.new("ShaderNodeAddShader"), nodes.new("ShaderNodeOutputMaterial")
    links.new(light.outputs[0], both.inputs[0])
    links.new(clear.outputs[0], both.inputs[1])
    links.new(both.outputs[0], out.inputs["Surface"])
    if fade:
        def sum_of(operation, a, b):
            node = nodes.new("ShaderNodeMath")
            node.operation = operation
            for k, value in enumerate((a, b)):
                if isinstance(value, (int, float)):
                    node.inputs[k].default_value = value
                else:
                    links.new(value, node.inputs[k])
            return node.outputs[0]

        place = nodes.new("ShaderNodeTexCoord")
        if fade == "round":
            far = nodes.new("ShaderNodeVectorMath")
            far.operation = "LENGTH"
            links.new(place.outputs["Object"], far.inputs[0])
            left = sum_of("MAXIMUM", sum_of("SUBTRACT", 1, far.outputs["Value"]), 0)
            power = sum_of("POWER", left, 2.6)
        else:
            axes, edge = nodes.new("ShaderNodeSeparateXYZ"), nodes.new("ShaderNodeLayerWeight")
            links.new(place.outputs["Object"], axes.inputs[0])
            edge.inputs["Blend"].default_value = 0.5
            left = sum_of("MAXIMUM", sum_of("SUBTRACT", 1, axes.outputs["Y"]), 0)
            thick = sum_of("SUBTRACT", 1, edge.outputs["Facing"])
            power = sum_of("MULTIPLY", sum_of("POWER", left, 2), sum_of("POWER", thick, 1.5))
        links.new(sum_of("MULTIPLY", power, strength), light.inputs["Strength"])
    return made


def dress(material, model):
    """Gives a material of a model its look: its colour, the texture and the shine content/model_looks.json gives the
    part, and the model's marks."""
    name = material.name.split(".")[0]
    shader = next(n for n in material.node_tree.nodes if n.type == "BSDF_PRINCIPLED")
    colour = tuple(shader.inputs["Base Color"].default_value)[:3]
    lamp = max(shader.inputs["Emission Color"].default_value[:3]) > 0 and name in ("burn", "ember", "fire")
    nodes, links = material.node_tree.nodes, material.node_tree.links
    nodes.clear()
    out = nodes.new("ShaderNodeOutputMaterial")
    if lamp:
        light = nodes.new("ShaderNodeEmission")
        light.inputs["Color"].default_value = (*linear(colour), 1)
        light.inputs["Strength"].default_value = 4
        links.new(light.outputs[0], out.inputs["Surface"])
        return
    look = LOOKS["parts"].get(model, {}).get(name, {})
    skin = nodes.new("ShaderNodeBsdfPrincipled")
    shine = look.get("shine", 15) / 100
    skin.inputs["Roughness"].default_value = 0.75 - 0.6 * shine
    skin.inputs["Metallic"].default_value = 0.25 * shine
    links.new(skin.outputs[0], out.inputs["Surface"])
    place = nodes.new("ShaderNodeTexCoord")

    def mixed(kind, amount, first, second):
        node = nodes.new("ShaderNodeMix")
        node.data_type, node.blend_type = "RGBA", kind
        for socket, value in ((node.inputs[0], amount), (node.inputs[6], first), (node.inputs[7], second)):
            if isinstance(value, (int, float, tuple)):
                socket.default_value = value
            else:
                links.new(value, socket)
        return node.outputs[2]

    paint = (*linear(colour), 1)
    if "texture" in look:
        # A grey picture laid on from three sides; middle grey leaves the colour as it is.
        laid, scaled = nodes.new("ShaderNodeTexImage"), nodes.new("ShaderNodeMapping")
        laid.image = picture(look["texture"])
        laid.image.colorspace_settings.name = "Non-Color"
        laid.projection, laid.projection_blend = "BOX", 0.1
        size = look.get("size", TEXTURES[look["texture"]]["size"])
        scaled.inputs["Scale"].default_value = (1 / size,) * 3
        links.new(place.outputs["Object"], scaled.inputs[0])
        links.new(scaled.outputs[0], laid.inputs[0])
        twice = mixed("ADD", 1.0, laid.outputs["Color"], laid.outputs["Color"])
        paint = mixed("MULTIPLY", look.get("strength", 100) / 100, paint, twice)
    for mark in LOOKS["marks"].get(model, []):
        if name not in mark.get("parts", [name]):
            continue
        # (Marks face up: the file's x to the left, z ahead, are the x and the -y of Blender.)
        x, _, z = mark["at"]
        across, along = mark["size"]
        turn = Matrix.Rotation(math.radians(mark.get("turn", 0)), 3, "Z")
        middle = turn @ Vector((-x / across, z / along, 0))
        laid, moved = nodes.new("ShaderNodeTexImage"), nodes.new("ShaderNodeMapping")
        laid.image, laid.extension = picture(mark["texture"]), "CLIP"
        moved.inputs["Scale"].default_value = (-1 / across, -1 / along, 1)
        moved.inputs["Rotation"].default_value = (0, 0, math.radians(mark.get("turn", 0)))
        moved.inputs["Location"].default_value = (0.5 - middle.x, 0.5 - middle.y, 0)
        links.new(place.outputs["Object"], moved.inputs[0])
        links.new(moved.outputs[0], laid.inputs[0])
        way, up, there = (nodes.new(kind) for kind in ("ShaderNodeSeparateXYZ", "ShaderNodeMath", "ShaderNodeMath"))
        links.new(place.outputs["Normal"], way.inputs[0])
        up.operation, up.inputs[1].default_value = "GREATER_THAN", 0.5
        there.operation = "MULTIPLY"
        links.new(way.outputs["Z"], up.inputs[0])
        links.new(up.outputs[0], there.inputs[0])
        links.new(laid.outputs["Alpha"], there.inputs[1])
        paint = mixed("MIX", there.outputs[0], paint, laid.outputs["Color"])
    if isinstance(paint, tuple):
        skin.inputs["Base Color"].default_value = paint
    else:
        links.new(paint, skin.inputs["Base Color"])


# ---- Where things are ----

def at(across, up, distance):
    """The point that is seen `across` and `up` the picture (each -1 to 1) at a distance from the eye."""
    return Vector((across * SPREAD * distance, distance, up * SPREAD * HEIGHT / WIDTH * distance))


def heading(place, way, bank=0.0, size=1.0):
    """The placing of a craft at `place` whose bow (the -y of a model) points along `way`, banked by degrees."""
    back = -Vector(way).normalized()
    side = back.cross(Vector((0, 0, 1))).normalized()
    turned = Matrix((side, back, side.cross(back))).transposed().to_4x4()
    return (Matrix.Translation(place) @ turned @ Matrix.Rotation(math.radians(bank), 4, "Y") @
            Matrix.Scale(size, 4))


def mesh(name, points, faces, material, placing):
    made = bpy.data.meshes.new(name)
    made.from_pydata(points, [], faces)
    made.materials.append(material)
    thing = bpy.data.objects.new(name, made)
    bpy.context.collection.objects.link(thing)
    thing.matrix_world = placing
    thing.visible_shadow = False
    return thing


def flame(place, half_wide, half_high, length, material):
    """A flame behind a nozzle, as wide as it is and narrower at its end; its own y runs from 0 to 1 along it."""
    sides, rings = 24, 8
    turn = 2 * math.pi / sides
    points = [(math.cos(i * turn) * (1 - 0.75 * j / rings), j / rings, math.sin(i * turn) * (1 - 0.75 * j / rings))
              for j in range(rings + 1) for i in range(sides)]
    faces = [(j * sides + i, j * sides + (i + 1) % sides, (j + 1) * sides + (i + 1) % sides, (j + 1) * sides + i)
             for j in range(rings) for i in range(sides)]
    thing = mesh("flame", points, faces, material, place @ Matrix.Diagonal((half_wide, length, half_high, 1)))
    for face in thing.data.polygons:
        face.use_smooth = True


def glow(place, size, material):
    """A round light that faces the eye."""
    turned = (-place).to_track_quat("Z", "Y").to_matrix().to_4x4()
    mesh("glow", [(-1, -1, 0), (1, -1, 0), (1, 1, 0), (-1, 1, 0)], [(0, 1, 2, 3)], material,
         Matrix.Translation(place) @ turned @ Matrix.Scale(size, 4))


def streak(start, end, wide, material):
    """A thin bar of light from one point to another."""
    way = end - start
    turned = way.to_track_quat("Y", "Z").to_matrix().to_4x4()
    points = [(x * wide, y, z * wide) for y in (0, 1) for x, z in ((-1, 0), (0, -1), (1, 0), (0, 1))]
    faces = [(i, (i + 1) % 4, 4 + (i + 1) % 4, 4 + i) for i in range(4)] + [(3, 2, 1, 0), (4, 5, 6, 7)]
    mesh("streak", points, faces, material,
         Matrix.Translation(start) @ turned @ Matrix.Diagonal((1, way.length, 1, 1)))


def craft(model, placing, fire, length):
    """Puts a model of the pack in the picture, with a flame `length` metres long behind each of its engines."""
    before = set(bpy.data.objects)
    bpy.ops.import_scene.gltf(filepath=os.path.join(ROOT, "models", model + ".glb"))
    for thing in set(bpy.data.objects) - before:
        if thing.type != "MESH":
            continue
        thing.matrix_world = placing
        nozzles = {}
        for face in thing.data.polygons:
            name = thing.data.materials[face.material_index].name.split(".")[0]
            corners = [thing.data.vertices[i].co for i in face.vertices]
            if name in ("burn", "ember") and face.normal.y > 0.9 and face.center.y > 0:
                nozzles.setdefault(face.center.x > 0, []).extend(corners)
        for corners in nozzles.values():
            low, high = (Vector(f(c[k] for c in corners) for k in range(3)) for f in (min, max))
            middle, half = (low + high) / 2, (high - low) / 2
            flame(placing @ Matrix.Translation(middle), half.x * 1.5, half.z * 1.5, length, fire)
            flame(placing @ Matrix.Translation(middle), half.x * 0.8, half.z * 0.8, length * 0.45, WHITE_FIRE)
            glow(placing @ (middle + Vector((0, 0.3, 0))), half.x * 3 * placing.median_scale, SOFT_FIRE)
        if model == "missile":
            flame(placing @ Matrix.Translation((0, 1.0, 0)), 0.14, 0.14, length, fire)
        for material in thing.data.materials:
            dress(material, model)


def blast(place, size):
    """A craft that has been hit: a fire of many lumps, sparks and pieces of its hull."""
    glow(place, size * 2.7, shining("blast_halo", (1.0, 0.42, 0.12), 0.6, "round"))
    lumps = [shining("blast_red", (0.95, 0.30, 0.10), 1.5, "round"),
             shining("blast_amber", (1.0, 0.62, 0.2), 1.6, "round"),
             shining("blast_white", (1.0, 0.92, 0.7), 2.0, "round")]
    for i in range(46):
        reach = DICE.random()
        way = Vector([DICE.gauss(0, 1) for _ in range(3)]).normalized() * size * reach
        kind = 2 if reach < 0.3 else 1 if reach < 0.65 else 0
        glow(place + way, size * (0.62 - 0.36 * reach) * DICE.uniform(0.6, 1.1), lumps[kind])
    hot = shining("spark", (1.0, 0.72, 0.36), 2.2)
    for _ in range(34):
        way = Vector([DICE.gauss(0, 1) for _ in range(3)]).normalized()
        near = size * DICE.uniform(0.9, 1.9)
        streak(place + way * near, place + way * (near + size * DICE.uniform(0.08, 0.3)), size * 0.009, hot)
    scrap = bpy.data.materials.new("scrap")
    scrap.use_nodes = True
    scrap.node_tree.nodes["Principled BSDF"].inputs["Base Color"].default_value = (*linear((0.40, 0.36, 0.38)), 1)
    for _ in range(16):
        way = Vector([DICE.gauss(0, 1) for _ in range(3)]).normalized() * size * DICE.uniform(0.8, 1.7)
        bpy.ops.mesh.primitive_cube_add(size=1, location=place + way, rotation=[DICE.uniform(0, 6) for _ in range(3)])
        piece = bpy.context.object
        piece.scale = [size * DICE.uniform(0.03, 0.13) for _ in range(3)]
        piece.data.materials.append(scrap)


def sun(way, colour, strength):
    light = bpy.data.lights.new("sun", "SUN")
    light.color, light.energy, light.angle = linear(colour), strength, 0.02
    lamp = bpy.data.objects.new("sun", light)
    lamp.rotation_euler = (-Vector(way)).to_track_quat("-Z", "Y").to_euler()
    bpy.context.collection.objects.link(lamp)


# ---- The picture ----

bpy.ops.object.select_all(action="SELECT")
bpy.ops.object.delete()

WHITE_FIRE = shining("white_fire", (1.0, 0.93, 0.74), 2.2, "along")
SOFT_FIRE = shining("soft_fire", (1.0, 0.60, 0.25), 0.7, "round")
AMBER_FIRE = shining("amber_fire", (1.0, 0.60, 0.22), 1.6, "along")
RED_FIRE = shining("red_fire", (1.0, 0.33, 0.14), 1.6, "along")
OUR_SHOT = shining("our_shot", (1.0, 0.86, 0.42), 2.4)
OUR_HALO = shining("our_halo", (1.0, 0.70, 0.25), 0.35, "round")
THEIR_SHOT = shining("their_shot", (1.0, 0.22, 0.14), 1.3)
THEIR_HALO = shining("their_halo", (1.0, 0.24, 0.12), 0.45, "round")


def shots(start, end, parts, long, wide, bar, halo):
    """Shots on their way from one point to another, each at one of `parts` of the way."""
    way = end - start
    for part in parts:
        middle = start + way * part
        streak(middle - way.normalized() * long / 2, middle + way.normalized() * long / 2, wide, bar)
        glow(middle, long * 0.7, halo)


courier = at(0.27, -0.20, 34)
leader = at(0.60, 0.52, 39)
stricken = at(0.02, 0.56, 72)
third = at(0.86, -0.10, 78)
craft("courier", heading(courier, (0.50, 0.72, 0.30), -24), AMBER_FIRE, 6.5)
craft("raider", heading(leader, courier - leader + Vector((-7, 0, 3)), 20), RED_FIRE, 5)
craft("raider", heading(stricken, (-0.7, -0.5, 0.15), 38), RED_FIRE, 4)
craft("raider", heading(third, (-0.8, -0.35, 0.1), -28), RED_FIRE, 6)
craft("dart", heading(at(-0.40, -0.36, 9.5), (0.62, 0.60, 0.42), -30), AMBER_FIRE, 0.9)
craft("dart", heading(at(0.78, -0.62, 14), (0.05, 0.8, 0.35), 18), AMBER_FIRE, 0.9)
hunter = at(-0.21, 0.24, 36)
craft("missile", heading(hunter, stricken - hunter, 0, 1.6), AMBER_FIRE, 3.0)
blast(stricken + Vector((4.2, 3, 0.8)), 3.6)

shots(courier + Vector((3.0, 4.4, 1.9)), leader + Vector((2.5, 0, -1.5)), (0.34, 0.66), 1.7, 0.07, OUR_SHOT, OUR_HALO)
for side in (-1, 1):
    shots(leader + Vector((side * 1.6, -4, -1.5)), courier + Vector((side * 1.6 - 7.5, 0, 4.5)), (0.3, 0.62), 1.9, 0.07,
          THEIR_SHOT, THEIR_HALO)

sun((-0.55, -0.62, 0.70), (1.0, 0.95, 0.86), 4.2)
sun((0.8, 0.5, -0.1), (0.42, 0.58, 1.0), 2.2)
world = bpy.data.worlds.new("dark")
world.use_nodes = True
world.node_tree.nodes["Background"].inputs[0].default_value = (0.10, 0.14, 0.26, 1)
world.node_tree.nodes["Background"].inputs[1].default_value = 0.35

view = bpy.data.cameras.new("eye")
view.sensor_width, view.lens = 36, 18 / SPREAD
view.clip_end = 1000
eye = bpy.data.objects.new("eye", view)
eye.rotation_euler = (math.pi / 2, 0, 0)
bpy.context.collection.objects.link(eye)

scene = bpy.context.scene
scene.camera, scene.world = eye, world
scene.render.engine, scene.cycles.device = "CYCLES", "CPU"
scene.cycles.samples, scene.cycles.seed = SAMPLES, 1
scene.cycles.use_denoising = False
scene.cycles.transparent_max_bounces = 128
scene.render.film_transparent = True
scene.render.resolution_x, scene.render.resolution_y = WIDTH * LARGER, HEIGHT * LARGER
scene.render.resolution_percentage = 100
scene.render.image_settings.file_format = "OPEN_EXR"
scene.render.image_settings.color_mode = "RGBA"
with tempfile.TemporaryDirectory(dir=HERE) as work:
    scene.render.filepath = os.path.join(work, "title.exr")
    bpy.ops.render.render(write_still=True)
    drawn = bpy.data.images.load(scene.render.filepath)
    light = numpy.array(drawn.pixels[:], dtype=numpy.float64).reshape(HEIGHT * LARGER, WIDTH * LARGER, 4)[::-1]
light = light.reshape(HEIGHT, LARGER, WIDTH, LARGER, 4).mean(axis=(1, 3))


def sky():
    """The stars and a little haze behind them, in linear light."""
    dice = numpy.random.RandomState(11)
    haze = numpy.zeros((HEIGHT, WIDTH))
    ys, xs = numpy.mgrid[0:HEIGHT, 0:WIDTH]
    for cells, weight in ((3, 0.5), (6, 0.27), (12, 0.15), (24, 0.08)):
        knots = dice.rand(cells + 2, 2 * cells + 2)
        y, x = ys * cells / HEIGHT, xs * 2 * cells / WIDTH
        j, i = y.astype(int), x.astype(int)
        v, u = ((t - t.astype(int)) for t in (y, x))
        v, u = v * v * (3 - 2 * v), u * u * (3 - 2 * u)
        haze += weight * ((knots[j, i] * (1 - u) + knots[j, i + 1] * u) * (1 - v) +
                          (knots[j + 1, i] * (1 - u) + knots[j + 1, i + 1] * u) * v)
    # (A band of it from the lower left to the upper right; the menu's side stays the darkest.)
    band = numpy.exp(-(((ys / HEIGHT - 0.95) + 0.85 * xs / WIDTH) / 0.33) ** 2)
    thick = numpy.clip(haze - 0.36, 0, 1) * 2.2 * band * numpy.clip(xs / WIDTH * 1.5, 0.15, 1)
    ground = numpy.array(linear((0.035, 0.050, 0.085)))
    out = ground + thick[..., None] * numpy.array(linear((0.17, 0.26, 0.50)))
    for _ in range(620):
        y, x, bright = dice.randint(HEIGHT), dice.randint(WIDTH), dice.rand() ** 5
        tint = numpy.array([(1.0, 0.86, 0.68), (0.72, 0.84, 1.0), (1.0, 1.0, 1.0)][dice.randint(3)])
        out[y, x] += tint * (0.05 + 0.85 * bright)
        if bright > 0.55:
            for dy, dx in ((0, 1), (1, 0), (0, -1), (-1, 0)):
                if 0 <= y + dy < HEIGHT and 0 <= x + dx < WIDTH:
                    out[y + dy, x + dx] += tint * 0.16 * bright
    return out


light = light[..., :3] + sky() * (1 - numpy.clip(light[..., 3:], 0, 1))
light = numpy.clip(light, 0, 1)
shown = numpy.where(light <= 0.0031308, light * 12.92, 1.055 * light ** (1 / 2.4) - 0.055) * 255

table = palette.table()
# (The scenic colours, and those of the drawn parts for their greys and reds. From 240 on, the entries are the
# program's.)
slots = list(range(palette.SCENIC_SLOTS[0], 240))
colours = numpy.array([table[s] for s in slots], dtype=numpy.float64)
weights = numpy.array([2.0, 3.0, 1.0])
left = numpy.zeros((HEIGHT + 1, WIDTH + 2, 3))
rows = []
for y in range(HEIGHT):
    row = []
    for x in range(WIDTH):
        want = shown[y, x] + left[y, x + 1]
        best = int(numpy.argmin(((colours - want) ** 2 * weights).sum(axis=1)))
        row.append(slots[best])
        # (Half of the error is handed on: all of it would cover the picture with grain.)
        error = numpy.clip(want - colours[best], -40, 40) * 0.5
        left[y, x + 2] += error * 7 / 16
        left[y + 1, x] += error * 3 / 16
        left[y + 1, x + 1] += error * 5 / 16
        left[y + 1, x + 2] += error * 1 / 16
    rows.append(row)
pngio.write_indexed(os.path.join(ROOT, "pictures", "title.png"), WIDTH, HEIGHT, rows, table)
print("wrote pictures/title.png")
