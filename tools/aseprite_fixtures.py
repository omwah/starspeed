#!/usr/bin/env python3
"""Writes the Aseprite files the sprite tests read (tests/fixtures/sprites/), with the Python standard library alone.

    python3 tools/aseprite_fixtures.py            # writes the files
    python3 tools/aseprite_fixtures.py --check    # exits 1 if a file differs from what this would write

Aseprite itself is not needed: the files are written here, byte by byte, to Aseprite's file layout
(github.com/aseprite/aseprite, docs/ase-file-specs.md). Their compressed cels are deflated here too, by a small
encoder of fixed-Huffman blocks with runs and of stored blocks, not by zlib, so that every machine writes the same
bytes (zlib is used only to check that each stream inflates to its pixels).

What it writes (the art is a few coloured blocks, made here):
  speaker.ase              10 x 8, five frames; layers "back", a hidden "hidden", a group "grp" with "face" in it, and a
                           hidden group "off" with "ghost" in it (neither of those two is drawn); raw, linked,
                           fixed-Huffman and stored cels, a cel partly off the canvas; tags of the four directions;
                           slices "origin" (with pivots) and "mouth" (without, and a key of no size); a user data
                           chunk, a colour profile and an old palette chunk, which are not used
  speaker.json, speaker.png the same sprite written as a sprite's JSON and its sheet, worked out here on their own: the
                           test holds the two routes to give the same sprite
  uuid.ase                 a small sprite whose layers carry UUIDs
  rgba.ase                 full colour, one layer: read
  rgba_layers.ase          full colour, a half-clear cel in a layer half opaque over an opaque one: read
  rgba_multiply.ase        full colour, a layer in the mode Multiply: refused
  grey.ase                 grey: refused
  other_palette.ase        entries 5 and 9-11 not the test palette's: refused
  transparent3.ase         its transparent colour entry 3: refused
  tilemap.ase              a tilemap layer: refused
  no_tags.ase              no tags: refused
  huge.ase                 a header of 4096 frames of 4096 x 4096 (nothing more): refused before anything is made
  bomb.ase                 a cel of 4 x 4 whose pixels inflate to a megabyte: refused
  wide_cel.ase             a cel that says it is 65535 x 65535: refused before it is inflated
  wide_linked.ase          1 x 64, 1024 frames, each linking to a cel of 65535 x 64 on frame 0: read, only the column
                           on the canvas composed, at once
  chain.ase                a cel linked to a cel that is linked itself: refused
  palette_flags.ase        a palette entry with a flag that is not a name's: refused
  old_palette_runs.ase     an old palette chunk of two runs: refused
  zero_ms.ase              a frame of 0 ms, the header's speed 100: 7 ticks
  zero_ms_no_speed.ase     a frame of 0 ms, the header's speed 0: 1 tick

The test palette: entry i is (i, 7i mod 256, 255 - i).
"""
import json
import os
import struct
import sys
import zlib

sys.dont_write_bytecode = True

HERE = os.path.dirname(os.path.abspath(__file__))
OUT = os.path.join(os.path.dirname(HERE), "tests", "fixtures", "sprites")

PALETTE = [(i, (7 * i) % 256, 255 - i) for i in range(256)]

# ---------------------------------------------------------------------------------------------- deflate


class Bits:
    def __init__(self):
        self.out = bytearray()
        self.acc = 0
        self.n = 0

    def put(self, value, count):
        """`count` bits of `value`, the lowest first (as deflate's extra bits and headers go)."""
        self.acc |= value << self.n
        self.n += count
        while self.n >= 8:
            self.out.append(self.acc & 0xFF)
            self.acc >>= 8
            self.n -= 8

    def code(self, value, count):
        """A Huffman code of `count` bits, its highest bit first."""
        for i in range(count - 1, -1, -1):
            self.put((value >> i) & 1, 1)

    def flush(self):
        if self.n:
            self.out.append(self.acc & 0xFF)
        self.acc = self.n = 0
        return bytes(self.out)


LENGTH_BASE = [3, 4, 5, 6, 7, 8, 9, 10, 11, 13, 15, 17, 19, 23, 27, 31, 35, 43, 51, 59, 67, 83, 99, 115, 131, 163,
               195, 227, 258]
LENGTH_EXTRA = [0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 2, 2, 2, 2, 3, 3, 3, 3, 4, 4, 4, 4, 5, 5, 5, 5, 0]


def fixed_symbol(bits, symbol):
    if symbol < 144:
        bits.code(0x30 + symbol, 8)
    elif symbol < 256:
        bits.code(0x190 + symbol - 144, 9)
    elif symbol < 280:
        bits.code(symbol - 256, 7)
    else:
        bits.code(0xC0 + symbol - 280, 8)


def adler32(data):
    return struct.pack(">I", zlib.adler32(data) & 0xFFFFFFFF)


def deflate_fixed(data):
    """A zlib stream of one fixed-Huffman block: each run of a byte as the byte and copies of distance 1."""
    bits = Bits()
    bits.put(1, 1)   # the last block
    bits.put(1, 2)   # of fixed codes
    i = 0
    while i < len(data):
        fixed_symbol(bits, data[i])
        run = 0
        while i + 1 + run < len(data) and data[i + 1 + run] == data[i] and run < 258:
            run += 1
        if run >= 3:
            code = max(k for k in range(29) if LENGTH_BASE[k] <= run)
            fixed_symbol(bits, 257 + code)
            bits.put(run - LENGTH_BASE[code], LENGTH_EXTRA[code])
            bits.code(0, 5)   # distance 1
            i += 1 + run
        else:
            i += 1
    fixed_symbol(bits, 256)
    stream = b"\x78\x01" + bits.flush() + adler32(data)
    assert zlib.decompress(stream) == data
    return stream


def deflate_stored(data):
    """A zlib stream of stored blocks."""
    out = bytearray(b"\x78\x01")
    pieces = [data[i:i + 65535] for i in range(0, len(data), 65535)] or [b""]
    for k, piece in enumerate(pieces):
        out.append(1 if k == len(pieces) - 1 else 0)
        out += struct.pack("<HH", len(piece), len(piece) ^ 0xFFFF) + piece
    stream = bytes(out) + adler32(data)
    assert zlib.decompress(stream) == data
    return stream


# ---------------------------------------------------------------------------------------------- the file


def text(s):
    b = s.encode("utf-8")
    return struct.pack("<H", len(b)) + b


def chunk(kind, body):
    return struct.pack("<IH", len(body) + 6, kind) + body


def palette_chunk(colours):
    body = struct.pack("<III", len(colours), 0, len(colours) - 1) + bytes(8)
    for r, g, b in colours:
        body += struct.pack("<HBBBB", 0, r, g, b, 255)
    return chunk(0x2019, body)


def old_palette_chunk(colours):
    body = struct.pack("<HBB", 1, 0, len(colours) % 256)
    for c in colours:
        body += bytes(c)
    return chunk(0x0004, body)


def layer_chunk(name, flags=1, kind=0, level=0, uuid=None, tileset=None, blend=0, opacity=255):
    body = struct.pack("<HHHHHHB", flags, kind, level, 0, 0, blend, opacity) + bytes(3) + text(name)
    if tileset is not None:
        body += struct.pack("<I", tileset)
    if uuid is not None:
        body += uuid
    return chunk(0x2004, body)


def cel_chunk(layer, cel):
    kind = cel["kind"]
    head = struct.pack("<HhhBHh", layer, cel.get("x", 0), cel.get("y", 0), 255,
                       {"raw": 0, "linked": 1, "fixed": 2, "stored": 2, "stream": 2}[kind], 0) + bytes(5)
    if kind == "linked":
        return chunk(0x2005, head + struct.pack("<H", cel["link"]))
    size = struct.pack("<HH", cel["w"], cel["h"])
    pixels = bytes(cel.get("pixels", b""))
    if kind == "raw":
        return chunk(0x2005, head + size + pixels)
    if kind == "stream":
        return chunk(0x2005, head + size + cel["stream"])
    return chunk(0x2005, head + size + (deflate_fixed if kind == "fixed" else deflate_stored)(pixels))


def tags_chunk(tags):
    body = struct.pack("<H", len(tags)) + bytes(8)
    for name, first, last, direction, repeat in tags:
        body += struct.pack("<HHBH", first, last, direction, repeat) + bytes(6) + bytes((200, 100, 50)) + b"\0"
        body += text(name)
    return chunk(0x2018, body)


def slice_chunk(name, keys):
    pivots = any(k[5] is not None for k in keys)
    body = struct.pack("<III", len(keys), 2 if pivots else 0, 0) + text(name)
    for frame, x, y, w, h, pivot in keys:
        body += struct.pack("<IiiII", frame, x, y, w, h)
        if pivots:
            body += struct.pack("<ii", *(pivot or (0, 0)))
    return chunk(0x2022, body)


def user_data_chunk(words):
    return chunk(0x2020, struct.pack("<I", 1) + text(words))


def colour_profile_chunk():
    return chunk(0x2007, struct.pack("<HHI", 1, 0, 0) + bytes(8))


def ase(width, height, frames, depth=8, transparent=0, flags=1, colours=256, size=None, speed=100):
    """`frames`: (milliseconds, [chunks]) for each frame."""
    body = b""
    for ms, chunks in frames:
        data = b"".join(chunks)
        body += struct.pack("<IHHHHI", 16 + len(data), 0xF1FA, min(len(chunks), 0xFFFF), ms, 0, len(chunks)) + data
    total = 128 + len(body)
    header = struct.pack("<IHHHHHIHIIB3xHBBhhHH", total if size is None else size, 0xA5E0, len(frames), width, height,
                         depth, flags, speed, 0, 0, transparent, colours % 256, 1, 1, 0, 0, 16, 16) + bytes(84)
    assert len(header) == 128
    return header + body


# ---------------------------------------------------------------------------------------------- the sprites


def block(w, h, colour, hole=None):
    """`w` x `h` of `colour`, with the pixels of `hole` (x, y) clear."""
    return bytes(0 if (x, y) == hole else colour for y in range(h) for x in range(w))


SPEAKER_W, SPEAKER_H = 10, 8
SPEAKER_MS = [100, 14, 250, 50, 7]
SPEAKER_LAYERS = [  # name, flags (1 visible), kind (0 pixels, 1 group), level
    ("back", 1, 0, 0),
    ("hidden", 0, 0, 0),
    ("grp", 1, 1, 0),
    ("face", 1, 0, 1),
    ("off", 0, 1, 0),
    ("ghost", 1, 0, 1),
]
# The cels of each frame: layer -> cel.
SPEAKER_CELS = [
    {0: dict(kind="raw", x=0, y=0, w=10, h=8, pixels=block(10, 8, 2, hole=(0, 0))),
     1: dict(kind="raw", x=0, y=0, w=10, h=8, pixels=block(10, 8, 99)),
     3: dict(kind="fixed", x=3, y=2, w=4, h=3, pixels=block(4, 3, 7, hole=(1, 1))),
     5: dict(kind="raw", x=1, y=1, w=2, h=2, pixels=block(2, 2, 98))},
    {0: dict(kind="linked", link=0),
     3: dict(kind="stored", x=4, y=2, w=4, h=3, pixels=bytes([8, 8, 0, 8, 9, 9, 9, 9, 8, 0, 8, 8]))},
    {0: dict(kind="fixed", x=0, y=0, w=10, h=8, pixels=bytes([3] * 40 + [4] * 40)),
     3: dict(kind="linked", link=1)},
    {0: dict(kind="raw", x=-2, y=1, w=6, h=9, pixels=bytes((5 + i % 3) for i in range(54))),
     3: dict(kind="fixed", x=6, y=5, w=6, h=4, pixels=block(6, 4, 11))},
    {0: dict(kind="linked", link=2),
     3: dict(kind="raw", x=2, y=3, w=3, h=2, pixels=bytes([12, 0, 12, 13, 13, 13]))},
]
SPEAKER_TAGS = [("idle", 0, 1, 0, 0), ("talk", 2, 4, 2, 2), ("back", 0, 4, 1, 0), ("ppr", 1, 3, 3, 0)]
SPEAKER_SLICES = [
    ("origin", [(0, 0, 0, 10, 8, (5, 7)), (3, 1, 0, 8, 8, (3, 6))]),
    ("mouth", [(0, 4, 3, 2, 1, None), (2, 3, 4, 3, 3, None), (4, 0, 0, 0, 0, None)]),
]


def speaker_frames(layers=SPEAKER_LAYERS, uuid=False):
    frames = []
    for i, cels in enumerate(SPEAKER_CELS):
        chunks = []
        if i == 0:
            chunks += [colour_profile_chunk(), old_palette_chunk(PALETTE), palette_chunk(PALETTE)]
            for k, (name, flags, kind, level) in enumerate(layers):
                chunks.append(layer_chunk(name, flags, kind, level, uuid=bytes(range(k, k + 16)) if uuid else None))
                if k == 0:
                    chunks.append(user_data_chunk("the body"))
        chunks += [cel_chunk(layer, cel) for layer, cel in sorted(cels.items())]
        if i == 0:
            chunks.append(tags_chunk(SPEAKER_TAGS))
            chunks += [slice_chunk(name, keys) for name, keys in SPEAKER_SLICES]
        frames.append((SPEAKER_MS[i], chunks))
    return frames


def composed(frame):
    """The pixels of a frame, worked out on their own: the drawn layers' cels in order, links followed."""
    out = [[0] * SPEAKER_W for _ in range(SPEAKER_H)]
    drawn = {0, 3}   # back, and face (in the visible group); not hidden, nor ghost (in the hidden group)
    for layer in sorted(drawn):
        f = frame
        cel = SPEAKER_CELS[f].get(layer)
        while cel and cel["kind"] == "linked":
            f = cel["link"]
            cel = SPEAKER_CELS[f].get(layer)
        if not cel:
            continue
        for sy in range(cel["h"]):
            for sx in range(cel["w"]):
                v = cel["pixels"][sy * cel["w"] + sx]
                x, y = cel["x"] + sx, cel["y"] + sy
                if v and 0 <= x < SPEAKER_W and 0 <= y < SPEAKER_H:
                    out[y][x] = v
    return out


def ticks(ms):
    out, total, given = [], 0, 0
    for m in ms:
        total += m
        end = (total * 70 + 500) // 1000
        t = max(1, end - given)
        out.append(t)
        given += t
    return out


def png(width, height, rows):
    raw = b"".join(b"\0" + bytes(r) for r in rows)

    def part(kind, data):
        return struct.pack(">I", len(data)) + kind + data + struct.pack(">I", zlib.crc32(kind + data))
    stream = deflate_stored(raw)
    return (b"\x89PNG\r\n\x1a\n" + part(b"IHDR", struct.pack(">IIBBBBB", width, height, 8, 3, 0, 0, 0)) +
            part(b"PLTE", b"".join(bytes(c) for c in PALETTE)) + part(b"IDAT", stream) + part(b"IEND", b""))


def speaker_json():
    n = len(SPEAKER_CELS)
    sheet = [[0] * (SPEAKER_W * n) for _ in range(SPEAKER_H)]
    for f in range(n):
        for y, row in enumerate(composed(f)):
            sheet[y][f * SPEAKER_W:(f + 1) * SPEAKER_W] = row
    origin = [(5, 7)] * 3 + [(4, 6)] * 2
    frames = [{"cut": [f * SPEAKER_W, 0, SPEAKER_W, SPEAKER_H], "origin": list(origin[f]), "ticks": t}
              for f, t in enumerate(ticks(SPEAKER_MS))]
    directions = ["forward", "reverse", "pingpong", "pingpong_reverse"]
    tags = {}
    for name, first, last, direction, repeat in SPEAKER_TAGS:
        tag = {"from": first, "to": last}
        if direction:
            tag["direction"] = directions[direction]
        if repeat:
            tag["repeat"] = repeat
        tags[name] = tag
    sprite = {"format": 1, "sheet": "speaker.png", "frames": frames, "tags": tags,
              "points": {"mouth": [{"from": 0, "to": 1, "at": [5, 3]}, {"from": 2, "to": 3, "at": [4, 5]}]}}
    return (json.dumps(sprite, indent=1) + "\n").encode(), png(SPEAKER_W * n, SPEAKER_H, sheet)


def small(depth=8, transparent=0, layers=None, tags=(("idle", 0, 0, 0, 0),), palette=PALETTE, uuid=False, cels=None,
          palette_chunks=None, ms=100, speed=100):
    """A sprite of one frame of 4 x 3."""
    chunks = list(palette_chunks) if palette_chunks is not None else [palette_chunk(palette)]
    for k, (name, kind) in enumerate(layers or [("body", 0)]):
        chunks.append(layer_chunk(name, kind=kind, uuid=bytes(range(16)) if uuid else None,
                                  tileset=0 if kind == 2 else None))
    if cels is None:
        bpp = depth // 8
        chunks.append(cel_chunk(0, dict(kind="raw", w=4, h=3, pixels=bytes([1] * 12 * bpp))))
    else:
        chunks += cels
    if tags:
        chunks.append(tags_chunk(list(tags)))
    return ase(4, 3, [(ms, chunks)], depth=depth, transparent=transparent, flags=1 | (4 if uuid else 0), speed=speed)


def files():
    out = {"speaker.ase": ase(SPEAKER_W, SPEAKER_H, speaker_frames())}
    out["speaker.json"], out["speaker.png"] = speaker_json()
    out["uuid.ase"] = small(uuid=True)
    out["rgba.ase"] = small(depth=32)
    under = [(200, 100, 40, 255)] * 11 + [(0, 0, 0, 0)]
    for name, blend in (("rgba_layers.ase", 0), ("rgba_multiply.ase", 1)):
        out[name] = ase(4, 3, [(100, [
            palette_chunk(PALETTE), layer_chunk("body"), layer_chunk("shade", blend=blend, opacity=128),
            cel_chunk(0, dict(kind="fixed", w=4, h=3, pixels=b"".join(bytes(c) for c in under))),
            cel_chunk(1, dict(kind="raw", w=2, h=3, pixels=bytes((0, 0, 255, 128)) * 6)),
            tags_chunk([("idle", 0, 0, 0, 0)])])], depth=32)
    out["grey.ase"] = small(depth=16)
    other = list(PALETTE)
    for e in (5, 9, 10, 11):
        other[e] = (1, 2, 3)
    out["other_palette.ase"] = small(palette=other)
    out["transparent3.ase"] = small(transparent=3)
    out["tilemap.ase"] = small(layers=[("tiles", 2)])
    out["no_tags.ase"] = small(tags=())
    out["huge.ase"] = struct.pack("<IHHHHHIHIIB3xHBBhhHH", 128, 0xA5E0, 4096, 4096, 4096, 8, 1, 100, 0, 0, 0, 0, 1,
                                  1, 0, 0, 16, 16) + bytes(84)
    out["bomb.ase"] = small(cels=[cel_chunk(0, dict(kind="stream", w=4, h=3, stream=deflate_fixed(bytes(1 << 20))))])
    out["wide_cel.ase"] = small(cels=[cel_chunk(0, dict(kind="stream", w=65535, h=65535,
                                                        stream=deflate_fixed(bytes(1000))))])
    wide = [palette_chunk(PALETTE), layer_chunk("body"),
            cel_chunk(0, dict(kind="fixed", w=65535, h=64, pixels=bytes([1]) * (65535 * 64))),
            tags_chunk([("idle", 0, 1023, 0, 0)])]
    out["wide_linked.ase"] = ase(1, 64, [(100, wide)] + [(100, [cel_chunk(0, dict(kind="linked", link=0))])] * 1023)
    first = [palette_chunk(PALETTE), layer_chunk("body"), cel_chunk(0, dict(kind="raw", w=4, h=3, pixels=bytes([1] * 12))),
             tags_chunk([("idle", 0, 2, 0, 0)])]
    out["chain.ase"] = ase(4, 3, [(100, first), (100, [cel_chunk(0, dict(kind="linked", link=0))]),
                                  (100, [cel_chunk(0, dict(kind="linked", link=1))])])
    flagged = bytearray(palette_chunk(PALETTE))
    flagged[6 + 20] = 2   # (the first entry's flags)
    out["palette_flags.ase"] = small(palette_chunks=[bytes(flagged)])
    runs = struct.pack("<H", 2) + struct.pack("<BB", 0, 128) + b"".join(bytes(c) for c in PALETTE[:128])
    runs += struct.pack("<BB", 0, 128) + b"".join(bytes(c) for c in PALETTE[128:])
    out["old_palette_runs.ase"] = small(palette_chunks=[chunk(0x0004, runs)])
    zero = [palette_chunk(PALETTE), layer_chunk("body"), cel_chunk(0, dict(kind="raw", w=4, h=3, pixels=bytes([1] * 12))),
            tags_chunk([("idle", 0, 0, 0, 0)])]
    out["zero_ms.ase"] = ase(4, 3, [(0, zero)])
    out["zero_ms_no_speed.ase"] = ase(4, 3, [(0, zero)], speed=0)
    return out


def main():
    check = "--check" in sys.argv[1:]
    differ = 0
    for name, data in sorted(files().items()):
        path = os.path.join(OUT, name)
        if check:
            try:
                with open(path, "rb") as f:
                    same = f.read() == data
            except OSError:
                same = False
            if not same:
                print(f"{path}: not what tools/aseprite_fixtures.py writes")
                differ += 1
            continue
        os.makedirs(OUT, exist_ok=True)
        with open(path, "wb") as f:
            f.write(data)
    return 1 if differ else 0


if __name__ == "__main__":
    sys.exit(main())
