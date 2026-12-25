"""The suit locker on the ark's bridge, where the pilot's looks are changed: two sprites laid over the room's picture.

    blender --background --factory-startup --python tools/bridge_locker.py -- tools/build/locker all # its renders
    python3 tools/bridge_locker.py tools/build/locker .                                              # its sprites

It stands in the bridge of bridge_room.py (LOCKER there says where), in the same camera and light, and is kept out of
the room's own picture so that both of those (pictures/bridge_room.png and bridge_room_planet.png) stay as they are. The
renders are the room about it with the locker (`with.png`) and without it (`without.png`), and how much of each pixel is
the locker's (`body.png`). The sprites are

    sprites/bridge_locker          the locker, which whoever stands farther off is hidden by
    sprites/bridge_locker_floor    what it changes of the room about it, its shadow above all: under whoever walks there
"""
import json
import math
import os
import sys

sys.dont_write_bytecode = True
HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import bridge_room as room  # noqa: E402

R = math.radians
PART = (0, 440, 400, 520)      # the part of the room's picture that is rendered (x, y, w, h)
FAINT = 6                      # a change of light of fewer levels than this, of 255, is not kept
SPECK = 60                     # fewer changed points than this, alone, are not kept


def locker(M):
    """A tall steel cabinet with one glazed door, a suit hanging behind it and its helmet on the shelf over it."""
    import blend as B
    import bpy
    from blend import pal
    L = room.LOCKER
    w, d, h = L["w"], L["d"], L["h"]
    before = set(bpy.data.objects)
    shell = B.mat("locker_shell", pal("steel", 7), 0.5, 0.45, bump=0.2, bscale=24, wear=pal("steel", 4), wscale=3.0, wamount=0.58, grain=0.3)
    inside = B.mat("locker_inside", pal("steel", 9), 0.7, 0.1, grain=0.2)
    front, foot = -d / 2, 0.14
    # its carcass: a plinth, two sides, a back, a top
    B.box((0, 0.02, foot / 2), (w - 0.08, d - 0.1, foot), M["dark"], 0.02)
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
        B.box((0, front - 0.065, 0.27 + i * 0.085), (w - 0.42, 0.03, 0.035), M["dark"], 0.008, rot=(R(-25), 0, 0))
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
    return made


def render(out):
    import blend as B
    import bpy
    import rooms
    out = os.path.abspath(out)
    B.reset(seed=sum(b"bridge_locker"))
    rooms.use_gpu()
    room.shell()
    room.desk(room._materials())

    def picture(name, clear=False):
        B.render(os.path.join(out, name + ".png"), room.WIDTH, room.HEIGHT, 256, clear, border=PART)
    picture("without")
    around = set(bpy.data.objects)
    locker(room._materials())
    picture("with")
    for o in around:                                     # (what stands before it still hides it)
        o.is_holdout = True
    picture("body", True)


def draw(src, game):
    import numpy as np
    from PIL import Image
    from scipy import ndimage

    import pictures
    import quantise as Q
    P = Q.pal()
    x, y, w, h = PART

    def load(name):
        """A render, where it is in the room's whole picture (the pattern the colours are mixed by is the whole's)."""
        rgba = np.zeros((room.HEIGHT, room.WIDTH, 4), dtype=np.float32)
        rgba[y:y + h, x:x + w] = Q.read_rgba(os.path.join(src, name + ".png"))
        return rgba

    there, gone = load("with"), load("without")
    body = load("body")[..., 3] >= 0.5
    even = [ndimage.uniform_filter(p[..., :3] * 255, (5, 5, 1)) for p in (there, gone)]
    changed = (np.abs(even[0] - even[1]).max(axis=-1) >= FAINT) & ~body
    near, count = ndimage.label(ndimage.binary_dilation(changed, iterations=4))
    if count:
        changed &= (ndimage.sum_labels(changed, near, np.arange(count + 1)) >= SPECK)[near]
    changed[:, x + w - 4:] = changed[:y + 4] = changed[y + h - 4:] = False       # (the filter's own edge)
    picture = pictures.as_the_room(there)
    for name, mask in (("bridge_locker", body), ("bridge_locker_floor", changed)):
        ys, xs = np.nonzero(mask)
        x0, x1, y0, y1 = xs.min(), xs.max() + 1, ys.min(), ys.max() + 1
        cut = np.where(mask, picture, 0)[y0:y1, x0:x1].astype(np.uint8)
        Q.write_indexed(os.path.join(game, "sprites", name + ".png"), cut, P)
        sheet = {"format": 1, "sheet": name + ".png",
                 "frames": [{"cut": [0, 0, int(x1 - x0), int(y1 - y0)], "origin": [-int(x0), -int(y0)], "ticks": 70}],
                 "tags": {"idle": {"from": 0, "to": 0}}, "hit": "box"}
        with open(os.path.join(game, "sprites", name + ".json"), "w", encoding="utf-8") as f:
            f.write(room.text(sheet) + "\n")
        print(name, cut.shape[::-1], "at", (int(x0), int(y0)))
    # (To look at: what the render without it has that the room's picture has not.)
    have = Q.to_rgb(Q.read_indexed(os.path.join(game, "pictures", "bridge_room.png")), P)[y:y + h, x:x + w]
    mine = Q.to_rgb(pictures.as_the_room(gone), P)[y:y + h, x:x + w]
    print("mean difference from the room's picture, of 255: %.2f" % np.abs(have.astype(float) - mine).mean())


if __name__ == "__main__":
    if "--" in sys.argv:
        render(sys.argv[sys.argv.index("--") + 1])
    else:
        draw(sys.argv[1], sys.argv[2])
