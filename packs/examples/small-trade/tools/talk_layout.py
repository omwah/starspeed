"""Writes layouts/talk.json: the conversation's translator, laid out in 640 x 360 units.

    python3 tools/talk_layout.py [<layouts folder>]

The panel's places are numbered in order: 1 and 2 scroll the words, then the left-hand choices, then the
right-hand buttons (here 3 choices and 2 buttons, so 7 places). The file's `moves` table (where each arrow key
leads from each place, for each arrangement of choices and buttons a node can show) follows one rule, which
this script writes out; change CHOICES or BUTTONS to lay out another panel, then draw
pictures/talk_buttons.png for it (tools/art.py) and keep every conversation node within CHOICES choices.
"""
import json
import os
import sys

sys.dont_write_bytecode = True

HERE = os.path.dirname(os.path.abspath(__file__))

CHOICES, BUTTONS = 3, 2


def moves():
    """For l choices on the left and r buttons on the right shown, for each of the places in order:
    where up, down, right and left lead (a place's number, 0 for nowhere)."""
    first_choice, first_button = 3, 3 + CHOICES
    out, arrangements = [], []
    for l in range(CHOICES + 1):
        for r in range(BUTTONS + 1):
            arrangements.append(len(arrangements))
            table = []
            last = first_choice + l - 1
            # the two scroll buttons
            table.append([0, 2, first_choice if l else (first_button if r else 0), 0])
            table.append([1, 0, first_button if r else (last if l else 0), 0])
            for k in range(CHOICES):
                if k >= l:
                    table.append([0, 0, 0, 0])
                    continue
                place = first_choice + k
                down = place + 1 if k + 1 < l else (first_button if r else 0)
                table.append([place - 1 if k else 0, down, 0, 1 if k < 2 else 2])
            for b in range(BUTTONS):
                if b >= r:
                    table.append([0, 0, 0, 0])
                    continue
                place = first_button + b
                table.append([last if l else 0, 0, place + 1 if b + 1 < r else 0, place - 1 if b else 2])
            out.append(table)
    return arrangements, out


def layout():
    arrangements, table = moves()
    places = [
        {"left": 8, "right": 36, "top": 190, "bottom": 222, "corner": [8, 190]},      # scroll up
        {"left": 8, "right": 36, "top": 322, "bottom": 354, "corner": [8, 322]},      # scroll down
    ]
    for k in range(CHOICES):                                                         # the choices
        top = 190 + k * 32
        places.append({"left": 44, "right": 604, "top": top, "bottom": top + 28, "corner": [44, top]})
    for b in range(BUTTONS):                                                         # the buttons
        left = 44 + b * 286
        places.append({"left": left, "right": left + 270, "top": 300, "bottom": 328, "corner": [left, 300]})
    return {
        "space": [640, 360], "shape": "square", "scene": [0, 0], "clear_colour": 217, "scene_colours": 256,
        "choices": CHOICES, "buttons": BUTTONS, "buttons_picture": "talk_buttons", "label_font": 1,
        "places": places, "probe": [3, 2], "arrangements": arrangements, "moves": table,
        "sprites": {"scroll_up": [0, 84, 28, 32], "scroll_down": [28, 84, 28, 32],
                    "scroll_up_lit": [56, 84, 28, 32], "scroll_down_lit": [84, 84, 28, 32],
                    "button": [0, 0, 560, 28], "button_lit": [0, 28, 560, 28],
                    "right_button": [0, 56, 270, 28], "right_button_lit": [270, 56, 270, 28]},
        "bar": {"area": [0, 180, 640, 180], "colour": 217},
        "button_area": {"area": [0, 180, 640, 180], "colour": 217},
        "scroll_up_at": [8, 190], "scroll_down_at": [8, 322],
        "window": [328, 8, 304, 164], "window_colour": 218, "text_x": 338, "text_depth": 148,
        "centred_width": 284, "text_colour": 224,
        "left_label": [10, 7], "right_label_x": 0, "right_label_dx": 10, "right_label_dy": 7,
        "shadow": [1, 1], "label_colour": 224, "label_shadow": 249, "label_over_lit": True,
        "lit_inset": [2, 2], "choice_colour": 248, "choice_flash": 221,
        "arrow_colour": 227, "arrow_flash": 230,
        "more_above": {"area": [8, 190, 28, 32], "from": 227, "to": 230},
        "more_below": {"area": [8, 322, 28, 32], "from": 227, "to": 230},
    }


def main(argv):
    out = os.path.abspath(argv[1]) if len(argv) > 1 else os.path.abspath(os.path.join(HERE, "../layouts"))
    os.makedirs(out, exist_ok=True)
    # one line for each key, the places and the table of moves each on a line of their own
    data = layout()
    lines = ["{\n"]
    keys = list(data)
    for i, key in enumerate(keys):
        value = data[key]
        if key == "moves":
            body = "[\n" + ",\n".join("    " + json.dumps(m, separators=(",", ":")) for m in value) + "\n  ]"
        elif key == "places":
            body = "[\n" + ",\n".join("    " + json.dumps(p, separators=(",", ":")) for p in value) + "\n  ]"
        else:
            body = json.dumps(value, separators=(", ", ": "))
        lines.append('  "%s": %s%s\n' % (key, body, "," if i + 1 < len(keys) else ""))
    lines.append("}\n")
    with open(os.path.join(out, "talk.json"), "w") as written:
        written.write("".join(lines))
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))
