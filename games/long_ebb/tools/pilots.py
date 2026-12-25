"""Builds a pilot of the bridge: `figure` of the suit A, B or C (suit_a.py, suit_b.py, suit_c.py)."""
import importlib
import os
import sys

sys.dont_write_bytecode = True
HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import bpy  # noqa: E402


def gpu(samples):
    s = bpy.context.scene
    p = bpy.context.preferences.addons["cycles"].preferences
    p.compute_device_type = "CUDA"
    p.get_devices()
    for d in p.devices:
        d.use = d.type == "CUDA"
    s.cycles.device = "GPU"
    s.cycles.samples = samples
    s.cycles.use_adaptive_sampling = True
    s.cycles.adaptive_threshold = 0.02
    s.cycles.denoiser = "OPENIMAGEDENOISE"
    s.cycles.denoising_use_gpu = True
    s.render.use_persistent_data = True
    s.cycles.debug_bvh_type = 'DYNAMIC_BVH'
    s.render.image_settings.compression = 5
    s.render.threads = 8


def figure(which):
    """Builds a pilot under one empty (its feet at the origin), and returns the empty."""
    before = set(bpy.data.objects)
    importlib.import_module("suit_" + which.lower()).build()
    bpy.context.view_layer.update()
    root = bpy.data.objects.new("pilot", None)
    bpy.context.scene.collection.objects.link(root)
    for o in set(bpy.data.objects) - before:
        if o is not root and o.parent is None:
            o.parent = root
    return root
