"""Reads and writes the PNG files of the pack with the Python standard library alone (zlib and struct).

read_rgb(path)      -> (width, height, rows)    rows of (r, g, b) tuples; 8-bit grey, RGB, RGBA and
                                                 palette pictures that are not interlaced
write_indexed(path, width, height, rows, palette)
                    writes an 8-bit palette picture (colour type 3) from rows of palette indices;
                    palette is a list of up to 256 (r, g, b) tuples. The same input gives the same
                    bytes: the data is compressed at level 9 and no other chunk is written.
write_rgba(path, width, height, rows)
                    writes a full-colour picture (colour type 6) from rows of (r, g, b, a) tuples
"""
import struct
import sys
import zlib

sys.dont_write_bytecode = True

SIGNATURE = b"\x89PNG\r\n\x1a\n"


def _chunk(kind, data):
    body = kind + data
    return struct.pack(">I", len(data)) + body + struct.pack(">I", zlib.crc32(body))


def write_indexed(path, width, height, rows, palette):
    if len(palette) > 256:
        raise ValueError("a palette picture holds 256 colours at most")
    raw = bytearray()
    for row in rows:
        raw.append(0)
        raw += bytes(row)
    plte = b"".join(bytes(c) for c in palette)
    png = (SIGNATURE + _chunk(b"IHDR", struct.pack(">IIBBBBB", width, height, 8, 3, 0, 0, 0)) +
           _chunk(b"PLTE", plte) + _chunk(b"IDAT", zlib.compress(bytes(raw), 9)) + _chunk(b"IEND", b""))
    with open(path, "wb") as out:
        out.write(png)


def write_rgba(path, width, height, rows):
    raw, before = bytearray(), bytes(width * 4)
    for row in rows:                                   # (each row as its difference from the one above, which packs smaller)
        line = bytes(v for pixel in row for v in pixel)
        raw.append(2)
        raw += bytes((a - b) & 255 for a, b in zip(line, before))
        before = line
    png = (SIGNATURE + _chunk(b"IHDR", struct.pack(">IIBBBBB", width, height, 8, 6, 0, 0, 0)) +
           _chunk(b"IDAT", zlib.compress(bytes(raw), 9)) + _chunk(b"IEND", b""))
    with open(path, "wb") as out:
        out.write(png)


def _paeth(a, b, c):
    p = a + b - c
    pa, pb, pc = abs(p - a), abs(p - b), abs(p - c)
    if pa <= pb and pa <= pc:
        return a
    return b if pb <= pc else c


def read_rgb(path):
    with open(path, "rb") as source:
        data = source.read()
    if data[:8] != SIGNATURE:
        raise ValueError(path + " is not a PNG file")
    at, header, palette, idat = 8, None, [], b""
    while at < len(data):
        size, kind = struct.unpack(">I4s", data[at:at + 8])
        body = data[at + 8:at + 8 + size]
        at += 12 + size
        if kind == b"IHDR":
            header = struct.unpack(">IIBBBBB", body)
        elif kind == b"PLTE":
            palette = [tuple(body[i:i + 3]) for i in range(0, len(body), 3)]
        elif kind == b"IDAT":
            idat += body
    width, height, depth, colour, _, _, interlace = header
    if depth != 8 or interlace:
        raise ValueError(path + ": only 8-bit pictures that are not interlaced are read")
    channels = {0: 1, 2: 3, 3: 1, 4: 2, 6: 4}[colour]
    stride = width * channels
    raw = zlib.decompress(idat)
    rows, previous = [], bytearray(stride)
    for y in range(height):
        kind = raw[y * (stride + 1)]
        line = bytearray(raw[y * (stride + 1) + 1:(y + 1) * (stride + 1)])
        for i in range(stride):
            left = line[i - channels] if i >= channels else 0
            up = previous[i]
            upleft = previous[i - channels] if i >= channels else 0
            if kind == 1:
                line[i] = (line[i] + left) & 255
            elif kind == 2:
                line[i] = (line[i] + up) & 255
            elif kind == 3:
                line[i] = (line[i] + ((left + up) >> 1)) & 255
            elif kind == 4:
                line[i] = (line[i] + _paeth(left, up, upleft)) & 255
        previous = line
        if colour == 3:
            rows.append([palette[v] for v in line])
        elif colour in (0, 4):
            rows.append([(line[i],) * 3 for i in range(0, stride, channels)])
        else:
            rows.append([tuple(line[i:i + 3]) for i in range(0, stride, channels)])
    return width, height, rows
