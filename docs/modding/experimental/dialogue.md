# A conversation's words (experimental)

A pack gives what a speaker says in a JSON file under `words/`. A conversation graph (`dialog/<name>.json`) names the
file in its `bin` entry, for example `"bin": "words/orrow.json"`; the graph chooses which node is shown and what the
choices do, and this file holds the words. Schema: [`dialogue.schema.json`](../schemas/dialogue.schema.json). The graph is in [a conversation's graph](dialogue-graph.md).

```json
{"speaker": "Orrow", "species": 3, "face": 1,
 "labels": ["I owe the forge nothing.", "I come to incur one.", "Trade", "Leave"],
 "nodes": [
   {"name": "challenge", "prose": ["Tug. You are in forge space,", "State your debt."], "right": ["Leave"]},
   {"name": "hall", "prose": "The forge hears you.", "left": [0, "I come to incur one."], "right": ["Trade", "Leave"]}
 ]}
```

| Key | Meaning |
|---|---|
| `labels` | the pool of what the player can say: at most 1024 texts of printable ASCII. A label's number is its place in the list, from 0 |
| `nodes` | from 0, the node numbers the graph's `node` entries name; at most 1024 |
| a node's `prose` | what is said: one text, or a list of lines already broken to fit the window (joined by carriage returns) |
| a node's `right` | the right-hand buttons: at most 2, each a label given by its number or by its text (the first label with that text) |
| a node's `left` | the left-hand choices, likewise: at most the translator's places for them, never more than 6. A node may leave them out: a graph's `list` gives the choices that are there at the time, by the labels' numbers |
| `speaker` | who says the words: the name shown for [a conversation of a name](dialogue-graph.md#a-conversation-of-a-name), in which a `{name}` of the graph's [`inserts`](dialogue-graph.md#a-variable-in-the-words) is filled; for a species' it is a note, as the species' own name is shown |
| `species`, `face`, a node's `name` | notes for the file's reader; they are checked for their kind and not used |

The texts of the pool the translator is given are the labels first, in order, then each node's prose, so the numbers a
graph uses for a choice's `text` agree with the labels' places. A key that is not named, a value of the wrong kind, a
label that is not in the list, more choices than the translator has places for, text that is not printable ASCII, or
more text than the pool can name (a little under 64 KiB) stops the launcher, which names the file and the place.

A pack gives the translator's scene through its conversation index; see
[the translator's layout](layouts-talk.md#the-scene-a-pack-gives).
