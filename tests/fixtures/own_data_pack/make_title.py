# Makes pictures/title.png: a 32x16 picture with a palette of four colours, a frame and a cross.
import struct
import sys
import zlib

width, height = 32, 16
pixels = [[0] * width for _ in range(height)]
for y in range(height):
    for x in range(width):
        if x in (0, width - 1) or y in (0, height - 1):
            pixels[y][x] = 1
        elif x - 8 == y or x + y == 23:
            pixels[y][x] = 2
        elif (x + y) % 5 == 0:
            pixels[y][x] = 3


def chunk(kind, data):
    body = struct.pack(">I", len(data)) + kind + data
    return body + struct.pack(">I", zlib.crc32(kind + data))


raw = b"".join(b"\x00" + bytes(row) for row in pixels)
png = (b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", width, height, 8, 3, 0, 0, 0)) +
       chunk(b"PLTE", bytes([0, 0, 0, 200, 180, 40, 40, 120, 220, 90, 90, 90])) +
       chunk(b"IDAT", zlib.compress(raw, 9)) + chunk(b"IEND", b""))
open(sys.argv[1], "wb").write(png)
