# Encounters: what an arrival at a system finds

Experimental. An encounter is a meeting a pack places at a system: an arrival there finds it in place of the usual
fleet. Which one happens depends on the place, on conditions over the game's variables and on chance. A pack without
encounters plays exactly as before. (`encounters.json` is something else: the chance of meeting a fleet on the way.)

Each encounter is a file of its own, `encounters/<name>.json`, with the schema
[`encounter.schema.json`](../schemas/encounter.schema.json). This is The Long Ebb's `encounters/last_copies.json`:

```json
{
  "at": "Margin",
  "when": [
    {"var": "mod.long-ebb.day", "op": ">=", "value": 12},
    {"var": "mod.long-ebb.day", "op": "<=", "value": 28},
    {"var": "species.2.standing", "op": "<", "value": 18},
    {"var": "ebb.showed_chart", "op": "==", "value": 0}
  ],
  "chance": 100,
  "repeat": "once",
  "ships": [
    {"species": "vellid", "kind": "kite", "place": [-2250, 5400, 600], "heading": 32768},
    {"species": "vellid", "kind": "kite", "place": [2250, 6300, -500], "heading": 32768}
  ],
  "begins": "waiting",
  "notice": "Two Vellid kites hold off your bow. Press O to hail them."
}
```

A key that begins with `_` and holds text is a comment.

| Field | What it says | If left out |
|---|---|---|
| `at` | the system's name, or a list of them | required |
| `ships` | each enemy ship: its `species`, `kind`, `place`, `heading` and `pitch` (below) | nobody is there |
| `speaks` | the species that answers a hail: one of the ships' | the first ship's |
| `player` | where your ship is: `place`, `heading`, `pitch` | where every arrival puts it |
| `begins` | `"waiting"`: they are as an arrival finds a fleet, and can be hailed. `"fight"`: they open fire | `"waiting"` |
| `when` | conditions on the game's variables, written as a [conversation's](dialogue-graph.md) | always |
| `chance` | percent, 1 to 100, for each arrival | 100 |
| `repeat` | `"once"`, `"always"` or a number of times | `"once"` |
| `priority` | where several could happen, the higher goes first, then by name | 0 |
| `notice` | what the cockpit says as the ship arrives | the usual greeting is not said |
| `keeps` | what stays once it is over: `damage`, `cargo`, `losses` | all stay |
| `improves`, `base_print` | makes the file an [improved version](#improved-versions) of another | an encounter of its own |

## The ships

```json
"player": {"place": [0, -20000, 0], "heading": 0},
"speaks": "orrow",
"ships": [
  {"species": "orrow", "kind": "hammer", "place": [0, 18000, 0], "heading": 32768},
  {"species": "orrow", "kind": "spark", "place": [-5200, 18800, 1500], "heading": 32768},
  {"species": "sesh", "kind": "skiff", "place": [9000, 15000, 0], "heading": 32768}
]
```

A `place` is three whole numbers: across, ahead and up from the middle of the space. It is not changed by the pack's
pace: a ship is where you put it. `heading` and `pitch` are 16-bit angles (65536 to the turn): heading 0 faces ahead,
32768 back toward where an arrival puts you. There are at most 16 ships of at most 4 species. A kind may set a most
of its own (The Long Ebb's hammers lead one hammer).

`starspeed-pack check` refuses a species or kind there is not, ships that overlap each other or yours, and species
whose fleets have different colours of their own. It tells of ships less than two sizes apart, and more than 60000
units from yours.

### A species that can be placed

Its script names the kinds it has and places a list of them:

```lua
ss.species_maker("my_kites", {
  kinds = { kite = { size = 788 } },        -- size: the radius in units; most: how many at most
  placed = function(list)                   -- each: kind, x, y, z, heading, pitch
    for _, p in ipairs(list) do ... end     -- set each up as `spawn` does
  end,
  spawn = ...,                              -- as ever, for usual fleets
  think = ...,
})
```

`placed` is called once, with that species' ships in the file's order, before any ship thinks. What a script keeps
between frames is set afresh there. A script should count and lead only ships of its own species (by `owner`).

## Several species

They stand together against you: there is one warning and one beginning, and the fight is won when every enemy ship is
gone. Each ship is flown by its own species' script and drawn, struck and targeted as itself; its hits act as its
species' hits do. A shot of one species that reaches another's ship hits and damages it; a ship destroyed that way is
no kill of yours (it adds nothing to the salvage), and nobody changes sides. Ships that run into each other are bumped.
A species runs when it would if it were alone, while the others fight on; its script then reads `fight.phase` as 3.
The whole fight is in its retreat once every species with ships left has run. A treaty, or a
species that forbids combat, keeps the peace only where every species there does. Wreckage is salvaged from the
species of the ships destroyed, in turn. `fight_started` and `fight_ended` are told for each species, lowest number
first, and each species' standing changes as after a fight with it. A talk with the species that `speaks` that ends
in no fight ends the encounter for all of them.

## Changed numbers

An encounter may change the player's ship and the bodies of the system while it is on, for example a faster tug beside
a heavier world that stands nearer. Nothing here is kept: the pack's own numbers and the ship's own parts are back afterwards.

```json
{
  "player": {
    "fitted": {"power": ["cell_stack", "cell_stack", "cell_stack", "cell_stack"]},
    "top_speed_percent": 150, "thrust_percent": 150, "turning_percent": 130,
    "hull": 60, "hull_strength_percent": 200
  },
  "bodies": {"sys.world": {"mass_percent": 1000}}
}
```

| Field | What it changes | Range |
|---|---|---|
| `player.fitted` | what each socket of the bays named holds (`null`: nothing). A list shorter than the bay leaves the rest empty; bays not named are the ship's own | the ids `rules/ship.json` lets each socket take |
| `player.top_speed_percent` | the ship's top speed | 10 to 1000 |
| `player.thrust_percent` | the main drive's thrust and the retro thrusters (not the maneuvering thrusters) | 10 to 1000 |
| `player.turning_percent` | how fast the ship turns | 10 to 1000 |
| `player.hull` | how whole the hull is as it begins | 1 to 100 |
| `player.hull_strength_percent` | how many points of a hit wear one percent of hull | 10 to 1000 |
| `bodies.<id>.mass_percent` | how hard `sys.world`, `sys.second` or `sys.sun` pulls | 0 to 100000 |
| `bodies.<id>.place` | where that body stands while the encounter is on ([places](system-bodies.md#the-places)) | at most 4000000 units from the middle of the space |

Percents are of the pack's own numbers, so they stay right when the pack is retuned, and they work together with what
the fitted parts give. The launched craft, the enemy ships and the maneuvering thrusters are not changed. The pull of a
body is small beside the engines and the flight assist cancels it, so try a large percent.

**When they end.** Fitted parts and the hull are lent: as the encounter ends the bays named are the ship's own again,
with the damage they had before; a lent part that was moved into the spares goes back with them (until then nothing of
the same item can be sold); and where `hull` is
given, the ship's own hull is worn by as much as was lost (never to nothing). The speed, thrust, turning, masses and
places hold until the cockpit the encounter is in is left, so that nothing jumps.

## Whether one happens

On each arrival the encounters of the place are looked at by `priority` and then by name. The first that has not
happened `repeat` times, whose `when` holds and whose chance passes, happens. It is counted as it begins, so leaving
a `"once"` encounter uses it up. A game whose flow takes an arrival elsewhere than to a cockpit (as to an ending)
has no encounter there.

The chance does not draw from the game's random numbers. It is worked out from a number of this game, the count of
arrivals and the encounter's name, so a game loaded again and flown the same way meets the same.

The game's variables tell of it:

| Variable | What it holds |
|---|---|
| `encounter.<name>.seen` | how often it has happened |
| `encounter.<name>.on` | 1 while it is on: a conversation can start from it |

## While it is on, and how it ends

The cockpit at that system has the encounter's ships, and a hail is answered by the species that `speaks`. (At the player's own
system the encounter takes the place of the arrival's film.) The game cannot be
saved: the save keys, the menus and the talk say what a place not to be saved at says.

| It ends when | `outcome` |
|---|---|
| a talk with the species that `speaks` ends without a fight | `peace` |
| all its ships are destroyed or gone | `won` |
| they are paid off | `paid` |
| the ship sets out from the system | `left` |
| the ship is lost, or left by the escape pod | `lost` |

After `peace` the ships are still where they were put, until you leave. With no ships, the encounter ends when you
leave (`left`).

Winning is no victory over the place: nothing is taken over, no tank is filled, and the usual fleet is there on the
next arrival. Standing changes as after any fight with each of those species.

Scripts hear `encounter_started` (`name`, `system`) and `encounter_ended` (`name`, `system`, `outcome`).

## What stays

Each of `keeps` is true unless the file says otherwise.

| Switched off | What is put back as the encounter ends |
|---|---|
| `damage` | the hull, the plating, and the parts a hit knocked out (a spare spent on mending stays spent) |
| `cargo` | the hold, the fuel and the mined pods |
| `losses` | missiles and launched craft used up; a lost ship is back at the system as it was, and the game goes on |

## The pilot's name in a conversation

A conversation's words and choices may write `{pilot}`: the game's text variable `pilot.name`, or, where the game holds none, the first name of its pilot
page, or "Pilot" in a game without one.

## Improved versions

A file with `"improves": "last_copies"` is an improved version of `encounters/last_copies.json`. The game plays it
and not the original, under the original's name: `encounter.last_copies.seen` counts it, its chance is the
original's, and saved games keep what they counted. `--encounter` takes either file's name. It is a whole
encounter, not a list of changes: nothing of the original is read into it.

An encounter has at most one improved version, and a version names an original, not another version; the game does
not load a pack that breaks either rule. `starspeed-pack check` warns where the original is not there (the file
then plays on its own, under the name it gives), and, where `base_print` says which version of the original was
copied, warns once the original says something else (a change of layout or of a comment does not count).
[The studio](studio.md#encounters) writes `base_print`, keeps the copied version as `<file>.json.base` and merges
the original's later changes.

## Try one at once

```
starspeed --data <pack> --encounter last_copies
```

This starts a new game that is thrown away, puts the ship at the first system the encounter names and begins the
encounter, whatever its `when`, `chance` and `repeat` say. Nothing of that game is saved. With `--shot picture.png` it
draws the cockpit into a picture with no window. An unknown name lists the encounters there are.

## Editing them

starspeed-studio has an Encounter view, and commands for the same: see [the studio](studio.md).

## Not yet

A script's own yes or no.
