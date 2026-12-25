"""The hoist's call plate on the cockpit's left pillar, painted on the cockpit's picture as it stands.

    blender --background --factory-startup --python tools/cockpit_hoist.py -- tools/build/hoist all # its renders
    python3 tools/cockpit_hoist.py tools/build/hoist .                                              # pictures/cockpit.png

The plate is modelled with the rest of the cockpit (cockpit_art.py hoist_call, at places.py HOIST), so a render of the whole
picture has it too. This renders the pillar about it with the plate (`with.png`) and without it (`without.png`), and
paints only what differs, so that nothing else of the picture changes."""
import os
import sys

sys.dont_write_bytecode = True
HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import places  # noqa: E402

ROUND = 16                     # how far about the plate is rendered, in the picture's pixels
SHADOW = 4                     # and how far about it what it changes is kept
FAINT = 10                     # a change of light of fewer levels than this, of 255, is not kept


def part():
    x, y, w, h = places.HOIST
    left = max(0, x - ROUND)
    return left, y - ROUND, x + w + ROUND - left, h + 2 * ROUND


def render(out):
    import blend as B
    import cockpit_art
    import rooms
    out = os.path.abspath(out)
    for name, there in (("without", False), ("with", True)):
        B.reset(seed=sum(b"cockpit"))
        rooms.use_gpu()
        made = cockpit_art.cockpit(rooms.common_mats(), there)
        fine = made["width"] // 960
        B.render(os.path.join(out, name + ".png"), made["width"], made["height"], 256, made["clear"],
                 border=tuple(v * fine for v in part()))


def draw(src, game):
    import numpy as np

    import pictures
    import quantise as Q
    P = Q.pal()
    x, y, w, h = part()

    def load(name):
        """A render, where it is in the whole picture (the pattern the colours are mixed by is the whole's)."""
        rgba = np.zeros((540, 960, 4), dtype=np.float32)
        rgba[y:y + h, x:x + w] = Q.read_rgba(os.path.join(src, name + ".png"), (w, h))
        return rgba[..., :3]

    there, gone = load("with"), load("without")
    near = np.zeros((540, 960), dtype=bool)
    px, py, pw, ph = places.HOIST
    near[py - SHADOW:py + ph + SHADOW, px - SHADOW:px + pw + SHADOW] = True
    changed = near & (np.abs(there - gone).max(axis=-1) * 255 >= FAINT)
    path = os.path.join(game, "pictures", "cockpit.png")
    was = Q.read_indexed(path)
    idx = np.where(changed, Q.quantise(pictures.bloom(there, 0.8, 0.3), dither=0.03, p=P), was).astype(np.uint8)
    Q.write_indexed(path, idx, P)
    print("%d pixels painted, %d of them another colour now" % (changed.sum(), (idx != was).sum()))


if __name__ == "__main__":
    if "--" in sys.argv:
        render(sys.argv[sys.argv.index("--") + 1])
    else:
        draw(sys.argv[1], sys.argv[2])
