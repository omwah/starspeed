"""Turns the rooms Blender rendered (tools/rooms.py) into the game's indexed pictures and scenes.

    pictures.py <renders dir> <game dir> [name ...]
    pictures.py --lamps <game dir>        # paints the window lamps on pictures/cockpit.png as it stands

Writes <game dir>/pictures/{cockpit,hornet_panel,trade_back,room_back,room_fans,frame,title,ending,
chart_table,bridge_room}.png, <game dir>/scenes/ending_{winter,cast,fair}.png with ending.json, ending_cast.json
and ending_fair.json, <game dir>/scenes/<terrain>.png and .json, <game dir>/sprites/<speaker>.png (the speaker's
frames, which speaker_sprites.py makes a sprite of, writing sprites/<speaker>.json and scenes/2d/<speaker>.json),
<game dir>/scenes/<people>_ship.png and .json (the three ships from inside: terrains with no speaker of their own). Every
picture carries the shared palette; wells the layouts draw in are made plain, the cockpit's and
the hornet's views are checked to be clear of the room and then made clear, their moving pieces
are drawn where places.py says they are cut from, and a terrain's
glowing parts are written in the two cycled runs so that turning them makes the light move.
Needs numpy, scipy and Pillow.
"""
import json
import os
import sys

sys.dont_write_bytecode = True

import numpy as np
from scipy.ndimage import gaussian_filter

import bridge_room as bridge
import cabins
import chart_table
import ending_places as E
import font
import orrow
import places
import quantise as Q
import sesh
import speaker_sprites
import vellid
import warden

P = Q.pal()
BLACK = P["ramps"]["grey"][0]  # the darkest grey: opaque black (entry 0 is clear)


def ramp(name, step):
    first, count = P["ramps"][name]
    return first + max(0, min(count - 1, step))


def fill(idx, rect, value, k=1):
    x, y, w, h = (int(v * k) for v in rect)
    idx[y:y + h, x:x + w] = value


def bloom(rgb, threshold=0.72, amount=0.9):
    bright = np.clip(rgb - threshold, 0, None)
    out = rgb.copy()
    for sigma, gain in ((6, 0.9), (22, 0.7), (60, 0.5)):
        out += amount * gain * np.stack([gaussian_filter(bright[..., c], sigma) for c in range(3)], axis=-1)
    return np.clip(out, 0, 1)


def load(src, name, size=None):
    return Q.read_rgba(os.path.join(src, name + ".png"), size)


def bar_piece(w, h, name, lo, hi, cap=None):
    """A gauge's piece: a column of the ramp, brightest at its top, with a cap. It is shaded as a lit
    tube: darker towards its sides, a line of light left of its middle (the same entries as a flat one)."""
    out = np.zeros((h, w), dtype=np.uint8)
    at = (np.arange(w) + 0.5) / w
    shade = np.where((at > 0.3) & (at < 0.42), 1, np.where((at < 0.16) | (at > 0.8), -1, 0))
    for y in range(h):
        level = int(round(hi - (hi - lo) * y / max(1, h - 1)))
        out[y, :] = [ramp(name, max(lo, min(hi, level + int(d)))) for d in shade]
    out[:, 0] = ramp(name, lo)
    out[:, -1] = ramp(name, lo)
    out[np.arange(h) % 6 == 5, :] = ramp(name, max(0, lo - 2))
    if cap is not None:
        out[:3, :] = cap
    return out


def clear_view(rgba, rect, name):
    """Checks a room against its view: the render is clear all through the rectangle, so nothing of the
    room stands in the view, and solid everywhere else, so nothing of the view is lost behind the room."""
    x, y, w, h = rect
    inside = rgba[max(0, y + 1):y + h - 1, max(0, x + 1):x + w - 1, 3]
    assert inside.max() < 0.02, "%s: something stands in the view" % name
    solid = rgba[..., 3] > 0.5
    solid[max(0, y):y + h, max(0, x):x + w] = True
    assert solid.all(), "%s: the room is open outside its view" % name


def column_piece(w, h, name, lo, hi, cap):
    """The speed's piece: a lit column in segments, as wide as its well, which the game slides down as the
    tug slows, so that it reads as a bar that stands as high as the speed."""
    out = bar_piece(w, h, name, lo, hi, cap=cap)
    out[np.arange(h) % 6 == 5, :] = BLACK
    out[:, :2] = out[:, -2:] = BLACK
    return out


def window_lamps(idx):
    """Paints the four window lamps of the cockpit's picture as they are with none lit: the mount at the
    four corners of each lamp's box and round it, and inside them the dark glass, its shade and its glint, which the
    layout's indicators paint again in the game (dark or lit). Painting it twice changes nothing."""
    grey = range(P["ramps"]["grey"][0], P["ramps"]["grey"][0] + P["ramps"]["grey"][1])
    for x, y, w, h in places.INDICATOR_LAMPS:
        for (cx, cy), entry in zip(((0, 0), (w - 1, 0), (0, h - 1), (w - 1, h - 1)), places.LAMP_CORNERS):
            idx[y + cy, x + cx] = entry
        # (the rendered lamp's lit edge, where it reaches a pixel past the box, is made the mount's grey)
        for j in range(y - 1, y + h + 1):
            for i in range(x - 1, x + w + 1):
                inside = x <= i < x + w and y <= j < y + h
                if not inside and idx[j, i] not in grey:
                    idx[j, i] = places.LAMP_CORNERS[0 if j < y + h // 2 else 2]
        idx[y + h, x + 1:x + w - 1] = places.LAMP_UNDER
        for (dx, dy, pw, ph), part in places.LAMP_PIECES:
            idx[y + dy:y + dy + ph, x + dx:x + dx + pw] = places.LAMP_OFF[part]


def cockpit_lamps(game):
    """Paints the window lamps on the cockpit's picture as it stands (`pictures.py --lamps <game dir>`), for
    a change of the lamps alone, which needs no new render."""
    path = os.path.join(game, "pictures", "cockpit.png")
    idx = Q.read_indexed(path)
    window_lamps(idx)
    Q.write_indexed(path, idx, P)


def cockpit(src, game):
    L, vent, craft = places.COCKPIT, places.VENT_BARS, places.CRAFT_BARS
    rgba = load(src, "cockpit", (960, 540))
    clear_view(rgba, L["window"], "cockpit")
    # (a little light spills from the lamps)
    idx = Q.quantise(bloom(rgba[..., :3], 0.8, 0.3), dither=0.03, p=P)
    fill(idx, L["window"], 0)
    for key in ("message", "hull_bar", "display", "radar", "crosses", "slider", "fuel", "power_bar", "compass_plate",
                "hull_window"):
        fill(idx, L[key], BLACK)
    # the word over the hull's window, painted on the panel: dark letters, sharp at the picture's own size
    word, (x, y) = places.HULL_LABEL
    for ch in word:
        rows = places.LABEL_LETTERS[ch]
        for j, row in enumerate(rows):
            for i, mark in enumerate(row):
                if mark == "#":
                    idx[y + j, x + i] = ramp("paint", 1)
        x += len(rows[0]) + places.LABEL_GAP
    # the bars lie in two wells, and the dials in round seats: a disc in each one's square
    for rows in (vent, craft):
        fill(idx, (rows[0][0] - 2, rows[0][1] - 2, rows[0][2] + 4, rows[-1][1] + rows[-1][3] - rows[0][1] + 4), BLACK)
    yy, xx = np.mgrid[0:idx.shape[0], 0:idx.shape[1]]
    for key in ("compass", "gauge_speed", "gauge_integrity"):
        x, y, w, h = L[key]
        idx[np.hypot(xx - (x + w / 2 - 0.5), yy - (y + h / 2 - 0.5)) <= w / 2] = BLACK
    # the lance's meter: red segments, which the game darkens from the top by the lance's wait (none of it is
    # the black the game would light)
    x, y, w, h = L["meter"]
    idx[y:y + h, x:x + w] = bar_piece(w, h, "stop", 2, 5)
    # the moving pieces, inside the view, where the game cuts them from and nothing shows them
    x, y, w, h = L["slider_piece"]
    idx[y:y + h, x:x + w] = column_piece(w, h, "glow", 12, 24, ramp("glow", 30))
    x, y, w, h = L["fuel_piece"]
    idx[y:y + h, x:x + w] = bar_piece(w, h, "signal", 6, 12, cap=ramp("signal", 15))
    window_lamps(idx)
    Q.write_indexed(os.path.join(game, "pictures", "cockpit.png"), idx, P)


def hornet_panel(src, game):
    L = places.HORNET
    rgba = load(src, "hornet_panel", (960, 540))
    clear_view(rgba, (0, -1, 960, L["view_h"] + 1), "hornet_panel")
    idx = Q.quantise(bloom(rgba[..., :3], 0.8, 0.3), dither=0.03, p=P)
    idx[:L["view_h"], :] = 0
    for key in ("radar", "gauges", "system_name"):
        fill(idx, L[key], BLACK)
    w, h = L["piece"]
    for (x, y), name in zip(L["piece_cuts"], ("signal", "go", "stop")):
        idx[y:y + h, x:x + w] = bar_piece(w, h, name, 2, 6 if name != "signal" else 12, cap=ramp(name, 7))
    Q.write_indexed(os.path.join(game, "pictures", "hornet_panel.png"), idx, P)


def trade_back(src, game):
    L = places.TRADE
    rgba = load(src, "trade_back")
    idx = Q.quantise(rgba[..., :3], dither=0.03, p=P)
    for key in ("left_list", "right_list", "offer", "request", "value_bar", "caption", "title"):
        fill(idx, L[key], BLACK, 2)
    Q.write_indexed(os.path.join(game, "pictures", "trade_back.png"), idx, P)


def room_back(src, game):
    L = places.ROOM
    rgba = load(src, "room_back")
    # (a little light spills from the lit lines and the core)
    idx = Q.quantise(bloom(rgba[..., :3], 0.82, 0.35), dither=0.03, p=P)
    # the wells: square, or a disc about the socket's middle in the bays whose mountings are round (the
    # room is drawn a little larger than its sheet of places: places.room_px)
    radius = places.room_len(L["socket_radius"])
    yy, xx = np.mgrid[0:idx.shape[0], 0:idx.shape[1]]
    for bay, is_round in zip(L["sockets"], L["socket_round"]):
        for x, y in bay:
            if is_round:
                cx, cy = places.room_px(x + 20, y + 20)
                idx[np.hypot(xx - (cx - 0.5), yy - (cy - 0.5)) <= radius] = BLACK
            else:
                px, py = places.room_px(x, y)
                fill(idx, (px, py, places.room_len(40), places.room_len(40)), BLACK)
    for x, y in L["spare_cells"]:
        px, py = places.room_px(x, y)
        fill(idx, (px, py, places.room_len(40), places.room_len(32)), BLACK)
    x, y, w, h = L["text_bed"]
    px, py = places.room_px(x, y)
    fill(idx, (px, py, places.room_len(w), places.room_len(h)), BLACK)
    # the bed of the hull's gauge
    fill(idx, places.room_hull()["bed"], BLACK)
    Q.write_indexed(os.path.join(game, "pictures", "room_back.png"), idx, P)


def room_fans(src, game):
    """The sheet of the engine room's fans turning: each fan's pictures, the blades a step on in each, clear
    outside the disc inside its shroud so that nothing else of the room is drawn over. The colours are found as
    the room's are, with the dither's pattern where the room's own has it."""
    cuts, (width, height) = places.room_fan_cuts()
    sheet = np.zeros((height, width), dtype=np.uint8)
    for k, mine in enumerate(cuts):
        cx, cy, radius = places.room_fan_disc(k)
        x0, y0, side = places.room_fan_box(k)
        yy, xx = np.mgrid[0:side, 0:side]
        disc = np.hypot(xx + x0 - (cx - 0.5), yy + y0 - (cy - 0.5)) <= radius
        rx, ry, rw, rh = places.room_fan_rendered(k)
        for at, (x, y, w, h) in enumerate(mine):
            rgba = load(src, "room_fans.%d.%d" % (k, at))
            assert rgba.shape[:2] == (rh, rw), "room_fans.%d.%d is not its fan's part of the room" % (k, at)
            # (the same spill of light as the room's, and the picture laid where it lies in a field of the
            # dither's cells, so that the pattern joins the room's)
            padded = np.zeros((rh + ry % 8, rw + rx % 8, 3), dtype=np.float32)
            padded[ry % 8:, rx % 8:] = bloom(rgba[..., :3], 0.82, 0.35)
            idx = Q.quantise(padded, dither=0.03, p=P)[ry % 8:, rx % 8:]
            idx = idx[y0 - ry:y0 - ry + side, x0 - rx:x0 - rx + side].copy()
            idx[~disc] = 0
            sheet[y:y + h, x:x + w] = idx
    Q.write_indexed(os.path.join(game, "pictures", "room_fans.png"), sheet, P)


def frame(src, game):
    rgba = load(src, "frame", (960, 540))
    idx = Q.quantise(bloom(rgba[..., :3], 0.8, 0.3), dither=0.03, p=P)
    fill(idx, places.FRAME["window"], BLACK)
    Q.write_indexed(os.path.join(game, "pictures", "frame.png"), idx, P)


def title(src, game):
    rgba = load(src, "title", (960, 540))
    rgb = bloom(rgba[..., :3], 0.6, 1.0)
    # the game's name, in its own letters
    face = dict(font.faces()["talk"][0])
    face["gap"] = 1.6
    word = font.lettering("THE LONG EBB", face, 3.2)
    h, w = word.shape
    x0, y0 = (960 - w) // 2, 34
    shade = gaussian_filter(word, 5)
    for c in range(3):
        rgb[y0:y0 + h, x0:x0 + w, c] *= 1 - 0.75 * np.clip(shade * 1.6, 0, 1)
    glow = gaussian_filter(word, 2.5)
    tint = np.array(P["colours"][ramp("glow", 16)]) / 255.0
    rgb[y0:y0 + h, x0:x0 + w] += glow[..., None] * tint * 0.6
    idx = Q.quantise(np.clip(rgb, 0, 1), dither=0.035, p=P)
    rows = np.linspace(0, 1, h)[:, None] * np.ones((1, w))
    letter = (ramp("glow", 30) - np.round(rows * 9)).astype(np.uint8)
    part = idx[y0:y0 + h, x0:x0 + w]
    part[word > 0.5] = letter[word > 0.5]
    Q.write_indexed(os.path.join(game, "pictures", "title.png"), idx, P)


# The light that stays lit in what rises at the end, for each outcome (ending_art.py renders such a
# light in its BEACON colour when the ark is rendered alone): an entry outside the glow's range.
ENDING_LIGHTS = {"winter": ramp("paint", 15), "cast": ramp("ice", 15), "fair": ramp("vellid", 15)}
# The ramps each of the ending's scenes is kept to, so that each is of one light. The wintering's has
# no grey: its shadows are the Ebb's cold dark, and none of it is the black that is made clear (no
# star shows through the ark or beside the dark the words stand on).
ENDING_RAMPS = {"winter": ["steel", "warden", "ice", "paint", "glow"],
                "cast": ["grey", "steel", "warden", "ice", "paint", "glow", "orrow"],
                "fair": ["grey", "steel", "paint", "dust", "glow", "orrow", "signal"]}


def ending_scene(src, game):
    """The three scenes of the ending, one for each outcome: the ark in the right-hand third, the
    picture let go dark to the left of her and clear where it is black, so that the stars show and
    the words have a quiet ground. `scenes/2d/ending.json` (the ending's own) is the wintering's."""
    width = E.SPACE[0]
    lit = np.clip((np.arange(width) - E.DARK) / float(E.LIT - E.DARK), 0, 1)
    lit = (lit * lit * (3 - 2 * lit))[None, :, None]
    for name in E.OUTCOMES:
        rgba = load(src, "ending_" + name, E.SPACE)
        rgb = bloom(rgba[..., :3] * lit, 0.8, 0.35)
        idx = Q.quantise(rgb, Q.entries(P, ENDING_RAMPS[name]), dither=0.03, p=P)
        idx[idx == BLACK] = 0
        Q.write_indexed(os.path.join(game, "scenes", "2d", "ending_%s.png" % name), idx, P)
        # a scene of one frame, which the ending plays under its words until a key is pressed
        with open(os.path.join(game, "scenes", "2d", "ending.json" if name == "winter" else "ending_%s.json" % name), "w") as f:
            json.dump({"picture": "ending_%s.png" % name, "space": list(E.SPACE), "at": [0, 0],
                       "frames": [[0, 0, E.SPACE[0], E.SPACE[1]]], "loop": [0], "ticks_a_frame": 255}, f, indent=1)
            f.write("\n")


def ending(src, game):
    """What rises at the end of each outcome, side by side in the order the story numbers them: the
    ark alone, cut from her own render where the scene showed her, in the glow's range only (its
    lightness is all that is kept: the ending turns the range from black to the outcome's colour),
    but for her lights, which stay lit."""
    x0, y0, w, h = E.SAIL
    first, count = P["ramps"]["glow"]
    out = np.zeros((h, w * len(E.OUTCOMES)), dtype=np.uint8)
    t = (np.tile(Q.BAYER8, (h // 8 + 1, w // 8 + 1))[:h, :w] + 0.5) / 64.0 - 0.5
    for k, name in enumerate(E.OUTCOMES):
        rgba = load(src, "ending_%s_sail" % name, E.SPACE)[y0:y0 + h, x0:x0 + w]
        r, g, b, a = (rgba[..., c] for c in range(4))
        there = a >= 0.5
        beacon = there & (r > 0.45) & (b > 0.45) & (g < 0.5 * np.minimum(r, b))
        light = 0.2126 * r + 0.7152 * g + 0.0722 * b
        # (the brightest of her is the top of the range, whatever light the outcome left her in)
        level = np.clip(light / np.percentile(light[there & ~beacon], 99.5), 0, 1) ** 0.85
        step = np.clip(np.round(1 + level * (count - 2) + t), 1, count - 1).astype(np.uint8)
        part = np.where(there, first + step, 0).astype(np.uint8)
        part[beacon] = ENDING_LIGHTS[name]
        out[:, k * w:(k + 1) * w] = part
    Q.write_indexed(os.path.join(game, "pictures", "ending.png"), out, P)


TERRAINS = {"lectern": ("vellid", "Vellid", 2, "Lectern"), "anvil": ("orrow", "Orrow", 3, "Anvil"),
            "shepherd": ("sesh", "Sesh", 4, "Shepherd"), "bridge": ("warden", "Warden", 5, "Harbour")}
# A speaker's frames: how many (the order they are shown in is speaker_sprites.py's), and the light
# that spills from the bright parts of its terrain (None for none). Four in a row of the sheet.
# `calm` takes that much of the colour out of a figure's brightest parts, so that pale fur or skin
# under a warm lamp stays on its own ramp and is not written in the lamps' yellows.
SPEAKERS = {"vellid": dict(frames=len(vellid.FRAMES), bloom=(0.8, 0.3), calm=0.6),
            "orrow": dict(frames=len(orrow.FRAMES), bloom=(0.8, 0.3)),
            "sesh": dict(frames=len(sesh.FRAMES), bloom=(0.8, 0.3), calm=0.6),
            # (the Warden is bloomed frame by frame below, from what its first frame holds still)
            "warden": dict(frames=warden.FRAMES, bloom=None, across=warden.COLUMNS)}
ACROSS = 4


def backdrop(src, game, name, how, system=None):
    """A terrain's picture and its record: the render on the palette, its glowing parts written in
    the two cycled runs. `system` is the place it is of (a ship's has none)."""
    rgba = load(src, name)
    idx = Q.quantise(bloom(rgba[..., :3], *how["bloom"]) if how["bloom"] else rgba[..., :3], dither=0.03, p=P)
    sh = load(src, name + ".shimmer")
    covered = sh[..., 2] > 0.5
    step = np.minimum((sh[..., 0] * 8).astype(np.int32), 7)
    warm = sh[..., 1] > 0.5
    first_w, first_c = P["ramps"]["shimmer_warm"][0], P["ramps"]["shimmer_cool"][0]
    idx[covered & warm] = (first_w + step)[covered & warm]
    idx[covered & ~warm] = (first_c + step)[covered & ~warm]
    Q.write_indexed(os.path.join(game, "scenes", "2d", name + ".png"), idx, P, clear=False)
    record = {"kind": "terrain", "picture": name + ".png", "system": system, "space": [1920, 1080],
              "at": [0, 0], "size": [1920, 680],
              "turns": [{"first": first_w, "count": 8, "way": 1}, {"first": first_c, "count": 8, "way": -1}]}
    if system is None:
        del record["system"]
    with open(os.path.join(game, "scenes", "2d", name + ".json"), "w") as f:
        json.dump(record, f, indent=1)
        f.write("\n")


def ship(src, game, name):
    """A speaker's own ship from inside (cabins.py): a terrain for the speaker its people has, made
    as that speaker's hall is, so that the speaker lies on it as it does on the hall."""
    backdrop(src, game, name, SPEAKERS[cabins.SHIPS[name]])


def terrain(src, game, name):
    speaker, _, _, system = TERRAINS[name]
    how = SPEAKERS[speaker]
    backdrop(src, game, name, how, system)
    # the speaker: its frames, in rows of ``across`` (the Warden's turn is its own)
    _, _, fw, fh = (v * 2 for v in places.TALK["figure"])
    count, across = how["frames"], how.get("across", ACROSS)
    cells = [[(k % across) * fw, (k // across) * fh, fw, fh] for k in range(count)]
    strip = np.zeros((fh * ((count + across - 1) // across), fw * across), dtype=np.uint8)
    first = None
    for k, (cx, cy, _, _) in enumerate(cells):
        fr = load(src, "%s.%d" % (speaker, k))
        assert fr.shape[:2] == (fh, fw), fr.shape
        if speaker == "warden":
            # What does not move is taken from the first frame, so that the render's grain does not
            # crawl over the desk from frame to frame; and its lamp, its eyes and the lit keys spill
            # a little light on what is beside them.
            if first is None:
                first = fr
            else:
                moved = gaussian_filter(np.abs(fr - first).max(axis=-1), 1.2) > 0.02
                fr = np.where(moved[..., None], fr, first)
            rgb = bloom(fr[..., :3] * fr[..., 3:], 0.8, 0.22)
        else:
            rgb = fr[..., :3]
            if how.get("calm"):
                top = rgb.max(axis=-1, keepdims=True)
                bright = np.clip((top - 0.55) / 0.4, 0, 1)
                rgb = rgb + (rgb.mean(axis=-1, keepdims=True) * 0.25 + top * 0.75 - rgb) * bright * how["calm"]
        part = Q.quantise(rgb, dither=0.03, p=P)
        part[fr[..., 3] < 0.5] = 0
        strip[cy:cy + fh, cx:cx + fw] = part
    # (the sheet of a sprite speaker: speaker_sprites.py cuts its frames into the tags `idle` and
    # `talk`, and writes the sprite and the scene that names it)
    os.makedirs(os.path.join(game, "sprites"), exist_ok=True)
    Q.write_indexed(os.path.join(game, "sprites", speaker + ".png"), strip, P)
    speaker_sprites.write(game, speaker)


SYSTEMS = ("harbour", "margin", "lectern", "anvil", "slag", "shepherd", "lowwater")
SYSTEM_SIZE = (864, 552)
SYSTEM_STIR = 0.09
# The ramps each place is drawn in: its sun's own, the dust's, and those of what is built there.
SYSTEM_RAMPS = {
    "harbour": ("glow", "paint", "dust", "steel", "grey", "warden", "signal", "stop", "go"),
    "margin": ("vellid", "dust", "glow", "warden"),
    "lectern": ("vellid", "dust", "glow", "warden"),
    "anvil": ("orrow", "glow", "dust", "grey", "paint", "warden", "steel"),
    "slag": ("orrow", "glow", "ice", "dust", "warden"),
    "shepherd": ("sesh", "ice", "signal", "steel", "glow", "warden"),
    "lowwater": ("ice", "warden", "steel"),
}


def bridge_room(src, game):
    """The ark's bridge to walk about (bridge_room.py): its picture, the Warden's frames in it and the stand-in's."""
    rgba = load(src, "bridge_room")
    # (What has hardly a colour of its own, the plates of the deck and the walls, is cooled to the steel the bridge is
    # made of: the palette has no dull warm greys, and mapped as they are they come out in blots of green and rust.)
    top = rgba[..., :3].max(axis=-1, keepdims=True)
    dull = np.clip(6.0 - 7.0 * top, 0, 1) * np.clip(1.6 - 3.2 * (top - rgba[..., :3].min(axis=-1, keepdims=True)) / np.maximum(top, 0.02), 0, 1)
    rgba[..., :3] *= 1 + dull * (np.array([0.74, 0.98, 1.26], dtype=np.float32) - 1)
    Q.write_indexed(os.path.join(game, "pictures", "bridge_room.png"),
                    Q.quantise(bloom(rgba[..., :3], 0.8, 0.35), Q.entries(P, without=["grey"]), dither=0.03, p=P), P, clear=False)
    # the Warden: what a frame does not move is the first frame's, as its translator's sheet is made (terrain, above)
    _, _, w, h = bridge.WARDEN_BOX
    across, count = bridge.WARDEN_ACROSS, len(bridge.WARDEN_POSES)
    sheet, first = np.zeros((h * -(-count // across), w * across), dtype=np.uint8), None
    for k in range(count):
        fr = load(src, "bridge_warden.%d" % k, (w, h))
        if first is None:
            first = fr
        moved = gaussian_filter(np.abs(fr - first).max(axis=-1), 1.2) > 0.02
        fr = np.where(moved[..., None], fr, first)
        idx = Q.quantise(bloom(fr[..., :3] * fr[..., 3:], 0.8, 0.22), dither=0.03, p=P)
        idx[fr[..., 3] < 0.5] = 0
        sheet[k // across * h:(k // across + 1) * h, k % across * w:(k % across + 1) * w] = idx
    Q.write_indexed(os.path.join(game, "sprites", "bridge_warden.png"), sheet, P)
    # the stand-in: a shadow lies under its feet, thinning out to its edge
    w, h = bridge.PILOT_BOX
    across, count = bridge.PILOT_ACROSS, len(bridge.PILOT_FRAMES)
    y, x = np.mgrid[0:h, 0:w]
    out = np.hypot((x - bridge.PILOT_FEET[0]) / 66.0, (y - bridge.PILOT_FEET[1] - 2) / 19.0)
    grain = np.tile(Q.BAYER8, (h // 8 + 1, w // 8 + 1))[:h, :w] / 64.0
    shadow = np.where(out + 0.45 * grain < 1.0, P["ramps"]["steel"][0], 0)
    sheet = np.zeros((h * -(-count // across), w * across), dtype=np.uint8)
    for k in range(count):
        fr = load(src, "bridge_pilot.%d" % k, (w, h))
        idx = Q.quantise(fr[..., :3], dither=0.025, p=P)
        idx = np.where(fr[..., 3] < 0.5, shadow, idx)
        sheet[k // across * h:(k // across + 1) * h, k % across * w:(k % across + 1) * w] = idx
    Q.write_indexed(os.path.join(game, "sprites", "bridge_pilot.png"), sheet, P)


def system(src, game, name):
    """A place of the system page: the render reduced to the page's rectangle, its lights spilt a
    little, on the palette's steady colours (no clear entry and none of the cycled runs)."""
    rgba = load(src, "system_" + name, SYSTEM_SIZE)
    rgb = bloom(rgba[..., :3], 0.8, 0.5)
    # (the palette has no colours between its ramps, so where two meet in a soft edge each of red,
    # green and blue is stirred by its own pattern and the edge comes out as a weave of both)
    h, w = rgb.shape[:2]
    t = (np.tile(Q.BAYER8, (h // 8 + 2, w // 8 + 2)) + 0.5) / 64.0 - 0.5
    for ch, (dx, dy) in enumerate(((0, 0), (3, 5), (6, 2))):
        rgb[..., ch] += t[dy:dy + h, dx:dx + w] * SYSTEM_STIR
    idx = Q.quantise(np.clip(rgb, 0, 1), Q.entries(P, SYSTEM_RAMPS[name]), dither=0.03, p=P)
    Q.write_indexed(os.path.join(game, "pictures", "systems", name + ".png"), idx, P, clear=False)


MAKERS = {"cockpit": cockpit, "hornet_panel": hornet_panel, "trade_back": trade_back, "room_back": room_back,
          "room_fans": room_fans,
          "frame": frame, "title": title, "ending_scene": ending_scene, "ending": ending,
          "chart_table": chart_table.picture, "bridge_room": bridge_room}
for _t in TERRAINS:
    MAKERS[_t] = (lambda src, game, t=_t: terrain(src, game, t))
for _c in cabins.SHIPS:
    MAKERS[_c] = (lambda src, game, c=_c: ship(src, game, c))
for _s in SYSTEMS:
    MAKERS["system_" + _s] = (lambda src, game, s=_s: system(src, game, s))


def main():
    if sys.argv[1] == "--lamps":
        cockpit_lamps(sys.argv[2])
        print("the cockpit's window lamps")
        return
    src, game = sys.argv[1], sys.argv[2]
    for name in sys.argv[3:] or list(MAKERS):
        MAKERS[name](src, game)
        print(name)


if __name__ == "__main__":
    main()
