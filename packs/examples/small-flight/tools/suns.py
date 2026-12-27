"""Renders the small picture of Ashgate's sun, pictures/suns/ashgate.png, with Blender.

    blender --background --factory-startup --python tools/suns.py

A ball that shines by itself, its surface a pattern of two noises between dark and bright reds, darker
towards its edge, on a clear ground. The star map (content/star_map.json) shows it.
"""
import os

import bpy

OUT = os.path.join(os.path.dirname(os.path.dirname(os.path.abspath(__file__))), "pictures", "suns", "ashgate.png")
SIDE = 128

bpy.ops.object.select_all(action="SELECT")
bpy.ops.object.delete()

bpy.ops.mesh.primitive_uv_sphere_add(segments=128, ring_count=64, radius=1)
ball = bpy.context.object
bpy.ops.object.shade_smooth()

mat = bpy.data.materials.new("sun")
mat.use_nodes = True
nodes, links = mat.node_tree.nodes, mat.node_tree.links
nodes.clear()
place = nodes.new("ShaderNodeTexCoord")
coarse = nodes.new("ShaderNodeTexNoise")
coarse.inputs["Scale"].default_value = 2.6
coarse.inputs["Detail"].default_value = 8
coarse.inputs["Distortion"].default_value = 1.4
links.new(place.outputs["Object"], coarse.inputs["Vector"])
ramp = nodes.new("ShaderNodeValToRGB")
stops = ramp.color_ramp.elements
stops[0].position, stops[0].color = 0.34, (0.16, 0.010, 0.004, 1)
stops[1].position, stops[1].color = 0.68, (1.0, 0.50, 0.12, 1)
middle = stops.new(0.52)
middle.color = (0.72, 0.085, 0.018, 1)
links.new(coarse.outputs["Fac"], ramp.inputs["Fac"])
# Darker towards the edge, as a sun's disc is.
edge = nodes.new("ShaderNodeLayerWeight")
edge.inputs["Blend"].default_value = 0.35
fall = nodes.new("ShaderNodeMapRange")
fall.inputs["From Min"].default_value, fall.inputs["From Max"].default_value = 0.0, 1.0
fall.inputs["To Min"].default_value, fall.inputs["To Max"].default_value = 1.35, 0.35
links.new(edge.outputs["Facing"], fall.inputs["Value"])
shine = nodes.new("ShaderNodeEmission")
links.new(ramp.outputs["Color"], shine.inputs["Color"])
links.new(fall.outputs["Result"], shine.inputs["Strength"])
out = nodes.new("ShaderNodeOutputMaterial")
links.new(shine.outputs["Emission"], out.inputs["Surface"])
ball.data.materials.append(mat)

camera = bpy.data.cameras.new("camera")
camera.type = "ORTHO"
camera.ortho_scale = 2.02
eye = bpy.data.objects.new("camera", camera)
eye.location = (0, -5, 0)
eye.rotation_euler = (1.5707963, 0, 0)
bpy.context.collection.objects.link(eye)

scene = bpy.context.scene
scene.camera = eye
scene.render.engine = "CYCLES"
scene.cycles.device = "CPU"
scene.cycles.samples = 64
scene.cycles.seed = 1
scene.render.film_transparent = True
scene.render.resolution_x = scene.render.resolution_y = SIDE
scene.render.resolution_percentage = 100
scene.render.image_settings.file_format = "PNG"
scene.render.image_settings.color_mode = "RGBA"
scene.view_settings.view_transform = "Standard"
scene.render.use_stamp = False
for field in ("date", "time", "frame", "scene", "camera", "filename", "render_time", "memory", "hostname"):
    if hasattr(scene.render, "use_stamp_" + field):
        setattr(scene.render, "use_stamp_" + field, False)
scene.render.filepath = OUT
bpy.ops.render.render(write_still=True)
