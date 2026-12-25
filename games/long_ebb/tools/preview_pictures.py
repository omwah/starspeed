"""Makes pictures to look the game's art over with: none of them is shipped.

    preview_pictures.py <game dir> <out dir>

Writes into <out dir>: a copy of every picture and scene as it ships; contact_pictures.png,
contact_scenes.png, contact_ships.png (each people aboard its ship beside the same people in its hall), contact_sheets.png and contact_systems.png (the system page's seven places); mock-ups of the screens with placeholder words
(screen_*.png, 1920 x 1080, and contact_screens.png); and a specimen of each font at 2x.
Needs numpy and Pillow.
"""
import json
import os
import shutil
import sys

sys.dont_write_bytecode = True

import numpy as np
from PIL import Image

import ending_places as E
import font
import places
import quantise as Q

P = Q.pal()


def ramp(name, step):
    return P["ramps"][name][0] + step


TEXT, DIM, MARK = ramp("grey", 13), ramp("grey", 8), ramp("mark", 0)


def read(game, rel):
    return Q.read_indexed(os.path.join(game, rel))


def twice(a):
    return np.repeat(np.repeat(a, 2, axis=0), 2, axis=1)


def over(canvas, piece, x, y):
    h = min(piece.shape[0], canvas.shape[0] - y)
    w = min(piece.shape[1], canvas.shape[1] - x)
    part = canvas[y:y + h, x:x + w]
    sel = piece[:h, :w] != 0
    part[sel] = piece[:h, :w][sel]


def cut(sheet, rec, name):
    x, y, w, h = rec["cuts"][name]
    return sheet[y:y + h, x:x + w]


def stars(canvas, seed, count=260):
    rng = np.random.default_rng(seed)
    ys, xs = rng.integers(0, canvas.shape[0], count), rng.integers(0, canvas.shape[1], count)
    for x, y, v in zip(xs, ys, rng.integers(5, 15, count)):
        if canvas[y, x] == 0:
            canvas[y, x] = ramp("grey", int(v))


def rgb(idx, back=(18, 12, 30)):
    out = Q.to_rgb(idx, P)
    out[idx == 0] = back
    return out


def centred(f, canvas, x, y, w, text, value):
    f.draw(canvas, x + (w - f.width(text)) // 2, y, text, value)


def screens(game):
    d = os.path.join(game, "fonts")
    small, large = font.Font(d, "body", 0), font.Font(d, "body", 1)
    with open(os.path.join(game, "pictures", "sheets.cuts.json")) as f:
        cuts = json.load(f)["sheets"]
    out = {}

    # cockpit: the view's stars, a bracket, a line in the bar
    L = places.COCKPIT
    c = twice(read(game, "pictures/cockpit.png"))
    stars(c, 1)
    sheet = read(game, "pictures/cockpit_sheet.png")
    over(c, twice(cut(sheet, cuts["cockpit_sheet"], "bracket")), 2 * 600, 2 * 150)
    x, y, w, h = L["message"]
    centred(small, c, 2 * x, 2 * y + 2, 2 * w, "Hail buoy launched", ramp("signal", 12))
    out["cockpit"] = c

    # hornet panel
    c = twice(read(game, "pictures/hornet_panel.png"))
    stars(c, 2)
    x, y, w, h = places.HORNET["system_name"]
    centred(small, c, 2 * x, 2 * y + 1, 2 * w, "SCREENS", ramp("stop", 6))
    out["hornet_panel"] = c

    # title and the window pages: menu lines
    c = twice(read(game, "pictures/title.png"))
    for i, t in enumerate(("New game", "Load game", "Settings", "Quit")):
        centred(small, c, 0, 2 * (330 + 30 * i), 1920, t, MARK if i == 0 else TEXT)
    out["title"] = c
    c = twice(read(game, "pictures/frame.png"))
    x, y, w, h = places.FRAME["window"]
    centred(small, c, 2 * x, 2 * (y + 30), 2 * w, "PAUSED", TEXT)
    for i, t in enumerate(("Return to the game", "Save game", "Load game", "Settings", "End the game")):
        centred(small, c, 2 * x, 2 * (180 + 30 * i), 2 * w, t, MARK if i == 0 else TEXT)
    out["window_pages"] = c

    # trade
    L = places.TRADE
    c = read(game, "pictures/trade_back.png").copy()
    sheet, rec = read(game, "pictures/trade_sheet.png"), cuts["trade_sheet"]
    x, y, w, h = L["title"]
    centred(large, c, 2 * x, 2 * 18, 2 * w, "Trade", TEXT)
    centred(large, c, 2 * x, 2 * 44, 2 * w, "Orrow", ramp("orrow", 13))
    for key, first in (("left_list", 0), ("right_list", 9)):
        x, y, w, h = L[key]
        for r in range(9):
            name = rec["items"][(first + r) % 21]
            over(c, cut(sheet, rec, name)[::2, ::2], 2 * x + 6, 2 * (y + r * 34) + 10)
            large.draw(c, 2 * x + 64, 2 * (y + r * 34) + 14, "%2d %s" % ((r * 5) % 7, rec["item_names"][(first + r) % 21]),
                       MARK if r == 2 and first == 0 else TEXT)
    for key, names in (("offer", (2, 3)), ("request", (18,))):
        x, y, w, h = L[key]
        for r, n in enumerate(names):
            large.draw(c, 2 * x + 8, 2 * (y + 6 + r * 34), " 2 %s" % rec["item_names"][n], TEXT)
    over(c, cut(sheet, rec, "marker"), 2 * (L["marker_first_x"] + 5 * L["marker_step"]), 2 * L["marker_y"])
    for i, ((x, y, w, h), word) in enumerate(zip(L["buttons"], ("Offer", "Take", "Deal", "Clear", "Values"))):
        over(c, cut(sheet, rec, "marked_button" if i == 2 else "button"), 2 * x, 2 * y)
        centred(large, c, 2 * x, 2 * y + 20, 2 * w, word, TEXT)
    for (x, y, w, h), name in zip(L["arrows"], ("arrow_up", "arrow_down", "arrow_up", "arrow_down")):
        over(c, cut(sheet, rec, name), 2 * x, 2 * y)
    x, y, w, h = L["caption"]
    centred(large, c, 2 * x, 2 * y + 2, 2 * w, "Lance emitter", TEXT)
    out["trade"] = c

    # engine room
    L = places.ROOM
    c = read(game, "pictures/room_back.png").copy()
    sheet, rec = read(game, "pictures/room_parts.png"), cuts["room_parts"]
    marks, mrec = read(game, "pictures/room_marks.png"), cuts["room_marks"]
    fit = (("spin_coil", "thrust_bell"), ("lance_emitter", "lance_lens"), ("fore_screen", "aft_screen"), ("cell_stack",),
           ("star_compass", "range_eye"))
    def put(c, im, x, y, w, h):
        # (set in the middle of its well, as the game sets it)
        over(c, im, *places.room_centre(x, y, w, h, im.shape[1]))

    for b, bay in enumerate(L["sockets"]):
        for k, (x, y) in enumerate(bay):
            part = fit[b][k % len(fit[b])]
            if (b * 3 + k) % 7 == 5:
                put(c, cut(marks, mrec, "ghost." + part), x, y, 40, 40)
            elif (b * 3 + k) % 11 == 4:
                put(c, cut(marks, mrec, "knocked_out"), x, y, 40, 40)
                put(c, cut(marks, mrec, "hit"), x, y, 40, 40)
            else:
                name = part + ".f%d" % (k % 3) if part in rec["lists"] else part
                put(c, cut(sheet, rec, name), x, y, 40, 40)
    for i, (x, y) in enumerate(L["spare_cells"]):
        put(c, cut(sheet, rec, rec["spares"][i]), x, y, 40, 36)
    for i, (x, y) in enumerate(L["lights"]):
        put(c, cut(sheet, rec, "light_on" if i == 3 else "light_off"), x, y, 16, 16)
    # (the tip is in screen pixels: the zone's name, then the listing under it)
    tip = L["tip"]
    centred(large, c, tip["x"], tip["y"], tip["width"], "LANCE", ramp("signal", 12))
    for i, t in enumerate(("2 ... Lance emitters", "1 ... Lance lens")):
        large.draw(c, tip["x"], tip["y"] + (i + 1) * tip["step"], t, TEXT if i else MARK)
    out["engine_room"] = c

    # the four conversations
    L = places.TALK
    buttons, brec = read(game, "pictures/talk_buttons.png"), cuts["talk_buttons"]
    says = {"vellid": "1. You are the ninth vessel of the Patient Hand to come to us. 2. The Ebb is forty days out. "
                      "3. A tide chart is lent, not given.",
            "orrow": "State your debt. The forge remembers every hull that left Anvil unpaid, and the Sesh who "
                     "raid us.",
            "sesh": "Toll or tumble, little tug! One ice, one part, or a wager: which of us reaches the dark first?",
            "warden": "The tug is all we have to pay with. Three loans, forty days. Bring them home and we cast off."}
    choices = ("We need a tide chart.", "I wager I reach the dark before you.", "Ula-of-the-Long-Fall sends me.")
    for i, (terrain, speaker) in enumerate((("lectern", "vellid"), ("anvil", "orrow"), ("shepherd", "sesh"),
                                            ("bridge", "warden"))):
        c = np.full((1080, 1920), ramp("grey", 0), dtype=np.uint8)
        c[:680] = read(game, "scenes/2d/%s.png" % terrain)[:680]
        with open(os.path.join(game, "scenes", "2d", speaker + ".json")) as f:
            sj = json.load(f)
        fx, fy, fw, fh = sj["frames"][1]
        over(c, read(game, "scenes/2d/%s.png" % speaker)[fy:fy + fh, fx:fx + fw], sj["at"][0], sj["at"][1])
        f = font.Font(d, "talk", i)
        x, y, w, h = L["window"]
        c[2 * y:2 * (y + h), 2 * x:2 * (x + w)] = ramp("grey", 1)
        line, row = "", 0
        for word in says[speaker].split() + [None]:
            if word is None or f.width(line + " " + word) > 1016:
                f.draw(c, 2 * 56, 2 * y + 8 + row * f.line, line.strip(), ramp(speaker, 13))
                line, row = "", row + 1
            if word:
                line += " " + word
        for k, name in enumerate(("scroll_up", "scroll_down")):
            sx, sy, sw, sh = L["scroll"][k]
            over(c, cut(buttons, brec, name), 2 * sx, 2 * sy)
        for k, text in enumerate(choices):
            x, y, w, h = L["choices"][k]
            over(c, cut(buttons, brec, "button_lit" if k == 1 else "button"), 2 * x, 2 * y)
            large.draw(c, 2 * x + 16, 2 * y + 8, text, TEXT)
        for k, text in enumerate(("Trade", "Leave")):
            x, y, w, h = L["buttons"][k]
            over(c, cut(buttons, brec, "small_button"), 2 * x, 2 * y)
            large.draw(c, 2 * x + 16, 2 * y + 8, text, TEXT)
        out["talk_" + speaker] = c

    # the ending, for each outcome: the scene with its line, the page on its ground, and what has
    # risen with the closing words under it (the glow is shown as the picture has it, not yet turned)
    text, title = font.Font(d, "closing", 0), font.Font(d, "closing", 1)
    said = json.load(open(os.path.join(game, "words", "screens.json")))["endings"]
    ink = ramp("vellid", 15)
    sx, sy, sw, sh = E.SAIL
    risen = read(game, "pictures/ending.png")
    for k, name in enumerate(E.OUTCOMES):
        words = said[E.NAMES[name]]
        scene = read(game, "scenes/2d/ending_%s.png" % name)
        c = np.zeros((E.SPACE[1], E.SPACE[0]), dtype=np.uint8)
        stars(c, 5 + k, 500)
        over(c, scene, 0, 0)
        text.draw(c, E.NARRATION[0], E.NARRATION[1], words["narration"], ink)
        out["ending_%s_scene" % name] = c
        c = np.zeros((E.SPACE[1], E.SPACE[0]), dtype=np.uint8)
        stars(c, 5 + k, 500)
        over(c, scene, 0, 0)
        px, py, pw, ph = E.PANEL
        c[py:py + ph, px:px + pw] = ink
        e = E.PANEL_EDGE
        c[py + e:py + ph - e, px + e:px + pw - e] = ramp("grey", 0)
        title.draw(c, E.HEADING[0], E.HEADING[1], words["title"], ink)
        text.draw(c, E.PAGE[0], E.PAGE[1], said["prompt"], ink)
        out["ending_%s_page" % name] = c
        c = np.zeros((E.SPACE[1], E.SPACE[0]), dtype=np.uint8)
        stars(c, 5 + k, 500)
        over(c, risen[:, k * sw:(k + 1) * sw], sx, sy)
        title.draw(c, E.CLOSING_TITLE[0], E.CLOSING_TITLE[1], words["title"], ink)
        text.draw(c, E.CLOSING_LINE[0], E.CLOSING_LINE[1], words["closing"], ink)
        out["ending_%s_sail" % name] = c
    c[c == 0] = ramp("grey", 0)
    for k in out:
        out[k][out[k] == 0] = ramp("grey", 0)
    return out


def tile(pieces, cols, cell, back=(40, 30, 56), gap=8):
    """RGB pictures fitted into cells of a grid."""
    rows = (len(pieces) + cols - 1) // cols
    sheet = Image.new("RGB", (cols * (cell[0] + gap) + gap, rows * (cell[1] + gap) + gap), back)
    for i, a in enumerate(pieces):
        im = Image.fromarray(a)
        k = min(cell[0] / im.width, cell[1] / im.height)
        if k < 1:
            im = im.resize((max(1, int(im.width * k)), max(1, int(im.height * k))), Image.LANCZOS)
        sheet.paste(im, (gap + (i % cols) * (cell[0] + gap) + (cell[0] - im.width) // 2,
                         gap + (i // cols) * (cell[1] + gap) + (cell[1] - im.height) // 2))
    return sheet


def main():
    game, out = sys.argv[1], sys.argv[2]
    os.makedirs(out, exist_ok=True)
    for folder in ("pictures", "scenes/2d"):
        for name in sorted(os.listdir(os.path.join(game, folder))):
            if name.endswith(".png"):
                shutil.copy(os.path.join(game, folder, name), os.path.join(out, name))
    eight = ["pictures/%s.png" % n for n in ("cockpit", "hornet_panel", "trade_back", "room_back", "frame", "title", "ending")]
    eight += ["scenes/2d/ending_%s.png" % n for n in E.OUTCOMES]
    tile([rgb(read(game, n)) for n in eight], 2, (960, 540)).save(os.path.join(out, "contact_pictures.png"))
    seven = ("harbour", "margin", "lectern", "anvil", "slag", "shepherd", "lowwater")
    tile([rgb(read(game, "pictures/systems/%s.png" % n)) for n in seven], 4, (864, 552)).save(os.path.join(out, "contact_systems.png"))
    pieces = []
    for terrain, speaker in (("lectern", "vellid"), ("anvil", "orrow"), ("shepherd", "sesh"), ("bridge", "warden")):
        t = read(game, "scenes/2d/%s.png" % terrain)
        s = read(game, "scenes/2d/%s.png" % speaker)
        with open(os.path.join(game, "scenes", "2d", speaker + ".json")) as f:
            cells = json.load(f)["frames"]
        both = np.zeros((820 + 640, 2560), dtype=np.uint8)
        both[:820, 320:2240] = t
        over(both, s[:640, :640], 320 + 640, 20)
        for k in range(4):                     # (the first four frames; the Warden has more)
            x, y, w, h = cells[k * (len(cells) // 4)]
            both[820:, k * 640:(k + 1) * 640] = s[y:y + h, x:x + w]
        pieces.append(rgb(both))
    tile(pieces, 2, (1280, 660)).save(os.path.join(out, "contact_scenes.png"))
    # the three peoples met on a journey: aboard its ship (left) and in its hall (right), each
    # with the speaker's first frame where the conversation puts it
    pieces = []
    for hall, speaker in (("lectern", "vellid"), ("anvil", "orrow"), ("shepherd", "sesh")):
        with open(os.path.join(game, "scenes", "2d", speaker + ".json")) as f:
            sj = json.load(f)
        fx, fy, fw, fh = sj["frames"][0]
        figure = read(game, "scenes/2d/%s.png" % speaker)[fy:fy + fh, fx:fx + fw]
        for terrain in (speaker + "_ship", hall):
            t = read(game, "scenes/2d/%s.png" % terrain).copy()
            over(t, figure, sj["at"][0], sj["at"][1])
            pieces.append(rgb(t))
    tile(pieces, 2, (1920, 820)).save(os.path.join(out, "contact_ships.png"))
    sheets = ("trade_sheet", "room_parts", "room_marks", "talk_buttons", "cockpit_sheet", "stars_sheet", "planets_sheet")
    pieces = []
    for n in sheets:
        a = read(game, "pictures/%s.png" % n)
        a = np.repeat(np.repeat(a, 4, 0), 4, 1) if n == "cockpit_sheet" else a
        pieces.append(rgb(a, (70, 40, 90)))
    tile(pieces, 2, (1120, 640), back=(20, 20, 24)).save(os.path.join(out, "contact_sheets.png"))
    made = screens(game)
    for name, idx in made.items():
        Image.fromarray(Q.to_rgb(idx, P)).save(os.path.join(out, "screen_%s.png" % name))
    tile([Q.to_rgb(i, P) for i in made.values()], 3, (960, 540)).save(os.path.join(out, "contact_screens.png"))
    font.specimen(os.path.join(game, "fonts"), out)
    for name in sorted(os.listdir(out)):
        print(os.path.join(os.path.abspath(out), name))


if __name__ == "__main__":
    main()
