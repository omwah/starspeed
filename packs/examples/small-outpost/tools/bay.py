"""Draws the picture of the bay, pictures/bay.png, from the pack's own models. Runs in Blender 4.2 or later:

    blender -b --factory-startup --python tools/bay.py

The camera here and the one in rooms/bay.json are the same one, so that the people who walk in the room stand in the
picture as if they had been drawn with it. It looks DOWN degrees down from HIGH metres over the floor and takes in WIDE
degrees. A metre on the floor is so many pixels large where the picture is at the row y:

    focal = 640 / tan(WIDE / 2)
    pixels = focal / HIGH * (sin(DOWN) + (y - 360) / focal * cos(DOWN))

which is a straight line of y: the room's "scale". The script prints what rooms/bay.json needs, the outline of the crates
that people walk behind too.
"""
import math
import os

import bpy
from mathutils import Vector

HERE = os.path.dirname(os.path.abspath(__file__))
PACK = os.path.dirname(HERE)
SIZE = (1280, 720)
DOWN, WIDE, HIGH = 20, 44, 5.8
UNIT = 24  # a metre, in the units of the scenes
ROBOT = 11  # the scale of the robots in models/ships.json: half as tall as the officer
WALL = 9.5  # how far off the wall at the back is


def colour(name, rgb, light=0, rough=0.7):
    made = bpy.data.materials.new(name)
    made.use_nodes = True
    shown = made.node_tree.nodes["Principled BSDF"]
    shown.inputs["Base Color"].default_value = [*rgb, 1]
    shown.inputs["Roughness"].default_value = rough
    if light:
        shown.inputs["Emission Color"].default_value = [*rgb, 1]
        shown.inputs["Emission Strength"].default_value = light
    return made


def box(at, size, material, bevel=0.03):
    """A box that stands on the floor at `at` (or as high as its third number says)."""
    bpy.ops.mesh.primitive_cube_add(size=1, location=(at[0], at[1], at[2] + size[2] / 2))
    made = bpy.context.object
    made.scale = size
    bpy.ops.object.transform_apply(location=False, rotation=False, scale=True)
    if bevel:
        edge = made.modifiers.new("edge", "BEVEL")
        edge.width, edge.segments = bevel, 2
    made.data.materials.append(material)
    return made


def model(name, at, turn=0, size=1):
    """One of the pack's models, its front to the viewer, turned to the right by `turn` degrees."""
    before = set(bpy.data.objects)
    bpy.ops.import_scene.gltf(filepath=os.path.join(PACK, "models", name + ".glb"))
    new = [o for o in bpy.data.objects if o not in before]
    for one in new:
        one.animation_data_clear()
    top = [o for o in new if o.parent is None]
    holder = bpy.data.objects.new(name, None)
    bpy.context.scene.collection.objects.link(holder)
    for one in top:
        one.parent = holder
    holder.location, holder.scale = at, (size, size, size)
    holder.rotation_euler = (0, 0, math.radians(turn))
    return [o for o in new if o.type == "MESH"]


def seen(points, camera):
    """Where places are on the picture, in pixels."""
    out, focal = [], SIZE[0] / 2 / math.tan(math.radians(WIDE / 2))
    for p in points:
        x, y, z = camera.matrix_world.inverted() @ Vector(p)
        out.append((round(SIZE[0] / 2 + x / -z * focal), round(SIZE[1] / 2 - y / -z * focal)))
    return out


def main():
    bpy.ops.wm.read_factory_settings(use_empty=True)
    scene = bpy.context.scene
    steel, dark = colour("steel", (.20, .23, .29)), colour("dark", (.075, .085, .11))
    plate, seam = colour("plate", (.17, .19, .23), rough=.45), colour("seam", (.05, .055, .07))
    orange, lamp = colour("orange", (.55, .16, .04)), colour("lamp", (1, .86, .62), 3)
    blue = colour("blue", (.06, .25, .6), 1.5)

    # The floor: plates with a gap between them.
    box((0, 6, -.3), (30, 30, .2), seam, 0)
    for i in range(-7, 8):
        for j in range(0, 8):
            box((i * 1.5, j * 1.5 - .4, -.1), (1.46, 1.46, .1), plate, .012)
    # The wall at the back, with ribs, a band and lamps.
    box((0, WALL + .3, 0), (30, .4, 6), dark, 0)
    for i in range(-7, 7):
        box((i * 1.5 + .75, WALL + .06, 1.05), (1.38, .12, 1.9), steel)
        box((i * 1.5 + .75, WALL + .06, 3.05), (1.38, .12, 1.9), steel)
        box((i * 1.5, WALL - .05, 0), (.16, .3, 6), dark)
    box((0, WALL, .1), (30, .14, .28), orange)
    for x in (-5.2, 0, 5.2):
        box((x, WALL - .1, 3.72), (1.6, .12, .1), lamp, .01)
    model("base_airlock", (-3.7, WALL - .7, 0), 0, .7)
    box((2.25, WALL - .25, 1.3), (1.9, .1, 1), blue, .02)
    box((2.25, WALL - .28, 1.2), (2.1, .16, .1), dark)
    # What stands about: crates on the right that people walk behind, and a light on the left.
    crates = []
    for at, turn, size in (((2.9, 5.6, 0), 12, .42), ((3.95, 5.7, 0), -8, .42), ((3.4, 5.6, .66), 30, .34)):
        crates += model("cargo_crate", at, turn, size)
    model("repair_bot", (-4.1, 6.0, 0), 60, ROBOT / UNIT)

    eye = bpy.data.cameras.new("eye")
    eye.sensor_fit, eye.angle = "HORIZONTAL", math.radians(WIDE)
    camera = bpy.data.objects.new("eye", eye)
    scene.collection.objects.link(camera)
    camera.location = (0, -6, HIGH)
    camera.rotation_euler = (math.radians(90 - DOWN), 0, 0)
    scene.camera = camera
    bpy.context.view_layer.update()

    def light(kind, at, watts, rgb, size, aim):
        made = bpy.data.lights.new(kind, "AREA")
        made.energy, made.color, made.size = watts, rgb, size
        o = bpy.data.objects.new(kind, made)
        o.location = at
        o.rotation_euler = (Vector(aim) - Vector(at)).to_track_quat("-Z", "Y").to_euler()
        scene.collection.objects.link(o)

    light("key", (-5, -1, 7), 420, (1, .95, .86), 3, (0, 5, 0))
    light("fill", (6, 2, 6), 160, (.7, .82, 1), 4, (0, 6, 0))
    light("back", (0, 7, 5.5), 120, (1, .85, .65), 3, (0, 8.5, 0))
    world = bpy.data.worlds.new("world")
    world.use_nodes = True
    world.node_tree.nodes["Background"].inputs[0].default_value = (.05, .06, .08, 1)
    scene.world = world

    scene.render.engine = "CYCLES"
    scene.cycles.samples, scene.cycles.use_denoising, scene.cycles.seed = 96, True, 1
    scene.render.resolution_x, scene.render.resolution_y = SIZE
    scene.view_settings.view_transform = "Standard"
    scene.render.image_settings.file_format, scene.render.image_settings.color_mode = "PNG", "RGB"
    scene.render.image_settings.compression = 100
    scene.render.filepath = os.path.join(PACK, "pictures", "bay.png")
    bpy.ops.render.render(write_still=True)

    focal = SIZE[0] / 2 / math.tan(math.radians(WIDE / 2))

    def metre(y):
        return focal / HIGH * (math.sin(math.radians(DOWN)) + (y - SIZE[1] / 2) / focal * math.cos(math.radians(DOWN)))

    def row(away):
        return seen([(0, away, 0)], camera)[0][1]

    usual = metre(500)
    print('"camera": {"down": %d, "wide": %d, "scale": %d, "walk": "floor"}' % (DOWN, WIDE, round(usual / UNIT * 100)))
    for y in (row(8.6), row(3.6)):
        print("scale at y %d: %.1f per cent" % (y, metre(y) / usual * 100))
    corners = []
    for one in crates:
        corners += seen([one.matrix_world @ v.co for v in one.data.vertices], camera)
    hull = []
    for points in (sorted(set(corners)), sorted(set(corners), reverse=True)):
        half = []
        for p in points:
            while len(half) > 1 and ((half[-1][0] - half[-2][0]) * (p[1] - half[-2][1])
                                     - (half[-1][1] - half[-2][1]) * (p[0] - half[-2][0])) <= 0:
                half.pop()
            half.append(p)
        hull += half[:-1]
    print("the crates:", [list(p) for p in hull])
    for name, at in (("airlock", (-3.7, WALL - 1.4, 0)), ("screen", (2.25, WALL - .1, 1.3)), ("bot", (-4.1, 6.0, 0))):
        print(name, seen([at], camera)[0])


main()
