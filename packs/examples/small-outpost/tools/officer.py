"""Writes models/officer.glb: a character whose face has shapes, from Dawn to Dusk Games' Anime Female Adventurer (CC0
1.0, https://dawn-to-dusk-games.itch.io/3d-anime-female-adventurer). Runs in Blender 4.2 or later, with the folder
`Model` of the download (too large to keep here):

    blender -b --factory-startup --python tools/officer.py -- <folder of the download>/Model

The points, the joints and the shapes are as they were; the shapes the pack does not use and the colours of the points are
left out, the face is a mesh of its own, and the pictures are made smaller. Three clips come with it: Idle, as the maker
moved the joints, with a blink that moves the shapes of the eyes, HandOnHip, and Walk, which stays on its spot.
"""
import os
import sys

import bpy

FROM = sys.argv[sys.argv.index("--") + 1]
TO = os.path.join(os.path.dirname(os.path.dirname(os.path.abspath(__file__))), "models", "officer.glb")
# The shapes that are kept, and what they are called in the game.
SHAPES = {"Mouth_Open": "mouth_open", "Mouth_Oh": "mouth_round", "Mouth_Smile_01": "smile", "Mouth_Smile_02": "grin",
          "Mouth_Sad_01": "frown", "LeftEye_Close": "blink_left", "RightEye_Close": "blink_right",
          "Eyes_Surprised_02": "eyes_wide", "Eyes_Smile_01": "eyes_smile", "Eyes_Left": "look_left",
          "Eyes_Right": "look_right"}
# The maker's surprised looks make the iris small, which reads as a fright whatever is said. Of these shapes the lids
# and the skin move as the maker has them, and the eyes stay as they are.
LIDS_ALONE = ["eyes_wide"]
# The picture of each material, and how wide and tall it is made.
PICTURES = {"Body": ("Body_Base.png", 256), "Head": ("Head_Base.png", 512), "Eyes": ("Eye_Base.png", 256),
            "Hair": ("Hair_Base.png", 256), "Outfit_02": ("Outfit_02_Base.png", 512)}
CLIPS = {"Idle": "Unarmed_Idle.fbx", "HandOnHip": "Unarmed_HandOnHip.fbx", "Walk": "Unarmed_Walk.fbx"}
BLINKS = [14, 45]  # the frames of Idle where the eyes are shut
SHUT = 1.3  # how far the lids come down in a blink: over their whole way, so that wide eyes shut too


def load(path):
    """Imports a file, and returns what it added."""
    before = set(bpy.data.objects)
    bpy.ops.import_scene.fbx(filepath=os.path.join(FROM, path))
    return [o for o in bpy.data.objects if o not in before]


def plain(material):
    """Has the material be its picture, made smaller, and nothing else."""
    name, size = PICTURES[material.name]
    picture = bpy.data.images.load(os.path.join(FROM, "Textures/Character", name))
    picture.scale(size, size)
    picture.pack()
    material.use_nodes = True
    nodes, links = material.node_tree.nodes, material.node_tree.links
    nodes.clear()
    shown, out, read = (nodes.new("ShaderNode" + kind) for kind in ("BsdfPrincipled", "OutputMaterial", "TexImage"))
    read.image = picture
    shown.inputs["Roughness"].default_value = 0.9
    links.new(read.outputs["Color"], shown.inputs["Base Color"])
    links.new(shown.outputs["BSDF"], out.inputs["Surface"])


def split_face(body):
    """Makes the faces of the head, the eyes and the hair under them a mesh of their own, and returns it."""
    bpy.ops.object.select_all(action="DESELECT")
    body.select_set(True)
    bpy.context.view_layer.objects.active = body
    face = {i for i, m in enumerate(body.data.materials) if m.name != "Body"}
    for part in (body.data.vertices, body.data.edges):
        part.foreach_set("select", [False] * len(part))
    for polygon in body.data.polygons:
        polygon.select = polygon.material_index in face
    bpy.ops.object.mode_set(mode="EDIT")
    bpy.ops.mesh.select_mode(type="FACE")
    bpy.ops.mesh.separate(type="SELECTED")
    bpy.ops.object.mode_set(mode="OBJECT")
    made = next(o for o in bpy.context.selected_objects if o != body)
    made.name = made.data.name = "Face"
    body.shape_key_clear()
    return made


def strip_of(owner, action, name, start):
    """Puts the action on a track called `name`, from the frame `start` on: those of one name become one clip."""
    data = owner.animation_data or owner.animation_data_create()
    data.action = None
    track = data.nla_tracks.new()
    track.name = name
    track.strips.new(name, start, action)


bpy.ops.wm.read_factory_settings(use_empty=True)
bpy.context.scene.render.fps = 30
model = load("Meshes/Character/AnimeFemaleAdventurer_Outfit_02.fbx")
skeleton = next(o for o in model if o.type == "ARMATURE")
skeleton.name = "officer"
for material in {m for o in model if o.type == "MESH" for m in o.data.materials}:
    plain(material)
for o in model:
    # (Colours of the points that a tool of the maker's left there, which its own pictures do without.)
    while o.type == "MESH" and o.data.color_attributes:
        o.data.color_attributes.remove(o.data.color_attributes[0])
face = split_face(next(o for o in model if o.name == "Body"))
keys = face.data.shape_keys.key_blocks
for key in list(keys)[1:]:
    if key.name in SHAPES:
        key.name = SHAPES[key.name]
    else:
        face.shape_key_remove(key)
eyes = {v for p in face.data.polygons if face.data.materials[p.material_index].name == "Eyes" for v in p.vertices}
for key in LIDS_ALONE:
    for v in eyes:
        keys[key].data[v].co = keys[0].data[v].co

for clip, path in CLIPS.items():
    added = load("Animations/" + path)
    action = next(o for o in added if o.type == "ARMATURE").animation_data.action
    for o in added:
        bpy.data.objects.remove(o)
    # (Walk goes round with no pause, so that it begins at the time 0. Idle goes with the frames of BLINKS.)
    strip_of(skeleton, action, clip, 0 if clip == "Walk" else int(action.frame_range[0]))
for frame in BLINKS:
    for key in ("blink_left", "blink_right"):
        keys[key].slider_max = SHUT
        for at, level in ((frame - 3, 0), (frame, SHUT), (frame + 1, SHUT), (frame + 4, 0)):
            keys[key].value = level
            keys[key].keyframe_insert("value", frame=at)
blink = face.data.shape_keys.animation_data.action
strip_of(face.data.shape_keys, blink, "Idle", int(blink.frame_range[0]))
for key in list(keys)[1:]:
    key.value = 0

# (The maker has the character look along -Y; the game's models look along +Y.)
skeleton.rotation_mode = "XYZ"
skeleton.rotation_euler.z += 3.141592653589793
bpy.ops.export_scene.gltf(filepath=TO, export_format="GLB", export_animation_mode="NLA_TRACKS", export_yup=True,
                          export_morph=True, export_morph_normal=True, export_morph_animation=True,
                          export_try_sparse_sk=True, export_optimize_animation_size=True, export_image_format="AUTO",
                          export_lights=False, export_cameras=False, export_tangents=False)
print("wrote", TO, os.path.getsize(TO))
