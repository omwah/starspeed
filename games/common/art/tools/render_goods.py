# Renders the built-in goods pictures. Run by make_art.py, inside Blender:
#   blender -b --factory-startup -P render_goods.py -- <kits folder> <output folder>
# Each picture is a model of one of Kenney's kits (kenney.nl, CC0), but for the rope and the letters, which are
# modelled here, seen from above and to one side by a level camera, on a clear ground.
import math
import os
import sys

import bpy
import mathutils

KITS, OUT = sys.argv[sys.argv.index("--") + 1:]
SURVIVAL = "Survival Kit/Models/GLB format/"
FOOD = "Food Kit/Models/GLB format/"
SPACE = "Space Kit/Models/GLTF format/"
MODELS = {
    "books": "Furniture Kit/Models/GLTF format/books.glb",
    "bottle": SURVIVAL + "bottle-large.glb",
    "bread": FOOD + "loaf-baguette.glb",
    "bucket": SURVIVAL + "bucket.glb",
    "canvas": SURVIVAL + "bedroll-packed.glb",
    "cheese": FOOD + "cheese.glb",
    "chest": SURVIVAL + "chest.glb",
    "coins": "Platformer Kit/Models/GLB format/coin-gold.glb",
    "crate": SURVIVAL + "box-large.glb",
    "crystal": SPACE + "rock_crystals.glb",
    "fish": SURVIVAL + "fish-large.glb",
    "fuel": SPACE + "barrel.glb",
    "hammer": SURVIVAL + "tool-hammer.glb",
    "lantern": "Holiday Kit/Models/GLB format/lantern.glb",
    "letters": None,
    "oil": FOOD + "bottle-oil.glb",
    "part": "Factory Kit/Models/GLB format/cog-a.glb",
    "planks": SURVIVAL + "resource-planks.glb",
    "rope": None,
    "stone": SURVIVAL + "resource-stone-large.glb",
    "tar": SURVIVAL + "barrel.glb",
}
# Which way the camera looks from, where it is not the usual way.
SEEN_FROM = {"letters": (-.2, -1.0, 1.3), "part": (-.4, -.5, 1.4)}


def material(name, colour):
    made = bpy.data.materials.new(name)
    made.use_nodes = True
    shader = made.node_tree.nodes["Principled BSDF"]
    shader.inputs["Base Color"].default_value = (*colour, 1)
    shader.inputs["Roughness"].default_value = .8
    return made


def ring(major, minor, z, of):
    bpy.ops.mesh.primitive_torus_add(major_radius=major, minor_radius=minor, location=(0, 0, z), major_segments=48)
    bpy.context.object.data.materials.append(of)
    bpy.ops.object.shade_smooth()


def slab(place, turn, size, of):
    bpy.ops.mesh.primitive_cube_add(size=1, location=place, rotation=(0, 0, turn))
    bpy.context.object.scale = size
    bpy.context.object.data.materials.append(of)


def model_rope():
    light, dark = material("light", (.55, .36, .16)), material("dark", (.40, .25, .10))
    for i in range(4):
        ring(.62 - (i % 2) * .03, .13, .13 + i * .2, dark if i % 2 == 0 else light)
    ring(.36, .12, .72, light)


def model_letters():
    paper, edge, wax = material("paper", (.80, .70, .50)), material("edge", (.62, .52, .34)), material("wax", (.55, .03, .03))
    for i in range(3):
        slab((.06 * i, .05 * i, .05 + .11 * i), .12 * i, (1.5, 1.0, .09), paper if i % 2 == 0 else edge)
    for side in (-1, 1):
        slab((.12 + .37 * side, .3, .33), .24 + .55 * side, (.85, .035, .02), edge)
    bpy.ops.mesh.primitive_cylinder_add(radius=.17, depth=.07, location=(.12, .08, .36))
    bpy.context.object.data.materials.append(wax)


for name, path in MODELS.items():
    bpy.ops.wm.read_factory_settings(use_empty=True)
    scene = bpy.context.scene
    if path:
        bpy.ops.import_scene.gltf(filepath=os.path.join(KITS, "3D assets", path))
    else:
        {"rope": model_rope, "letters": model_letters}[name]()
    bpy.context.view_layer.update()
    points = [o.matrix_world @ v.co for o in scene.objects if o.type == "MESH" for v in o.data.vertices]
    middle = mathutils.Vector([(min(p[i] for p in points) + max(p[i] for p in points)) / 2 for i in range(3)])
    camera = bpy.data.objects.new("camera", bpy.data.cameras.new("camera"))
    scene.collection.objects.link(camera)
    scene.camera = camera
    camera.data.type = "ORTHO"
    way = mathutils.Vector(SEEN_FROM.get(name, (-.75, -1.25, .85))).normalized()
    camera.location = middle + way * 20
    camera.rotation_euler = (-way).to_track_quat("-Z", "Y").to_euler()
    bpy.context.view_layer.update()
    seen = [camera.matrix_world.inverted() @ p for p in points]
    xs, ys = [p.x for p in seen], [p.y for p in seen]
    camera.location += camera.matrix_world.to_3x3() @ mathutils.Vector(((min(xs) + max(xs)) / 2, (min(ys) + max(ys)) / 2, 0))
    camera.data.ortho_scale = max(max(xs) - min(xs), max(ys) - min(ys)) * 1.06
    for turn, strength in (((40, 0, -50), 4.0), ((60, 0, 60), 1.4)):
        light = bpy.data.objects.new("sun", bpy.data.lights.new("sun", "SUN"))
        light.data.energy, light.data.angle = strength, .3
        light.rotation_euler = [math.radians(a) for a in turn]
        scene.collection.objects.link(light)
    world = bpy.data.worlds.new("world")
    scene.world = world
    world.use_nodes = True
    world.node_tree.nodes["Background"].inputs[0].default_value = (.6, .65, .8, 1)
    world.node_tree.nodes["Background"].inputs[1].default_value = .7
    scene.render.engine = "CYCLES"
    scene.cycles.samples, scene.cycles.seed, scene.cycles.device = 48, 1, "CPU"
    scene.render.threads_mode, scene.render.threads = "FIXED", 4
    scene.render.film_transparent = True
    scene.view_settings.view_transform = "Standard"
    scene.render.resolution_x = scene.render.resolution_y = 192
    scene.render.image_settings.color_mode = "RGBA"
    scene.render.filepath = os.path.join(OUT, name + ".png")
    bpy.ops.render.render(write_still=True)
