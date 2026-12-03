# The fights' files

What a fight of The Long Ebb is made of, and which tool writes which file.

| File | What it is | Written by |
|---|---|---|
| `models/ships.json` | the list of the tug's craft (`ships`): the tug, hornet, gnat, maul, hail buoy and bolt | `tools/fight_tables.py` |
| `models/fleet.kites.json`, `models/fleet.hammers.json`, `models/fleet.skiffs.json` | each fleet's ships: a model's number is its place in the list (`0x100` is the first) | `tools/fight_tables.py` |
| `content/hit_boxes.json` | the boxes shots are tested against, from each model's size | `tools/fight_tables.py` |
| `rules/fight.json`, `rules/fight_shape.json` | the numbers of a fight and the kinds of craft the tug launches | by hand |
| `scripts/fights.lua` | how each fleet is set up and how its ships think (`ebb_kites`, `ebb_hammers`, `ebb_skiffs`) | by hand |
| `layouts/cockpit.json` | the cockpit: the view, the lance's meter, the crosses, the slider and fuel gauge, the radar, the displays and the hornet's panel | `tools/layouts.py` |
| `content/cockpit.json` | the names of the cockpit's pictures | by hand |

`python3 tools/fight_tables.py` writes the lists and the boxes from `content/ships.json`; `--check` exits 1 if the files
differ from what it would write. After a model changes, run `tools/models_ledger.py`, then `tools/assets_ledger.py`.

The fleets:

- The Vellid's kites hold station and never fire; the Vellid forbid combat, so the fight cannot be opened by the player.
- The Orrow's hammer charges the tug and fires heavy bolts (two parts a hit); its sparks hold formation on it and chase
  the craft the tug launches.
- The Sesh's skiffs circle the tug at a set gap, dart in one at a time, run when the first of them is destroyed, and
  upset the tug's controls with a hit.

A bolt's damage is in points, and the tug's ship rules take a part for each 40 of them.
