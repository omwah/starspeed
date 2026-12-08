"""Checks that the game's long labels fit the places the screens give them, in the made fonts.

    check_fit.py <fonts dir>

Widths are measured as the game measures them: a font's own pixels divided by its detail are
units of the screen. Screens laid out in 960 x 540 take the body font's first size; those laid out
in 1920 x 1080 its second and the four talk faces. Fails if a label is wider than its place.
"""
import json
import os
import sys

sys.dont_write_bytecode = True

import ending_places
import font
import places

CHOICES = ["What do we need?", "What can I pay with?", "How long?", "Fuel", "Cast off.", "Not yet.",
           "Ask the Vellid to take us in.", "Ask the Orrow to take us in.", "Ask the Sesh to take us in.",
           "Tell me of the Ebb.", "Tell me of the others.", "We need a tide chart.", "Ask at Lectern.", "The Orrow?",
           "The Sesh?", "Pay in instruments.", "Carry your archive out.", "I know where the Sesh herd.",
           "Give it, or we take it.", "A second chart.", "Shelter the ark.", "I spoke badly.",
           "I owe the forge nothing.", "I come to incur one.", "My ark is dying.", "Then I will go.",
           "We need a keel weld.", "What of the Sesh?", "Pay in guns.", "I will swear.", "The bounty is done.",
           "I swear.", "No.", "I will hunt them.", "Plating for your pardon.", "One ice.", "A part, then.",
           "I wager I reach the dark before you.", "Ula-of-the-Long-Fall sends me.", "We need a wake line.",
           "What of the Orrow?", "Pay in drive parts.", "Read this chart.", "I will run your gauntlet.",
           "Then we are even.", "Wager me a Wingman.", "Done.", "Ready."]
ITEMS = ["Spin coil", "Thrust bell", "Lance emitter", "Lance lens", "Fore screen", "Aft screen", "Cell stack",
         "Ebb clock", "Range eye", "Gnat", "Hornet", "Maul", "Scoop pod", "Hail buoy", "Plating", "Seed case",
         "Fuel", "Tide chart", "Keel weld", "Wake line", "Ballast ice", "Gunner", "Wingman"]
PLURALS = ["Spin coils", "Thrust bells", "Lance emitters", "Lance lenses", "Fore screens", "Aft screens",
           "Cell stacks", "Ebb clocks", "Range eyes", "Plating", "Gunners", "Wingmen"]
NAMES = ["Vellid", "Orrow", "Sesh", "Warden", "Harbour", "Margin", "Lectern", "Anvil", "Slag", "Shepherd", "Lowwater",
         "Patient Hand", "Marrow", "Fair wind", "Cast off", "Wintering", "The Long Ebb"]
ZONES = ["DRIVE", "LANCE", "SCREENS", "POWER", "EYES"]
BUTTONS = ["Trade", "Leave", "Offer", "Take", "Deal", "Clear", "Values"]
MESSAGES = ["Hail buoy launched", "No reply to the hail buoy", "Toll or tumble.", "State your debt.",
            "Lance emitter knocked out", "The Sesh demand a Thrust bell", "Fuel required: 80", "Fuel on board: 360",
            "The Wingman is flying the Hornet.", "The Sesh put a Wingman aboard. Fit it at the left eye."]
PROMPTS = ["Save game", "Load game", "Name of the saved game:", "No saved games", "That file exists. Replace it? (Y/N)",
           "The file could not be read", "The file could not be written", "Page up and page down for more",
           "New game", "Settings", "Quit", "Return to the game", "End the game? (Y/N)"]
PROSE = "Seven suns sit in a fold of dust called the Shoal. Every nine centuries a tide of cold dust crosses it."


def main():
    d = sys.argv[1]
    small, large = font.Font(d, "body", 0), font.Font(d, "body", 1)
    talk = [font.Font(d, "talk", i) for i in range(4)]
    bad = []

    def check(what, f, texts, room, k):
        """room in units of a 960 x 540 screen; k = the screen's pixels to such a unit."""
        worst = max(texts, key=f.width)
        got = f.units(worst)
        ok = got <= room * k
        print("%-34s widest %4d of %4d  %s  %r" % (what, got, room * k, "ok " if ok else "BAD", worst))
        if not ok:
            bad.append(what)

    # screens in 960 x 540 (first size of body, a unit is two of its pixels)
    # (the message bar's width is the cockpit's own)
    check("cockpit message bar", small, MESSAGES, places.COCKPIT["message"][2], 1)
    check("file dialog and menu lines", small, PROMPTS, 560, 1)
    # the system page's lines, from the game's own words (content/screen_words.json) and places
    # (tools/places.py SYSTEM): each line from its left edge to the frame's, a deposit within its column,
    # a menu line within its bar
    root = os.path.dirname(os.path.abspath(d))
    page = json.load(open(os.path.join(root, "content", "screen_words.json")))["system_page"]
    names = json.load(open(os.path.join(root, "words", "screens.json")))["names"]
    owners = list(names["species"].values()) + [page["nobody"]]
    frame_x, _, frame_w, _ = places.SYSTEM["frame"]
    line_room = frame_x + frame_w - places.SYSTEM["words_x"] - 24
    _, _, desc_w, desc_lines, _ = places.SYSTEM["description"]
    check("system page owner, kind and position", large,
          [page["owner"] + o for o in owners] + [page["status"] + k for k in page["kinds"]] +
          [page["position"] + "999, 999, 999", page["deposits"], page["nothing"]], line_room, 2)
    check("system page message", large, page["messages"] + page["unvisited"][:1], line_room, 2)
    check("system page deposit", large, [k + page["mined_mark"] for k in page["deposit_kinds"]],
          line_room - 18, 2)
    descriptions = json.load(open(os.path.join(root, "words", "screens.json")))["systems"]
    check("system page description (a line of three)", large, descriptions, desc_w * desc_lines, 2)
    check("system page menu line", large,
          [page["menu"][0] + o for o in owners + page["unvisited"][1:]] +
          [page["menu"][1] + o for o in owners + page["unvisited"][1:]] + page["menu"][2:],
          places.SYSTEM["menu"][2] - 4, 2)
    check("system page name", large, names["systems"], 900, 2)
    sp = places.SYSTEM
    rows = sorted([sp["owner_y"], sp["status_y"], sp["position_y"], sp["heading_y"], sp["deposit_y"],
                   sp["message_y"]])
    gaps = [b - a for a, b in zip(rows, rows[1:])] + [sp["deposit_down"], sp["menu"][3]]
    print("%-34s lines %d pixels high, the closest rows %d apart  %s" % (
        "system page line steps", large.line, 2 * min(gaps), "ok " if large.line <= 2 * min(gaps) else "BAD"))
    if large.line > 2 * min(gaps):
        bad.append("system page line steps")
    check("chart bar", small, NAMES, 600, 1)
    # the star chart's map (places.py CHART, in 1920 units; layouts/chart.json's words): the chosen system's name
    # in the bar, the heading and the help in their wells (their words start 20 in), the fuel lines in theirs (16 in)
    chart = places.CHART
    chart_words = json.load(open(os.path.join(root, "layouts", "chart.json")))["plain"]
    labels = json.load(open(os.path.join(root, "content", "screen_words.json")))["chart"]["labels"]
    check("star chart bar", large, names["systems"], (chart["bar"][2] - 32) // 2, 2)
    check("star chart heading", large, [chart_words["title"]["words"]], (chart["title"][2] - 40) // 2, 2)
    check("star chart help", large, [chart_words["help"]["words"]], (chart["help"][2] - 40) // 2, 2)
    check("star chart fuel lines", large, [label + "9999" for label in labels[:2]],
          (min(w for _, _, w, _ in chart["fuel"]) - 32) // 2, 2)
    reach = max(large.width(n) for n in names["systems"]) // 2
    shown = [places.chart_point(*s["position"])
             for s in json.load(open(os.path.join(root, "clusters", "1.json")))["systems"]]
    apart = min(max(abs(a[0] - b[0]) - 2 * reach, abs(a[1] - b[1]) - large.line)
                for i, a in enumerate(shown) for b in shown[i + 1:])
    inside = all(reach <= x < chart["view"][2] - reach and chart["name_rise"] <= y < chart["view"][3] - chart["box_half"]
                 for x, y in shown)
    print("%-34s the closest two names %d pixels apart, all inside the glass: %s  %s" % (
        "star chart names", apart, "yes" if inside else "no", "ok " if apart > 0 and inside else "BAD"))
    if apart <= 0 or not inside:
        bad.append("star chart names")
    # screens in 1920 x 1080 (second size of body: a unit is one pixel, and a 960-unit is two)
    check("talk choice (300 less 8 a side)", large, CHOICES, 284, 2)
    check("talk right-hand button", large, BUTTONS[:2], 136, 2)
    check("trade list row, count and name", large, ["%2d %s" % (12, n) for n in ITEMS], 252, 2)
    check("trade table row", large, ["%2d %s" % (2, n) for n in ITEMS], 140, 2)
    check("trade button", large, BUTTONS, 92, 2)
    check("trade title and caption", large, NAMES + ITEMS, 400, 2)
    check("engine room zone name", large, ZONES, 850, 2)
    check("engine room listing line", large, ["%d ... %s" % (6, n) for n in PLURALS], 540, 2)
    for i, f in enumerate(talk):
        check("speaker's name, talk face %d" % i, f, NAMES, 508, 2)
        per_line = 1016 // max(1, f.width(PROSE) // len(PROSE))
        lines = (264 // f.line) + 1
        print("%-34s about %d letters a line, %d lines of %d pixels in the window" % ("prose, talk face %d" % i, per_line, lines, f.line))
        if per_line < 40 or lines < 5:
            bad.append("prose, talk face %d" % i)
    # the ending (ending_places.py, in pixels): the title that heads the page and the closing words
    endings = json.load(open(os.path.join(root, "words", "screens.json")))["endings"]
    three = [endings[k] for k in ("fair_wind", "cast_off", "wintering")]
    closing_text, closing_title = font.Font(d, "closing", 0), font.Font(d, "closing", 1)
    check("ending title on its page", closing_title, [e["title"] for e in three], ending_places.PAGE[2] // 2, 2)
    check("ending closing line (not broken)", closing_text, [e["closing"] for e in three],
          ending_places.CLOSING_WIDTH // 2, 2)
    check("ending prompt", closing_text, [endings["prompt"]], ending_places.PAGE[2] // 2, 2)
    if bad:
        print("DO NOT FIT:", ", ".join(bad))
        sys.exit(1)
    print("every label fits")


if __name__ == "__main__":
    main()
