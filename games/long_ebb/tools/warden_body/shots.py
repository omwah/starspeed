"""Renders the human-sized Warden. blender ... --python shots.py -- <what> [options]"""
import importlib
import math
import os
import sys

sys.dont_write_bytecode = True
HERE = os.path.dirname(os.path.abspath(__file__))
sys.path[:0] = [HERE, os.path.join(HERE, "lib"), os.path.dirname(HERE)]
import bpy  # noqa: E402
import numpy as np  # noqa: E402
from mathutils import Matrix, Vector  # noqa: E402

import blend as B  # noqa: E402
from blend import pal  # noqa: E402

R = math.radians
OUT = os.path.join(HERE, "out")
SIZE = 2.45 / 1.85         # the room's units to a metre: a person is 2.45 of them tall there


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
    s.cycles.debug_bvh_type = "DYNAMIC_BVH"
    s.render.image_settings.compression = 5
    s.render.threads = 8


def studio(stands=((0, 0),), wide=False):
    """The pilots' own stand and lights (pilots.py), so that the figures can be compared."""
    floor = B.mat("floor", pal("steel", 3), .42, .35, bump=.15, bscale=40, grain=.3)
    edge = B.mat("edge", pal("steel", 9), .3, .9)
    for x, y in stands:
        r = .62 if not wide else .46
        B.cyl((x, y, -.03), r, .06, floor, verts=96, bevel=.008)
        B.torus((x, y, -.001), r - .02, .004, edge)
    B.box((0, 0, -.08), (30, 30, .04), B.mat("ground", (34, 37, 46), .9))
    B.world((30, 33, 42), 1.0)
    for x, _ in (stands if wide else ((0, 0),)):
        k = .33 if wide else 1.0
        B.lamp((x - 2.1, -2.9, 2.9), 300 * k, pal("glow", 30), kind="AREA", size=1.4, rot=(R(58), 0, R(-36)))
        B.lamp((x + 2.8, -1.8, 1.5), 110 * k, pal("warden", 13), kind="AREA", size=2.4, rot=(R(82), 0, R(57)))
        B.lamp((x + 1.7, 2.6, 2.7), 190 * k, pal("glow", 24), kind="AREA", size=1.0, rot=(R(-58), 0, R(-33)))
        B.lamp((x - 2.2, 2.2, 1.6), 70 * k, pal("signal", 13), kind="AREA", size=1.2, rot=(R(-80), 0, R(45)))
    c = B.box((0, -2.6, 4.2), (5.0, 1.6, .02), B.glow("card", pal("warden", 13), .55), rot=(R(-50), 0, 0))
    c.visible_camera = c.visible_diffuse = False
    return B.camera((0, -5.6, 1.28), look=(0, 0, .925), lens=93)


def pilot(which):
    before = set(bpy.data.objects)
    importlib.import_module("suit_" + which.lower()).build()
    bpy.context.view_layer.update()
    root = bpy.data.objects.new("pilot", None)
    bpy.context.scene.collection.objects.link(root)
    for o in set(bpy.data.objects) - before:
        if o is not root and o.parent is None:
            o.parent = root
    bpy.context.view_layer.update()
    return root


def tallest(root):
    """The height of the highest point of a figure."""
    bpy.context.view_layer.update()
    dg = bpy.context.evaluated_depsgraph_get()
    hi = (-9, "")
    for o in root.children_recursive:
        if o.type in ("MESH", "CURVE") and not o.hide_render:
            e = o.evaluated_get(dg)
            me = e.to_mesh()
            if len(me.vertices):
                hi = max(hi, (max((e.matrix_world @ v.co).z for v in me.vertices), o.name))
            e.to_mesh_clear()
    return hi


def shoot(path, w=None, h=None):
    s = bpy.context.scene
    if w:
        s.render.resolution_x, s.render.resolution_y = w, h
    s.render.filepath = path
    bpy.ops.render.render(write_still=True)


def main():
    a = sys.argv[sys.argv.index("--") + 1:]
    what = a[0]
    B.reset(1)
    import figure as F
    import poses as Q
    if what in ("still", "turn", "close"):
        cam = studio()
        W = F.Warden()
        import time
        t0 = time.time()
        W.settle(Q.POSES[a[2]] if what != "turn" and len(a) > 2 else Q.STAND)
        print("NOTE settle", time.time() - t0)
        print("NOTE tall", tallest(W.root))
        gpu(48)
        if what == "still":
            for d in [int(v) for v in a[1].split(",")]:
                W.root.rotation_euler.z = R(d)
                shoot(os.path.join(OUT, "still_%s_%d.png" % (a[2] if len(a) > 2 else "stand", d)), 900, 1080)
        elif what == "close":                                   # close <angles> <pose> <height> <metres high>
            z, m = float(a[3]), float(a[4])
            cam.location, cam.rotation_euler = (0, -5.6, z + .1), (R(89), 0, 0)
            cam.data.lens = 36 * 5.6 / m
            for d in [int(v) for v in a[1].split(",")]:
                W.root.rotation_euler.z = R(d)
                shoot(os.path.join(OUT, "close_%s_%d.png" % (a[2], d)), 1000, 1000)
        else:
            gpu(64)
            cam.data.sensor_fit, cam.data.sensor_height = "VERTICAL", 36.0
            os.makedirs(os.path.join(OUT, "turn"), exist_ok=True)
            for i in range(0, 144, int(a[1]) if len(a) > 1 else 1):
                f = os.path.join(OUT, "turn", "%04d.png" % i)
                if not os.path.exists(f):
                    W.pose(Q.idle(i / 24.0, 6.0))
                    W.root.rotation_euler.z = 2 * math.pi * i / 144
                    shoot(f, 1920, 1080)
        return
    Q.more(what, a, globals())


if __name__ == "__main__":
    main()
