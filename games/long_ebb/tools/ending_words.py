"""Writes the `ending` list of content/screen_words.json from the endings of words/screens.json.

    python3 tools/ending_words.py            # rewrites the list in content/screen_words.json
    python3 tools/ending_words.py --check    # exits 1 if the list is not what this would write

The program reads a game's own ending words as one list, by place (`games/long_ebb/long_ebb_ending.h` names each
place), so the list is made here from the words the page is written in. The order:

    0        the prompt
    1 to 11  fair wind: title, two lines of the page, the Vellid, Orrow and Sesh lines by treaty and plain (2 each),
             narration, closing
    12 to 24 cast off: title, two lines of the page, the five wrongs (a chart shown, an oath broken, Orrow ships
             broken, Sesh skiffs broken, a stolen weld), what the Vellid, Orrow and Sesh remember, narration, closing
    25 to 40 wintering: title, the three lines of the page of a Vellid, an Orrow, a Sesh and no shelter, the pod,
             narration, closing

Only the `ending` key of the file is written; the rest of it is kept as it is. Standard library only.
"""

import json
import os
import re
import sys

sys.dont_write_bytecode = True

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
TARGET = os.path.join(ROOT, "content", "screen_words.json")
PEOPLES = ["vellid", "orrow", "sesh"]
WRONGS = ["showed_chart", "oath_broken", "fought_orrow", "fought_sesh", "stolen_weld"]


def build():
    with open(os.path.join(ROOT, "words", "screens.json"), "rb") as f:
        endings = json.loads(f.read().decode("ascii"))["endings"]
    fair, cast, winter = endings["fair_wind"], endings["cast_off"], endings["wintering"]
    out = [endings["prompt"], fair["title"]] + fair["page"]
    for who in PEOPLES:
        out += [fair["peoples"][who]["treaty"], fair["peoples"][who]["plain"]]
    out += [fair["narration"], fair["closing"], cast["title"]] + cast["page"]
    out += [cast["wronged"][w] for w in WRONGS] + [cast["remembers"][who] for who in PEOPLES]
    out += [cast["narration"], cast["closing"], winter["title"]]
    for who in PEOPLES + ["alone"]:
        out += winter["pages"][who]
    out += [winter["pod"], winter["narration"], winter["closing"]]
    return out


def render(words):
    return '  "ending": [\n' + ",\n".join("    " + json.dumps(w) for w in words) + "\n  ]"


def rewritten(text, words):
    block = render(words)
    found = re.search(r'  "ending": \[\n.*?\n  \]', text, re.S)
    if found:
        return text[:found.start()] + block + text[found.end():]
    end = text.rstrip().rfind("}")
    return text[:end].rstrip() + ",\n" + block + "\n}\n"


def main():
    with open(TARGET) as f:
        text = f.read()
    now = rewritten(text, build())
    if "--check" in sys.argv:
        if now != text:
            print("content/screen_words.json: the `ending` list is not what tools/ending_words.py writes")
            sys.exit(1)
        return
    with open(TARGET, "w") as f:
        f.write(now)
    json.loads(now)


if __name__ == "__main__":
    main()
