"""Writes log_words.lua: the words of the Log page, and what it needs to tell them, for the script.

    python3 tools/log_words.py            # writes log_words.lua
    python3 tools/log_words.py --check    # exits 1 if log_words.lua is not what this would write

A script reads only the Lua files of the game's directory, so the words of `words/screens.json`
(the `log` part and the names of items), the three peoples' names, and the systems that drown and
the day each does (`clusters/1.json`) are copied there. Standard library only.
"""

import json
import os
import re
import sys

sys.dont_write_bytecode = True

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(HERE)
TARGET = os.path.join(ROOT, "log_words.lua")
LOANS = ["tide_chart", "keel_weld", "wake_line"]
PEOPLES = [2, 3, 4]


def load(path):
    with open(os.path.join(ROOT, path), "rb") as f:
        return json.loads(f.read().decode("utf-8"))


def lua(value, indent=0):
    """A Lua constructor for a JSON value (keys in file order, so that the words keep their order)."""
    pad = "  " * (indent + 1)
    end = "  " * indent
    if isinstance(value, bool):
        return "true" if value else "false"
    if isinstance(value, int):
        return str(value)
    if isinstance(value, str):
        return json.dumps(value)  # (ASCII: a JSON string is a Lua string)
    if isinstance(value, list):
        if all(not isinstance(v, (list, dict)) for v in value):
            return "{" + ", ".join(lua(v) for v in value) + "}"
        return "{\n" + "".join(pad + lua(v, indent + 1) + ",\n" for v in value) + end + "}"
    keys = []
    for k, v in value.items():
        name = k if re.fullmatch(r"[A-Za-z_][A-Za-z_0-9]*", k) else "[" + json.dumps(k) + "]"
        keys.append(pad + name + " = " + lua(v, indent + 1) + ",\n")
    return "{\n" + "".join(keys) + end + "}"


def build():
    screens = load("words/screens.json")
    cluster = load("clusters/1.json")
    species = {s["number"]: s["name"] for s in load("species.json")["species"]}
    drowning = sorted(
        ({"name": s["name"], "day": s["fields"]["drowns_on"]} for s in cluster["systems"]
         if s.get("fields", {}).get("drowns_on", 0) > 0 and not s.get("retired")),
        key=lambda d: d["day"])
    data = {
        "log": screens["log"],
        "calls": screens["calls"],
        "items": {item: screens["names"]["items"][item] for item in LOANS},
        "loans": LOANS,
        "peoples": [{"key": species[n], "name": screens["names"]["species"][str(n)]} for n in PEOPLES],
        "drowning": drowning,
    }
    head = ("-- Made by tools/log_words.py from words/screens.json and clusters/1.json: do not edit.\n"
            "-- The words of the Log page, the loans' names, the peoples' names and the systems that drown.\n")
    return head + "return " + lua(data) + "\n"


def main():
    text = build()
    if "--check" in sys.argv[1:]:
        with open(TARGET, "rb") as f:
            if f.read().decode("utf-8") != text:
                print("log_words.lua is not what tools/log_words.py writes")
                return 1
        return 0
    with open(TARGET, "w", encoding="utf-8", newline="\n") as f:
        f.write(text)
    return 0


if __name__ == "__main__":
    sys.exit(main())
