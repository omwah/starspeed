"""The set's cockpit, laid out in 640 x 360 units: The Long Ebb's panel made two thirds as large.

A unit is then 2, 3, 4 or 6 pixels at 1280 x 720, 1920 x 1080, 2560 x 1440 and 3840 x 2160. The picture is made by
the mean of each 1.5 x 1.5 pixels of the source and put to the palette's own entries; the places of the instruments go
with it. Standard library only.
"""

import json
import os

import png

LIVE = list(range(1, 17)) + list(range(17, 224))


def _smaller(rows, palette, x0, y0, w, h, out_w, out_h, near, clear=None):
    """A piece of a picture at another size. Where most of a pixel is `clear`, the pixel is clear."""
    out = []
    for y in range(out_h):
        top, foot = y * h / out_h, (y + 1) * h / out_h
        row = bytearray()
        for x in range(out_w):
            left, right = x * w / out_w, (x + 1) * w / out_w
            r = g = b = whole = seen = 0.0
            for j in range(int(top), min(h, int(foot - 1e-9) + 1)):
                hj = min(foot, j + 1) - max(top, j)
                for i in range(int(left), min(w, int(right - 1e-9) + 1)):
                    k = hj * (min(right, i + 1) - max(left, i))
                    whole += k
                    e = rows[y0 + j][x0 + i]
                    if e == clear:
                        continue
                    seen += k
                    c = palette[e]
                    r, g, b = r + k * c[0], g + k * c[1], b + k * c[2]
            row.append(clear if clear is not None and seen < whole * 0.5 else near(r / seen, g / seen, b / seen))
        out.append(row)
    return out


def _paste(rows, piece, x, y):
    for j, row in enumerate(piece):
        rows[y + j][x:x + len(row)] = row


def two_thirds(value):
    return round(value * 2 / 3)


def _rect(r):
    x0, y0 = two_thirds(r["x"]), two_thirds(r["y"])
    return {"x": x0, "y": y0, "w": two_thirds(r["x"] + r["w"]) - x0, "h": two_thirds(r["y"] + r["h"]) - y0}


def layout(old):
    """The Long Ebb's layout at two thirds, without what this set does not use (crafts, windows, the clock)."""
    new = {k: old[k] for k in ("shape", "stars", "star_spread", "streak", "square_models", "eye", "blink_entries",
                               "glow_first", "sight_colour", "glare_colour", "doors", "field_of_view_setting")}
    new["space"] = [640, 360]
    new["window"] = _rect(old["window"])
    new["star_field"] = [new["window"]["w"] if new["window"]["w"] < 511 else 511, new["window"]["h"]]
    new["focal"] = two_thirds(old["focal"])
    new["sky"] = dict(old["sky"], stars=2048, seed=1223, band=22)
    new["dust"] = old["dust"]
    new["radar"] = dict(_rect(old["radar"]), field=[100, 75])
    new["display"] = dict(_rect(old["display"]), focal=two_thirds(old["display"]["focal"]))
    bar = old["hull_bar"]
    new["hull_bar"] = dict(bar, y=two_thirds(bar["y"]), middle=320, clear_from=200, clear_to=439)
    new["message"] = {"clear": _rect(old["message"]["clear"]), "text": [104, 237], "colour": 14, "turret": [104, 340]}
    new["meter"] = dict(_rect(old["meter"]), full=60)
    new["crosses"] = _rect(old["crosses"])
    s = old["slider"]
    new["slider"] = {"x": two_thirds(s["x"]), "top": two_thirds(s["top"]), "w": 16, "h": 80, "cut": [48, 140],
                     "max_y": two_thirds(s["max_y"]), "travel": 66, "full": s["full"],
                     "true_speed": {"colour": 16, "edge": 1, "overhang": 2},
                     "throttle_tick": {"colour": 213, "edge": 1, "length": 6, "gap": 3}}
    new["fuel"] = {"x": 40, "w": 18, "h": 80, "cut_x": 67, "cut_w": 8, "line_x": 57, "max_y": 333, "travel": 66,
                   "line_colour": 224}
    new["lights"] = old["lights"]
    bars = []
    for bar in old["bars"]:
        if bar["source"] == "item" and bar["item"] != "plating":
            continue
        bars.append(dict(bar, area=_rect(bar["area"])))
    new["bars"] = bars
    small = {"kind": "gauge", "picture": "gauges", "frame": [24, 24],
             "needles": {"count": 24, "columns": 8, "cut": [0, 0]}}
    new["dials"] = [
        {"kind": "gauge", "at": [75, 257], "picture": "dial", "frame": [43, 43],
         "needles": {"count": 64, "columns": 16, "cut": [0, 0]}, "face": [0, 172], "source": "speed", "full": 200},
        dict(small, at=[69, 321], face=[0, 72], source="thrusters", full=1000),
        dict(small, at=[99, 321], face=[24, 72], source="integrity", full=28)]
    new["flight_path"] = dict(old["flight_path"], radius=6, wing=5, fin=4, arrow=6, inset=14)
    new["target_mark"] = dict(old["target_mark"], least=11, most=18, stroke=4, padding=3, arrow=11)
    m = old["missile"]
    new["missile"] = {
        "view_h": 220, "radar": [270, 280], "flash_colour": 14, "gauges": {"x": 480, "y": 280, "w": 67, "h": 53},
        "gauges_max_y": 333, "piece_base": 331, "piece": [20, 48], "filler": {"x": 545, "y": 280, "w": 2, "h": 53},
        "filler_colour": 1, "charge": {"cut": [288, 284], "x": 481}, "speed": {"cut": [309, 284], "x": 502},
        "hull": {"cut": [331, 284], "x": 524}, "dark_bar": m["dark_bar"],
        "system_name": {"x": 87, "y": 301, "w": 133, "h": 11}, "name_colours": m["name_colours"]}
    return new


def make(source, out):
    """Writes the pack's cockpit pictures, layouts/cockpit.json and content/cockpit.json."""
    w, h, rows, palette = png.read(os.path.join(source, "pictures/cockpit.png"))
    near = png.Nearest(palette, LIVE)
    with open(os.path.join(source, "layouts/cockpit.json"), encoding="utf-8") as f:
        old = json.load(f)
    new = layout(old)
    small = _smaller(rows, palette, 0, 0, w, h, 640, 360, near)
    window = new["window"]
    open_entry = rows[old["window"]["y"] + 40][old["window"]["x"] + 400]
    for y in range(window["y"], window["y"] + window["h"]):
        for x in range(window["x"], window["x"] + window["w"]):
            small[y][x] = open_entry
    s = old["slider"]
    _paste(small, _smaller(rows, palette, s["cut"][0], s["cut"][1], s["w"], s["h"], 16, 80, near), 48, 140)
    _paste(small, _smaller(rows, palette, old["fuel"]["cut_x"], s["cut"][1], old["fuel"]["cut_w"], s["h"], 8, 80, near),
           67, 140)
    png.write(os.path.join(out, "pictures/cockpit.png"), small, palette)

    # The small gauges and the dial, a frame at a time, so that no frame has a neighbour's pixels.
    _, _, sheet, _ = png.read(os.path.join(source, "pictures/gauge_sheet.png"))
    gauges = [bytearray(192) for _ in range(96)]
    for j in range(4):
        for i in range(8):
            _paste(gauges, _smaller(sheet, palette, i * 36, j * 36, 36, 36, 24, 24, near, 0), i * 24, j * 24)
    png.write(os.path.join(out, "pictures/gauges.png"), gauges, palette, True)
    _, _, sheet, _ = png.read(os.path.join(source, "pictures/compass_sheet.png"))
    dial = [bytearray(688) for _ in range(215)]
    for j in range(4):
        for i in range(16):
            _paste(dial, _smaller(sheet, palette, i * 64, j * 64, 64, 64, 43, 43, near, 0), i * 43, j * 43)
    _paste(dial, _smaller(sheet, palette, 0, 256, 64, 64, 43, 43, near, 0), 0, 172)
    png.write(os.path.join(out, "pictures/dial.png"), dial, palette, True)

    with open(os.path.join(source, "content/cockpit.json"), encoding="utf-8") as f:
        content = json.load(f)
    lights = [{"x": two_thirds(r["x"]), "y": two_thirds(r["y"]), "width": 6, "height": 6} for r in content["lights"]]
    keep = {k: content[k] for k in ("stars", "radar", "system_names", "glow_shades") if k in content}
    keep.update({"picture": "cockpit", "bracket_picture": "gauges", "lights": lights})
    write_json(os.path.join(out, "layouts/cockpit.json"), new)
    write_json(os.path.join(out, "content/cockpit.json"), keep)


def write_json(path, value):
    with open(path, "w", encoding="utf-8", newline="\n") as f:
        json.dump(value, f, indent=1)
        f.write("\n")
