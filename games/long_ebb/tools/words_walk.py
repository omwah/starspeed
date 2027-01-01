"""Walks every path through the four conversations and says how long they are.

    python3 tools/words_walk.py [--show] [--paths] [name ...]

For each conversation (warden, vellid, orrow, sesh; all when none is named) and each starting
situation in tools/words_scenarios.json, every path from the start to the end is followed, a path
never coming twice to the same state with the same values. Printed: the number of paths, the
shortest and the longest in lines and words, the reading time at 200 words a minute, and each
distinct way the talk can end. `--show` prints each state as the player sees it; `--paths` prints
the shortest and the longest path of each situation, choice by choice.

The walk follows the engine's reader of a conversation (start rules, init rules, switches,
readings, lists, `$previous`, `on_end`). What the game's own actions do to the values is written
out in `act` below, as tools/words.md describes them. Standard library only.
"""

import json
import os
import sys

sys.dont_write_bytecode = True

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
NAMES = ("warden", "vellid", "orrow", "sesh")
MOST_PATHS = 400000
WORDS_A_MINUTE = 200
OPS = {
    "==": lambda a, b: a == b,
    "!=": lambda a, b: a != b,
    "<": lambda a, b: a < b,
    "<=": lambda a, b: a <= b,
    ">": lambda a, b: a > b,
    ">=": lambda a, b: a >= b,
}
# Actions that hand over to a screen or end the meeting: they change no value.
PLAIN = ("ebb:where", "ebb:refuel", "ebb:attack", "ebb:peace", "trade", "trade_special", "ending",
         "mod.long-ebb.wager")


class Trouble(Exception):
    pass


def load(name):
    with open(os.path.join(ROOT, "dialog", name + ".json"), encoding="ascii") as f:
        graph = json.load(f)
    with open(os.path.join(ROOT, graph["bin"]), encoding="ascii") as f:
        words = json.load(f)
    return graph, words


def scenarios(name):
    with open(os.path.join(ROOT, "tools", "words_scenarios.json"), encoding="ascii") as f:
        return json.load(f)[name]


def holds(when, values):
    for c in when or []:
        left = values.get(c["var"], 0) & c.get("mask", -1)
        right = values.get(c["other"], 0) if "other" in c else c["value"]
        if not OPS[c["op"]](left, right):
            return False
    return True


def apply(effects, values):
    for e in effects or []:
        if "set" in e:
            values[e["var"]] = e["set"]
        elif "add" in e:
            values[e["var"]] = values.get(e["var"], 0) + e["add"]
        elif "copy" in e:
            values[e["var"]] = values.get(e["copy"], 0)
        else:
            low, high = e["clamp"]
            values[e["var"]] = min(max(values.get(e["var"], 0), low), high)


def act(action, values, species):
    """What an action does to the values. Raises Trouble for one nobody has described."""
    parts = action.split(":")
    if parts[0] == "ebb" and len(parts) > 1:
        what, rest = "ebb:" + parts[1], parts[2:]
    else:
        what, rest = parts[0], parts[1:]
    if what in PLAIN:
        return
    if what == "ebb:give" and len(rest) == 2:
        have = "have." + rest[0]
        values[have] = values.get(have, 0) - int(rest[1])
        # (What is given may be a part that works: the walk takes it so, as the worst case.)
        working = "have.working." + rest[0]
        if working in values:
            values[working] = max(0, values[working] - int(rest[1]))
        # (And what can still be given, as the worst case: one fewer for each.)
        giveable = "have.giveable." + rest[0]
        if giveable in values:
            values[giveable] = max(0, values[giveable] - int(rest[1]))
        if values[have] < 0:
            raise Trouble("%s takes more %s than the tug has" % (action, rest[0]))
    elif what == "ebb:gift" and len(rest) == 2:
        values["have." + rest[0]] = values.get("have." + rest[0], 0) + int(rest[1])
    elif what == "ebb:treaty" and len(rest) == 2:
        values["species.%s.treaty" % rest[0]] = int(rest[1])
    elif what == "ebb:toll_part" and not rest:
        values["have.spares"] = values.get("have.spares", 0) - 1
        if values["have.spares"] < 0:
            raise Trouble("ebb:toll_part with no spare aboard")
    elif what == "ebb:settle" and not rest:
        standing = "species.%d.standing" % species
        values["species.%d.met" % species] = 1
        values[standing] = min(max(values.get(standing, 0), 0), 24)
    else:
        raise Trouble("unknown action " + action)


def refresh(graph, values):
    for name, d in graph.get("derived", {}).items():
        base = values.get(d["of"], 0) + sum(values.get(p, 0) for p in d.get("plus", []))
        table = d.get("table", [])
        if table:
            values[name] = table[base] if 0 <= base < len(table) else base - d.get("tail", 0)
        else:
            div = d.get("div", 1)
            total = base + d.get("add", 0)
            # (the engine divides toward zero)
            values[name] = 0 if div == 0 else int(total / div)


class Talk:
    """One conversation under way: the engine's runner, with the actions done as `act` says."""

    def __init__(self, graph, words, values):
        self.graph, self.words, self.values = graph, words, dict(values)
        self.species = words["species"]
        self.state = None
        self.previous = ""
        self.ended = False
        self.done = []  # every action run, in order

    def copy(self):
        other = Talk.__new__(Talk)
        other.graph, other.words, other.species = self.graph, self.words, self.species
        other.values = dict(self.values)
        other.state, other.previous, other.ended = self.state, self.previous, self.ended
        other.done = list(self.done)
        return other

    def run(self, actions):
        for a in actions or []:
            act(a, self.values, self.species)
            self.done.append(a)

    def start(self):
        self.run(self.graph.get("on_start"))
        refresh(self.graph, self.values)
        first = next((r["state"] for r in self.graph["start"] if holds(r.get("when"), self.values)), None)
        due = [r for r in self.graph.get("init", []) if holds(r.get("when"), self.values)]
        for r in due:
            apply(r.get("effects"), self.values)
            self.run(r.get("actions"))
        refresh(self.graph, self.values)
        if first is None:
            self.finish()
        else:
            self.enter(first)

    def finish(self):
        self.state = None
        if self.ended:
            return
        self.ended = True
        for r in self.graph.get("on_end", []):
            if holds(r.get("when"), self.values):
                apply(r.get("effects"), self.values)
                self.run(r.get("actions"))

    def enter(self, target):
        for _ in range(64):
            if target in ("$end", ""):
                return self.finish()
            name = self.previous if target == "$previous" else target
            st = self.graph["states"].get(name)
            if st is None:
                return self.finish()
            if st.get("remember"):
                self.previous = name
            apply(st.get("on_enter"), self.values)
            self.run(st.get("actions"))
            if st.get("end"):
                if st.get("on_enter") or st.get("actions"):
                    refresh(self.graph, self.values)
                return self.finish()
            if st.get("switch"):
                refresh(self.graph, self.values)
                target = next((b["target"] for b in st["switch"] if holds(b.get("when"), self.values)), "")
                continue
            self.state = name
            refresh(self.graph, self.values)
            return None
        return self.finish()

    def node(self):
        return self.words["nodes"][self.graph["states"][self.state]["node"]]

    def prose(self):
        """The node's lines with the state's figures set into them."""
        text = "\r".join(self.node()["prose"])
        at = 0
        for name in self.graph["states"][self.state].get("figures", []):
            at = text.find("[", at)
            if at < 0 or at + 1 >= len(text):
                break
            text = text[: at + 1] + chr(ord("0") + self.values.get(name, 0)) + text[at + 2:]
            at += 2
        return text.split("\r")

    def options(self):
        """What can be taken now: (label, the choice or None for a reading)."""
        st = self.graph["states"][self.state]
        right = self.node()["right"]
        if st.get("continue"):
            return [(right[0] if right else "(any key)", None)]
        out = []
        for line in st.get("list", []):
            if holds(line.get("when"), self.values):
                out.append((self.words["labels"][line["text"]], line))
        for k, choice in enumerate(st.get("choices", [])):
            out.append((right[k] if k < len(right) else "(button %d)" % (k + 1), choice))
        return out

    def choose(self, n):
        st = self.graph["states"][self.state]
        if st.get("continue"):
            return self.enter(st["continue"])
        _, choice = self.options()[n]
        apply(choice.get("effects"), self.values)
        self.run(choice.get("actions"))
        return self.enter(choice.get("target", ""))

    def key(self):
        return (self.state, self.previous, tuple(sorted((k, v) for k, v in self.values.items() if v)))


def count_words(text):
    return len(text.split())


def how_it_ends(talk, left_from, label):
    marks = []
    for a in talk.done:
        if a == "ending":
            by = talk.values.get("ebb.sheltered_by", 0)
            marks.append("the ending, sheltered by %s" % talk.words_of(by) if by else "the ending")
        elif a in ("ebb:attack", "ebb:peace"):
            marks.append("they attack" if a == "ebb:attack" else "peace")
        elif a.startswith("ebb:treaty:"):
            marks.append("treaty made" if a.endswith(":1") else "treaty ended")
    return "from %s by '%s'%s" % (left_from, label, (": " + ", ".join(marks)) if marks else "")


def _words_of(self, species):
    return {2: "the Vellid", 3: "the Orrow", 4: "the Sesh"}.get(species, "species %d" % species)


Talk.words_of = _words_of


def walk(name, scenario):
    """Every path of one starting situation. Returns a dict of what was found."""
    graph, words = load(name)
    found = {"paths": 0, "capped": False, "shortest": None, "longest": None, "ends": {}, "states": set(),
             "taken": set(), "stuck": [], "trouble": [], "most_shown": 0}
    first = Talk(graph, words, scenario["vars"])
    try:
        first.start()
    except Trouble as t:
        found["trouble"].append(str(t))
        return found

    def record(talk, steps, lines, total, left_from, label):
        found["paths"] += 1
        path = (total, lines, steps)
        if found["shortest"] is None or (total, lines) < found["shortest"][:2]:
            found["shortest"] = path
        if found["longest"] is None or (total, lines) > found["longest"][:2]:
            found["longest"] = path
        found["ends"].setdefault(how_it_ends(talk, left_from, label), path)

    def go(talk, seen, steps, lines, total):
        if found["paths"] >= MOST_PATHS:
            found["capped"] = True
            return
        if talk.state is None:
            record(talk, steps, lines, total, "the start", "nothing")
            return
        key = talk.key()
        if key in seen:
            return
        seen = seen | {key}
        found["states"].add(talk.state)
        prose = talk.prose()
        lines += len(prose)
        total += count_words(" ".join(prose))
        options = talk.options()
        left = sum(1 for _, c in options if c is not None and "text" in c)
        found["most_shown"] = max(found["most_shown"], left)
        if not options:
            found["stuck"].append(talk.state)
            return
        for n, (label, _) in enumerate(options):
            found["taken"].add((talk.state, label))
            after = talk.copy()
            try:
                after.choose(n)
            except Trouble as t:
                found["trouble"].append("%s, '%s': %s" % (talk.state, label, t))
                continue
            step = steps + [(talk.state, label)]
            words_now = total + count_words(label)
            if after.state is None:
                record(after, step, lines, words_now, talk.state, label)
            else:
                go(after, seen, step, lines, words_now)

    go(first, frozenset(), [], 0, 0)
    return found


def show(name):
    graph, words = load(name)
    print("== %s (%s), talk face %d" % (name, words["speaker"], words["face"]))
    for sid, st in graph["states"].items():
        if "node" not in st:
            print("\n[%s] switch -> %s" % (sid, ", ".join(b["target"] for b in st.get("switch", []))))
            continue
        node = words["nodes"][st["node"]]
        print("\n[%s] node %d" % (sid, st["node"]))
        for line in node["prose"]:
            print("    | " + line)
        if st.get("continue"):
            print("    (%s) -> %s" % (node["right"][0] if node["right"] else "any key", st["continue"]))
            continue

        def tail(choice):
            bits = ["-> " + choice.get("target", "$end")]
            if choice.get("when"):
                bits.append("if " + " and ".join("%s %s %s" % (c["var"], c["op"], c.get("value", c.get("other")))
                                                 for c in choice["when"]))
            for e in choice.get("effects", []):
                bits.append("%s %s" % (e["var"], "= %d" % e["set"] if "set" in e else "%+d" % e.get("add", 0)))
            bits += choice.get("actions", [])
            return "  ".join(bits)

        for line in st.get("list", []):
            print("    - %-38s %s" % (words["labels"][line["text"]], tail(line)))
        for k, choice in enumerate(st.get("choices", [])):
            print("    [%s] %s" % (node["right"][k] if k < len(node["right"]) else "?", tail(choice)))


def report(name, with_paths):
    graph, words = load(name)
    print("== %s" % name)
    shortest = longest = None
    ends = {}
    for scenario in scenarios(name):
        found = walk(name, scenario)
        for t in found["trouble"] + ["stuck in " + s for s in found["stuck"]]:
            print("  TROUBLE %s: %s" % (scenario["name"], t))
        if found["shortest"] is None:
            print("  %s: no path reaches an end" % scenario["name"])
            continue
        s, l = found["shortest"], found["longest"]
        print("  %-48s %6d paths%s  shortest %2d lines %3d words, longest %3d lines %4d words (%.1f min)"
              % (scenario["name"], found["paths"], "+" if found["capped"] else "", s[1], s[0], l[1], l[0],
                 l[0] / WORDS_A_MINUTE))
        if with_paths:
            for what, path in (("shortest", s), ("longest", l)):
                print("    %s: %s" % (what, "; ".join("%s '%s'" % step for step in path[2])))
        if shortest is None or s[:2] < shortest[:2]:
            shortest = s
        if longest is None or l[:2] > longest[:2]:
            longest = l
        for end, path in found["ends"].items():
            ends.setdefault(end, scenario["name"])
    if shortest:
        print("  shortest of all: %d lines, %d words; longest of all: %d lines, %d words, %.1f minutes"
              % (shortest[1], shortest[0], longest[1], longest[0], longest[0] / WORDS_A_MINUTE))
    print("  %d distinct ends:" % len(ends))
    for end in sorted(ends):
        print("    %s   (%s)" % (end, ends[end]))


def main():
    flags = [a for a in sys.argv[1:] if a.startswith("--")]
    names = [a for a in sys.argv[1:] if not a.startswith("--")] or list(NAMES)
    for name in names:
        if "--show" in flags:
            show(name)
            print()
        report(name, "--paths" in flags)
        print()


if __name__ == "__main__":
    main()
