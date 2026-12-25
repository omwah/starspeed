"""Builds the world the ark lies at: dry and bare, pale plains and sands with dark uplands over two fifths of it, pale
dust along its parallels, and one long dry rift with two arms.

    harbour_world.py <game dir>
    harbour_world.py --page <build dir>     # before Blender renders Harbour's page

Writes <game dir>/models/harbour_world.glb, Harbour's world in the set `bodies` (tools/bodies3d.py writes the list),
and harbour_world_ball.png, the picture the game paints it from.
The second writes <build dir>/harbour_world.npz, the same ground on a ball cut finer, for Harbour's page
(tools/systems.py) and the window of the bridge (tools/bridge_room.py). It is made as the world the ark is bound
for is (tools/far_world.py: a round ball of small triangles, each of one ground, each ground a run of eight tones of
its own colours), from the same heights with their water gone: no sea, ice or cloud. The dark uplands are the
highest of tools/bodies.py's own noise for Harbour. No lamp is on it: its night side is dark. Standard library and
numpy; the same on every run.
"""
import math
import os
import sys

import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import bodies as B  # noqa: E402
import far_world as F  # noqa: E402

RADIUS = 0.76
# How often each edge of the twenty-sided solid is cut for the page's ball.
PAGE_CUT = 170
# How far down the rift lies, of the radius.
RIFT_DEPTH = 0.985
# How high the ground is where the dark uplands begin (the higher, the fewer), and where they are darkest.
UPLAND, UPLAND_DEEP = 0.55, 0.60
GROUNDS = {"basin": (206, 160, 98), "plain": (222, 178, 112), "pale": (236, 200, 138), "sand": (214, 166, 108),
           "land": (172, 108, 64), "high": (122, 72, 50), "upland": (150, 88, 50), "upland_deep": (112, 64, 40),
           "rift": (52, 34, 34), "dust": (240, 212, 160)}
# The rift and its two arms: from, to, how wide, and how far and how finely each winds.
CUTS = (((-0.95, 0.42, 0.35), (0.95, 0.30, 0.45), 0.030, 0.16, 2.2),
        ((0.12, 0.62, 0.78), (0.30, -0.25, 0.93), 0.020, 0.10, 3.1),
        ((-0.40, 0.66, 0.66), (-0.62, -0.10, 0.80), 0.018, 0.10, 2.7))


def cut(noise, p, a, b, width, winds, fine):
    """How deep a winding cut from a to b is at each of p, from 0 to 1."""
    a, b = F.unit(np.array(a)), F.unit(np.array(b))
    across = F.unit(np.cross(a, b))
    along = F.unit(np.cross(across, a))
    off = p @ across + winds * noise.sum(p, 3, fine)
    at, length = np.arctan2(p @ along, p @ a), math.acos(float(a @ b))
    taper = np.minimum(1, np.minimum(at, length - at) / 0.12 + 0.15)
    inside = (at >= 0) & (at <= length)
    return np.where(inside, np.maximum(0, 1 - np.abs(off) / (width * np.where(inside, taper, 1))), 0)


def ground_of(faces):
    """What each face is of, by its name in GROUNDS."""
    return ground_at(F.unit(faces.sum(axis=1)))


def ground_at(p):
    """What the ball is of at each of the places p (N x 3, of length 1), by its name in GROUNDS."""
    noise, warp, cloud = F.Noise(F.SEED), F.Noise(F.SEED + 1), F.Noise(F.SEED + 2)
    bent = np.stack([warp.sum(p + shift, 3, 2.0) for shift in ((0, 0, 0), (3, 0, 0), (0, 3, 0))], axis=1)
    height = noise.sum(p + bent * 0.35, 6, 1.6) * 1.9
    names = np.array(["basin", "plain", "pale", "sand", "land", "high"])
    made = names[np.searchsorted((-0.25, 0.08, 0.16, 0.25, 0.62), height, side="right")].astype("<U12")
    drawn = p * (1.0, 2.6, 1.0) + 0.6 * warp.sum(p, 4, 3.1)[:, None]
    dust = (cloud.sum(drawn, 6, 1.9) * 1.7 > 0.42) & np.isin(made, ("plain", "pale", "sand"))
    made[dust] = "dust"
    c, seed = p.astype(np.float32), B.SEEDS["harbour"]
    high = B.fbm(c * 1.45 + 5, seed + 1, 4) + 0.12 * (B.fbm(c * 3.4 + 2, seed, 5) - 0.5)
    made[high > UPLAND] = "upland"
    made[high > UPLAND_DEEP] = "upland_deep"
    made[np.max([cut(noise, p, *one) for one in CUTS], axis=0) > 0.05] = "rift"
    return made


def page(build):
    """The page's ball, of radius 1: its points, its triangles and the ground of each, by its place in GROUNDS; and
    the radius the model's ball has."""
    faces = F.globe(PAGE_CUT)
    made = ground_of(faces)
    corners = np.round(faces * np.where(made == "rift", RIFT_DEPTH, 1.0)[:, None, None], 6).reshape(-1, 3)
    points, order = np.unique(corners, axis=0, return_inverse=True)
    names = list(GROUNDS)
    np.savez(os.path.join(build, "harbour_world.npz"), points=points, faces=order.reshape(-1, 3),
             grounds=np.searchsorted(sorted(names), made), names=np.array(sorted(names)),
             colours=np.array([GROUNDS[name] for name in sorted(names)]), radius=RADIUS)
    print("harbour_world.npz %d triangles" % len(faces))


def main():
    if sys.argv[1] == "--page":
        page(sys.argv[2])
        return
    faces = F.globe(F.CUT)
    made = ground_of(faces)
    runs = {name: [F.tone(rgb, shade) for shade in F.SHADES] for name, rgb in GROUNDS.items()}
    radii = {name: RADIUS * (RIFT_DEPTH if name == "rift" else 1) for name in GROUNDS}
    with open(os.path.join(sys.argv[1], "models", "harbour_world.glb"), "wb") as f:
        f.write(F.glb("harbour_world", faces, made, runs, radii))
    with open(os.path.join(sys.argv[1], "models", "harbour_world_ball.png"), "wb") as f:
        f.write(F.ball_picture(ground_at, runs))
    dark = np.isin(made, ("upland", "upland_deep")).mean()
    print("harbour_world %d triangles, %.1f %% dark: %s" % (
        len(faces), 100 * dark, ", ".join("%s %d" % (g, (made == g).sum()) for g in GROUNDS)))


if __name__ == "__main__":
    main()
