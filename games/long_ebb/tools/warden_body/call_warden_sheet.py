"""Makes the sprite of the Warden in a talk or a call of the frames call_warden.py renders, in full
colour with its own transparency.

    call_warden_sheet.py <rendered frames> <game dir>      # sprites/warden.png and .json, scenes/2d/warden.json"""
import os
import sys

sys.dont_write_bytecode = True
HERE = os.path.dirname(os.path.abspath(__file__))
sys.path[:0] = [HERE, os.path.join(HERE, "lib"), os.path.dirname(HERE)]
import numpy as np  # noqa: E402
from PIL import Image  # noqa: E402
from scipy.ndimage import gaussian_filter  # noqa: E402

import full_colour  # noqa: E402
import speaker_sprites  # noqa: E402
import warden_call as call  # noqa: E402


def load(src, name, w, h):
    """A frame at the sprite's size, its colours multiplied by how solid it is."""
    a = np.asarray(Image.open(os.path.join(src, "warden.%s.png" % name)).convert("RGBA"), np.float32) / 255
    a = np.concatenate([a[..., :3] * a[..., 3:], a[..., 3:]], -1)
    return a.reshape(h, a.shape[0] // h, w, a.shape[1] // w, 4).mean((1, 3))


def spill(rgb, threshold=.8, amount=.22):
    """The lamp and the eyes spill a little light on what is beside them."""
    bright = np.clip(rgb - threshold, 0, None)
    for sigma, gain in ((6, .9), (22, .7), (60, .5)):
        rgb = rgb + amount * gain * np.stack([gaussian_filter(bright[..., c], sigma) for c in range(3)], -1)
    return rgb


def main():
    src, game = sys.argv[1:3]
    _, _, w, h = call.PLACE
    across = call.COLUMNS
    sheet = np.zeros((h * -(-len(call.FRAMES) // across), w * across, 4), dtype=np.uint8)
    first = None
    for k, (name, _) in enumerate(call.FRAMES):
        f = load(src, name, w, h)
        # What does not move is taken from the first frame, so that the render's grain does not crawl over it.
        if first is None:
            first = f
        moved = gaussian_filter(np.abs(f - first).max(-1), 1.2) > .02
        f = np.where(moved[..., None], f, first)
        rgb = np.clip(spill(f[..., :3] / np.maximum(f[..., 3:], 1e-3) * (f[..., 3:] > 0)), 0, 1)
        y, x = k // across * h, k % across * w
        sheet[y:y + h, x:x + w] = full_colour.over(rgb, f[..., 3])
    full_colour.write(os.path.join(game, "sprites", "warden.png"), sheet)
    speaker_sprites.write(game, "warden")


if __name__ == "__main__":
    main()
