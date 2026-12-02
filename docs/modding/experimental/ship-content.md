# The tables a fight is made from (experimental)

A pack gives the tables its fights are made from in JSON files under `content/`. What a pack leaves out, its fights lack:
a game's catalogue withholds the screens that need it.

## Collision boxes: `content/hit_boxes.json`

The boxes shots are tested against, as lists. Schema: [`hit_boxes.schema.json`](../schemas/hit_boxes.schema.json).

```json
{"player": [[{"from": [-6, -11, -4], "size": [12, 22, 9]}], []],
 "species": [[[{"from": [-15, -50, -7], "size": [30, 80, 18]}]]]}
```

| Key | Meaning |
|---|---|
| `player` | for each model of the player's own file, in order from 0, a list of its boxes (at most 128 models, 64 boxes each) |
| `species` | for each enemy species, in the order of the species' numbers from 0, its file's models with their boxes (at most 64 species) |
| a box's `from`, `size` | the corner of the box with the smallest numbers, and how long the box is along each axis: whole numbers from -32768 to 32767 (`size` from 0), in the model's own units and axes, as the original models are laid out |

A model a list does not reach, and a species it does not reach, have no boxes. Both keys may be left out. A key that is
not named, a value of the wrong kind or out of range, or more models, boxes or species than are given above stops the
launcher, which names the file and the place in it. The original games' boxes are a block in their program file, which
their own content reads as before.
