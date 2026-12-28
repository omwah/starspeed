"""Checks the four conversations and the words of the other screens.

    python3 tools/check_words.py

For each of dialog/<name>.json and the words file it names:

- the graph has the form the engine's reader of a conversation takes (known keys, kinds, targets),
  with nothing it would ignore;
- every state can be reached from a start rule, every choice leads somewhere, every state can
  reach the end, and nothing is left unused (a node, a label);
- no state shows more than five choices on the left or two buttons on the right, whatever the
  values are;
- only printable ASCII; no "%"; a "[" only where a figure is set in;
- every line of prose fits the window in the speaker's talk face, no node needs scrolling, and
  every label fits its button in the body font;
- variables and actions are the ones tools/words.md lists;
- walked from every situation in tools/words_scenarios.json (tools/words_walk.py), no path sticks,
  no action takes what the tug does not have, and between them the situations reach every state
  and take every choice;
- the text keeps to its share of the game's 15 to 30 minutes, at 200 words a minute.

Then words/screens.json: ASCII, the lines of the cockpit's bar, the menus and the Log against
their widths, and the ending's pages against the room the page has (ending_places.py).

Standard library only. Exits 1 on any failure.
"""

import itertools
import json
import os
import re
import sys

sys.dont_write_bytecode = True

import ending_places as E
import words_walk

ROOT = words_walk.ROOT
NAMES = words_walk.NAMES

# The conversation's places, in the pixels of its 1920 x 1080 space (the design's units doubled).
PROSE_WIDTH = 1016  # the width the words are centred in
TEXT_DEPTH = 264  # a line starting lower than this is not drawn
LABEL_WIDTH = 568  # a left-hand button of 600, less 16 a side
BUTTON_WIDTH = 272  # a right-hand button of 288, less 8 a side
MOST_LEFT, MOST_RIGHT = 5, 2
# Screens laid out in 960 x 540, in their units (the body font's first size, two pixels a unit).
BAR_WIDTH = 600  # the cockpit's message bar
PAGE_WIDTH = 560  # a line of a window page: menus, the Log
# The ending's places are ending_places.py's; the line set beside its scene may take this many lines.
NARRATION_LINES = 3

# Minutes of reading each speaker may take in all, from the play-through's timeline: the Warden's
# briefing and hand-over; Margin and Lectern; Anvil; a toll party and Shepherd. The trade page and
# the engine room share those minutes, so the text is to stay well inside them.
# (The greetings after a hang-up and the Warden's calls are each read once, if at all.)
MINUTES = {"warden": 3.0, "vellid": 4.8, "orrow": 3.0, "sesh": 4.0}
MOST_MINUTES_IN_ALL = 12.5
MOST_WORDS_A_NODE = 60

TOP_KEYS = {"bin", "on_start", "init", "start", "states", "on_end", "derived"}
STATE_KEYS = {"node", "remember", "continue", "on_enter", "actions", "choices", "list", "figures", "switch",
              "end", "entry"}
CHOICE_KEYS = {"target", "effects", "actions"}
LINE_KEYS = CHOICE_KEYS | {"text", "when"}

FLAGS_OF_THE_GRAPHS = {"saw_brief", "knows_days", "knows_debt", "knows_name", "archive_aboard", "sold_herd",
                       "betrayal_told", "bounty", "bounty_paid", "oath", "oath_broken", "toll_paid", "toll_now",
                       "showed_chart", "gauntlet", "saw_herd", "even", "respect", "sheltered_by", "parley",
                       "wing_wager", "case_copies", "copies_delivered", "copies_late", "vellid_name"}
FLAGS_OF_THE_CODE = {"place", "drowned", "day", "skiffs_beaten", "skiffs_broken"}
# (The calls', under `mod.long-ebb.`: the script sets them, and the graphs clear them as they are told.)
FLAGS_OF_THE_CALLS = {"hail", "cut_warden", "cut_vellid", "cut_orrow", "cut_sesh"}
DERIVED = {"day_tens", "day_ones", "left_tens", "left_ones"}

problems = []


def bad(where, what):
    problems.append("%s: %s" % (where, what))


def read(path):
    with open(os.path.join(ROOT, path), "rb") as f:
        raw = f.read()
    try:
        text = raw.decode("ascii")
    except UnicodeDecodeError:
        bad(path, "is not ASCII")
        text = raw.decode("utf-8", "replace")
    return json.loads(text)


class Font:
    def __init__(self, family, index):
        self.rec = read("fonts/%s.json" % family)[index]
        self.line = self.rec["cell_height"]

    def width(self, text):
        """In the font's own pixels."""
        r = self.rec
        total = 0
        for ch in text:
            k = ord(ch) - r["first_char"]
            if 0 <= k < r["glyphs"]:
                total += (r.get("fixed_width") or r["widths"][k]) + r.get("spacing", 0)
        return total

    def units(self, text):
        d = self.rec.get("detail", 1)
        return (self.width(text) + d - 1) // d


def wrapped(font, text, width):
    """How many lines the words take, broken to fit a width."""
    lines, line = 1, ""
    for word in text.split():
        trial = (line + " " + word).strip()
        if font.width(trial) <= width or not line:
            line = trial
        else:
            lines += 1
            line = word
    return lines


def plain(where, text, figures=False):
    if not isinstance(text, str):
        bad(where, "is not words")
        return
    for ch in text:
        if not 32 <= ord(ch) <= 126:
            bad(where, "has a character that is not printable ASCII: %r" % ch)
    if text != text.strip():
        bad(where, "begins or ends with a space")
    if "  " in text:
        bad(where, "has two spaces together")
    if "%" in text and not figures:
        bad(where, "has a %, which the conversation reads as a word to set in")
    if ("[" in text or "]" in text) and not figures:
        bad(where, "has a square bracket, which the conversation reads as a figure")


# ------------------------------------------------------------------------------------------ the graph's form


def check_conditions(where, when, variables):
    if not isinstance(when, list):
        return bad(where, "'when' must be a list")
    for c in when:
        if not isinstance(c, dict) or set(c) - {"var", "op", "value", "other", "mask"}:
            bad(where, "a condition has a key the reader does not know: %s" % c)
            continue
        if "var" not in c or "op" not in c or not ("value" in c or "other" in c):
            bad(where, "a condition needs var, op and value (or other)")
            continue
        if c["op"] not in words_walk.OPS:
            bad(where, "unknown comparison %r" % c["op"])
        if "value" in c and (not isinstance(c["value"], int) or isinstance(c["value"], bool)):
            bad(where, "a condition's value must be a whole number")
        variables["read"].add(c["var"])
        if "other" in c:
            variables["read"].add(c["other"])


def check_effects(where, effects, variables):
    if not isinstance(effects, list):
        return bad(where, "'effects' must be a list")
    for e in effects:
        if not isinstance(e, dict) or "var" not in e or len(e) != 2:
            bad(where, "an effect is a 'var' and one of set, add, copy or clamp: %s" % e)
            continue
        kind = next(k for k in e if k != "var")
        if kind in ("set", "add"):
            if not isinstance(e[kind], int) or isinstance(e[kind], bool):
                bad(where, "an effect's '%s' must be a whole number" % kind)
        elif kind == "copy":
            variables["read"].add(e["copy"])
        elif kind == "clamp":
            if not (isinstance(e["clamp"], list) and len(e["clamp"]) == 2):
                bad(where, "'clamp' is the lowest and the highest value")
        else:
            bad(where, "an effect has a key the reader does not know: %s" % kind)
        variables["written"].add(e["var"])


def check_actions(where, actions, used, items, tables):
    if not isinstance(actions, list) or not all(isinstance(a, str) for a in actions):
        return bad(where, "'actions' must be a list of names")
    for a in actions:
        used.add(a)
        ok = (
            a in ("ebb:where", "ebb:settle", "ebb:refuel", "ebb:toll_part", "ebb:attack", "ebb:peace", "trade",
                  "ending", "mod.long-ebb.wager:won", "mod.long-ebb.wager:lost")
            or (re.fullmatch(r"ebb:(give|gift):([a-z_]+):[1-9]", a) and a.split(":")[2] in items)
            or re.fullmatch(r"ebb:treaty:[234]:[01]", a)
            or (a.startswith("trade_special:") and a.split(":", 1)[1] in tables)
        )
        if not ok:
            bad(where, "action %r is not one tools/words.md lists" % a)


def check_variable_names(name, variables, items, derived):
    known_flags = FLAGS_OF_THE_GRAPHS | FLAGS_OF_THE_CODE
    for v in sorted(variables["read"] | variables["written"]):
        if re.fullmatch(r"species\.[2345]\.(standing|treaty|met)", v):
            if v in variables["written"] and not v.endswith(".standing"):
                bad(name, "%s is written by an effect; treaties and meetings are the game's actions'" % v)
        elif v.startswith("have."):
            if v.startswith("have.working."):
                item = v[len("have.working."):]
            elif v.startswith("have.giveable."):
                item = v[len("have.giveable."):]
            else:
                item = v[5:]
            if item not in items and v != "have.spares":
                bad(name, "%s names no item" % v)
            if v in variables["written"]:
                bad(name, "%s is written by an effect; what the tug has is changed by actions" % v)
        elif v.startswith("ebb.") and v[4:] in derived:
            if v in variables["written"]:
                bad(name, "%s is derived and written" % v)
        elif v.startswith("ebb.") and v[4:] in known_flags:
            if v[4:] in FLAGS_OF_THE_CODE and v in variables["written"]:
                bad(name, "%s is the game's code's to set" % v)
        elif v.startswith("mod.long-ebb.") and v[len("mod.long-ebb."):] in FLAGS_OF_THE_CALLS:
            pass
        elif v.startswith("encounter."):
            if v in variables["written"]:
                bad(name, "%s is the game's to set" % v)
        else:
            bad(name, "variable %s is not one tools/words.md lists" % v)


def most_shown(lines):
    """The most lines of a list that can hold at once, over every value their conditions tell apart."""
    names = sorted({c["var"] for line in lines for c in line.get("when", [])})
    if any("other" in c for line in lines for c in line.get("when", [])):
        return len(lines)
    values = []
    for n in names:
        marks = {0}
        for line in lines:
            for c in line.get("when", []):
                if c["var"] == n:
                    marks |= {c["value"] - 1, c["value"], c["value"] + 1}
        values.append(sorted(marks))
    most = 0
    for combo in itertools.product(*values):
        at = dict(zip(names, combo))
        most = max(most, sum(1 for line in lines if words_walk.holds(line.get("when"), at)))
    return most


def check_graph(name, graph, words, items, tables):
    where = "dialog/%s.json" % name
    used_actions = set()
    variables = {"read": set(), "written": set()}
    for k in set(graph) - TOP_KEYS:
        bad(where, "key %r is not one this game's graphs use" % k)
    states = graph.get("states")
    if not isinstance(states, dict) or not states:
        return bad(where, "needs a 'states' object")
    if graph.get("bin") != "words/%s.json" % name:
        bad(where, "'bin' must name words/%s.json" % name)
    if not isinstance(graph.get("start"), list) or not graph["start"]:
        return bad(where, "needs a non-empty 'start' list")
    if graph["start"][-1].get("when"):
        bad(where, "the last start rule must have no conditions, or a talk could open on nothing")

    def target_ok(t):
        return t in ("$end", "$previous") or t in states

    for r in graph["start"]:
        if set(r) - {"when", "state"} or r.get("state") not in states:
            bad(where, "a start rule names a missing state or has an unknown key: %s" % r)
        check_conditions(where + " start", r.get("when", []), variables)
    for key in ("init", "on_end"):
        for r in graph.get(key, []):
            if set(r) - {"when", "effects", "actions"}:
                bad(where, "a rule of '%s' has an unknown key" % key)
            check_conditions(where + " " + key, r.get("when", []), variables)
            check_effects(where + " " + key, r.get("effects", []), variables)
            check_actions(where + " " + key, r.get("actions", []), used_actions, items, tables)
    check_actions(where + " on_start", graph.get("on_start", []), used_actions, items, tables)
    if graph.get("on_start") != ["ebb:where"]:
        bad(where, "'on_start' must be ebb:where alone")
    last = (graph.get("on_end") or [{}])[-1]
    if last.get("when") or last.get("actions") != ["ebb:settle"]:
        bad(where, "the last 'on_end' rule must run ebb:settle whatever the values")
    derived = set()
    for d_name, d in graph.get("derived", {}).items():
        if set(d) - {"of", "add", "div", "plus", "table", "tail"} or "of" not in d:
            bad(where, "derived %s is not in the reader's form" % d_name)
        variables["read"].add(d["of"])
        derived.add(d_name[4:] if d_name.startswith("ebb.") else d_name)
        if d_name[4:] not in DERIVED:
            bad(where, "derived %s is not one tools/words.md lists" % d_name)
        for value in d.get("table", []):
            if not 0 <= value <= 9:
                bad(where, "derived %s has a table value that is not one digit" % d_name)

    nodes = words["nodes"]
    labels = words["labels"]
    nodes_used, labels_used = set(), set()
    remembered = [sid for sid, st in states.items() if st.get("remember")]
    for sid, st in states.items():
        at = "%s state %s" % (where, sid)
        if not re.fullmatch(r"[a-z][a-z0-9_]*", sid):
            bad(at, "a state's name is small letters, digits and _")
        for k in set(st) - STATE_KEYS:
            bad(at, "key %r is not one the reader takes" % k)
        check_effects(at, st.get("on_enter", []), variables)
        check_actions(at, st.get("actions", []), used_actions, items, tables)
        if "switch" in st:
            if set(st) - {"switch", "on_enter", "actions"}:
                bad(at, "mixes a switch with a node")
            if not st["switch"] or st["switch"][-1].get("when"):
                bad(at, "the last branch of a switch must have no conditions")
            for b in st["switch"]:
                if set(b) - {"when", "target"} or not target_ok(b.get("target", "")):
                    bad(at, "a branch leads to a missing state: %s" % b)
                check_conditions(at, b.get("when", []), variables)
            continue
        if st.get("end"):
            continue
        n = st.get("node")
        if not isinstance(n, int) or isinstance(n, bool) or not 0 <= n < len(nodes):
            bad(at, "has no node of the words file")
            continue
        nodes_used.add(n)
        node = nodes[n]
        if node["name"] != sid:
            bad(at, "shows node %d, which is named %r" % (n, node["name"]))
        marks = "\r".join(node["prose"]).count("[")
        if marks != len(st.get("figures", [])):
            bad(at, "has %d figures for %d marks in its words" % (len(st.get("figures", [])), marks))
        for f in st.get("figures", []):
            variables["read"].add(f)
        right = node["right"]
        if "continue" in st:
            if st.get("list") or st.get("choices"):
                bad(at, "is a reading with choices")
            if not target_ok(st["continue"]):
                bad(at, "continues to a missing state")
            if len(right) != 1:
                bad(at, "a reading shows one button on the right, to go on with")
            for r_label in right:
                labels_used.add(r_label)
            continue
        lines, choices = st.get("list", []), st.get("choices", [])
        if not isinstance(lines, list) or not isinstance(choices, list):
            bad(at, "'list' and 'choices' must be lists")
            continue
        if len(choices) != len(right):
            bad(at, "has %d buttons in the graph and %d in the words" % (len(choices), len(right)))
        if len(right) > MOST_RIGHT:
            bad(at, "shows more than two buttons on the right")
        for r_label in right:
            labels_used.add(r_label)
        if not any(not line.get("when") for line in lines) and not choices:
            bad(at, "may show nothing to choose: give it a button or a line without conditions")
        for line in lines:
            if set(line) - LINE_KEYS:
                bad(at, "a line has a key the reader does not take: %s" % sorted(set(line) - LINE_KEYS))
            t = line.get("text")
            if not isinstance(t, int) or isinstance(t, bool) or not 0 <= t < len(labels):
                bad(at, "a line needs a 'text' number of the words file's labels")
            else:
                labels_used.add(labels[t])
            check_conditions(at, line.get("when", []), variables)
        for c in lines + choices:
            if "target" not in c or not target_ok(c["target"]):
                bad(at, "a choice leads to a missing state: %r" % c.get("target"))
            if c.get("target") == "$previous" and not remembered:
                bad(at, "goes to $previous, and no state is remembered")
            check_effects(at, c.get("effects", []), variables)
            check_actions(at, c.get("actions", []), used_actions, items, tables)
        for c in choices:
            if set(c) - CHOICE_KEYS:
                bad(at, "a button has a key the reader does not take: %s" % sorted(set(c) - CHOICE_KEYS))
        shown = most_shown(lines)
        if shown > MOST_LEFT:
            bad(at, "can show %d choices on the left; the panel has five" % shown)

    for n, node in enumerate(nodes):
        if n not in nodes_used:
            bad("words/%s.json" % name, "node %d (%s) is shown by no state" % (n, node["name"]))
    for label in labels:
        if label not in labels_used:
            bad("words/%s.json" % name, "label %r is used by nothing" % label)
    check_variable_names(where, variables, items, derived)

    # Reached from a start rule, and able to reach the end, whatever the values.
    def out_of(sid):
        st = states[sid]
        targets = [b.get("target") for b in st.get("switch", [])]
        targets += [c.get("target") for c in st.get("list", []) + st.get("choices", [])]
        if "continue" in st:
            targets.append(st["continue"])
        out = set()
        for t in targets:
            out |= set(remembered) if t == "$previous" else {t}
        return out

    reached, todo = set(), [r["state"] for r in graph["start"] if r.get("state") in states]
    while todo:
        sid = todo.pop()
        if sid in reached or sid not in states:
            continue
        reached.add(sid)
        todo += [t for t in out_of(sid) if t != "$end"]
    for sid in states:
        if sid not in reached:
            bad(where, "state %s cannot be reached from a start rule" % sid)
    ends = {sid for sid in states if "$end" in out_of(sid) or states[sid].get("end")}
    grew = True
    while grew:
        grew = False
        for sid in states:
            if sid not in ends and out_of(sid) & ends:
                ends.add(sid)
                grew = True
    for sid in states:
        if sid not in ends:
            bad(where, "state %s can never reach the end" % sid)
    return used_actions, variables


# ------------------------------------------------------------------------------------------ the words


def check_words_file(name, words, face, body):
    where = "words/%s.json" % name
    if set(words) != {"speaker", "species", "face", "labels", "nodes"}:
        bad(where, "has the keys speaker, species, face, labels and nodes, and no others")
    if words.get("face") != words.get("species", 0) - 2:
        bad(where, "the talk face is the species' number less 2")
    labels = words["labels"]
    if len(set(labels)) != len(labels):
        bad(where, "a label is given twice")
    for label in labels:
        plain(where + " label %r" % label, label)
    window_lines = TEXT_DEPTH // face.line + 1
    names = set()
    for n, node in enumerate(words["nodes"]):
        at = "%s node %d (%s)" % (where, n, node.get("name"))
        if set(node) != {"name", "prose", "right"}:
            bad(at, "has the keys name, prose and right, and no others")
            continue
        if node["name"] in names:
            bad(at, "the name is given twice")
        names.add(node["name"])
        if not node["prose"]:
            bad(at, "says nothing")
        if len(node["prose"]) > window_lines:
            bad(at, "has %d lines; the window shows %d without scrolling" % (len(node["prose"]), window_lines))
        for line in node["prose"]:
            plain(at, line, figures=True)
            if "%" in line or "]" in line:
                bad(at, "has a %% or a ]: %r" % line)
            for found in re.finditer(r"\[", line):
                if line[found.start() + 1: found.start() + 2] != "0":
                    bad(at, "a figure's mark is written [0")
            got = face.width(line)
            if got > PROSE_WIDTH:
                bad(at, "a line is %d pixels wide of %d: %r" % (got, PROSE_WIDTH, line))
        total = words_walk.count_words(" ".join(node["prose"]))
        if total > MOST_WORDS_A_NODE:
            bad(at, "says %d words; the most at once is %d" % (total, MOST_WORDS_A_NODE))
        for label in node["right"]:
            if label not in labels:
                bad(at, "button %r is not among the labels" % label)
            elif body.width(label) > BUTTON_WIDTH:
                bad(at, "button %r is %d pixels wide of %d" % (label, body.width(label), BUTTON_WIDTH))
    buttons = {label for node in words["nodes"] for label in node["right"]}
    for label in labels:
        if label not in buttons and body.width(label) > LABEL_WIDTH:
            bad(where, "label %r is %d pixels wide of %d" % (label, body.width(label), LABEL_WIDTH))
    widest = max((line for node in words["nodes"] for line in node["prose"]), key=face.width)
    return face.width(widest), max(len(node["prose"]) for node in words["nodes"]), window_lines


def check_walks(name, graph):
    states = {sid for sid, st in graph["states"].items() if "node" in st}
    reached, taken = set(), set()
    longest = shortest = None
    ends = set()
    for scenario in words_walk.scenarios(name):
        at = "%s, %s" % (name, scenario["name"])
        found = words_walk.walk(name, scenario)
        for t in found["trouble"]:
            bad(at, t)
        for s in found["stuck"]:
            bad(at, "the player is stuck in %s with nothing to choose" % s)
        if found["capped"]:
            bad(at, "more paths than the walk follows")
        if found["shortest"] is None:
            bad(at, "no path reaches an end")
            continue
        if found["most_shown"] > MOST_LEFT:
            bad(at, "%d choices are shown on the left at once" % found["most_shown"])
        reached |= found["states"]
        taken |= found["taken"]
        ends |= set(found["ends"])
        if shortest is None or found["shortest"][:2] < shortest[:2]:
            shortest = found["shortest"]
        if longest is None or found["longest"][:2] > longest[:2]:
            longest = found["longest"]
    for sid in sorted(states - reached):
        bad(name, "no situation of tools/words_scenarios.json reaches state %s" % sid)
    words = words_walk.load(name)[1]
    for sid in sorted(states & reached):
        st = graph["states"][sid]
        if st.get("continue"):
            continue
        node = words["nodes"][st["node"]]
        wanted = [words["labels"][line["text"]] for line in st.get("list", [])] + list(node["right"])
        for label in wanted:
            if (sid, label) not in taken:
                bad(name, "no situation takes '%s' in state %s" % (label, sid))
    return shortest, longest, len(ends)


# ------------------------------------------------------------------------------------------ the other screens


def strings(value, path=""):
    if isinstance(value, str):
        yield path, value
    elif isinstance(value, list):
        for k, v in enumerate(value):
            yield from strings(v, "%s[%d]" % (path, k))
    elif isinstance(value, dict):
        for k, v in value.items():
            yield from strings(v, path + "." + k if path else k)


def filled(text):
    """The words with their places filled by the longest thing that goes there."""
    return text.replace("%d", "40").replace("%s", "Lowwater")


def check_screens(screens, small, faces):
    where = "words/screens.json"
    for path, text in strings(screens):
        plain("%s %s" % (where, path), filled(text))
        if "%" in text.replace("%d", "").replace("%s", ""):
            bad("%s %s" % (where, path), "has a % that is neither %d nor %s")

    def fits(path, text, room):
        got = small.units(filled(text))
        if got > room:
            bad("%s %s" % (where, path), "is %d units wide of %d: %r" % (got, room, text))

    for path, text in strings(screens["fight"], "fight"):
        fits(path, text, BAR_WIDTH)
    demand = screens["fight"]["demand"]
    fits("fight.demand, whole", "%s a Lance emitter %s" % (demand["first_half"], demand["second_half"]), BAR_WIDTH)
    for path, text in strings(screens["journey"], "journey"):
        fits(path, text, BAR_WIDTH)
    for key in ("title", "log", "systems"):
        for path, text in strings(screens[key], key):
            if path.startswith("log.grievance_words"):
                continue
            fits(path, text, PAGE_WIDTH)
    for band in screens["log"]["grievance_words"]:
        fits("log.grievance", screens["log"]["grievance"] % ("Vellid", band["words"]), PAGE_WIDTH)
    for path, text in strings(screens["trade"], "trade"):
        fits(path, text, PAGE_WIDTH)
    # (A part added since may have no words of its own here yet.)
    items = read("rules/items.json")["items"]
    named = screens["names"]["items"]
    for item in items:
        if item["id"] not in named and not (item["kind"] == "fitted" and item.get("added_later")):
            bad(where, "names.items has no words for " + item["id"])
    for name in sorted(set(named) - {item["id"] for item in items}):
        bad(where, "names.items has %s, which is no item of rules/items.json" % name)
    # (Both lists go by the systems' numbers. A system added since may have no words of its own yet;
    # one taken out of new games keeps its number and its words.)
    systems = len(read("clusters/1.json")["systems"])
    for path, words in (("names.systems", screens["names"]["systems"]), ("systems", screens["systems"])):
        if len(words) > systems:
            bad("%s %s" % (where, path), "has words for %d systems, and clusters/1.json has %d" % (len(words), systems))

    endings = screens["endings"]
    fair, cast, winter = endings["fair_wind"], endings["cast_off"], endings["wintering"]
    closing, heading = Font("closing", 0), Font("closing", 1)
    pages = {
        "fair_wind": fair["page"] + [max(p.values(), key=closing.width) for p in fair["peoples"].values()],
        # (at the worst the page names every wrong in one paragraph, and what each people remembers in another)
        "cast_off": cast["page"] + [" ".join(cast["wronged"].values()), " ".join(cast["remembers"].values())],
    }
    for who, page in winter["pages"].items():
        pages["wintering." + who] = [winter["pod"]] + page
    worst = 0
    for which, paragraphs in pages.items():
        # (a blank line after each paragraph, then the line that asks for a key; a line must be
        # narrower than the page to stay whole)
        rows = sum(wrapped(closing, filled(p), E.PAGE[2] - 1) + 1 for p in paragraphs) + 1
        worst = max(worst, rows)
        if rows > E.PAGE_ROWS:
            bad("%s endings.%s" % (where, which), "takes %d rows of %d on the ending's page" % (rows, E.PAGE_ROWS))
    for which in ("fair_wind", "cast_off", "wintering"):
        said = endings[which]
        if wrapped(closing, said["narration"], E.NARRATION[2] - 1) > NARRATION_LINES:
            bad("%s endings.%s.narration" % (where, which), "takes more than %d lines" % NARRATION_LINES)
        if closing.width(said["closing"]) > E.CLOSING_WIDTH:
            bad("%s endings.%s.closing" % (where, which), "is %d pixels wide, of %d (it is not broken)"
                % (closing.width(said["closing"]), E.CLOSING_WIDTH))
        if heading.width(said["title"]) > E.PAGE[2]:
            bad("%s endings.%s.title" % (where, which), "is wider than the page it heads")
    return worst


def main():
    screens = read("words/screens.json")
    items = {item["id"] for item in read("rules/items.json")["items"]}
    tables = set(screens["trade"]["talk_tables"])
    body_small, body_large = Font("body", 0), Font("body", 1)
    faces = [Font("talk", k) for k in range(4)]
    all_actions, minutes_in_all, tables_used = set(), 0.0, set()
    written, read_by = set(), set()
    print("%-7s %5s %6s %6s %7s %8s   %-22s %-24s %s"
          % ("", "nodes", "labels", "words", "minutes", "of", "shortest path", "longest path", "ends"))
    for name in NAMES:
        graph = read("dialog/%s.json" % name)
        words = read("words/%s.json" % name)
        face = faces[words["face"]]
        widest, most_lines, window_lines = check_words_file(name, words, face, body_large)
        result = check_graph(name, graph, words, items, tables)
        if result is None or problems:
            shortest = longest = None
            ends = 0
        else:
            shortest, longest, ends = check_walks(name, graph)
        if result:
            all_actions |= result[0]
            written |= result[1]["written"]
            read_by |= result[1]["read"]
        total = sum(words_walk.count_words(" ".join(node["prose"])) for node in words["nodes"])
        total += sum(words_walk.count_words(label) for label in words["labels"])
        minutes = total / words_walk.WORDS_A_MINUTE
        minutes_in_all += minutes
        if minutes > MINUTES[name]:
            bad(name, "is %.1f minutes of reading; its share is %.1f" % (minutes, MINUTES[name]))
        print("%-7s %5d %6d %6d %7.1f %8.1f   %-22s %-24s %d"
              % (name, len(words["nodes"]), len(words["labels"]), total, minutes, MINUTES[name],
                 "%d lines, %d words" % (shortest[1], shortest[0]) if shortest else "-",
                 "%d lines, %d words" % (longest[1], longest[0]) if longest else "-", ends))
        print("        widest line %d of %d pixels; most lines %d of %d in the window"
              % (widest, PROSE_WIDTH, most_lines, window_lines))
    if minutes_in_all > MOST_MINUTES_IN_ALL:
        bad("the four conversations", "are %.1f minutes of reading in all; the most is %.1f"
            % (minutes_in_all, MOST_MINUTES_IN_ALL))
    print("all four: %.1f minutes of reading at %d words a minute, if every word is read once"
          % (minutes_in_all, words_walk.WORDS_A_MINUTE))
    for table in sorted(tables):
        if "trade_special:" + table not in all_actions:
            bad("words/screens.json", "talk table %s is opened by no conversation" % table)
    for flag in sorted(FLAGS_OF_THE_GRAPHS):
        v = "ebb." + flag
        if v not in written:
            bad("the graphs", "%s is listed as theirs to set, and none sets it" % v)
    worst = check_screens(screens, body_small, faces)
    print("screens: the longest ending page takes %d rows of %d" % (worst, E.PAGE_ROWS))
    print("actions used: " + ", ".join(sorted(all_actions)))
    for p in problems:
        print("FAIL", p)
    print("%d problems" % len(problems) if problems else "the words are sound")
    sys.exit(1 if problems else 0)


if __name__ == "__main__":
    main()
