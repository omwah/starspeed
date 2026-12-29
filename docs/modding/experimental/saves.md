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
| the system's unnamed bytes (`header_*`, `trailer`, `system_state`) | the original's blocks | none of the bytes are written; what the ship has done at the system is: `visited`, `scanned` and `taken` (booleans), and `kind` (the system's home or colony, 255 for neither) |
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

A saved game's text whose objects and lists go more than 256 deep inside each other (a technical ceiling; the
program's own saved games go a few tens deep) is refused as it is read, before it is parsed, naming the ceiling.

## Variables that hold text

The game's variables are an object by name in the player's entity, `"variables"`. A variable that holds a whole
number is a JSON integer, as always; one that holds [text](README.md#variables-that-hold-text) is a JSON string:

```json
"variables": {"species.2.met": 1, "story.rival": "Corvane", "trade.deals": 3}
```

A game whose variables hold any text is saved in version 3 of the saved game's form (its `"version"`); every other
game is saved in version 2, as before, the same to the byte. A build that reads up to version 2 refuses a version-3
saved game, naming the version, rather than misread it; this build reads both. As a saved game is read, a variable
that is neither a whole number nor a string, a text that is not UTF-8 or longer than 4000 letters and 16000 bytes, or a
text on a variable the program keeps as a number, is refused, naming the variable; and the texts of every entity of
the saved game are judged together, more than 4096 of them or more than 1 MiB of their names and texts all together
being refused, naming the [ceiling](README.md#variables-that-hold-text).

An original game's own saved game (`.SAV`) is as it always was: it has no place for text, so what is written to one
leaves the texts out, and a game read from one begins with none.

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
  "refusal": "NOT HERE"
}
```

| Key | What it is |
|---|---|
| `checkpoints` | 1 to 32 names of the screens of the catalogue the game may be saved on (with pack format 11 also `room`: a save resumes in the room, with nothing under it) |
| `inside` | optional: pages that sit inside a checkpoint, by name. A save made on one resumes at that checkpoint. `room` (pack format 6) is inside `chart`, `system_page`, `system_view` or `cockpit`: see [saving in a room](rooms.md#saving-in-a-room) |
| `refusal` | optional: 1 to 60 printable letters the pause menu and the save key say where the game may not be saved (default: the game's line for a battle) |

Every name must be a screen of the game's catalogue whose subsystem the game has; a pack that names another is
refused when it starts, naming the file and the screen. Only the pack's own file counts; a mod cannot change it.

* The Pause menu over the cockpit offers *Save game* only where `cockpit` is a checkpoint (the key that saves does
  nothing elsewhere). A game without the file keeps the original rule. Where the game has the file, the cockpit is
  saved only at rest: in the drive and while it is coming out of it the key says the game's `refusal` instead of
  opening the dialog, and while a fleet is closing both keys say the game's line for a battle.
* The key that saves is Alt with the guided missile's key (G), and the key that loads is Alt with L, on the cockpit
  and, in a game with the file, on the chart and on the page of a system (the screens `chart`, `system_page` and
  `system_view`; the dialog opens where the game names the screen a checkpoint or inside one). A save made from the chart or from a page that is a checkpoint, or inside one, resumes there; a game
  without the file has these keys on the cockpit alone. The chart opened over a fight has them only where nothing is
  closing.
* The save and load dialog is a window page: drawn in the cockpit, or, in a game with no cockpit, as
  [`layouts/window_pages.json`](layouts-window-pages.md) lays it out. A game that has the file and can draw neither
  has keys that do nothing; `starspeed-pack check` says so (`rules/saving.json: ... cannot show the save and load
  dialog`).
* The cockpit resumes as a cockpit at the system the ship is at (the system is in the saved game's `resume`, found from
  where the ship is). A fleet that was near and had not turned on the ship (the one an arrival shows) is there again:
  the `resume` has `approach`, `species` and `level` as `numbers`, and the fleet is made as an arrival makes it, in its
  places, not where its ships had moved to. A meeting on a journey that may be flown (the tug held by a fleet that is
  hailed, the pack's `meeting_still_frames` above 0) is saved too, and the `resume` holds the journey (where it set out
  from, the leg it is at, the system it is bound for) and the meeting's state: the frames stood still, the frames left
  to an approach in progress (-1: none), whether the hold has been stood out, the speed and the throttle, and the
  least speed an approach is measured from (the window of speeds starts over from it and the speed), and `engaged` (1)
  when the fleet dropped the ship out of a warning by engaging it. In a game with the rule `meetings_warn_first` the
  warning of a fleet near, given while the ship stays in the drive, is saved too: the `resume` has `warning`, the
  journey as a meeting's has it, `species` and `level`, `engage_at` (the frame of the warning the fleet engages at,
  -1: never) and `run` (the frames of it already run), and a load is in the drive with the warning as far run. A save
  with neither key (an older one) loads as before.
  In a game with the rule `journey_meetings` (the flow of [Meetings on a
  journey](packs.md#meetings-on-a-journey)) a meeting is saved as the `resume` of a `warning`, the
  key the warning has: the journey, `species` and `level`, `run` (the frames of the meeting already
  run), `engage_at` (0 or more: the fleet decided to attack and ambushes as the meeting's time ends;
  -1: it did not, and lets the ship go), `length` (how long the meeting lasts in all, in frames, as
  the rules gave it when it began: a load does not ask them again), `warp` (1 when the ship is held
  in the drive, the meeting no answered hail has ended: the load is in the drive, the drive view
  up, with the meeting as far run) and `hailed` (1 when a hail was made and not answered, so that
  a second press does nothing; the ship stays in the drive, the ambush or the let-go coming at
  `length` as before. A save of an open meeting that has `hailed` loads in the open cockpit, as
  saves of the old flow were made). A save with no `warp` (one made before the ship was held
  in the drive, or of the open meeting) loads in the open cockpit, as it was saved. A save made
  before `length` was kept loads with the time the rules give now, asked once; one made before
  `hailed` was kept loads as not hailed. A save of a held meeting (`meeting`) or of a warning in the
  drive made in a game before the flow still loads (the first as the held meeting it was, with the
  pack's `meeting_still_*` numbers; the second as an open meeting). A ship in the drive is not saved
  at all otherwise, nor is the short moment a fleet that is not hailed passes the ship in.
* `system_view` (the page of a system by itself: the one a probe brings up) is a checkpoint a game may name; it resumes
  as the page of the same system. `system_page` is the chart's page of a system, which a chart that shows the systems
  on a picture of its own does not have: a game with such a chart names `system_view` and not `system_page`. A page
  that is inside a checkpoint (`inside`) resumes at the checkpoint it names.
* `talk`, `trade` and `engine_room` may be checkpoints too, and then have the same two keys. A talk resumes at the state
  it was at (its `resume` has the species and kind as `numbers`, and the state and the last remembered one as `texts`
  `state` and `previous`): the conversation is made as it opens, the player's variables are put back as the save had
  them (what the opening and its start rules changed is not done again), and the state is entered without its effects.
  A call between ships met on a journey has no keys, and is not saved. A trade page resumes for the species (and the
  special table of the offer that opened it, `texts` `table`) with an empty table; the engine room resumes with the
  ship as the room had it at the save. Leaving a page resumed this way goes on to the game as a loaded game at rest
  does (a talk first follows the game's flow, as it does anywhere).
* `checkpoints` may name `room` (pack format 11), for a game whose places are its rooms: the game may be saved in a
  room at rest, and resumes in that room as it stood, with nothing under it (see [where a new game
  starts](packs.md#where-a-new-game-starts-rulesnew_gamejson)). The `resume` then has `screen` `room` and the same
  `room` as below. `room` is a checkpoint or inside one, not both.
* `inside` may name `room` (pack format 6): the game may then be saved in a [room](rooms.md#saving-in-a-room) at
  rest, and resumes at the checkpoint named (`chart`, `system_page`, `system_view` or `cockpit`, made at the system
  the ship is at) with the room entered over it again as it stood: the `resume` holds `room`, the room's `name`, the
  `args` it was entered with and its `state` (its tick, where its random numbers stand, the entry it was entered by,
  and each object's state, whether it shows, its place, its name and an actor's facing), at most 1 MiB. A `resume` with a `room` that the game's file does not name
  inside its checkpoint, or that is wrong in any key, refuses the load, naming the place.
  A room is not saved in where its checkpoint could not bring back what is pending (a journey under way, a cockpit
  that holds a fight or a fleet that may fight, or the drive's rush, a room entered from a talk between ships): the
  save key says the game's `refusal` over the room instead, as the chart and the cockpit refuse a save then, so that a
  save and a load in a room is no way out of a fight or a meeting.
* A screen or a module saves with `campaign::save_from(screen, args, file)`. It refuses a screen that is neither a
  checkpoint nor inside one, naming it, and writes nothing. Otherwise the saved game holds a `resume` object (the
  checkpoint's name, and the `numbers`, `texts` and `system` the checkpoint is made with, a system by its place in
  the cluster file). What is only on the page, such as an offer on a table, is not part of the game and is not saved.
* Loading such a saved game opens the checkpoint it names. If the checkpoint cannot be made as asked (a missing
  system, a screen without its content) the game says so on the error stream and opens as any loaded game does.
  A `resume` that names a screen that is not a checkpoint of this game, or whose entries are not whole numbers,
  short words and a place in the cluster, refuses the load, naming the place. A saved game of a game that gave no file
  is never given a `resume`.
* Saved games of a described game written before the saved game held its description are refused, naming the
  missing description; they are not read as another game's.

### Saving while docked

While a [docking port](ports.md#holding-the-ship) holds the ship, the `resume` of a saved game has `docked` in its
`texts`: the port's full name, for example `harbour.airlock`. This is so from every checkpoint, and from a room over
one. Loading such a game puts the ship at the port's mark, held, at the first cockpit of that system, and tells no
`docked` event.

```json
"resume": {"screen": "cockpit", "system": 0, "texts": {"docked": "harbour.airlock"}}
```

If the game no longer has a port of that name that holds a ship at the system, the game says so on the error stream
and the ship begins where an arrival puts it. A saved game without the entry, as every older one is, loads as before.

## A module's own section

A C++ module that keeps state of its own registers a section with the `save_sections` service
(`games/common/hooks/save_sections.h`), once, as the game is set up:

```cpp
class tally final : public hooks::save_section {
public:
    std::string_view name() const override { return "tally.count"; }   // 1 to 48 of a-z, 0-9, _ and .
    int version() const override { return 2; }                         // 1 to 1000
    nlohmann::json write() const override { return {{"count", count_}}; }
    std::string read(const nlohmann::json& data, int version) override { ...; return {}; }  // or why not
    void reset() override { count_ = 0; }
    int count_ = 0;
};
ext::service_ref<hooks::save_sections>(services)->add(std::make_shared<tally>());
```

The saved game then holds `"sections": {"tally.count": {"version": 2, "data": {...}}}`. A game with no section has no
`sections` key, and its saved game is as it was. The rules:

| When | What happens |
|---|---|
| a new game, or a game is about to be loaded | every section is `reset()` |
| the saved game has the section | `read(data, version)` is given what was written and the version that wrote it. An empty answer means it was read; any words refuse the load, naming the section and the words (and every section is reset) |
| the saved game has it in a version above the section's, or below 1 | the load is refused, naming the section and the version |
| the saved game lacks it | `when_missing()` decides: `defaults` (the default: the section stays reset and the load goes on) or `refuse` (the load is refused, naming the section) |
| the saved game has a section no module registered | it is dropped with a warning on the error stream, and not written again |
| a section writes more than 1 MiB | the save is refused, naming the section |

A game may register at most 16 sections. A name that is not plain, is taken, or a version outside 1 to 1000 is refused
by `add`, which answers why. A section is part of the game's `state_hash`.

## The automatic save a script asks for

`starspeed.autosave()` has the game saved without asking the player: to `autosave.json` among the player's saved games,
which the Load game dialog lists as `autosave` with the others, and which each automatic save replaces. A saved game of
that name that the player made is never written over: the automatic one is then `autosave-2`, or the first after it
that is free (up to `autosave-99`; with all of them taken it is not made, which is said on the error stream). An
automatic save has the entry `"automatic": true`, which is what tells it from the player's.

```lua
local ss = starspeed
ss.on("docked", function() ss.autosave() end)
```

- It is a [request](README.md#what-a-handler-may-ask-for): the save is made at the end of the first tick at which the
  screen on display could be saved by the player's save key, and it holds the game as it is **then**. That is where the
  game's `rules/saving.json` allows it (a checkpoint, or a room inside one), or, in a game without the file, the
  cockpit; with no fight or fleet about, no journey under way, no craft or probe out (under a page or a room too), and
  a room [at rest](rooms.md#saving-in-a-room). Until then it waits. A talk, a trade page and the engine room are not
  saved in, whatever the file says: the save waits until they are left.
- It goes ahead of the screens, rooms and scenes asked for in the same handler, where the screen on display can be
  saved: `ss.autosave() ss.room_open("harbour")` saves the cockpit, then enters the room.
- One waits at the most: asked for again meanwhile, it is the same one. The file is written once a second at the most.
- It tells `before_save` and `game_saved` as any save does. A handler of these that asks for another is not heard.
- Starting or loading a game drops one that waits, as it drops the other requests.
- One that cannot be written is said on the error stream and not tried again; the last automatic save stays as it was.
- Its name is the program's choice, so that no script can write over a game the player saved. A script cannot load a
  saved game: that is the player's to choose.
- A [walk](testing.md) saves nothing. A recording that is replayed saves into its own copy of the saved games.
