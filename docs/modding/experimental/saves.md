# The saved game of a game of its own

This is [experimental](README.md): it may change, and it is for a game's module and its files, not a mod's script.

A game's saved game is a JSON file. The original games' saved games are as they have always been, and a `.SAV` file
of an original is still read and written byte for byte. A game that has **a description of its own** saves what it
holds by names and ids, says in the file what it was made for, and is refused a saved game of another description.

## What counts as a description of its own

A game has one when it gave any of: its own [list of items](items.md) (`rules/items.json`), its own systems
(`rules/systems.json`), its own species fields (`rules/species_fields.json`) or its own ship (`rules/ship.json`), or
when it has fewer subsystems than the program's eight (a later commit). A game that gave none of these writes nothing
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
