# Modding

To make a whole game of your own as a pack, start with the
[pack quickstart](experimental/pack-quickstart.md). Four example packs are in the source tree:
[`packs/examples/small-trade`](../../packs/examples/small-trade/README.md), a game of files and one short script that
trades and talks, with a room or two;
[`packs/examples/small-flight`](../../packs/examples/small-flight/README.md), a game of files and one Lua script that
flies and fights, with its own cockpit, ship, engine room, 3D models and raiders, and a depot to
[dock at](../../packs/examples/small-flight/README.md#docking-at-havens-depot) with a room to go aboard;
[`packs/examples/small-outpost`](../../packs/examples/small-outpost/README.md), one short 3D scene whose models move, and
a 2D room with sprites drawn from them; and
[`packs/examples/small-rooms`](../../packs/examples/small-rooms/README.md), the 2D layer of sprites and rooms in one
place: sprite speakers, rooms drawn in the Tiled editor, objects, walking, talks, trade and saves in rooms. The
[sprites and rooms](experimental/sprites-and-rooms.md) page tells that layer in one read.

starspeed layers mods over a game's files: a mod replaces a file by giving one of the same name. That is what a
**data mod** is. A mod of the kind `lua` also runs a script (its `entry`, `main.lua` if it names none) in a sandbox of
its own ([Mods written in Lua](#mods-written-in-lua)). The manifest also knows the kinds `plugin` and `static`: the files
of such a mod are layered in the same way, but the program does not run their code, and says so.

## A data mod

A mod is a directory under `mods/` (or the directory given with `--mods DIR`):

    mods/engine-start-sound/
        mod.toml
        sound.json

Without `--mods`, the program looks for `mods/` in the directory it is started from. The settings file cannot name
another directory.

`mod.toml`:

    id = "engine-start-sound"       # required: lower-case letters, digits, '-' and '_'
    name = "Engine start sound"     # optional
    version = "1.0.0"               # required
    kind = "data"                   # required
    api = 1                         # required: the mod interface the mod is written for
    depends = ["other-mod >= 1.0"]  # optional: must be present and loads first
    load_after = ["other-mod"]      # optional: loads after it if it is present
    conflicts = ["old-mod"]         # optional: must not be present together

`api` is the version of the program's mod interface, now 1. A mod to be loaded without it, or naming another, stops
the launcher, which names the mod and the line it needs.

The mods are layered in load order (dependencies first, otherwise by id), and a later mod's file shadows an earlier
mod's and the game's. A file is replaced by giving the same path.

### A mod for one game

All games share the mods directory. `depends` and `conflicts` may also name one of the program's own modules,
without a version: `starspeed.lightspeed`, `starspeed.hyperspeed`, or `starspeed.common`, which every game runs.

    depends = ["starspeed.hyperspeed"]    # for Hyperspeed alone

When the game being started does not run a module a mod depends on (or runs one it conflicts with), the mod is left
out and the launcher prints `mod left out: <id> <why>`. So is every mod that depends on a mod left out. A name
`starspeed.<something>` that is no module of the program stops the launcher.

## What a mod can replace

| Path in the mod | What it replaces |
|---|---|
| `sound.json` | effects and beat callbacks of the AdLib sound: see [Sounds](#sounds). These are added to the game's rather than replacing it; a [pack](experimental/packs.md#the-games-own-data-files) that names no module of the program brings them whole |
| `mt32.json` | the same for the MT-32 |
| `ship_stats.json` | the species' ships: for each species and role, the fields to change (`model`, `state`, `hull`, `top_speed`, `starts_at_top_speed`, `turn_rate`, `radius`, `light`), e.g. `{"didin": {"ship": {"hull": 500}}}`. The names are those of `games/originals/combat/ship_stats.json`. Three species (the first, the drones and the Trajan) take theirs from the player's data files |
| `dialog/<name>.json` | a species' conversation graph (`dialog/species.json` lists Lightspeed's, `dialog/hs_species.json` Hyperspeed's; start from that game's `games/<game>/dialog/`); the form is in [a conversation's graph](experimental/dialogue-graph.md) (experimental; [schema](schemas/dialog.schema.json)) |
| `rules/fight_world.json` | not a mod's to give: a pack's own file says whether its fights are flown in the original games' world or the [wide world](experimental/fight-world.md) (experimental); a mod over a game cannot change it |
| `rules/fight_effects.json` | not a mod's to give: what a blow shows where it struck and on the cockpit's window, and what a destroyed body shows, in the [wide world](experimental/fight-world.md#what-a-blow-shows) (experimental; [schema](schemas/fight_effects.schema.json)) |
| `rules/fleet_ships.json` | not a mod's to give: the ships and fleets of the peoples a pack's game fights, which [its script reads](experimental/packs.md#the-ships-of-other-peoples) (experimental; [schema](schemas/fleet_ships.schema.json)) |
| any file the game reads by name (pictures, text, models) | the player's own copy of it |
| `encounters.json`, `prices.json`, `game.json`, `species.json`, `clusters.json` | parts of the game's data: see [Game data](#game-data) (the last two are [experimental](experimental/README.md)). These are added to the game's rather than replacing it |

## Sounds

A mod's `sound.json` gives only the effects and beat callbacks it changes, each by its number:

    {"effects": {"7": [{"op": "laser", "a": 47}]}, "callbacks": {}}

Each is a list of ops, `{"op": "...", ...}` with the fields of `audio::script_op` (`voice`, `seq`, `loop`, `a`,
`value`, ...), and takes the place of the game's effect of that number. `games/<game>/sound.json` shows the game's
numbers and ops. The mods' files are read over one another in the order the mods load. `mt32.json` does the same for
the MT-32; a mod that is to be heard with either gives both files.

The program asks for its sounds by name (`effect.cockpit.hit`, `music.title`); each game's
`games/<game>/cues.json` says which effect a name plays, which is a help in finding the number to change. A mod over
Lightspeed or Hyperspeed cannot give a `cues.json` of its own yet; a mod over a pack can (see
[sounds by name](experimental/sound.md)).

A file with a `"layout"` is a whole description, with every effect and callback in a list and the places of the
driver's tables, which must match the player's `ASOUND.LT` (`RSOUND.LT` for the MT-32). It takes the place of all
that is beneath it, so it suits only the game it was made for.

## Game data

A mod (of any kind) may give these files at its top level, and `species.json` and `clusters.json`, which are
[experimental](experimental/README.md). Each is read over the program's, and over the mods loaded before.
A file that cannot be read, or that names something the game does not have, stops the launcher with the mod and the
file named. Species and clusters are numbered as in `games/<game>/species.json` and `clusters.json`; mods cannot add
one yet. (A game made of files, a [pack](experimental/packs.md), gives its own `species.json` and `clusters/`, and so
can: see [the game's own data files](experimental/packs.md#the-games-own-data-files).) Most mods of this kind are for one game (see [A mod for one game](#a-mod-for-one-game)).

**`encounters.json`**: who is met on a journey, by cluster. For a cluster the game has a table for, it gives the
fields it changes; a list it gives (`ranges`) replaces the game's. `games/<game>/encounters.json` shows them all.

    {"clusters": {"1": {"meet_one_in": 4, "pick_modulus": 63, "near_from": 32, "near_radius": 60,
                        "ranges": [{"low": 0, "high": 5, "species": 2}]}}}

At the end of each leg of a journey a random number is drawn, and someone is met when it divides by `meet_one_in`.
In a game with the rule `journey_meetings` the table may also give `meet_percent` (instead of `meet_one_in`), `leg_length`,
`meeting_seconds` (1 to 600), and a `when` rule in a range: see [Meetings on a journey](experimental/packs.md#meetings-on-a-journey).
Another number from 0 to `pick_modulus` less 1 is the pick. The species is that of the last range holding the pick
(`low` included, `high` not), or of `default_species` (`{"from": 12, "species": 27}`: picks of 12 or more) where no
range holds it. A pick of `near_from` or more instead meets the species of the nearest system, if it is within
`near_radius`, looking only at the first `systems_looked_at` systems of the cluster's file (1 to 256; 19 unless the
table says another number, as in the original games). A species with no system left, or with a treaty with the player, is not met.

**`game.json`**: its `rules` object turns rules on or off, each `true` or `false`; the ones it names change, e.g.
`{"rules": {"one_probe_at_a_time": true}}`. `parts_score_nothing`,
`one_probe_at_a_time`, `turned_cannon_bolts`, `heavy_cannon_from_fitting`, `later_rounding` and
`warning_first_refusals` (where the approach's lines are in the program's text) are on in Hyperspeed and off in
Lightspeed; `contact_makes_colony` and `refusal_halts_throttle` (a refused shot also brings the throttle to nothing) are on in
Lightspeed alone; `taken_worlds_keep_their_mark` (a world that was taken is shown as no species', visited or not) is
on in Hyperspeed alone. `new_name_for_taken_worlds` is on in Lightspeed alone; `status_words_rotated`,
`resource_goals_by_cluster` and `signed_ending_colours` are on in Hyperspeed alone (these four say how a game's own
files are read and shown, and changing them is rarely of use). `fleets_stay_gone` (off in the original games) keeps a
fleet that the ship beat at a system gone through the rest of the visit, whatever the ship does there (a talk, the
page of the system); the next arrival, anywhere, meets the fleet again. A save made mid-visit keeps it. `journeys_must_be_paid` (off in the original games) makes the chart's fuel to cross the sum of every leg's burn, and refuses a journey whose fuel the tank does not hold, before the drive spins up, with the journey words' `no_fuel` line. `meetings_warn_first` (off in the original games, on in The Long Ebb) changes a fleet met on a journey, where the fleet's species is `hailable` and the game's meeting [may be flown](experimental/README.md): the ship does not drop out of the drive. It flies on with the stars rushing while the cockpit warns of the fleet (the species' `warning` line of the hails in `content/fight_words.json`, or its `passing` line) and the klaxon (`effect.cockpit.klaxon` in `cues.json`, if the game has it) sounds once a second, for `meeting_warn_frames` in `rules/fight.json`. The fleet's attack rule is rolled as the warning begins: a fleet that attacks engages the ship `meeting_engage_frames` into the warning and drops it out of the drive into the meeting, which goes on as a meeting does except that standing still is answered by the attack, with no second roll. The probe key in the warning drops the ship out into the hail, as the probe does in a meeting; with the rule `warning_probe_spends` too (off unless a game turns it on; on in The Long Ebb) it first spends one of the item `rules/fight_shape.json` names as `probe_item` from the hold, and with none it is refused, the cockpit says the `probe_none` line of `content/fight_words.json` if there is one, and the warning goes on. `probes_always_spend` (off unless a game turns it on; on in The Long Ebb) asks the same price of every launch: one the game's flow answers with a system's page, the warning's, and the hail of a fleet the ship stands with, each refused with the `probe_none` line when the hold has none (without it, a probe the flow answers and a meeting's hail cost nothing). The hail of a fleet met in the flow of `journey_meetings` is not a probe: it costs nothing whatever these two rules say. A fleet that does not engage is left behind, not beaten (it is no fleet of a system, so `fleets_stay_gone` does not count it), and the journey goes on and arrives; a later leg may meet a fleet again by the game's encounter rule. A save made in the warning has it again, as far run. `meetings_show_the_fleet` (off in the original games, on in The Long Ebb) shows the fleet from the moment the ship drops out of the drive with it. Without it the view of a meeting that is flown has only the stars (the fleet is known by the target's display), and ships come in with the view as it runs in from the drive, too far off to be seen for most of the way. With it a meeting draws the fleet's ships in the view, with the radar and the target's mark (still no sight: nothing is fired in a meeting), and while the view runs in, into a meeting or into an attack on a journey, the ships are drawn where they are. It changes only what is drawn: where the ships start, when they move and when the fight begins are the same. The arrival at a system is not changed. `arrivals_wait_for_the_drive` (off in the original games, on in The Long Ebb) keeps what an arrival does to the ship until the drive is over: the cockpit shown while the ship is in the drive is at no system (the rules are not told there that the ship is at one, and no notice is said in it), and what a journey that ends at its system leads to is made as the rush ends, not before it is shown. `notices_follow_each_other` (off in the original games, on in The Long Ebb) lets a cockpit that has a line to say once ask for the next one each time its console falls quiet out of a fight, until there is none; without it a cockpit says one, and the rest wait for later cockpits. `meetings_never_block` (off in the original games, on in The Long Ebb) makes a fleet met on a journey, of a species that is `hailable`, never hold the ship: the ship is in its own cockpit, flown as in any (the turn, the throttle, the thrusters, the weapons, the chart, the pause and the rest answer), with the species' `passing` line (or its `warning` line) of the hails in `content/fight_words.json` up for `meeting_warn_frames` of `rules/fight.json` (and the klaxon, `effect.cockpit.klaxon`, sounding once a second while it lasts), and neither the warning in the drive nor the meeting that takes only the throttle is made. The fleet's attack rule is rolled as the meeting begins: a fleet that attacks opens its fight `meeting_engage_frames` plus `meeting_still_frames` in (as long as it would have held a ship that stands still after engaging), and any other lets the ship go when `meeting_warn_frames` have run (a fleet that engages is given the frames it needs), the journey going on from the leg it was at. The probe key hails the fleet at once, at the price `warning_probe_spends` and `probes_always_spend` ask (a hail that cannot be paid is refused with the `probe_none` line and the meeting goes on); the cockpit's own probe is not launched. The cockpit is at no system (it says no notice, and the rules are not told that the ship is at one) and stays so until the meeting ends; the journey does not advance while the meeting lasts, as it does not in a warning. A save made in it has it again, as far run. `journey_meetings` (off in the original games; on for a pack on the common module unless its `game.json` says `false`) has the program meet fleets on a journey by its own flow, with no script: legs of `leg_length`, one leg in `meet_one_in` (or `meet_percent` in a hundred) meets a fleet, whose species and whether it attacks are decided once; 
the meeting never blocks the ship's pause and save, and its chart opens (for the fuel and the
distances) but refuses every journey with the `fleet_near` line ("A fleet is near."). The ship
stays in the drive, in warp, and drops out of it only for a hail the fleet answers or an ambush.
The meeting's time stands still only while the pause menu is open; under the chart, the Settings
or a file dialog it runs on.
The hail has a key of its own, O or the gamepad's right shoulder button (`flight.hail`), is by radio and costs nothing: the hail buoys
are for probing, on P. A fleet that did not decide to attack and has a conversation answers it
(`travel.answers_hail`) and then the talk decides, with the drive view back for the rest of the
journey if it ends in peace; any other fleet ignores it ("No reply to the hail.": the
`hail_no_reply` line; the probe's own is `probe_no_reply`) and the ship stays in the drive.
After `meeting_seconds` a fleet lets the
ship go or ambushes it, and a ship let go (or let go by a talk) plays the rest of the journey in
the drive, to the next meeting or the arrival. In the drive the target's display shows one of the fleet's ships turning
(`meeting_scanner_off`, off unless a game turns it on, shows none), and the ambush shows the fleet
from the drop-out as `meetings_show_the_fleet` does. See [Meetings on a
journey](experimental/packs.md#meetings-on-a-journey). `view_label` (off in the original games, on in The Long Ebb; on for a pack
on the common module unless its `game.json` says `false`) has a fight of the wide world name the view at its top left, over the
view: `FORE`, `STARBOARD`, `AFT` or `PORT` for the window the ship looks out of, `TURRET` in the blaster turret and nothing in a
launched craft's view. It takes effect only where the ship has windows (`windows` of `layouts/cockpit.json`) or a turret
(`turret` of `rules/ship.json`), the player has it on (Settings, Display, View label, on by default; `view_label = false`
under `[video]` in the settings file) and the game is not one of the original games. The words are `view_fore`,
`view_starboard`, `view_aft`, `view_port` and `view_turret` of `content/fight_words.json` (the English ones above when it gives none;
an empty one draws nothing for that view); the place, colours and font are the cockpit layout's `view_label`
([the cockpit layout](experimental/layouts-cockpit.md#the-windows-of-the-ship)). What else the file may give is
[experimental](experimental/README.md#game-data).

**`prices.json`**: what a species charges and pays, by its name in `species.json`. In the original games each list has
23 prices from 0 to 127 (0: not traded): 18 components, then fuel, then four resources. A talk may still change a row as the game goes.

    {"species": {"didin": {"sells": [0, ...], "buys": [0, ...]}}}

A game with a [list of items of its own](experimental/items.md) (a pack's `rules/items.json`) has one price for each
of its items instead of 23, as a list of that length or as an object keyed by the items' ids (`"sells": {"hull": 3}`:
an item left out is not traded).

## Example

Each example has a README in its directory that says how to try it. `busy-space` is for Lightspeed and is left out
of a game of Hyperspeed; the others run with either game. From the top of
the source tree, `build/linux-debug/app/starspeed --data /path/to/your/Lightspeed --mods mods/examples` loads all
of them.

`mods/examples/engine-start-sound` changes one effect, for the AdLib sound and the MT-32: the ship's engines start
with the instrument of a flown craft's. `tests/assets/shipped_data_test.cpp` loads it and checks the change.

`mods/examples/busy-space` is a mod of game data for Lightspeed: a leg of a journey meets someone one time in two
instead of one in four, the Fel attack half the time in the first cluster, where they never did, and the Didin have
prices of their own.

The others are [mods written in Lua](#mods-written-in-lua):

| Example | What it does | What it shows |
|---|---|---|
| `play-stats` | keeps statistics of a game and shows them from the Pause menu | events, the saved store, a page |
| `encounter-journal` | keeps what each species said and what was answered | the conversation events, pages, a key |
| `quiet-space` | calls off half of the meetings in deep space | a rule overridden |
| `second-visit-trade` | a species trades only from the second asking | a conversation's action changed |
| `wary-fel` | the Fel's ships turn away from a near ship | a species' ships flown |
| `pass-through` | nothing | the shape of every override and handler |

The launcher prints `mod: <id>` for each mod it layers. Every mod found in the directory is loaded unless the
settings' `[mods] enabled` list, when given, picks which (`enabled = []` loads none, and a name with no mod stops the
launcher).

## Mods written in Lua

A mod of the kind `lua` is a directory with a `mod.toml` and a script (`main.lua`, or the manifest's `entry`). The
script runs once, as the mod loads; there it says what it wants to hear of. Its files are layered over the game's as a
data mod's are.

    id = "my-mod"
    name = "My mod"
    version = "1.0.0"
    kind = "lua"
    api = 1

    -- main.lua
    local ss = starspeed
    ss.on("fight_ended", function(e)
        if e.won then print("won against species " .. e.species) end
    end)

### The sandbox

A mod has Lua 5.4's base functions, `table`, `string`, `math` and `utf8`. It has no files, programs, clock or network:
there is no `io`, `os`, `debug` or `coroutine`, no `dofile`, `loadfile`, `string.dump` or finalizers, `load` takes
text only, and `collectgarbage` only counts. `require` reads the Lua files of the mod's own directory (a link there
may not lead out of it), and the scripts the program carries, named `starspeed.<name>` (a file of the mod's own under
`starspeed/` is not read in their place: [the arrival at home](experimental/scenes-3d.md#the-programs-arrival-at-home)
is one); `print` writes to the log. `table.insert`, `remove`, `concat`, `sort` and `move` take
no table with `__len`.

What a mod sees is the same from run to run: `tostring` of a table or a function numbers it, `%p` is refused, and
random numbers come from the game's one stream. Two things are not: the order in which `pairs` visits keys that are
tables or functions (use `ss.sorted_pairs`, or number them yourself, where order matters), and when a table with weak
keys or values loses entries.

Each mod has 64 MiB of memory. A mod that goes over it, or raises an error nothing catches, is switched off and the log
says why; the game goes on. (An error while it loads stops the launcher.)

A call into a mod runs as long as it runs: the engine sets no limit. The game stands still while it does, and a tick is
a seventieth of a second, so work that is too long for one call is better split over many: do a share of it in each
[`flight_frame`](experimental/README.md#after-a-time-and-as-the-ship-flies) or `timer_ended`, or between two waits of a
room or a 3D scene, and keep how far it has come in `ss.store`. A table worked out before the game (a map, a list of
prices) is better shipped as data and read with `require`. A player whose game is held up by a script that never ends
closes the window, or presses Alt-Q once it has stood still for two seconds: the script is stopped, nothing is saved,
and the program ends.

A pack may set a limit of its own, `script_instructions` in its
[`game.toml`](experimental/packs.md#a-limit-on-the-scripts-script_instructions), for its script and every mod over it: a
call that runs past it is an error the mod cannot catch, and the mod is switched off as above. The limit counts Lua's
instructions, not time. The loops of the `table` functions above, what `string.rep` builds, what is logged and each file required
count as instructions. Other time spent inside Lua's own functions, such as matching a pattern or joining long
strings, is not counted, so a mod that does enough of it can hold up the game whatever the limit, and closing the
window stops it only once that function is done.

The tools and the runs with no window (`starspeed-pack check`, the studio, `--walk`, `--script`, `--replay`, `--shot`) have no one to
close a window, so they have [a limit of their own](experimental/testing.md#a-script-that-never-ends), which you can
change.

### What `starspeed` holds

| Name | What it does |
|---|---|
| `log(text)` | writes a line to the log |
| `random(n)` | a number from 0 to `n` - 1 (`n` from 1 to 32767) from the game's stream; not while loading |
| `random15()` | the stream's next number, 0 to 32767; not while loading |
| `sorted_pairs(t)` | as `pairs`: numbers in ascending order, then strings |
| `game` | `module` (the game's built-in module), `api`, `clusters`, `species_list` (each with `number` and `name`), `items` (each with `number`, `id` and `name`; the number is the one that events such as `trade_completed` give, from 0) |
| `vars.get(name)` | a variable of the game being played (0 if it has none); any may be read (an earlier name is refused with the present one). A variable the game's own script set to a text ([experimental](experimental/README.md#variables-that-hold-text)) is read as a string |
| `vars.set(name, n)` | sets one of the mod's own: `name` is put under `mod.<id>.` |
| `vars.add(name, n)` | adds to one of the mod's own, and returns it |
| `store` | a table kept with the saved game |
| `species(number, functions)`, `species_maker(name, functions)` | how a species' ships think and set up a fight; in the main script only |
| `action(name, function)` | handles a conversation's action of the mod's own; in the main script only |
| `override(rule, function)` | lays the function over one of the game's rules; in the main script only |
| `on(event, function)` | calls the function when the event happens; in the main script only, at most 16 to an event |
| `ship.socket(bay, n)` | what the declared ship holds in socket `n` (from 1) of the bay of that name: a table of `part` (an item's id; missing if empty), `working` and `hit`; nil if there is no such socket, or the game's ship is not a declared one. Read only |
| `hold.count(item)` | how many of the item (by its id) the hold carries, a part's loose spares among them. A game without [`trade`](experimental/subsystems.md) has no hold: there the spare parts of a ship of the game's own shape are counted (the items of kind `fitted`, but for the money), and no other item can be. It raises an error, which says why and switches the mod off if it is not caught, for an item that cannot be counted, for an id the game has no item of, and when no game is being played. Read only |
| `register_action(name, codes, where)` | adds an action to the player's keys; in the main script only, at most 32 |

The game's variables are there once a game is being played, so a mod reads them in its handlers, not as it loads.

`store` holds booleans, integers, finite numbers, UTF-8 text, and tables of those keyed by strings and integers, with
no cycles, nested at most 64 deep, with at most 200,000 values and 8 MiB of text. A table held in two places comes
back as two. A new game starts the store as the main script left it; loading a saved game puts that game's back. A
mod whose store cannot be saved is switched off. Original saved games (`.SAV`) cannot hold it. Keep what must last in
`store` or in variables, not in locals: those are not saved.

`register_action("mod.<id>.<action>", {"key:j", "pad:north"}, where)` lists the action on a "Mods" page of the key
settings, where the player may change its keys; `where` is `"fight"`, `"menus"`, `"both"`, `"chart"` or `"room"`, and
says which other actions its keys may clash with. A key can open a [page](experimental/README.md#pages) over the star
chart or a cockpit, and one for `"room"` can [run a function of a room](experimental/rooms.md#keys-of-the-scripts-own).
Elsewhere a mod cannot yet read whether it is pressed.

### Overriding rules

`override(rule, fn)` puts `fn(base, args)` over a rule of the game. `args` is a table of what the rule is given, and
`fn` answers with a table of what the rule answers. `base(args)` asks the rule underneath, the game's own or an earlier
override, with the same tables.

    ss.override("travel.fuel_for", function(base, a)
        return {fuel = base(a).fuel // 2}   -- the spindrive burns half
    end)

| Rule | `args` | The answer |
|---|---|---|
| `travel.fuel_for` | `length`, `working_pairs` | `fuel`, 0 to 65535 |
| `travel.legs` | `distance` | `legs`: the stretches' lengths, at least one, each 0 to 32767 |
| `travel.roll_encounter` | `cluster`, `position` (three numbers), `systems` (each `x`, `y`, `z`, `species`, `lives`, and `number`, its place in the cluster's file from 0, as `starspeed.system` gives it), `treaties` (species), `forced`, `met` (in a game with `journey_meetings`: whether the leg's chance passed, rolled by the program first; else true) | `species` (-1 for no one), `level` (0 to 3; 2 near a base), `forced` |
| `travel.attacks` | `cluster`, `species` | `attacks`: true or false |
| `travel.answers_hail` | `cluster`, `species`, `attacks` (what the fleet decided) | `answers`: whether the fleet answers a hail (a game with `journey_meetings`) |
| `travel.meeting_seconds` | `cluster`, `species`, `seconds` (the cluster's) | `seconds`, 1 to 600: how long a meeting lasts unhailed (a game with `journey_meetings`) |
| `trade.prices` | `species`, `sells`, `buys` (one price for each item: 23 in the original games, 0: not traded) | `sells`, `buys`, 0 to 255 |
| `trade.acceptable` | `offered`, `requested` (what each is worth) | `acceptable` |
| `trade.refuse` | `species`, `offered`, `requested` (the id of every unit on each side of the table), `refused` (each `item`, an id, and `message`: what the game's own rows refuse) | `refused`: what the species will not give; asked after every change of a table of one page ([refusing to trade](experimental/game-flow.md#refusing-to-trade)) |
| `combat.damage_unit` | `cluster`, `score` (the expedition's time) | `unit`: the damage that breaks one point of the ship, 1 to 32767 |
| `combat.hit_amount` | `species` (0: no enemy), `amount` | `amount`: what reaches the ship's systems |
| `mining.mine` | `deposit` (the chosen deposit's byte, 255 none), `pods`, `stock` (5, by kind), `cargo` (the carried goods in the hold: 4 in the original games), `in_view`, `is_current`, `minable` | `result` (`"mined"`, `"not_in_view"`, `"not_here"`, `"no_pods"`, `"not_minable"`, `"no_deposit"`, `"already_mined"`), `deposit`, `pods`, `stock`, `cargo` |
| `ending.ends_at` | `system` (its place in the cluster's file) | `ends` |
| `talk.action` | `species`, `name`, `arg` | `handled`, `follow_up` (`""`, `"trade"`, `"trade_special:<table>"` or `"ending"`) |
| `talk.insert` | `species`, `node` | `text`: what stands for `%s` in the node's words; asked only where the game has a word to put there |
| `world.leg_flown` | `time`: what the leg added | nothing |
| `world.arrived` | `system` | nothing |
| `world.fight_won` | `species`, `level` | `mend`: whether broken panels are mended |
| `species.take_stock` | nothing | nothing |
| `species.settle_tally` | `species` | nothing |

`forced` is the species that has set out to find the ship, or 0.

- `base` may be called once in a call, and only in the call it was given to. What it does is done: numbers drawn stay
  drawn, a species that was looking for the ship has found it, and a pod is used. Answering with another `species`
  changes only whom the ship meets now; answer with `forced` set to send a species after it again. What a mining rule
  answers for `deposit`, `pods`, `stock` and `cargo` is what the game then holds.
- For a rule that answers nothing, not calling `base` means that what it would have done does not happen.
- The `species` given to `base` of `talk.action` and `talk.insert` is the one spoken to.
- An answer needs every field. If `fn` raises an error, goes over a limit or answers wrongly, the game uses what
  `base` answered, or asks the rule underneath if `base` was not called, and the mod is switched off.

`action(name, fn)` handles an action of the mod's own, named `mod.<id>.<action>`, that a conversation asks for. `fn(call)` is
given `species`, `name` and `arg`, and answers `handled` and `follow_up` as above; with `handled = false` the action
passes on to the rules underneath.

An action may also answer `{open = "<screen>"}`, a request to the game's flow to open that screen of its catalogue
(one of `trade`, `engine_room`, `system_page`, `status_page`, `ship_view` and `ending`). It is the same as answering
`handled = true` with that name as `follow_up`: the game says on the error stream if the screen cannot be made or
the game has left out the part it belongs to, and carries on without it. An answer that gives `open` with `handled`
or `follow_up` is refused and the mod is switched off. A conversation graph's list line is taken only if its conditions still hold when it is chosen: a
mod that changed what they read after the line was shown has the choice refused, with none of its effects applied,
and the lines shown made again. These are additions to `api = 1`.

### How ships fight

`species(number, {think = fn, spawn = fn})` flies the ships of the species of that number, and
`species_maker(name, {think = fn, spawn = fn})` those of every species whose data gives `name` as its `fight`, so a
mod's own species can be given ships. Either function may be left out.

- `spawn(base, level, stage, species)` sets a fight up. `level` is 0 to 3; `stage` is a number some set-ups read;
  `species` is the number of the species fought (2 to 255).
- `think(base, i, senses, species)` decides, once a frame, for the ship or part at index `i`. `senses.player_firing`
  is true while the main gun alarms the ships, `senses.may_dodge` in the frame it is fired; `species` is as `spawn`'s.

`species` is what lets one `species_maker` serve several species that name it as their `fight`, each in its own
way (`if species == 7 then ... end`), where otherwise each would need a maker of its own. A function that takes
fewer arguments is called as before.

In a pack's wide fights the table may also give `kinds` and `placed(ships, species)`, so that an
[encounter](experimental/encounters.md) can place the species' ships one by one. Experimental.
- `base()` does what the species underneath does, once in a call; `base(level, stage)` and `base(i, senses)` give it
  others. A name that no species had does nothing.

Both run with `fight`, which stands for the fight and only for the call it is given to.

| Name | What it is |
|---|---|
| `fight.object(i)` | object `i`, 0 to `fight.size` - 1 (29 in the original games); 0 and 1 are the player's |
| `fight.size`, `fight.count`, `fight.phase`, `fight.level` | the places the table has, the places in use, how far the approach has come (2: fighting, 3: the enemy runs), the fight's level |
| `fight.aim_at(i, j)` | how `i` sees `j`: `dx`, `dy`, `dz`, `yaw_error`, `pitch_error`, and `gap`, the distance between their middles less the two radii (so a ship of radius 160 that holds a `gap` of 250 off a ship of radius 256 is 666 units away) |
| `fight.gap_to_player(i)` | the game's estimate of the room between `i` and the ship |
| `fight.paths_cross(i, j)` | whether their paths in this frame come near each other |
| `fight.flee(i, gap)` | ship `i`, `gap` away, turns tail |
| `fight.retarget_nearest(i, gap)` | `i` goes after the nearest of the player's craft closer than `gap` |
| `fight.bumped(i)` | whether ship `i` ran into the player's ship in the last frame or the one before (needs `bump_full_speed` in the fight numbers; false otherwise) |
| `fight.fire_bolt(i, side, range, damage, life)` | one bolt from `i` (`side` 0 to 3 picks the barrel); its index, or -1 |
| `fight.allocate()` | a free place (the last one, as it is, when all are taken) |
| `fight.remove(i)` | takes an object away, with the parts riding on it |
| `fight.sound(n)` | plays sound effect `n`; or give a name from the game's `cues.json` (`"effect.cockpit.hit"`), which may change from release to release |

An object has the fields `model`, `x`, `y`, `z`, `previous_x`, `previous_y`, `previous_z`, `step`, `heading`,
`pitch`, `roll`, `speed`, `want_yaw`, `want_pitch`, `turn_rate`, `top_speed`, `timer`, `cooldown`, `radius`,
`damage_taken`, `damage_dealt`, `hull`, `target`, `category`, `owner`, `flag_36`, `mode`, `light`, `flash`,
`weapons`, `kind` and `part_offset` (three numbers, set as a whole). A ship turns by what is set in `want_yaw` and
`want_pitch`. Numbers are the game's: positions and speeds are 16 bits, and angles are 65536 to a turn and wrap
round. `target` is an object's index or -1; `fight.remove` and `fight.flee` take indices from 2.

A species' functions that raise an error, go over a limit or give a value out of range switch the mod off, and the
species underneath flies on.

#### Experimental: ships in a wide fight

**Experimental: this may change from release to release.** A pack flies its fights in the wide world (places
that cannot wrap, an attitude that can point anywhere, ships that keep drifting after a bump, solid hulls); the
original games fly theirs in their own world. The same `think` and `spawn` fly a species there, with `fight` and its objects as above:
every name above is there, with the same meaning, and positions in the same whole units. A species flies a wide
fight only if there is no species underneath it or that one flies wide as well. In a wide fight:

- Numbers are 32 bits and nothing wraps: `x`, `y`, `z`, `previous_*` and `part_offset` are -4194304 to 4194303 (the
  world's edge), `speed`, `top_speed` -1048576 to 1048576, `hull`, `damage_taken`, `damage_dealt` -16777216 to
  16777216, `radius` -262144 to 262144, `want_yaw`, `want_pitch`, `turn_rate` -32768 to 32767, `timer`, `cooldown`
  and `step` any 32-bit number. A write out of range raises an error that names the field.
- `heading`, `pitch` and `roll` are read from the attitude as 65536 to a turn; writing one sets the attitude from the
  three angles and stops any spin a bump gave the ship. Writing back an angle that was read snaps the attitude to 16
  bits and stops that spin too. Writing `x`, `y` or `z` in whole units drops the fine fraction of the place (`x_fine`
  keeps it).
- The attitude can point anywhere, so a body that turns is given its three angles again after every frame in which it
  turns: `pitch` is read from -16384 to 16384 (49152 to 65535 and 0 to 16384), and a body that has gone past the
  vertical reads its `heading` and `roll` half a turn (32768) on. A script that writes `s.pitch = s.pitch + 4096` to
  a ship that turns will not go over the top; turn such ships with `want_yaw`, `want_pitch` and `turn_rate`. A body
  that does not turn in a frame reads back the three angles that were written.
- `fight.wide` is true. The flat world's `fight` has no such name and raises an error, so a script that serves both
  worlds asks with `pcall`: `local ok, wide = pcall(function() return fight.wide end)` is `true, true` in a wide
  fight and `false, <error>` in a flat one.
- `fight.allocate()` gives -1 when the table is full; `fight.flee` and `fight.retarget_nearest` take 32-bit gaps;
  `fight.paths_cross(i, j)` says whether the boxes around their paths of the frame (each widened by the sphere
  around the ship's hull) overlap; `fight.gap_to_player(i)` is exact.

An object also has:

| Name | What it is |
|---|---|
| `x_fine`, `y_fine`, `z_fine` | the place in fine units, 256 to a whole unit (-1073741824 to 1073741823) |
| `vx`, `vy`, `vz` | the drift: velocity apart from the nose's, fine units a frame (-16777216 to 16777216); a bump changes it, thrust cancels it |
| `want_speed`, `accel` | the speed the ship chases (-1048576 to 1048576), by `accel` a frame (0 to 1048576); an `accel` of 0 leaves `speed` as set |
| `thrust_flight` | 0 or 1 (0 unless set): 1 gives a ship (category 5) with `accel` and `top_speed` above 0 a velocity of its own, which its engines move by at most `accel` a frame toward its nose times `want_speed`; turning does not turn it ([more](experimental/fight-world.md#ships-that-fly-by-thrust)) |
| `mass` | 0 to 65535; 0 takes the hull's |
| `hold_mass` | 0 to 65535; the mass the attitude hold's torque is worked out against, 0 the ship's own |
| `bank_gain`, `bank_limit`, `bank` | the ship rolls into its turns: toward `bank_gain` times the yaw turned in a frame, held to `bank_limit`; `bank` is the roll it has banked now (each -32768 to 32767) |

and `fight` also has:

| Name | What it is |
|---|---|
| `fight.impact(i)` | nil, or what the last bump did to `i`: `strength` (0 to 255), `frames` since, `scrape`, `damaging`, `other` (what struck it, -1: nothing), `nx`, `ny`, `nz` (the way it was pushed, 65536 to a whole length) |
| `fight.wide` | true (the flat world's `fight` has no such name) |
| `fight.pace` | the fight's pace in percent (`pace_percent` of `rules/fight_world.json`, 100 unless the game says): the numbers of the game's files are taken at it already, and a script takes its own speeds, accelerations and distances at it (the flat world's `fight` has no such name) |
| `fight.ship_speed` | the percent the game's ships fly faster at (`ship_speed_percent` of `rules/fight_world.json`, 100 unless the game says): a script takes the top speed and the acceleration of each ship it makes at it, after the pace, so that a ship takes the time it took to reach its top speed and to stop, over that many times the distance (not its shots, turns or distances; the flat world's `fight` has no such name) |
| `fight.distance(i, j)` | the distance between their centres in whole units, exact |
| `fight.turret(i)` | one frame of the turret at `i`: a part that wears down the player's missiles and craft in its reach (its `top_speed` times 16 units) and cone (its `turn_rate`, a cosine in Q15); true if it worked on a target. An error unless the pack gives `turret_damage` (see "Turrets" in the fight-world page) |
| `fight.closing(i, j)` | how fast they are coming together, in speed units; negative while they draw apart |
| `fight.velocity(i)` | the velocity of `i` (its nose times its speed, plus its drift): `x`, `y`, `z` in speed units, along the world's axes |
| `fight.aim_point(i, x, y, z)` | how `i` sees a place (whole units, within the world): `yaw_error`, `pitch_error` and `distance` from its middle |

### Events

A handler is given a table of what happened. Species are numbers, as in `species.json`.

| Event | Its fields |
|---|---|
| `game_started` | `cluster` |
| `game_loaded`, `before_save` | |
| `leg_flown` | `time`: what the leg added to the expedition's time |
| `system_reached` | `system` |
| `before_encounter` | `species`, `level`, `cancelled`: set it to make the leg quiet |
| `talk_opened` | `species`, `cluster` ([more](experimental/README.md#conversations)) |
| `talk_action` | `name`, `arg` |
| `talk_closed` | `species`, `graph`: the conversation's name |
| `fight_started` | `species`, `level` |
| `fight_ended` | `species`, `level`, `won` |
| `trade_completed` | `species`, `given`, `received`: items, one entry a unit |
| `trade_button` | `species`, `action`: a button of the trading page that a pack added with an `action` target was pressed ([the trading page's layout](experimental/layouts-trade.md#extra-buttons-a-page-or-an-action-for-the-pack)) |
| `deposit_mined` | `system`, `type` (0 to 4) |

`fight_started` comes with the first shooting, theirs or yours, and `fight_ended` follows only a fight that
started: a cockpit whose ships stay at peace, as when a probe talks to them, tells of neither.

A conversation tells of `talk_opened`, then its `talk_action`s as they come, and `talk_closed` if it is talked to its
end. Events of what is said and chosen are [experimental](experimental/README.md#conversations). So are the events of the screens, a script's own
events, the `outcome` of `fight_ended`, and what a handler may ask the game for (a screen, a talk, a sound):
[experimental](experimental/README.md#events-of-the-screens-and-of-the-scripts-own).

`mods/examples/play-stats` uses several of these to keep statistics of a game, and `mods/examples/encounter-journal`
keeps the conversations of a game to be read back on pages of its own, each for either game.

## What stays the same

This is version 1 of the mod interface, the one a manifest's `api = 1` names. Through version 1, what follows only gains
additions; a mod written to it goes on working:

- the rules a mod can [override](#overriding-rules), with what they are given and answer;
- the functions of `starspeed` in the [table above](#what-starspeed-holds), `fight` and its objects, and the
  [events](#events) with the fields listed;
- the sandbox's memory, which may only grow, and that the engine sets no limit on how long a call runs;
- `encounters.json`, `prices.json`, `ship_stats.json`, the `rules` of `game.json`, and the form of a conversation's
  graph;
- the names of the game's variables, as they are now: one renamed in a later release will still answer to the name it
  has today. (This does not cover the [old names](#old-names) from before version 1.)

Modules in C++, which are built into the program, have the same promise for the rules they implement through the
`*_forward` helpers, for what the rules see of the campaign (`campaign_view`, and the components of the world) and for
the options of `game_data::rules`. A mod directory cannot carry C++ yet.

Everything else may change: all that is [experimental](experimental/README.md), how the sounds are described, which
files of the game a mod can replace, and the rest of the C++.

## Saved games

A saved game lists the mods that were loaded when it was made. Loading it without one of them gives a warning and
goes on. It also keeps what each mod written in Lua has in its `store`; what a mod that is not loaded had there is
carried on to the next save.

A saved game keeps only the price rows that have changed since it was begun. The other rows are those of the mods
loaded now, so taking a price mod away, or adding one, changes them. An imported original save (`.SAV`) holds every
row, and its rows take the place of a mod's.

## Flight control layers

How the fights read the keys, mouse and gamepad is a replaceable layer, chosen by name with `[controls] flight` or
`--flight-controls`. A new layer is code: see [flight](../subsystems/flight.md#control-layers).

## Old names

The word for the games' peoples is "species". A mod written with the earlier names is not loaded: the program names
the mod's file or graph, the old name and the new one. Rename `dialog/races.json` and `dialog/hs_races.json` to
`species.json` and `hs_species.json`, the world variables `race.<n>.<field>` to `species.<n>.<field>` (and the other
names holding the word, such as `insert_race`), and `second_race` in `ship_stats.json` to `second_species`.

## What a mod cannot change

A mod changes the rules only where there is an [override](#overriding-rules), an action or a species' function for it.
What these do not reach is code. A mod cannot add a species or a cluster yet (a pack's own `species.json` and `clusters/` can: see
[the game's own data files](experimental/packs.md#the-games-own-data-files)). The import manifests and the names of the
world's variables are compiled into the program and are not read from a mod.
