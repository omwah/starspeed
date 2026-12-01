# Modding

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
    api = 1                         # will be required: without it the mod loads with a warning
    depends = ["other-mod >= 1.0"]  # optional: must be present and loads first
    load_after = ["other-mod"]      # optional: loads after it if it is present
    conflicts = ["old-mod"]         # optional: must not be present together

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
| `sound.json` | effects and beat callbacks of the AdLib sound: see [Sounds](#sounds). These are added to the game's rather than replacing it |
| `mt32.json` | the same for the MT-32 |
| `ship_stats.json` | the species' ships: for each species and role, the fields to change (`model`, `state`, `hull`, `top_speed`, `starts_at_top_speed`, `turn_rate`, `radius`, `light`), e.g. `{"didin": {"ship": {"hull": 500}}}`. The names are those of `games/common/combat/ship_stats.json`. Three species (the first, the drones and the Trajan) take theirs from the player's data files |
| `dialog/<name>.json` | a species' conversation graph (`dialog/species.json` lists Lightspeed's, `dialog/hs_species.json` Hyperspeed's; start from that game's `games/<game>/dialog/`) |
| any file the game reads by name (pictures, text, models) | the player's own copy of it |
| `species.json`, `clusters.json`, `encounters.json`, `prices.json`, `game.json` | parts of the game's data: see [Game data](#game-data). These are added to the game's rather than replacing it |

## Sounds

A mod's `sound.json` gives only the effects and beat callbacks it changes, each by its number:

    {"effects": {"7": [{"op": "laser", "a": 47}]}, "callbacks": {}}

Each is a list of ops, `{"op": "...", ...}` with the fields of `audio::script_op` (`voice`, `seq`, `loop`, `a`,
`value`, ...), and takes the place of the game's effect of that number. `games/<game>/sound.json` shows the game's
numbers and ops. The mods' files are read over one another in the order the mods load. `mt32.json` does the same for
the MT-32; a mod that is to be heard with either gives both files.

A file with a `"layout"` is a whole description, with every effect and callback in a list and the places of the
driver's tables, which must match the player's `ASOUND.LT` (`RSOUND.LT` for the MT-32). It takes the place of all
that is beneath it, so it suits only the game it was made for.

## Game data

A mod (of any kind) may give these files at its top level. Each is read over the program's, and over the mods loaded before.
A file that cannot be read, or that names something the game does not have, stops the launcher with the mod and the
file named. Species and clusters are numbered as in `games/<game>/species.json` and `clusters.json`; mods cannot add
one yet. Most mods of this kind are for one game (see [A mod for one game](#a-mod-for-one-game)).

**`encounters.json`**: who is met on a journey, by cluster. For a cluster the game has a table for, it gives the
fields it changes; a list it gives (`ranges`) replaces the game's. `games/<game>/encounters.json` shows them all.

    {"clusters": {"1": {"meet_one_in": 4, "pick_modulus": 63, "near_from": 32, "near_radius": 60,
                        "ranges": [{"low": 0, "high": 5, "species": 2}]}}}

At the end of each leg of a journey a random number is drawn, and someone is met when it divides by `meet_one_in`.
Another number from 0 to `pick_modulus` less 1 is the pick. The species is that of the last range holding the pick
(`low` included, `high` not), or of `default_species` (`{"from": 12, "species": 27}`: picks of 12 or more) where no
range holds it. A pick of `near_from` or more instead meets the species of the nearest system, if it is within
`near_radius`. A species with no system left, or with a treaty with the player, is not met.

**`species.json`**: of each species it names, the fields it gives.

    {"species": [{"number": 5, "never_met_on_journeys": false,
                  "attacks": {"1": {"what": "chance", "chance": {"mask": 1, "accept": [1]}}}}]}

The game's own file also has `fight`, which names the maker of a species' fight rules, and `stats`, which names the
entry of `ship_stats.json` its ships take their numbers from (it must have every role the maker's own entry has). A
mod cannot change these two yet.

A fight asks these of a species:

| Field | Value | Meaning |
|---|---|---|
| `refuses_combat` | `no`, `forbids`, `forbids_second` | it forbids opening fire, with the first or the second message |
| `holds_target` | true or false | the player's choice of target stays where it is |
| `fought_unseen` | true or false | choosing a weapon starts the fight with no ship picked out, and the sight shows no box |
| `fading_ships_hold_target` | true or false | the choice of target stays while the third object is one of its fading ships |
| `hits` | `breaks`, `upsets` | its hits knock things out, or turn controls over |

`starting_record` gives the bytes of a species' record that a new game sets, by their offset from 0 to 28 (offset 1 is
the standing): `{"starting_record": {"1": 12}}`. It is replaced as a whole.

`stock` names a rule the species take stock by, run in the order of their numbers: `brood`, `cicisbeo` and `fel` in
Lightspeed, `event_brood`, `event_cicisbeo` and `event_fel` in Hyperspeed. A rule works on the species it is named
for, whichever entry names it, and only one entry may name it. An empty string in `stock`, `aftermath` or
`spared_base` removes it.

`aftermath` names what a fight won against the species does to the species' records (Hyperspeed's sheets go by the
species' short names; `aftermath` of another species' entry gives it that species' sheet), and `spared_base` names when
its beaten base keeps its system (`while_the_tenth_may_choose`, `unmarked_outside_the_fourth`). Only Hyperspeed has
either.

`rating` gives what a species is worth in the performance rating, by cluster: `{"1": {"destroyed": 20, "treaty": 25}}`
adds the first once none of its systems stands and the second for a treaty with it. It replaces the species' whole
list, and each weight is from -200 to 200.

A conversation asks these of a species:

| Field | Value | Meaning |
|---|---|---|
| `flagless_in_clusters` | a list of clusters | where its conversation always offers a fight |
| `contact_count` | `by_score` | a contact is counted when the score has moved on by more than 50 since the last talk (the first talk counts if the species had this as the game was started; in a game already under way, once the score is past 50) |
| `talk_insert` | `named_species`, `alliance_end`, `touched_species`, `worlds_ahead`, `title_and_world`, `sought` | which of the originals' words are set into its conversation's text |

`revised_ai` has a species' ships fly and fire by the revised form of their rules, where the species has two (brood,
fel, athdal, automata, dacian and dignee).

`presentation` says how a species' fleet is shown: `fleet_files`, the names of its fleet's files by level (the last
serves the levels past it; without them one file named for the species' short name serves them all); `models_file`,
another file its ships' models come from; `cloak_palette`, the colours of its fading ships; `centred_translator`, true
for a translator placed in the middle; `translator_shows_standing`, true for one coloured by the standing (the first two
clusters); and `talk_tune`, the number of its conversation's tune. Each field given replaces what was there.

`attacks` says, by cluster, whether the species attacks when met (otherwise it passes by, and may be attacked). It is
replaced as a whole. `what` is one of:

| `what` | Attacks | Other fields |
|---|---|---|
| `always` | always | none |
| `never` | never | none |
| `chance` | when `chance` passes | `chance` |
| `standing` | when a byte of the species' record, read from -128 to 127, passes the test, and then `chance` passes | `value`; `test` (`at_least`, the default, `above`, `equals`, `not_equals`); `offset` (the byte, 1 by default: the standing); `chance` |

`chance` is `{"mask": 3, "accept": [0]}`: a random number is drawn, and passes when its bits under `mask` make one of
the numbers in `accept` (here, one time in four). A mask of 0 draws nothing and passes.

**`clusters.json`**: `unlisted_attacks`, the rule for species with none of their own in the cluster; and `events`,
the story events the cluster runs on each leg of a journey, by name, replacing the list: `first_cluster`,
`second_cluster` and, in Hyperspeed, `third_cluster` and `fourth_cluster`.

    {"clusters": [{"number": 2, "unlisted_attacks": {"what": "always"}}]}

**`game.json`**: rules turned on or off, each `true` or `false`; the ones it names change. `parts_score_nothing`,
`one_probe_at_a_time`, `turned_cannon_bolts`, `heavy_cannon_from_fitting`, `later_rounding` and
`warning_first_refusals` (where the approach's lines are in the program's text) are on in Hyperspeed and off in
Lightspeed; `contact_makes_colony` and `refusal_halts_throttle` (a refused shot also brings the throttle to nothing) are on in
Lightspeed alone; `taken_worlds_keep_their_mark` (a world that was taken is shown as no species', visited or not) is
on in Hyperspeed alone. `new_name_for_taken_worlds` is on in Lightspeed alone; `status_words_rotated`,
`resource_goals_by_cluster` and `signed_ending_colours` are on in Hyperspeed alone (these four say how a game's own
files are read and shown, and changing them is rarely of use). `talk` may give `panels_mended_var`, the variable a conversation reads once the panels have been
mended.

`cues` (the sounds some screens ask for, by number from 0 to 255:
`ending`, `opening_next`, `menu_departure`, `ship_hum`, `craft_hum`, `bay`, `bay_turn`, `doors`, `doors_open`) and
`front` (`own_door_colours`, `silent_viewer_end`, `menu_star_rush`) are read too; neither is settled. A game's
own `game.json` also has `program`, which says what is read from its files and how its conversations and saved games
keep the world; a mod cannot change that.

`fights` names the species of the fights a game sets up itself: `cockpit` (whose ships the empty cockpit is made
with), `opening` (`{"species": "monad", "level": 3}`, the fight a new game begins in, which needs both; levels 0 to 3) and `development`
(the species of the development title's fights). In `species.json`, a species' `presentation.viewer_models` lists its
ships' models for the ship viewer where the game's data has none.

`takes_no_system` (in `species.json`) marks a species whose beaten base takes no system. In `presentation`,
`viewer_pitch`, `viewer_lights` and `viewer_model_lights` (by model number) say how the ship viewer shows its ships.

**`prices.json`**: what a species charges and pays, by its name in `species.json`. Each list has 23 prices from 0 to
127 (0: not traded): 18 components, then fuel, then four resources. A talk may still change a row as the game goes.

    {"species": {"didin": {"sells": [0, ...], "buys": [0, ...]}}}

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
data mod's are. This interface may still change.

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
may not lead out of it), and `print` writes to the log. `table.insert`, `remove`, `concat`, `sort` and `move` take
no table with `__len`.

What a mod sees is the same from run to run: `tostring` of a table or a function numbers it, `%p` is refused, and
random numbers come from the game's one stream. Two things are not: the order in which `pairs` visits keys that are
tables or functions (use `ss.sorted_pairs`, or number them yourself, where order matters), and when a table with weak
keys or values loses entries.

Each mod has 64 MiB of memory and each call into it ten million instructions. A mod that goes over either, or raises
an error nothing catches, is switched off and the log says why; the game goes on. (An error while it loads stops the
launcher.) The loops of the `table` functions above, what `string.rep` builds, what is logged and each file required
count as instructions. Other time spent inside Lua's own functions, such as matching a pattern or joining long
strings, is not counted, so a mod that does enough of it can still hold up the game.

### What `starspeed` holds

| Name | What it does |
|---|---|
| `log(text)` | writes a line to the log |
| `random(n)` | a number from 0 to `n` - 1 (`n` from 1 to 32767) from the game's stream; not while loading |
| `random15()` | the stream's next number, 0 to 32767; not while loading |
| `sorted_pairs(t)` | as `pairs`: numbers in ascending order, then strings |
| `game` | `module` (the game's built-in module), `api`, `clusters`, `species_list` (each with `number` and `name`) |
| `vars.get(name)` | a variable of the game being played (0 if it has none); any may be read (an earlier name is refused with the present one) |
| `vars.set(name, n)` | sets one of the mod's own: `name` is put under `mod.<id>.` |
| `vars.add(name, n)` | adds to one of the mod's own, and returns it |
| `store` | a table kept with the saved game |
| `species(number, functions)`, `species_maker(name, functions)` | how a species' ships think and set up a fight; in the main script only |
| `species_traits(number)` | what the data files say of a species: a copy of its entry in `species.json`, or nil; experimental |
| `action(name, function)` | handles a conversation's action of the mod's own; in the main script only |
| `override(rule, function)` | lays the function over one of the game's rules; in the main script only |
| `on(event, function)` | calls the function when the event happens; in the main script only, at most 16 to an event |
| `register_action(name, codes, where, page)` | adds an action to the player's keys; in the main script only, at most 32 |
| `page(name, function)` | registers a page of the mod's own (see below); in the main script only, at most 32 |
| `menu_line(menu, {label, opens})` | puts a line that opens a page under a menu; in the main script only, at most 8 |

The game's variables are there once a game is being played, so a mod reads them in its handlers, not as it loads.

`store` holds booleans, integers, finite numbers, UTF-8 text, and tables of those keyed by strings and integers, with
no cycles, nested at most 64 deep, with at most 200,000 values and 8 MiB of text. A table held in two places comes
back as two. A new game starts the store as the main script left it; loading a saved game puts that game's back. A
mod whose store cannot be saved is switched off. Original saved games (`.SAV`) cannot hold it. Keep what must last in
`store` or in variables, not in locals: those are not saved.

`register_action("mod.<id>.<action>", {"key:j", "pad:north"}, where)` lists the action on a "Mods" page of the key
settings, where the player may change its keys; `where` is `"fight"`, `"menus"`, `"both"` or `"chart"`. A fourth
argument names a page the key opens (see below); otherwise a mod cannot yet read whether it is pressed.

### Pages

Pages, and the menu lines and keys that open them, are not settled yet: they may change.

A mod can show pages of its own in the cockpit's dark view. `page(name, fn)` registers one, under the name
`mod.<id>.<name>`. `fn(arg)` runs each time the page is shown (coming back to it from a page it
opened included) and returns a table that says what is on it:

```lua
local ss = starspeed

ss.page("log", function()
  return {
    title = "Log",
    kind = "list",
    lines = {
      { text = "Count one", choose = function() ss.vars.add("counted", 1) end },
      { text = "Details", colour = "yellow", choose = function() return { open = "details", arg = 3 } end },
    },
  }
end)
ss.page("details", function(arg) return { title = "Details", lines = { "You asked for " .. arg } } end)

ss.menu_line("pause_menu", { label = "Log", opens = "log" })
ss.register_action("mod.my-mod.log", { "key:l" }, "fight", "log")
```

| `kind` | The page's fields |
|---|---|
| `"text"` (the default) | `lines`: words, which wrap and scroll |
| `"list"` | `lines`: words the player chooses among; a line's `choose` function runs when it is taken |
| `"table"` | `columns`, each `{title, width}` (at most 8, the width in letter cells), and `rows`, each a list of words; what does not fit its column is cut and marked `..` |
| `"free"` | `cells`: words with a `row` and a `column`, counted from 1; the view holds 40 columns, and 9 rows at a time below the title |

Words are a string, a whole number, or `{text, bold, colour}`; the colours are `"green"`, `"white"`, `"red"`,
`"yellow"`, `"blue"` and `"grey"`. The lettering has plain ASCII only: other characters show as `?`.

A `choose` function returns nothing (the page is made anew), `"close"`, or `{open = <page>, arg = <value>}`, which
puts another of the mod's pages over this one. Up and down (and Page Up and Page Down) move, Return or a click takes a
line, and Escape goes back.

Only the player opens a page: from a line under the `"main_menu"` or the `"pause_menu"`, or with the key of an action,
which works over the cockpit and the chart. The game waits while a page is up, in a battle too. A key that opens a
page does nothing with Alt held, so it may share a key with an action that needs Alt, such as loading a game (Alt-L).
Before a game is being played (a main menu), a page cannot read the game's variables.

A page that fails, or returns something that is not one, switches its mod off like any other error.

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
| `travel.roll_encounter` | `cluster`, `position` (three numbers), `systems` (each `x`, `y`, `z`, `species`, `lives`), `treaties` (species), `forced` | `species` (-1 for no one), `level` (0 to 3; 2 near a base), `forced` |
| `travel.attacks` | `cluster`, `species` | `attacks`: true or false |
| `trade.prices` | `species`, `sells`, `buys` (23 prices each, 0: not traded) | `sells`, `buys`, 0 to 255 |
| `trade.acceptable` | `offered`, `requested` (what each is worth) | `acceptable` |
| `combat.damage_unit` | `cluster`, `score` (the expedition's time) | `unit`: the damage that breaks one point of the ship, 1 to 32767 |
| `combat.hit_amount` | `species` (0: no enemy), `amount` | `amount`: what reaches the ship's systems |
| `mining.mine` | `deposit` (the chosen deposit's byte, 255 none), `pods`, `stock` (5, by kind), `cargo` (the 4 resources in the hold), `in_view`, `is_current`, `minable` | `result` (`"mined"`, `"not_in_view"`, `"not_here"`, `"no_pods"`, `"not_minable"`, `"no_deposit"`, `"already_mined"`), `deposit`, `pods`, `stock`, `cargo` |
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

### How ships fight

`species(number, {think = fn, spawn = fn})` flies the ships of the species of that number, and
`species_maker(name, {think = fn, spawn = fn})` those of every species whose data gives `name` as its `fight`, so a
mod's own species can be given ships. Either function may be left out.

- `spawn(base, level, stage)` sets a fight up. `level` is 0 to 3; `stage` is a number some set-ups read.
- `think(base, i, senses)` decides, once a frame, for the ship or part at index `i`. `senses.player_firing` is true
  while the main gun alarms the ships, `senses.may_dodge` in the frame it is fired.
- `base()` does what the species underneath does, once in a call; `base(level, stage)` and `base(i, senses)` give it
  others. A name that no species had does nothing.

Both run with `fight`, which stands for the fight and only for the call it is given to.

| Name | What it is |
|---|---|
| `fight.object(i)` | object `i`, 0 to 29; 0 and 1 are the player's |
| `fight.count`, `fight.phase`, `fight.level` | the places in use, how far the approach has come (2: fighting, 3: the enemy runs), the fight's level |
| `fight.aim_at(i, j)` | how `i` sees `j`: `dx`, `dy`, `dz`, `yaw_error`, `pitch_error`, `gap` |
| `fight.gap_to_player(i)` | the game's estimate of the room between `i` and the ship |
| `fight.paths_cross(i, j)` | whether their paths in this frame come near each other |
| `fight.flee(i, gap)` | ship `i`, `gap` away, turns tail |
| `fight.retarget_nearest(i, gap)` | `i` goes after the nearest of the player's craft closer than `gap` |
| `fight.fire_bolt(i, side, range, damage, life)` | one bolt from `i` (`side` 0 to 3 picks the barrel); its index, or -1 |
| `fight.allocate()` | a free place (the last one, as it is, when all are taken) |
| `fight.remove(i)` | takes an object away, with the parts riding on it |
| `fight.sound(n)` | plays sound effect `n` |

An object has the fields `model`, `x`, `y`, `z`, `previous_x`, `previous_y`, `previous_z`, `step`, `heading`,
`pitch`, `roll`, `speed`, `want_yaw`, `want_pitch`, `turn_rate`, `top_speed`, `timer`, `cooldown`, `radius`,
`damage_taken`, `damage_dealt`, `hull`, `target`, `category`, `owner`, `flag_36`, `mode`, `light`, `flash`,
`weapons`, `kind` and `part_offset` (three numbers, set as a whole). A ship turns by what is set in `want_yaw` and
`want_pitch`. Numbers are the game's: positions and speeds are 16 bits, and angles are 65536 to a turn and wrap
round. `target` is an object's index or -1; `fight.remove` and `fight.flee` take indices from 2.

A species' functions that raise an error, go over a limit or give a value out of range switch the mod off, and the
species underneath flies on.

### Experimental parts

`species_traits`, `page`, `menu_line` and the events `talk_said` and `talk_chose` are not settled yet: a later version
may change them. A mod that uses one says so with `experimental = true` in its `mod.toml`; one that does not is told in
the terminal.

### Events

A handler is given a table of what happened. Species are numbers, as in `species.json`.

| Event | Its fields |
|---|---|
| `game_started` | `cluster` |
| `game_loaded`, `before_save` | |
| `leg_flown` | `time`: what the leg added to the expedition's time |
| `system_reached` | `system` |
| `before_encounter` | `species`, `level`, `cancelled`: set it to make the leg quiet |
| `talk_opened` | `species`, `cluster`, `system`, `graph`: the conversation's name, `time`: the expedition's time, `species_name`, `system_name` |
| `talk_said` | `species`, `graph`, `state`, `node`, `text`: what is shown, as one line, `words`: the inserted word, if any, then each figure |
| `talk_chose` | `species`, `graph`, `state`, `option`: its place among those shown, from 0, `text_id`, `text`: its label |
| `talk_action` | `name`, `arg` |
| `talk_closed` | `species` |
| `fight_started` | `species`, `level` |
| `fight_ended` | `species`, `level`, `won` |
| `trade_completed` | `species`, `given`, `received`: items, one entry a unit |
| `deposit_mined` | `system`, `type` (0 to 4) |

A conversation tells of `talk_opened`, then `talk_said`; then for each choice `talk_chose`, its `talk_action`s and
the next `talk_said`; and `talk_closed` if it is talked to its end. Actions that run as it opens come before the first
`talk_said`. The new fields of `talk_opened`, and `talk_said` and `talk_chose`, may still change. Their words are the
game's own: keep them in the saved game (`starspeed.store`), not in a mod's files.

`mods/examples/play-stats` uses several of these to keep statistics of a game, and `mods/examples/encounter-journal`
keeps the conversations of a game to be read back on pages of its own, each for either game.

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

The rules themselves (what a species does in a fight, what an event does to the world) are code. The import manifests
and the names of the world's variables are compiled into the program and are not read from a mod.
