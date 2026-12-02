# The saved game of a game of its own

This is [experimental](README.md): it may change, and it is for a game's module and its files, not a mod's script.

A game's saved game is a JSON file. The original games' saved games are as they have always been, and a `.SAV` file
of an original is still read and written byte for byte. A game that has **a description of its own** saves what it
holds by names and ids, says in the file what it was made for, and is refused a saved game of another description.

## What counts as a description of its own

A game has one when it gave any of: its own [list of items](items.md) (`rules/items.json`), its own systems
(`rules/systems.json`), its own species fields (`rules/species_fields.json`) or its own ship (`rules/ship.json`), or
when it has [fewer subsystems](subsystems.md) than the program's eight. A game that gave none of these writes nothing
new.

## What the saved game holds

A game with a description writes a `description` object, and holds its state this way:

| What | The original games' form | A game with its own description |
|---|---|---|
| the hold (`ship_cargo`) | two lists of counts, by place | two objects of counts, by the ids of the items (`{"components": {"coil": 2}, "resources": {"ice": 0}}`) |
| the prices a talk changed | a list of bytes: what is charged, then what is paid | `{"sells": {id: price}, "buys": {id: price}}` |
| a system's deposits | a list of bytes | a list with one entry for each place: `null`, or `{"kind": "<name>", "mined": false}` |
| the mining stock | a list of counts, by kind | an object of counts by the kind's name |
| the system's unnamed bytes (`header_*`, `trailer`, `system_state`) | the original's blocks | none: they are not written |
| the ship | `raw`, `kinds`, `spares`, `flash` (byte blocks) | `declared`: the ids of the items fitted in each socket (already so) |
| a speaker's fields, the game's variables, a system's fields | by name | by name |

A saved game of the original form is still read by a game with a description: the old lists are read as they were,
with the same checks on their lengths. Counts by id must name every item of the game's list once, and no other.

## The description

```json
"description": {
  "items":   {"coil": {"kind": "fitted", "family": "parts"}, "ice": {"kind": "carried", "family": "goods"}},
  "systems": {"places": 3, "kinds": {"ice": {"yields": "ice"}}, "fields": {"drowned": {"min": 0, "max": 1}}},
  "species": {"first": 2, "count": 3, "fields": {"mood": {"min": 0, "max": 9}}},
  "ship":    {"bays": {"drive": [["coil", "bell"], ["coil", "bell"]]}},
  "subsystems": {"chart": true, "talks": true}
}
```

Only what the game gave is there (`subsystems` only when the game left one out). Everything is an object keyed by
names, so the order in the game's files does not matter; the sockets of a bay are a list because their places are.

**On loading**, the saved game's description is compared with the game's. If they differ the game is not changed and
the load is refused with one line for each difference (at most eight), each naming the place:

```
this saved game is not of this game's description:
  items: the game has 'gem', the saved game does not
  items.lens.kind: the saved game has "fitted", the game has "carried"
```

A saved game with no description is refused by a game that has one, and a saved game with one by a game that has none.
Nothing is truncated or padded to make a saved game fit.

## What is still a fixed size

A game of the original layout keeps the original's blocks of bytes (the `.SAV` form and the lists above). A game with
a description of its own has none of them in its saved game; the lists that remain are lists by place that are
genuinely places (the sockets of a bay, the places of a system's deposits), bounded by the description.

## Where a game may be saved: `rules/saving.json`

The original games are saved from the cockpit, outside a battle. A game that gives `rules/saving.json`
([schema](../schemas/saving.schema.json)) says where it may be saved instead:

```json
{
  "checkpoints": ["chart", "system_page", "cockpit"],
  "inside": {"trade": "system_page", "talk": "system_page"},
  "resume": "chart"
}
```

| Key | What it is |
|---|---|
| `checkpoints` | 1 to 32 names of the screens of the catalogue the game may be saved on |
| `inside` | optional: pages that sit inside a checkpoint, by name. A save made on one resumes at that checkpoint |
| `resume` | optional, default the first checkpoint: where a save made on any other screen resumes |

Every name must be a screen of the game's catalogue whose subsystem the game has; a pack that names another is
refused when it starts, naming the file and the screen. Only the pack's own file counts; a mod cannot change it.

* The Pause menu over the cockpit offers *Save game* only where `cockpit` is a checkpoint (the key that saves does
  nothing elsewhere). A game without the file keeps the original rule.
* A screen or a module saves with `campaign::save_from(screen, args, file)`. It refuses a screen that is neither a
  checkpoint nor inside one, naming it, and writes nothing. Otherwise the saved game holds a `resume` object (the
  checkpoint's name, and the `numbers`, `texts` and `system` the checkpoint is made with, a system by its place in
  the cluster file). What is only on the page, such as an offer on a table, is not part of the game and is not saved.
* Loading such a saved game opens the checkpoint it names. If the checkpoint cannot be made as asked (a missing
  system, a screen without its content) the game says so on the error stream and opens as any loaded game does.
  A `resume` that names a screen that is not a checkpoint of this game, or whose entries are not whole numbers,
  short words and a place in the cluster, refuses the load, naming the place. A saved game of a game that gave no file
  is never given a `resume`.
