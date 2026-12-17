"""Turns the eight painted pictures into the pack's indexed pictures, with the Python standard library alone.

    python3 tools/pictures.py <folder holding title.png, ending.png, station.png, moon.png,
    lantern.png, tallow.png, ember.png and navmap.png> [<out>]

The eight originals were made for this pack with an image-generation tool, from the prompts in
tools/prompts.json; they are 1672 x 941 pictures in full colour and are not part of the pack (they are
large, and the pack ships what the game reads). This script is what the pack keeps of them:

  1. each original is scaled down to 640 x 360 by averaging the pixels each new pixel covers;
  2. one palette of 183 colours is made for all eight at once (median cut over their colours, each
     colour weighted by how many pixels have it), and written to tools/palette.json. The game puts up
     a picture's palette when it shows one, so the pictures share it (see tools/palette.py);
  3. each picture is written as an 8-bit palette picture whose indices lie only in the scenic slots
     of that palette (index 0 is clear and is never used):

         pictures/title.png               title.png at 640 x 360 (the menus' and the title's background)
         scenes/2d/ending_picture.png     ending.png at 640 x 360 (the ending's scene)
         pictures/systems/quay.png        station.png at 320 x 180 (the system page of Quay)
         pictures/systems/wick.png        moon.png at 320 x 180 (the system page of Wick)
         scenes/2d/quay.png and wick.png  the same two at 320 x 180 (the terrain of their talks)
         pictures/systems/lantern.png     lantern.png at 320 x 180 (the system page of Lantern)
         pictures/systems/tallow.png      tallow.png at 320 x 180 (the system page of Tallow)
         pictures/systems/ember.png       ember.png at 320 x 180 (the system page of Ember)
         pictures/chart_table.png         navmap.png at 640 x 360 (the star chart's map: layouts/chart.json)

No dithering is used: the pictures are flat paint, and plain indices compress best.
The same originals give the same files. A different set of originals gives a different palette, and then
every drawn picture must be made again (python3 tools/art.py), so run both.
"""
import json
import os
import sys

sys.dont_write_bytecode = True

import palette
import pngio

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.join(HERE, "..")
WIDTH, HEIGHT = 640, 360

# (original, picture at 640 x 360, picture at 320 x 180 or None)
OUTPUTS = {
    "title": [("pictures/title.png", 1)],
    "ending": [("scenes/2d/ending_picture.png", 1)],
    "station": [("pictures/systems/quay.png", 2), ("scenes/2d/quay.png", 2)],
    "moon": [("pictures/systems/wick.png", 2), ("scenes/2d/wick.png", 2)],
    "lantern": [("pictures/systems/lantern.png", 2)],
    "tallow": [("pictures/systems/tallow.png", 2)],
    "ember": [("pictures/systems/ember.png", 2)],
    "navmap": [("pictures/chart_table.png", 1)],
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
    table[1:64] = colours[:63]
    table[96:216] = colours[63:]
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
            target = os.path.join(out, path)
            os.makedirs(os.path.dirname(target), exist_ok=True)
            pngio.write_indexed(target, len(indexed[0]), len(indexed), indexed, table)
            print(path, len(indexed[0]), "x", len(indexed), os.path.getsize(target), "bytes")
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))
