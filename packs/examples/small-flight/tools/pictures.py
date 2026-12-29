"""Turns the painted pictures into the pack's indexed pictures, with the Python standard library alone.

    python3 tools/pictures.py <folder holding title.png, cockpit.png, depot.png and navmap.png> [<out>]

The four originals were made for this pack with an image-generation tool, from the prompts in
tools/prompts.json; they are 1672 x 941 pictures in full colour and are not part of the pack (they are
large, and the pack ships what the game reads). This script is what the pack keeps of them:

  1. each original is scaled down to 640 x 360 by averaging the pixels each new pixel covers;
  2. one palette of 200 colours is made for all four at once (median cut over their colours, each
     colour weighted by how many pixels have it), and written to tools/palette.json. The game puts up
     a picture's palette when it shows one, so the pictures share it (see tools/palette.py);
  3. each picture is written as an 8-bit palette picture whose indices lie only in the scenic slots
     of that palette (index 0 is clear and is never used):

         pictures/cockpit.png        cockpit.png at 640 x 360 (the cockpit: tools/cockpit.py then draws the
                                     instruments' wells and pieces on it)
         pictures/systems/haven.png  depot.png at 320 x 180 (the system page of Haven)

     (title.png and navmap.png, earlier paintings of the title and the star chart, only lend their colours to
     the palette.)

Then tools/chart_table.py draws the star chart's background on that palette. Last, tools/room.py draws the engine
room's three pictures (pictures/room_back.png, room_parts.png and room_marks.png) with the same palette: they are
drawn, not painted. The title is a render: tools/title.py makes it, with Blender, and puts it on this palette.

No dithering is used: the pictures are flat paint, and plain indices compress best.
The same originals give the same files. A different set of originals gives a different palette, and then
the drawn pictures must be made again too: this script does that, the same run (but tools/title.py is run after it).
"""
import json
import os
import sys

sys.dont_write_bytecode = True

import chart_table
import cockpit
import palette
import pngio
import room

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.join(HERE, "..")
WIDTH, HEIGHT = 640, 360

# original: [(picture, how many times smaller than 640 x 360 it is written)]
OUTPUTS = {
    "title": [],
    "cockpit": [("pictures/cockpit.png", 1)],
    "depot": [("pictures/systems/haven.png", 2)],
    "navmap": [],
}


def scale(rows, width, height, to_width, to_height):
    """Averages the pixels each pixel of the smaller picture covers (weighted by how much of
    each it covers), in two passes: across, then down. Returns rows of (r, g, b) tuples."""
    def spans(size, to_size):
        out = []
        for i in range(to_size):
            low, high = i * size / to_size, (i + 1) * size / to_size
            first, last = int(low), min(size - 1, int(high - 1e-9))
            out.append([(k, min(high, k + 1) - max(low, k)) for k in range(first, last + 1)])
        return out

    across = spans(width, to_width)
    wide = []
    for row in rows:
        line = []
        for span in across:
            total = sum(w for _, w in span)
            line.append(tuple(sum(row[k][c] * w for k, w in span) / total for c in range(3)))
        wide.append(line)
    down = spans(height, to_height)
    out = []
    for span in down:
        total = sum(w for _, w in span)
        out.append([tuple(int(sum(wide[k][x][c] * w for k, w in span) / total + 0.5) for c in range(3))
                    for x in range(to_width)])
    return out


def bucket(colour):
    return (colour[0] >> 3) << 10 | (colour[1] >> 3) << 5 | (colour[2] >> 3)


def median_cut(counts, boxes):
    """counts: {bucket: [pixels, red sum, green sum, blue sum]}. Returns `boxes` colours."""
    def parts(key):
        return (key >> 10 & 31, key >> 5 & 31, key & 31)

    def spread(keys):
        low = [min(parts(k)[c] for k in keys) for c in range(3)]
        high = [max(parts(k)[c] for k in keys) for c in range(3)]
        widths = [(high[c] - low[c]) * (2, 3, 1)[c] for c in range(3)]
        return widths

    work = [sorted(counts)]
    while len(work) < boxes:
        best, best_score = None, 0
        for i, keys in enumerate(work):
            if len(keys) < 2:
                continue
            pixels = sum(counts[k][0] for k in keys)
            score = pixels * max(spread(keys))
            if score > best_score:
                best, best_score = i, score
        if best is None:
            break
        keys = work.pop(best)
        widths = spread(keys)
        channel = widths.index(max(widths))
        keys.sort(key=lambda k: (parts(k)[channel], k))
        half, running, cut = sum(counts[k][0] for k in keys) / 2, 0, 0
        for cut, k in enumerate(keys):
            running += counts[k][0]
            if running >= half:
                break
        cut = min(max(cut + 1, 1), len(keys) - 1)
        work.append(keys[:cut])
        work.append(keys[cut:])
    colours = []
    for keys in work:
        n = sum(counts[k][0] for k in keys)
        colours.append(tuple(int(sum(counts[k][1 + c] for k in keys) / n + 0.5) for c in range(3)))
    return sorted(colours, key=lambda c: (c[0] + c[1] + c[2], c))


def main(argv):
    if len(argv) < 2:
        print(__doc__)
        return 2
    source = argv[1]
    out = os.path.abspath(argv[2]) if len(argv) > 2 else os.path.abspath(ROOT)
    full = {}
    for name in OUTPUTS:
        width, height, rows = pngio.read_rgb(os.path.join(source, name + ".png"))
        full[name] = scale(rows, width, height, WIDTH, HEIGHT)
    counts = {}
    for rows in full.values():
        for row in rows:
            for colour in row:
                entry = counts.setdefault(bucket(colour), [0, 0, 0, 0])
                entry[0] += 1
                for c in range(3):
                    entry[1 + c] += colour[c]
    colours = median_cut(counts, len(palette.SCENIC_SLOTS))
    while len(colours) < len(palette.SCENIC_SLOTS):
        colours.append(colours[-1])
    with open(os.path.join(out, "tools/palette.json"), "w") as written:
        json.dump([list(c) for c in colours], written)
        written.write("\n")
    table = palette.table()
    table[palette.SCENIC_SLOTS[0]:palette.SCENIC_SLOTS[-1] + 1] = colours
    cache = {}

    def index_of(colour):
        key = bucket(colour)
        if key not in cache:
            r, g, b = (key >> 10 & 31) * 8 + 4, (key >> 5 & 31) * 8 + 4, (key & 31) * 8 + 4
            best = min(range(len(colours)),
                       key=lambda i: (2 * (colours[i][0] - r) ** 2 + 3 * (colours[i][1] - g) ** 2 +
                                      (colours[i][2] - b) ** 2, i))
            cache[key] = palette.SCENIC_SLOTS[best]
        return cache[key]

    for name, files in OUTPUTS.items():
        for path, shrink in files:
            rows = full[name]
            if shrink == 2:
                rows = [[tuple((rows[2 * y][2 * x][c] + rows[2 * y][2 * x + 1][c] +
                                rows[2 * y + 1][2 * x][c] + rows[2 * y + 1][2 * x + 1][c] + 2) // 4
                               for c in range(3)) for x in range(WIDTH // 2)] for y in range(HEIGHT // 2)]
            indexed = [[index_of(colour) for colour in row] for row in rows]
            if name == "cockpit":
                cockpit.decorate(indexed)
            target = os.path.join(out, path)
            os.makedirs(os.path.dirname(target), exist_ok=True)
            pngio.write_indexed(target, len(indexed[0]), len(indexed), indexed, table)
            print(path, len(indexed[0]), "x", len(indexed), os.path.getsize(target), "bytes")
    chart_table.write(out, table)
    room.write(out, table)
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))
