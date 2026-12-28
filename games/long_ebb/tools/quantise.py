"""Maps a colour picture onto the game's shared palette and writes it as an 8-bit indexed PNG.

As a program: quantise.py in.png out.png [--size W H] [--dither S] [--without ramp,ramp]
                                          [--only ramp,ramp] [--clear-below A]
As a module it also gives the PNG writer every other tool uses, so that all of the game's indexed
pictures carry the same 240 palette entries in the same order (needs numpy, scipy and Pillow).
"""
import argparse
import os
import struct
import zlib

import numpy as np
from PIL import Image
from scipy.spatial import cKDTree

import palette as palette_file

BAYER8 = np.array([
    [0, 32, 8, 40, 2, 34, 10, 42], [48, 16, 56, 24, 50, 18, 58, 26],
    [12, 44, 4, 36, 14, 46, 6, 38], [60, 28, 52, 20, 62, 30, 54, 22],
    [3, 35, 11, 43, 1, 33, 9, 41], [51, 19, 59, 27, 49, 17, 57, 25],
    [15, 47, 7, 39, 13, 45, 5, 37], [63, 31, 55, 23, 61, 29, 53, 21]], dtype=np.float32)


def pal():
    return palette_file.load()


def entries(p, only=None, without=None):
    """The palette entries a picture may use: all 224, or the named ramps, less the named ramps.
    The cycled runs are left out unless they are asked for by name."""
    if only:
        names = list(only)
    else:
        names = [n for n in p["ramps"] if n not in p["cycled"]]
    names = [n for n in names if not without or n not in without]
    out = []
    for n in names:
        first, count = p["ramps"][n]
        out.extend(range(first, first + count))
    return sorted(out)


def oklab(rgb):
    """sRGB (0 to 1, any shape ending in 3) to Oklab."""
    rgb = np.asarray(rgb, dtype=np.float32)
    lin = np.where(rgb <= 0.04045, rgb / 12.92, ((rgb + 0.055) / 1.055) ** 2.4)
    r, g, b = lin[..., 0], lin[..., 1], lin[..., 2]
    l = np.cbrt(0.4122214708 * r + 0.5363325363 * g + 0.0514459929 * b)
    m = np.cbrt(0.2119034982 * r + 0.6806995451 * g + 0.1073969566 * b)
    s = np.cbrt(0.0883024619 * r + 0.2817188376 * g + 0.6299787005 * b)
    return np.stack([0.2104542553 * l + 0.7936177850 * m - 0.0040720468 * s,
                     1.9779984951 * l - 2.4285922050 * m + 0.4505937099 * s,
                     0.0259040371 * l + 0.7827717662 * m - 0.8086757660 * s], axis=-1)


def srgb(lab):
    """Oklab back to sRGB (0 to 1), what lies outside it at its edge."""
    lab = np.asarray(lab, dtype=np.float32)
    l = (lab[..., 0] + 0.3963377774 * lab[..., 1] + 0.2158037573 * lab[..., 2]) ** 3
    m = (lab[..., 0] - 0.1055613458 * lab[..., 1] - 0.0638541728 * lab[..., 2]) ** 3
    s = (lab[..., 0] - 0.0894841775 * lab[..., 1] - 1.2914855480 * lab[..., 2]) ** 3
    lin = np.clip(np.stack([4.0767416621 * l - 3.3077115913 * m + 0.2309699292 * s,
                            -1.2684380046 * l + 2.6097574011 * m - 0.3413193965 * s,
                            -0.0041960863 * l - 0.7034186147 * m + 1.7076147010 * s], axis=-1), 0, 1)
    return np.where(lin <= 0.0031308, lin * 12.92, 1.055 * np.maximum(lin, 1e-6) ** (1 / 2.4) - 0.055)


def quantise(rgb, allowed=None, dither=0.035, chroma=1.6, p=None, cell=1):
    """rgb: H x W x 3 floats 0 to 1. Returns H x W palette entries (uint8). Ordered dither of the
    lightness by `dither` (in Oklab's lightness, 0 for none); `chroma` weighs hue against lightness
    so that a grey is not taken for a dull colour; `cell` is the width in pixels of a cell of the
    dither's pattern (1, or more for a picture that is shown smaller than it is)."""
    p = p or pal()
    allowed = allowed if allowed is not None else entries(p)
    cols = np.array([p["colours"][i] for i in allowed], dtype=np.float32) / 255.0
    scale = np.array([1.0, chroma, chroma], dtype=np.float32)
    tree = cKDTree(oklab(cols) * scale)
    h, w = rgb.shape[:2]
    lab = oklab(np.clip(rgb, 0, 1))
    if dither:
        bayer = np.kron(BAYER8, np.ones((cell, cell), dtype=np.float32)) if cell > 1 else BAYER8
        t = (np.tile(bayer, (h // bayer.shape[0] + 1, w // bayer.shape[1] + 1))[:h, :w] + 0.5) / 64.0 - 0.5
        lab[..., 0] += t * dither
    lab *= scale
    _, near = tree.query(lab.reshape(-1, 3), workers=4)
    return np.array(allowed, dtype=np.uint8)[near].reshape(h, w)


def _chunk(kind, data):
    return struct.pack(">I", len(data)) + kind + data + struct.pack(">I", zlib.crc32(kind + data) & 0xFFFFFFFF)


def write_indexed(path, idx, p=None, clear=True):
    """Writes H x W entries as an 8-bit palette PNG with the shared palette's 240 entries. Entry 0
    is marked clear for other programs (the game treats it as clear whatever the file says)."""
    p = p or pal()
    idx = np.ascontiguousarray(idx, dtype=np.uint8)
    h, w = idx.shape
    assert idx.max() < 240, "a picture names an entry of the toolkit"
    raw = np.zeros((h, w + 1), dtype=np.uint8)
    raw[:, 1:] = idx
    plte = bytes(v for c in p["colours"] for v in c)
    data = b"\x89PNG\r\n\x1a\n" + _chunk(b"IHDR", struct.pack(">IIBBBBB", w, h, 8, 3, 0, 0, 0)) + _chunk(b"PLTE", plte)
    if clear:
        data += _chunk(b"tRNS", b"\x00")
    data += _chunk(b"IDAT", zlib.compress(raw.tobytes(), 9)) + _chunk(b"IEND", b"")
    os.makedirs(os.path.dirname(os.path.abspath(path)), exist_ok=True)
    with open(path, "wb") as f:
        f.write(data)


def read_indexed(path):
    im = Image.open(path)
    assert im.mode == "P", path
    return np.array(im)


def read_rgba(path, size=None):
    """A colour picture as floats 0 to 1 (H x W x 4), reduced to `size` (w, h) with a box filter
    when it is a whole number of times larger, else with Lanczos."""
    im = Image.open(path).convert("RGBA")
    if size and tuple(size) != im.size:
        whole = im.size[0] % size[0] == 0 and im.size[1] % size[1] == 0
        im = im.resize(tuple(size), Image.BOX if whole else Image.LANCZOS)
    return np.asarray(im, dtype=np.float32) / 255.0


def to_rgb(idx, p=None):
    """Entries back to colours (H x W x 3 uint8), for looking at."""
    p = p or pal()
    table = np.zeros((256, 3), dtype=np.uint8)
    table[:240] = np.array(p["colours"], dtype=np.uint8)
    return table[idx]


def main():
    a = argparse.ArgumentParser()
    a.add_argument("source")
    a.add_argument("out")
    a.add_argument("--size", nargs=2, type=int)
    a.add_argument("--dither", type=float, default=0.035)
    a.add_argument("--without", default="")
    a.add_argument("--only", default="")
    a.add_argument("--clear-below", type=float, default=0.5, help="alpha under this becomes entry 0")
    o = a.parse_args()
    p = pal()
    rgba = read_rgba(o.source, o.size)
    allowed = entries(p, [n for n in o.only.split(",") if n], [n for n in o.without.split(",") if n])
    idx = quantise(rgba[..., :3], allowed, o.dither, p=p)
    idx[rgba[..., 3] < o.clear_below] = 0
    write_indexed(o.out, idx, p)


if __name__ == "__main__":
    main()
