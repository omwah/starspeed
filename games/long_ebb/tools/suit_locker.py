"""The suit locker in the tug's airlock room, where the pilot's looks are changed: two sprites laid over the room's picture.

    blender --background --factory-startup --python tools/suit_locker.py -- tools/build/locker all # its renders
    python3 tools/suit_locker.py tools/build/locker .                                              # its sprites

It stands in the room of boarding_rooms.py (LOCKER there says where), in the same camera and light, and is kept out of
the room's own picture so that pictures/tug_lock_room.png stays as it is. The renders are the room with the locker
(`tug_lock_with.png`) and without it (`tug_lock_without.png`), and how much of each pixel is the locker's
(`body.png`). The sprites are in
full colour, with soft edges:

    sprites/suit_locker          the locker, which whoever stands farther off is hidden by
    sprites/suit_locker_floor    what it changes of the room about it, its shadow above all: under whoever walks there
"""
import json
import math
import os
import sys

sys.dont_write_bytecode = True
HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import boarding_rooms as way  # noqa: E402
import bridge_room as room  # noqa: E402

R = math.radians
PART = (1140, 280, 620, 540)    # the part of the room's picture that it may change (x, y, w, h)
FAINT = 6                      # a change of light of fewer levels than this, of 255, is not kept
SPECK = 60                     # fewer changed points than this, alone, are not kept


def locker(M):
    """A tall steel cabinet with one glazed door, a suit hanging behind it and its helmet on the shelf over it."""
    import blend as B
    import bpy
    from blend import pal
    L = way.LOCKER
    w, d, h = L["w"], L["d"], L["h"]
    before = set(bpy.data.objects)
    shell = B.mat("locker_shell", pal("steel", 7), 0.5, 0.45, bump=0.2, bscale=24, wear=pal("steel", 4), wscale=3.0, wamount=0.58, grain=0.3)
    inside = B.mat("locker_inside", pal("steel", 9), 0.7, 0.1, grain=0.2)
    front, foot = -d / 2, 0.14
    # its carcass: a plinth, two sides, a back, a top
    B.box((0, 0.02, foot / 2), (w - 0.08, d - 0.1, foot), M["gun_low"], 0.02)
    for s in (-1, 1):
        B.box((s * (w / 2 - 0.035), 0, foot + (h - foot) / 2), (0.07, d, h - foot), shell, 0.02)
        for z in (0.5, 1.35, 2.2):                       # the bands riveted round it
            B.box((s * (w / 2 + 0.005), 0, z), (0.03, d - 0.08, 0.07), M["trim"], 0.008)
    B.box((0, d / 2 - 0.03, foot + (h - foot) / 2), (w - 0.08, 0.06, h - foot), inside)
    B.box((0, 0, h - 0.05), (w + 0.05, d + 0.05, 0.12), M["trim"], 0.03)
    B.box((0, 0, foot + 0.03), (w - 0.1, d - 0.04, 0.06), shell, 0.01)
    # the door: a steel frame about a long pane, its lower part solid and louvred
    for s in (-1, 1):
        B.box((s * (w / 2 - 0.12), front - 0.03, foot + (h - foot) / 2 - 0.03), (0.13, 0.06, h - foot - 0.14), shell, 0.015)
    for z, high in ((h - 0.2, 0.13), (0.4, 0.44)):
        B.box((0, front - 0.027, z), (w - 0.3, 0.05, high), shell, 0.012)
    for i in range(4):
        B.box((0, front - 0.065, 0.27 + i * 0.085), (w - 0.42, 0.03, 0.035), M["gun_low"], 0.008, rot=(R(-25), 0, 0))
    for z in (0.55, h - 0.35):                           # its hinges, its handle and the plate over it
        B.cyl((-w / 2 + 0.05, front - 0.05, z), 0.035, 0.18, M["brass"], verts=16)
    B.cyl((w / 2 - 0.12, front - 0.12, 1.2), 0.022, 0.36, M["brass"], verts=16)
    for z in (1.05, 1.35):
        B.cyl((w / 2 - 0.12, front - 0.085, z), 0.018, 0.07, M["brass"], rot=(R(90), 0, 0), verts=12)
    B.box((0, front - 0.068, h - 0.2), (0.34, 0.02, 0.07), M["brass"], 0.008)
    pane = B.mat("locker_pane", pal("ice", 11), 0.05)
    next(n for n in pane.node_tree.nodes if n.type == "BSDF_PRINCIPLED").inputs["Alpha"].default_value = 0.1
    B.box((0, front - 0.02, 1.44), (w - 0.36, 0.015, 1.64), pane)
    # the suit, on a hanger under the shelf, and its helmet
    cloth = B.mat("locker_cloth", pal("vellid", 11), 0.85, bump=0.3, bscale=30, grain=0.25)
    seam = B.mat("locker_seam", pal("paint", 8), 0.7, grain=0.2)
    y = 0.02
    B.box((0, y, 1.86), (w - 0.14, d - 0.16, 0.035), M["trim"], 0.006)
    B.ball((0, y - 0.02, 2.06), 0.17, cloth, scale=(1, 1, 1.04), segs=32)
    B.ball((0, y - 0.085, 2.06), 0.135, B.mat("locker_visor", pal("steel", 3), 0.12, 0.6), scale=(1, 0.86, 0.8), segs=32)
    B.torus((0, y - 0.02, 1.91), 0.13, 0.025, M["brass"])
    B.cyl((0, y, 1.74), 0.012, 0.2, M["trim"], verts=8)
    B.torus((0, y, 1.64), 0.085, 0.024, M["brass"])
    B.ball((0, y, 1.4), 0.2, cloth, scale=(1.0, 0.62, 1.2), segs=32)
    B.ball((0, y, 1.13), 0.17, cloth, scale=(1.0, 0.62, 1.1), segs=32)
    B.box((0, y - 0.005, 1.1), (0.345, 0.225, 0.055), seam, 0.02)
    B.box((0, y - 0.125, 1.4), (0.14, 0.04, 0.12), seam, 0.015)
    for s in (-1, 1):
        B.tube([(s * 0.15, y, 1.52), (s * 0.235, y - 0.01, 1.4), (s * 0.255, y - 0.02, 1.2), (s * 0.25, y - 0.04, 0.98)], 0.062, cloth)
        B.torus((s * 0.25, y - 0.04, 0.98), 0.05, 0.02, seam)
        B.tube([(s * 0.085, y, 1.08), (s * 0.095, y, 0.86), (s * 0.095, y - 0.01, 0.6)], 0.085, cloth)
    B.lamp((0, front + 0.09, h - 0.26), 3.2, pal("glow", 28), radius=0.05)
    B.lamp((0, front + 0.06, 1.78), 3.4, pal("glow", 28), radius=0.06)
    made = set(bpy.data.objects) - before
    root = bpy.data.objects.new("locker", None)
    bpy.context.scene.collection.objects.link(root)
    for o in made:
        o.parent = root
    root.location, root.rotation_euler = (L["x"], L["y"], 0), (0, 0, R(L["turn"]))
    root.scale = [L["scale"]] * 3
    return made


def render(out):
    import blend as B
    import bpy
    import rooms
    out = os.path.abspath(out)
    B.reset(seed=sum(b"tug_lock"))
    rooms.use_gpu()
    way.tug_lock(0, False)

    def picture(name, clear=False):
        B.render(os.path.join(out, name + ".png"), room.WIDTH, room.HEIGHT, 256, clear)
    picture("tug_lock_without")
    around = set(bpy.data.objects)
    locker(way.tug_materials())
    picture("tug_lock_with")
    for o in around:                                     # (what stands before it still hides it)
        o.is_holdout = True
    picture("body", True)


def draw(src, game):
    import numpy as np
    from scipy import ndimage

    import boarding_clip as clip
    import full_colour as F
    import quantise as Q
    x, y, w, h = PART
    gone, unlit = clip.picture(src, "tug_lock_without")
    picture, lit = clip.picture(src, "tug_lock_with")
    body = Q.read_rgba(os.path.join(src, "body.png"))[..., 3]
    even = [ndimage.uniform_filter(p * 255, (5, 5, 1)) for p in (lit, unlit)]
    within = np.zeros(body.shape, bool)
    within[y:y + h, x:x + w] = True
    light = np.abs(even[0] - even[1]).max(axis=-1)
    changed = (light >= FAINT) & within
    near, count = ndimage.label(ndimage.binary_dilation(changed, iterations=4))
    if count:
        changed &= (ndimage.sum_labels(changed, near, np.arange(count + 1)) >= SPECK)[near]
    # (Under the locker itself what it changes is its shadow gone on, from the pixels about it.)
    own = body > 0.02
    near = ndimage.distance_transform_edt(own, return_distances=False, return_indices=True)
    about, share = picture[tuple(near)], (F.between(light, FAINT / 2, FAINT * 2) * changed)[tuple(near)]
    share *= ndimage.gaussian_filter((changed | (body >= 0.5)).astype(np.float32), 2)
    share *= ndimage.gaussian_filter(1 - F.between(ndimage.distance_transform_edt(body >= 0.5), 6, 12), 2) + (body < 0.5)
    for name, made in (("suit_locker", F.cut_out(picture, body, gone)), ("suit_locker_floor", F.over(about, np.clip(share, 0, 1)))):
        cut, x0, y0 = F.trimmed(made)
        y1, x1 = y0 + cut.shape[0], x0 + cut.shape[1]
        F.write(os.path.join(game, "sprites", name + ".png"), cut)
        sheet = {"format": 1, "sheet": name + ".png",
                 "frames": [{"cut": [0, 0, int(x1 - x0), int(y1 - y0)], "origin": [-int(x0), -int(y0)], "ticks": 70}],
                 "tags": {"idle": {"from": 0, "to": 0}}, "hit": "box"}
        with open(os.path.join(game, "sprites", name + ".json"), "w", encoding="utf-8") as f:
            f.write(room.text(sheet) + "\n")
        print(name, cut.shape[1::-1], "at", (int(x0), int(y0)))
    # (To look at: what the render without it has that the room's picture has not.)
    have = F.read_room(os.path.join(game, "pictures", "tug_lock_room.png"))[y:y + h, x:x + w]
    print("mean difference from the room's picture, of 255: %.2f" % (np.abs(have - gone[y:y + h, x:x + w]).mean() * 255))


if __name__ == "__main__":
    if "--" in sys.argv:
        render(sys.argv[sys.argv.index("--") + 1])
    else:
        draw(sys.argv[1], sys.argv[2])
