"""Writes Aseprite files (.ase) of indexed colour with the Python standard library alone (zlib and struct).

write_indexed(path, width, height, frames, palette, tags=(), slices=(), layer="sprite")

    frames   a list of (milliseconds, rows): rows of palette indices, `width` by `height`; a frame whose rows
             are those of an earlier one is written as a cel linked to it
    palette  a list of up to 256 (r, g, b) tuples; index 0 is the clear colour
    tags     (name, first frame, last frame, direction, repeat): direction 0 forward, 1 reverse, 2 to and fro,
             3 to and fro from the last frame; repeat 0 for ever
    slices   (name, keys): keys are (frame, x, y, width, height, pivot), pivot an (x, y) or None

One layer, each frame one cel of the whole canvas, its pixels compressed by zlib at level 9: Aseprite opens the file,
and the game reads it. The layout is Aseprite's (github.com/aseprite/aseprite, docs/ase-file-specs.md). The same input
gives the same bytes.
"""
import struct
import sys
import zlib

sys.dont_write_bytecode = True


def _text(s):
    b = s.encode("utf-8")
    return struct.pack("<H", len(b)) + b


def _chunk(kind, body):
    return struct.pack("<IH", len(body) + 6, kind) + body


def write_indexed(path, width, height, frames, palette, tags=(), slices=(), layer="sprite"):
    _write(path, width, height, 8, frames, palette, tags, slices, layer)


def write_rgba(path, width, height, frames, tags=(), slices=(), layer="sprite"):
    """In full colour: each row of a frame is its pixels' red, green, blue and alpha, one after the other."""
    _write(path, width, height, 32, frames, [(0, 0, 0)], tags, slices, layer)


def _write(path, width, height, depth, frames, palette, tags, slices, layer):
    if len(palette) > 256:
        raise ValueError("an indexed sprite holds 256 colours at most")
    body = b""
    seen = []
    for i, (ms, rows) in enumerate(frames):
        chunks = []
        if i == 0:
            pal = struct.pack("<III", len(palette), 0, len(palette) - 1) + bytes(8)
            for r, g, b in palette:
                pal += struct.pack("<HBBBB", 0, r, g, b, 255)
            chunks.append(_chunk(0x2019, pal))
            chunks.append(_chunk(0x2004, struct.pack("<HHHHHHB", 3, 0, 0, 0, 0, 0, 255) + bytes(3) + _text(layer)))
        pixels = b"".join(bytes(r) for r in rows)
        head = struct.pack("<HhhB", 0, 0, 0, 255)
        if pixels in seen:
            chunks.append(_chunk(0x2005, head + struct.pack("<Hh", 1, 0) + bytes(5) +
                                 struct.pack("<H", seen.index(pixels))))
        else:
            chunks.append(_chunk(0x2005, head + struct.pack("<Hh", 2, 0) + bytes(5) +
                                 struct.pack("<HH", width, height) + zlib.compress(pixels, 9)))
        seen.append(pixels)
        if i == 0 and tags:
            t = struct.pack("<H", len(tags)) + bytes(8)
            for name, first, last, direction, repeat in tags:
                t += struct.pack("<HHBH", first, last, direction, repeat) + bytes(6) + bytes((0, 0, 0)) + b"\0"
                t += _text(name)
            chunks.append(_chunk(0x2018, t))
        if i == 0:
            for name, keys in slices:
                pivots = any(k[5] is not None for k in keys)
                s = struct.pack("<III", len(keys), 2 if pivots else 0, 0) + _text(name)
                for frame, x, y, w, h, pivot in keys:
                    s += struct.pack("<IiiII", frame, x, y, w, h)
                    if pivots:
                        s += struct.pack("<ii", *(pivot or (0, 0)))
                chunks.append(_chunk(0x2022, s))
        data = b"".join(chunks)
        body += struct.pack("<IHHHHI", 16 + len(data), 0xF1FA, len(chunks), ms, 0, len(chunks)) + data
    header = struct.pack("<IHHHHHIHIIB3xHBBhhHH", 128 + len(body), 0xA5E0, len(frames), width, height, depth, 1, 100,
                         0, 0, 0, len(palette) % 256, 1, 1, 0, 0, 16, 16) + bytes(84)
    with open(path, "wb") as out:
        out.write(header + body)
