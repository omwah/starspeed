# Makes fonts/body.png: 95 glyphs of 8x8 in 16 columns, each a pattern that depends on the character's code.
import struct
import sys
import zlib

cell, cols, count = 8, 16, 95
rows = (count + cols - 1) // cols
width, height = cell * cols, cell * rows
pixels = [[0] * width for _ in range(height)]
for g in range(count):
    gx, gy = (g % cols) * cell, (g // cols) * cell
    for y in range(7):
        for x in range(6):
            if (x in (0, 5) or y in (0, 6)) and g > 0 or ((x * 3 + y * 5 + g) % 4 == 0 and g > 0):
                pixels[gy + y][gx + x] = 1


def chunk(kind, data):
    body = struct.pack(">I", len(data)) + kind + data
    return body + struct.pack(">I", zlib.crc32(kind + data))


raw = b"".join(b"\x00" + bytes(row) for row in pixels)
png = (b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", width, height, 8, 3, 0, 0, 0)) +
       chunk(b"PLTE", bytes([0, 0, 0, 255, 255, 255])) + chunk(b"IDAT", zlib.compress(raw, 9)) + chunk(b"IEND", b""))
open(sys.argv[1], "wb").write(png)
