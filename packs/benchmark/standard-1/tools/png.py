"""Pictures of palette entries: PNG files read and written, and colours put to the nearest entry (standard library)."""

import struct
import zlib


def read(path):
    """(width, height, rows of entries, palette of (r, g, b)) of an indexed PNG of 8, 4, 2 or 1 bits."""
    with open(path, "rb") as f:
        data = f.read()
    at, idat, palette = 8, b"", []
    while at < len(data):
        size, kind = struct.unpack_from(">I4s", data, at)
        body = data[at + 8:at + 8 + size]
        if kind == b"IHDR":
            width, height, bits, colour, _, _, lace = struct.unpack(">IIBBBBB", body)
            if colour != 3 or lace:
                raise ValueError(path + ": not a picture of palette entries")
        elif kind == b"PLTE":
            palette = [tuple(body[i:i + 3]) for i in range(0, size, 3)]
        elif kind == b"IDAT":
            idat += body
        at += 12 + size
    raw = zlib.decompress(idat)
    wide = (width * bits + 7) // 8
    rows, before = [], bytearray(wide)
    for y in range(height):
        kind = raw[y * (wide + 1)]
        row = bytearray(raw[y * (wide + 1) + 1:(y + 1) * (wide + 1)])
        if kind == 1:
            for x in range(1, wide):
                row[x] = (row[x] + row[x - 1]) & 255
        elif kind == 2:
            row = bytearray((a + b) & 255 for a, b in zip(row, before))
        elif kind == 3:
            for x in range(wide):
                row[x] = (row[x] + (((row[x - 1] if x else 0) + before[x]) >> 1)) & 255
        elif kind == 4:
            for x in range(wide):
                a, b, c = (row[x - 1] if x else 0), before[x], (before[x - 1] if x else 0)
                p = a + b - c
                pa, pb, pc = abs(p - a), abs(p - b), abs(p - c)
                row[x] = (row[x] + (a if pa <= pb and pa <= pc else b if pb <= pc else c)) & 255
        before = row
        if bits < 8:
            most = (1 << bits) - 1
            row = bytearray((row[x * bits // 8] >> (8 - bits - x * bits % 8)) & most for x in range(width))
        rows.append(row[:width])
    return width, height, rows, palette


def write(path, rows, palette, clear=False):
    """Writes rows of entries (bytes) as an indexed PNG; with `clear`, entry 0 lets what is under it show."""
    width, height = len(rows[0]), len(rows)

    def part(kind, body):
        return struct.pack(">I", len(body)) + kind + body + struct.pack(">I", zlib.crc32(kind + body))

    raw = b"".join(b"\0" + bytes(row) for row in rows)
    out = b"\x89PNG\r\n\x1a\n" + part(b"IHDR", struct.pack(">IIBBBBB", width, height, 8, 3, 0, 0, 0))
    out += part(b"PLTE", b"".join(bytes(c) for c in palette))
    if clear:
        out += part(b"tRNS", b"\0")
    out += part(b"IDAT", zlib.compress(raw, 9)) + part(b"IEND", b"")
    with open(path, "wb") as f:
        f.write(out)


class Nearest:
    """The palette entry nearest a colour, out of the entries allowed; it keeps what it has worked out."""

    def __init__(self, palette, allowed):
        self.rows = [(i,) + tuple(palette[i]) for i in allowed]
        self.known = {}

    def __call__(self, r, g, b):
        key = (int(r) >> 1, int(g) >> 1, int(b) >> 1)
        found = self.known.get(key)
        if found is None:
            best = 1e9
            for i, pr, pg, pb in self.rows:
                # Weighted to the eye: green the most, and red and blue by how red the colour is.
                m = (pr + r) / 2
                e = (2 + m / 256) * (pr - r) ** 2 + 4 * (pg - g) ** 2 + (2 + (255 - m) / 256) * (pb - b) ** 2
                if e < best:
                    best, found = e, i
            self.known[key] = found
        return found
