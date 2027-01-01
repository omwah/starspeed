# Experimental parts

What is on this page is not settled: a later version may change it, and it is not covered by
[what stays the same](../README.md#what-stays-the-same). A mod that uses a part of it says so with
`experimental = true` in its `mod.toml`: one that gives `species.json`, `clusters.json` or more of `game.json` than its
`rules`, or whose script uses `species_traits`, `data`, `page`, `control_schemes`, `menu_line`, `answers`, `talk_said`, `talk_chose`,
`screen_opened`, `screen_closed`, an event of [the game's moments](#events-of-the-games-moments), `emit`, `named:`
events, a [request](#what-a-handler-may-ask-for), a [3D scene](#3d-scenes), a [room](#rooms) or `vars.set_any`. One that
does not is told in the terminal.

## Functions

| Name | What it does |
|---|---|
| `species_traits(number)` | what the data files say of a species: a copy of its entry in `species.json`, or nil |
| `data(name)` | what a [data file of the pack's own](packs.md#data-files-of-the-packs-own) holds, as new tables: `starspeed.data("prices")` for `data/prices.json` |
| `page(name, function)` | registers a page of the mod's own (see below); in the main script only, at most 32 |
| `menu_line(menu, {label, opens})` | puts a line that opens a page under a menu; in the main script only, at most 8. With `menu` `"system_view"` it is `{label, room, entry, system}`: a line on a system's page, above the one that leaves, that enters the room `room` by `entry` over the page, shown only while the ship is at that page's system (`system`: its number; none: every system) and no journey or fight is on; a game saved in the room resumes on the page, where `rules/saving.json` lets it be saved there |
| `emit(name, table)` | tells every script that hears `named:<name>` (see [events](#events-of-the-screens-and-of-the-scripts-own)); not in the main script |
| `page_open(name, value)` | asks for a page of the mod's own (see [requests](#what-a-handler-may-ask-for)) |
| `main_menu(opts)` | asks to leave the game for its main menu (see [requests](#what-a-handler-may-ask-for)) |
| `ship_move(system)` | asks for the ship to be put at a system (see [requests](#what-a-handler-may-ask-for)) |
| `screen.open(name, with)` | asks for a screen of the game's catalogue (see [requests](#what-a-handler-may-ask-for)) |
| `chart_mark(system, mark)` | [marks a system](#marks-on-the-chart) on the star chart |
| `timer.start(name, ticks)`, `timer.stop(name)`, `timer.left(name)` | [timers](#after-a-time-and-as-the-ship-flies) that count as the ship flies |
| `autosave()` | asks for the game's [automatic save](saves.md#the-automatic-save-a-script-asks-for), made at the next moment the game may be saved; true, or false with no game being played |
| `talk.open(species)`, `talk.open(name)` | asks for a talk with the species at the system the ship is at, or for the [conversation of a name](dialogue-graph.md#a-conversation-of-a-name) |
| `answers(name, fn)` | gives the [answers a script gives](dialogue-graph.md#answers-a-script-gives) in a conversation |
| `offer_call(species, opts)` | a [call](#calls) from the species rings in the cockpit when it can; true, or false and why not |
| `offered_call()` | the number of the species whose call is offered, or nil |
| `cancel_call()` | takes the offered call back |
| `notice(line, opts)` | shows a line (1 to 200 bytes) on the cockpit's message bar: see [lines on the message bar](#lines-on-the-message-bar) |
| `flow.raise(name)` | asks the game's [flow](game-flow.md) for the screen it opens on an event of the game's own |
| `sound(cue)` | plays a sound of the game's `cues.json` at the end of the tick |
| `music(cue)` | plays a tune of the game's `cues.json` at the end of the tick; `"stop"` ends the tune playing |
| `scene3d(name, opts, fn)` | registers a [3D scene](scenes-3d.md) (`opts` may be left out); in the main script only |
| `play_scene3d(name, args, opts)` | asks for a 3D scene to be played (a [request](#what-a-handler-may-ask-for)); answers whether it asked |
| `room(name, opts, fn)` | registers a [room](rooms.md) (`opts` may be left out); in the main script only |
| `room_add(name, fn)` | adds to a [room](rooms.md#registering-a-room) another of the mod's scripts registers; in the main chunk only |
| `room_open(name, args, opts)` | asks for a room to be entered (a [request](#what-a-handler-may-ask-for)), by `opts.entry` where given |
| `control_schemes()` | the ready-made [colour schemes](controls.md#colour-schemes) of a form, in order, each `{name, label}` |
| `system(name)` | the number of the system the pack's files call `name` (its `id`, or its name where it has none; capital letters do not count), as the events give a system (`e.system`): `starspeed.system("harbour")`. In the cluster being played, or with no game begun the first cluster that has it; nil where only another cluster has it, and an error that lists the systems where none has. Better than writing the number: it stays right whatever the file's order |
| `fleet_ships(people)` | the ships the pack's `rules/fleet_ships.json` gives a people, by its name in `species.json`: `local ships, fleets, paced = starspeed.fleet_ships("raiders")`. New tables with every value in them; an error where the file or the people is not there. See [the ships of other peoples](packs.md#the-ships-of-other-peoples), and [how a ship behaves](packs.md#how-a-ship-behaves) for a script that flies them by behaviours |
| `system_name(index)` | the name of the system at `index` (from 0) of the cluster being played, as the events give a system (`e.system`), or nil; with no game begun, of the cluster a game begins in. A number [taken out of new games](packs.md#a-systems-id-and-systems-taken-out) gives nil, though later ones may have a name |
| `system_visited(index)` | whether the ship has been to the system at `index` (as `system_name` numbers them), or nil where there is none or no game is being played |
| `ship_system()` | the place of the system the ship is at, as the events give a system (-1 where it is at none), or nil with no game being played |
| `flight.animate(body, clip, how)`, `flight.turn_part`, `flight.slide_part`, `flight.move(body, id, on)` | have [a model in flight move](ship-content.md#from-a-script); true, or false and why not |
| `dock_ship(port)` | puts the ship in a [docking port](ports.md#docking-by-a-script) that holds it, `"<system>.<port id>"`, at the system it is at; true, or false and why not |
| `docked_port()` | the name of the [docking port](ports.md#docking-by-a-script) that holds the ship now, `"<system>.<port id>"`; `nil` where none does |
| `has_model(name)` | whether the game has the model `name`, `"<set>:<mesh>"` (a mesh by its name, or its number from 0), as a [3D scene](scenes-3d.md)'s bodies find theirs; false where no game is loaded |
| `has_sound(cue)` | whether the game has the sound `cue` of its `cues.json` |
| `vars.set_any(name, value)` | the game's own script only: sets any of the game's variables by its whole name (`story.met`), as a conversation's effects may. `value` is a whole number or a text ([below](#variables-that-hold-text)) |
| `vars.add_any(name, amount)` | the same, adding a whole number to a variable that holds one; answers the new value |

The table `game` has `playing()`, whether a game is in hand, whose variables `vars` reads and writes: false in the
menus before one is begun (a [3D scene](scenes-3d.md#from-menus-sequences-and-talks) a menu line plays has none).

`register_action(name, codes, where, page)` takes the name of a page as a fourth argument: the key then opens it.

## Variables that hold text

A game's variable holds a whole number (64 bits) or a text, one or the other. `vars.set_any` sets either: a Lua number
with no fraction (`2`, `2.0`) sets a number, and a string sets a text, whatever it looks like: `"12"` is the text
`12`, not the number. (Before, a string that Lua reads as a whole number, `"12"`, `" 0x1F "` or `"2.0"`, set that
number, and any other string was refused: a script that set a number from a string now sets text, and passes
`tonumber(s)` for the number.) A number with a fraction (`number has no integer representation`), a boolean, a table
and a nil are refused, and the variable is left as it was. Setting a number takes the name's text away, and setting a
text takes its number away: a name holds one or the other. Where the program's own code puts a number on a name that
held text, the number is what the name holds, and the text is gone for good.

The variables the program keeps as numbers cannot hold text: those whose names begin `species.`, `system.`,
`systems.`, `room.`, `score.`, `chart.`, `status.`, `trade.`, `talk.`, `ship.`, `saved.`, `hs_spare.`, `rand.`,
`species_color.`, `drive.` or `goal.`, and `panels_broken`, `panels_mended`, `named_species`, `carries_item`,
`escape_cost`, `event_counter` and `hostile` (`'species.2.met' is a variable the program keeps as a whole number: it
cannot hold text`). A game's own story keeps its texts under names of its own, such as `story.rival`. The names
`talk.with` and `talk.with.name` are the exception: both hold text.

```lua
local ss = starspeed
ss.vars.set_any("story.rival", "Corvane")   -- a text: the conversations compare it with == and !=
ss.vars.set_any("story.rival_known", 1)     -- a number
print(ss.vars.get("story.rival"))           -- Corvane (a Lua string)
```

What holds for each:

- `vars.get` answers a text as a string, a number as an integer, and 0 for a name that holds neither.
- `vars.add_any` (and `vars.add`) refuses a variable that holds text (`'story.rival' holds text, and text is not
  added to`); `vars.add_any` takes a Lua number alone, as its amount.
- A mod's own `vars.set` and `vars.add` are [settled](../README.md#what-stays-the-same) and stay as they were: they
  take a whole number, or a string Lua reads as one, and set a number (`vars.set` takes away a text the game's own
  script left on the name). A mod keeps words in its [store](../README.md#what-starspeed-holds).
- A conversation compares a text with `==` and `!=`, sets one and copies one: see
  [its conditions and effects](dialogue-graph.md#conditions-and-effects). Where a number is wanted (a condition with a
  number, `add`, `clamp`, `node_var`, `figures`, the program's own reading), a variable that holds text reads 0, as
  one nobody set; `starspeed-pack check` tells of such a use in the conversations.
- A room's variables (`r.var`, `r.set_var`) stay whole numbers.
- The saved game keeps the texts beside the numbers, and a game that holds any is saved in the saved game's version 3
  (see [saves](saves.md#variables-that-hold-text)). A replay sets them as it set them, and the state's hash a mark
  takes holds them.
- An original game's own saved game (`.SAV`) has no place for text: what it is written with leaves the texts out, and
  one read in begins with none.

A text is UTF-8 (a string that is not is refused: `a variable's text must be UTF-8`). Its technical ceilings, kept so
that a damaged saved game or a script cannot run the program out of memory, are the same for a script, a conversation
and a saved game; past one the text is refused, naming it, and the variable is left as it was:

| Technical ceiling | Value |
|---|---|
| the letters of one variable's text (characters of UTF-8, not bytes) | 4000, and 16000 bytes (four a letter) |
| variables that hold text at once | 4096 |
| the bytes of all their names and texts together | 1 MiB |

## Threads

A [3D scene](scenes-3d.md)'s function runs as a thread of its script: a function that waits (`s.wait(ticks)`,
`s.wait_for(body)`) and goes on where it stopped; so do a [room](rooms.md)'s function, its objects' `on_click` and
what it starts with `r.thread`. A script makes no thread itself (there is no `coroutine` library); it waits only by
calling one of the program's functions that waits, which a scene and a room alone are given. What is settled for such
a thread:

- it runs in the script's sandbox, as a handler does: the same functions (`starspeed` included), the mod's 64 MiB,
  shared with its handlers, and no limit on how long it runs from one wait to the next, unless
  [the pack sets one](packs.md#a-limit-on-the-scripts-script_instructions) for each call;
- `pcall` and `xpcall` can be waited inside;
- an error in it, or a limit it reaches, ends that thread alone, and the log says why with the mod's name; the mod is
  not switched off, so a mistake in a scene leaves the script's species, rules and pages working;
- it is never saved: beginning a game or loading one ends every thread of the game left, and so does the mod being
  switched off. A to-be-closed variable (`<close>`) of a thread that is ended so, or by an error, is not closed;
- there is no count of threads a mod may have: only the program makes them (a room runs 4096 at once at the most, a
  technical ceiling, and a limit the pack sets on a call holds for what its threads and handlers run in one tick all
  together, not each).

## 3D scenes

A script registers a scene with `scene3d(name, opts, fn)` and asks for one with `play_scene3d(name, args, opts)`; the
scene plays on a screen of its own (`scene3d.<name>`), at the next safe point and never over a fight. All of it is on
[its own page](scenes-3d.md).

### Events

| Event | Its fields |
|---|---|
| `scene3d_started` | `name`: the scene's; told as its screen first runs, before its function |
| `scene3d_ended` | `name`, `skipped`: true where the player skipped it (false where it ended by itself, by `s.done`, or by an error) |
| `scene3d_choice` | `scene`, `choice` (the name `s.choice` gave it, or its number in the playing from 1, as words), `answer` (the number in the script's list, from 1); told as the answer is taken (by the player, by Escape or by its timeout), before the scene's function goes on with it |

## Rooms

A script registers a room with `room(name, opts, fn)` and asks for one with `room_open(name, args)`; a conversation's
action `room:<name>` (or `room:<name>:<entry>`, by an entry) enters one over the talk, as do a menu line and a
sequence step. The room is a screen of its own (`room.<name>`), a picture the player points into, whose objects say
words (`r.say`), offer choices (`r.choice`), show the game's talks (`r.talk`) and open the trade page over it
(`r.trade`); its exits and `r.go_to` go on to another room, and the game may be saved in it. All of it is on [its own
page](rooms.md); a room's set file may be drawn in the Tiled editor ([rooms drawn in Tiled](tiled-rooms.md)), and its
objects are [sprites](sprites.md). The whole layer, how its files go together, its pack formats, its technical ceilings,
the checker's messages and how to test a room, is told in one read in [sprites and rooms](sprites-and-rooms.md), and
[`packs/examples/small-rooms`](../../../packs/examples/small-rooms/README.md) has every part of it.

### Events

| Event | Its fields |
|---|---|
| `room_entered` | `name`: the room's; told as its screen first runs, before its function |
| `room_clicked` | `room`, `object` (the object's id); told as the player clicks an object (or chooses it with the keys and acts), before its `on_click` runs, whether it has one or not |
| `room_choice` | `room`, `choice` (the name `r.choice` gave it, or its number in the room from 1, as words), `answer` (the number in the script's list, from 1); told as the answer is taken (by the player, by its timeout, or by the leave key of a room it does not leave), before the script goes on with it |
| `room_left` | `name`; told as the room is left: by the player, by its script (`r.leave`, `r.go_to`), by an exit, or by an error |

## Pages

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
| `"form"` | `items`: buttons, switches, sliders, choices, text fields, tabs, lists and tables. See [forms](controls.md) |
| `"free"` | `cells`: words with a `row` and a `column`, counted from 1; the view holds 40 columns, and 9 rows at a time below the title |

Words are a string, a whole number, or `{text, bold, colour}`; the colours are `"green"`, `"white"`, `"red"`,
`"yellow"`, `"blue"` and `"grey"`. The lettering has plain ASCII only: other characters show as `?`.

A `choose` function returns nothing (the page is made anew), `"close"`, or `{open = <page>, arg = <value>}`, which
puts another of the mod's pages over this one. Up and down (and Page Up and Page Down) move, Return or a click takes a
line, and Escape goes back. The mouse's wheel scrolls a page three rows a notch, and a click on the arrow head drawn
above or below the rows (shown when there is more that way) scrolls it a row; on a list, the line chosen stays on the
page.

Only the player opens a page: from a line under the `"main_menu"` or the `"pause_menu"`, or with the key of an action,
which works over the cockpit and the chart. The game waits while a page is up, in a battle too. A key that opens a
page does nothing with Alt held, so it may share a key with an action that needs Alt, such as loading a game (Alt-L). The same key, pressed again with no Alt held, closes the page it opened, as Escape does (but not while a form's text field is typed in).
Before a game is being played (a main menu), a page cannot read the game's variables.

A page's function may also return `"close"`: the page then shows nothing and closes at once. So a key can open a room, a
screen or a 3D scene rather than a page. The function asks for it, and it opens as the page has gone:

```lua
ss.page("bag", function()
  ss.room_open("inventory")
  return "close"
end)
ss.register_action("mod.my-mod.bag", { "key:i" }, "chart", "bag")
```

Over a fight what was asked for waits until the fight has ended, as every request does, and from the line of a menu until
the menu has been left. A fight is on from the first shot, or from where the ships there have made up their minds to
attack. Before that, with ships near or on the ship's heels, the room opens at once: the cockpit stands still behind it,
and all goes on from there as the room is left. A page opened from another page goes back to that one. In a room a key is heard
[by the room's script](rooms.md#keys-of-the-scripts-own) instead.

A page that fails, or returns something that is not one, switches its mod off like any other error.

## Conversations

`talk_opened` also gives `system`, `graph` (the conversation's name), `time` (the expedition's time), `species_name` and
`system_name`. Two more events tell of what is said:

### Events

| Event | Its fields |
|---|---|
| `talk_said` | `species`, `graph`, `state`, `node`, `text`: what is shown, as one line, `words`: the inserted word, if any, then each figure, then what each [`{name}`](dialogue-graph.md#a-variable-in-the-words) of the words stands for |
| `talk_chose` | `species`, `graph`, `state`, `option`: its place among those shown, from 0, `text_id`, `text`: its label |

A conversation tells of `talk_opened`, then `talk_said`; then for each choice `talk_chose`, its `talk_action`s and
the next `talk_said`; and `talk_closed` if it is talked to its end. Actions that run as it opens come before the first
`talk_said`. A talk a saved game is loaded in tells none of these as it opens again (not `talk_opened`, the actions
its opening runs, nor the words it shows): what it says and what is chosen from then on is told as ever. Their words are the game's own: keep them in the saved game (`starspeed.store`), not in a mod's files.

The screens a game goes to after a talk, a fight, a journey or a new game are its [flow](game-flow.md).

## Encounters

A pack may place [encounters](encounters.md) at its systems. Scripts hear of them:

### Events

| Event | Its fields |
|---|---|
| `encounter_started` | `name`, `system`: told as the ship arrives and the encounter begins |
| `encounter_ended` | `name`, `system`, `outcome`: `won`, `peace`, `paid`, `left` or `lost` |

## Events of the screens, and of the scripts' own

`fight_ended` also gives `outcome`: `"won"` (the enemy cleared or fled), `"lost"` (left, or the ship abandoned) or
`"paid"` (a demand met).

### Events

| Event | Its fields |
|---|---|
| `screen_opened` | `name`: the screen's name (as a [flow](game-flow.md) names screens: `main_menu`, `chart`, `cockpit`, `talk`, `trade`, a page of a mod's own, ...), `resumed`: true where a saved game being loaded opened it |
| `screen_closed` | `name`, `resumed`: as it was when the screen opened |

Each screen is told of once as it comes on display and once as it goes, whether a game is being played or not (the
menus before a game are told too; a handler there cannot read or write the game's variables). The screens the game
starts with are told as the first tick runs. Where several go at once the topmost is told first, and those that come
are told from the bottom up; what is left is told before what comes. A screen that plays others in its place (an
arrival that becomes the cockpit) is told again for each one.

Loading a saved game tells `game_loaded`. Every screen told of before it belongs to the game that was left, and none of
them is told of as it goes, whenever it goes: the load's own dialog, the menu it was chosen from and the cockpit under
it are each told `screen_closed` before the load, or never. The screen the game goes on at is told `screen_opened`
with `resumed = true` whenever it comes: at once from the title's Load game, and after the title (told as an ordinary
`screen_opened`) when the game is loaded from the pause menu.

A script's own events: `emit(name, table)` tells every handler of `named:<name>`, in every script that hears it (the
one that emitted it too), in the order the scripts loaded. `ss.on("named:<name>", fn)` hears one. What is emitted is
never told inside the handler that emits it: it is queued, and told after every handler of the event now being told
has run (emitted where no event is being told, as by a rule's override, or by a handler of an event that is then
called off, at the end of the tick), in the order emitted, breadth first: an
event emitted by a handler of an emitted event comes after those emitted before it. Each handler gets a copy of
`table` of its own: it may hold booleans, numbers, strings and tables of those keyed by strings and integers, as the
[store](../README.md#what-starspeed-holds) may, with no count of the values or the text, and strings need not be
UTF-8 (a table inside itself is refused, and tables go at most 64 deep, a technical ceiling of the copy). An event no
one hears is not queued. Two technical ceilings stop a loop of emits, each counted afresh every tick: past 10,000
events queued in one tick, and past 256 MiB of copies in one tick (each value counting 16 bytes and each string its
length besides, once for every handler that is given a copy), the rest of that tick's are dropped, and the log says so
once. A handler whose script has no room left in its memory for the copy is not told of it (the log says so), and its
script goes on.

What a handler may do depends on what it hears:

- `before_encounter` can be called off (`cancelled`).
- A fight is on from the first shot (another species' ships have turned on the ship, or it on them), or from the
  moment the attack is decided (a fleet has warned the ship off and counts down, or a fleet met on a journey will
  engage), until the fight has ended or is called off (the ship stops before the countdown runs out), for as long as its cockpit is the latest the ship is in (a cockpit the ship has left for another, still
  under the chart, holds none); a practice fight is one from its start. A cockpit whose ships keep the peace (the
  ships of a station the ship has come to, a fleet that lets it pass) is no fight. While a fight is on, whatever is
  told is told while the fight is on: `fight_started` always, and any other event told meanwhile (the pause menu or
  a page opened over the fight). Its handlers, and the handlers of what they emit, may write variables and the store, but
  `random` and `random15` raise an error there (the game's random numbers are the fight's ships' then, so a fight
  goes the same whether a script hears it or not), and what they ask for waits until the fight is over.
  `fight_ended` is told once it is over, however it ends (won, left, paid off, the pod), and its handlers may
  draw. As a saved game is loaded, a fight of the game left (a meeting under the pause menu the load was chosen
  from) is no fight of the loaded game's: `game_loaded`'s handlers may draw, whatever the game was loaded from.
- The rest tell of what has happened; their handlers may do all of the above.

### What a handler may ask for

`screen.open`, `page_open`, `ship_move`, `main_menu`, `talk.open`, `flow.raise`, `play_scene3d`, `room_open`,
`autosave`, `sound` and `music` are requests: nothing is done as they are called (and none may be made by the main
script). Each is queued, in the order asked, and done later. At most 1000 wait to be opened, and 1000 to be heard; what
is asked for past that is dropped, and the error stream says so once.

- A screen, a talk, a flow's event, a [3D scene](scenes-3d.md) or a [room](rooms.md) is opened at the next safe point: when the screen on display takes requests (the
  star chart, the page of a system, or a cockpit that holds no fight and is not in the drive: an empty one, one whose
  ships keep the peace, or one whose fight has ended), and no fight is on (a chart opened over a fight's cockpit takes
  none). It is put over that screen, which waits, as a page does, and comes back when it is left. What is asked while
  the ship is in the drive is opened once it is out (at the cockpit it arrives in, once it stands, or at the page of
  the system). A talk, a trading page and the engine room take none: each holds what one opened over it could undo
  (a talk its words and the game's variables of the talk, a trading page the deal on its table and the hold it was
  counted from, the engine room the cockpit's ship being fitted), so what is asked there waits until the player has
  left them. A star chart opened over a cockpit takes its journeys as the cockpit's own chart (its key) does: the
  ship the cockpit flies, its wear, missiles, buoys and craft, is handed back as it sets out, with the same
  refusals. Several are opened one over another
  for as long as the screen on top takes them; those asked for while one opens wait for the next tick. One that cannot
  be made (a name the catalogue does not have, a screen the game leaves out, a species with no talk, no game being
  played) is said on the error stream, and the next is tried. What waits belongs to the game it was asked in: starting
  or loading a game drops what was asked before (what the handlers of `game_started` and `game_loaded` ask for is
  kept), and going back to the title (from the pause menu, or as a game is lost) drops what was asked in earlier
  ticks, except on the way to a loaded game's screen.
- `page_open(name, value)`: opens the mod's page `name` (registered with `page`; another name raises an error), whose
  function is given `value`, any value of Lua's, as with a list's `{open = name, arg = value}`. What waits is not kept
  with a saved game.
- `ship_move(system)`: puts the ship at the system numbered `system`, as if a journey had just ended there: the ship
  comes out of the drive (or into the bay of a home base), a fleet there meets it, and `system_reached`, `drive_exit` and
  `arrived` are told. A journey it was on is over, a port that held it lets it go, and its craft are aboard. No time
  passes and no fuel is burnt; `departed` and `leg_flown` are not told. The screens there were are gone, and what else
  was asked for in the same handler and still waits is dropped: ask for it as `arrived` is told. It takes a safe point as
  the rest do, so never in a fight. A handler of `system_reached`, `drive_exit` or `arrived` that asks for it each time
  moves the ship for ever and the player never gets to play: look first at where the ship is, or whether it was moved.
- `main_menu(opts)`: asks the player the pause menu's question, as what is not saved is lost, and leaves the game for
  its main menu if they say yes. `main_menu({ask = false})` leaves at once: for a mod that has asked already, or whose
  story is over.
- `screen.open(name, with)`: `name` is a screen of the catalogue, as a [flow](game-flow.md) names them; `with` holds
  what it is opened with, by name: whole numbers (`species`, `level`, `cluster`, `kind`, ...), words (`table`,
  `outcome`, ...), and `system`, a system by its place in the cluster's file. `engine_room` over a cockpit (or over a
  chart opened from one) is the engine room of the ship flown, as the cockpit's own key opens it: the parts moved are in
  the ship as the room is left, and the player is back where it was asked for. It cannot be made while a craft or a
  missile is flown or an escape pod is out, as the key does nothing then; the error stream says so.
- `talk.open(species)`: the talk with that species, at the system the ship is at (with the scene of a home world
  there, or else a colony's). `talk.open("<name>")`: the
  [conversation of that name](dialogue-graph.md#a-conversation-of-a-name), wherever the ship is.
- `flow.raise(name)`: the game's flow is told of the `named` event `name`, at the system the ship is at; the screen
  it answers with is opened, and with no answer nothing is.
- `room_open(name, args, opts)`: the room a script registered as `name`, its function given a copy of `args` (a table
  of plain values; none: an empty one), entered by the entry `opts.entry` where one is given. With `opts.here = true`
  the request is dropped, and not kept waiting, once a fight is on or the ship has left the system it was asked at. A
  room takes no request itself: what its script asks for waits until it is left.
- `autosave()`: the game is saved at the end of the first tick at which it may be, ahead of whatever else waits: see
  [the automatic save](saves.md#the-automatic-save-a-script-asks-for).
- `sound(cue)` and `music(cue)` play at the end of the tick they were asked in, in a fight too. They are only heard:
  nothing the game keeps depends on them, and with the sound off nothing plays. A name the game's `cues.json` does
  not have plays nothing, and the log says so once.

A [walk](testing.md) does not open what is asked for: it lists each request it was left with, as
`walk: request: <kind> <name> (mod <id>): reported, not followed`.

## Events of the game's moments

These tell of what happens in a game. A system is given by its place in the cluster's file, from 0, or -1 where the ship
is at none (in open space). A "moment" is a place in the game where a handler may place a
[3D scene](scenes-3d.md#at-the-games-moments) before, after or instead of what follows; otherwise it is told as any
notice is. None of them is told as a saved game is
loaded: a load tells `game_loaded`, then `screen_opened` with `resumed = true` for the screen it resumes at, and
nothing else of the screens it makes (a cockpit a load opens tells no `cockpit_opened`, `drive_exit` or `arrived`).

### Events

| Event | Its fields | Kind |
|---|---|---|
| `game_saved` | `checkpoint`: the screen the saved game resumes at, or `""` | notice, once the file is written |
| `before_ending` | `outcome`: the outcome's name (as the ending's layout names it), or its number as text where it has none | can be called off (`cancelled`): the ending is not made, and what led to it goes on as if there were none |
| `ending_reached` | `outcome` | moment: before the ending is made |
| `chart_opened` | `system`: where the ship is | notice |
| `chart_closed` | `system`: where the ship is then | notice: as the chart goes, or as a journey is taken from it (the chart stays under the screens of the journey, as the original games have it), whichever is first; once |
| `journey_chosen` | `from`, `to`, `legs`: how many legs it is flown in | notice: none of the refusals stopped it |
| `departed` | `from`, `to` | moment: before the legs are flown and the drive's rush is shown |
| `time_passed` | `from`, `to`: the expedition's time (the variable `score.total`) before and after a leg | notice, once a leg |
| `meeting` | `species`, `level`, `attacks`: the fleet decided as it was met to attack (false where it decided not to, or decides later by what the ship does) | moment: once the screen the fleet is met in has been made, before it is shown (a fleet with no screen to meet the ship in, which lets it pass, is not met); told while a fight is on where `attacks` is true |
| `drive_exit` | `system`: where the ship comes out, `replaceable`: a cockpit where no fight may come shows the ship coming out, which a scene placed `instead` replaces | moment: as the screen it comes out into comes on display (the cockpit at a system, a meeting's, a fight's on the way, the talk a hail from the drive opens, the ship adrift, or whatever an arrival opens) |
| `arrived` | `system`, `species`: the system's owner (0: none), `home`: the system is the player's own people's, `replaceable`: the arrival is a home base's docking movie (only in a game with `fights`), which a scene placed `instead` replaces | moment: as the screen of the arrival comes on display, before anything of it is shown |
| `dock_approach` | `system`, `body`: the body by its id (`sys.second` for a second body, such as a station, that has a docking place), `port`: the [docking port](ports.md)'s id on it | notice: the ship has come within the docking place's `approach` (where it is as a cockpit is begun or loaded is no coming: a ship that begins within the approach, or at the docking place, is told nothing of it until it has left and comes again; its leaving is told) |
| `docked` | `system`, `body`, `port` (empty at a home's bay) | moment: the ship has docked (at the home's bay in the original games' arrival, `body` is `sys.bay`, told as the arrival's pictures end) |
| `undocked` | `system`, `body`, `port` | notice: the ship, docked, has gone more than twice the docking place's tolerance from it, or the pilot has let it go from a port that held it (from the home's bay: as the cockpit that leaves it comes) |
| `craft_launched` | `launch_type`: its kind, from 0, `index`: its object in the cockpit's world | notice (a missile is one too) |
| `craft_recalled` | `launch_type`, `index`: the object it was | notice: a recalled craft is back in its bay |
| `flight_mark` | `index`: the body in the cockpit's world (the ship's is 0), `body`: `"ship"`, the id of a body of the system or `""`, `clip`, `move`: the `id` of the movement or `""`, `mark` | notice: a model in flight has come to a [mark](ship-content.md#what-a-model-does-in-flight-moves) of a clip |
| `flight_frame` | `frame`: how many this cockpit has run, from 1, `system`, `fight`: a fight is on | notice: a frame of a cockpit's flight has run ([after a time, and as the ship flies](#after-a-time-and-as-the-ship-flies)) |
| `timer_ended` | `mod`: the id of the mod it is of, `name` | notice: a [timer](#after-a-time-and-as-the-ship-flies) has run out |
| `cockpit_opened` | `system`, `quiet`: no fight is on in it as it opens | notice: as a cockpit comes on display that is not in the drive (the drive's rush, a warning or a meeting held in the drive is not one; nor is a practice fight) |
| `ship_destroyed` | `species`: whose ships were in the cockpit (0: none) | moment: the breaking-up has been seen out, before the page that follows (which forgets the game) |
| `ship_lost` | | moment: the escape pod is home, before the screen its arrival leads to is made |
| `ship_hit` | `weapon`: what struck (`bolt`, `missile`, `ram`, `beam` or `ray`), `amount`: its damage in the fight's points (a beam that drains the ship's systems with no blow on it: the points of the systems it cost), `result`: `shield` (the shields took it; nothing of the ship was touched), `hull` (the ship took it: its damage counts toward the next part broken, or broke parts, or wore the hull) or `turned` (it got past the shields to systems that had nothing left to break, and wore no hull), `broken`: the names of the ship's systems (its bays) with a part that worked before the blow and does not after it, in their order | told as a fight's step deals a blow on the player's ship, once it is dealt (see below) |
| `enemy_destroyed` | `species`: whose ship it was, `model`: its model as the fight numbers it (the object's number in the low byte, the model's file in the high byte, as a species' script reads `model`), `index`: the object it was in the cockpit's world | told as a fight's step destroys an enemy's ship, or a part of one drawn on its own (not one that leaves, nor a craft or missile of the player's; see below) |

Each is told once where it happens, on the tick, and in this order on a journey taken from the chart (the
`screen_opened` and `screen_closed` of the screens on the way are told too):

1. `chart_closed` (where the ship sets out from), `journey_chosen`, then `departed`;
2. for each leg, `leg_flown` then `time_passed`; a leg that meets a fleet tells `before_encounter` (which may call it
   off), then `meeting`;
3. at the last leg, `system_reached`;
4. as the rush is over and the screen the ship comes to is on display: `drive_exit`, `arrived`, then (where that screen
   is a cockpit) `cockpit_opened`; at the home base whose arrival shows the ship docking, `docked` as that ends, then
   `undocked` and `cockpit_opened` as the cockpit leaves the bay;
5. flying in the cockpit, `dock_approach` and `docked` at a docking place, and `undocked` as the ship leaves it.

A meeting comes before its cockpit: `meeting`, then (as the cockpit comes on display) `drive_exit` where the ship drops
out of the drive into it, and `cockpit_opened` where the cockpit is not held in the drive. A journey taken from a
cockpit (its drive keys, or the chart over it, which is told closed as it goes) tells `fight_ended` first where a
fight was on, then `journey_chosen` and `departed`; by the emergency spindrive, once the hits it costs have been
shown. A ship broken up tells `ship_destroyed`;
one left in the escape pod tells `fight_ended` (`lost`), then `ship_lost` as the pod is home.

What a handler may do is as above: `meeting` with `attacks`, and anything told while a fight is on (a craft launched in
a battle, the chart over a fight's cockpit), may not draw random numbers, and what its handlers ask for waits until the
fight is over.

### In a fight

`ship_hit` and `enemy_destroyed` are told by the fight's step, as the cockpit deals what the fight's tick did. Their
handlers observe: they may write variables and the store and emit, `random` and `random15` raise an error there (not
caught, it switches the script off, as any error of a handler does), and what they ask for waits until the fight is
over. (A blow with no fight on, such as running into a station's hull in a quiet cockpit, is told too, and its
handlers draw no number either; what they ask for is opened over the cockpit as any request is.) A fight goes the same, tick by tick, whether a script hears them or not;
where none does, the step does nothing for them. Within a tick they are told in the order the tick dealt what they
tell, one after another with `craft_recalled` (a craft back in its bay) and the docking places' events: a blow is told
once it has been dealt in full (a ram's broken panel with it), before what the tick dealt after it; an enemy
destroyed as the step comes to it. `craft_launched` is told as the launch key is dealt, before the tick's step. Each is
told once. What the tick dealt after a blow that leaves the ship broken up is not told (the ship's end is), and none
is told in a practice fight, which leaves nothing in the game, nor on a load.

## Events of talks, trade, mining, the ship and the world

These are told as the moments above are: once, on the tick, and never as a saved game is loaded. An item or a part is
named by its id in the game's list of items (as `hold.count` and `ship.socket` name it), a bay by its name, a socket by
its place in the bay from 1.

### Events

| Event | Its fields | Kind |
|---|---|---|
| `talk_left` | `species`, `state`: the conversation's state it was left at, `graph`: the conversation's name | notice: the talk has left the screens without being talked to its end (a page opened over it that takes a journey, the main menu); one a saved game is loaded over tells nothing |
| `trade_opened` | `species`: who the page trades with | notice: as a trade page comes on display (not again as a page put over it, such as the engine room, goes) |
| `trade_closed` | `species` | notice: as it leaves the screens |
| `trade_refused` | `species`, `item`: the item's id (`""` for a deal), `why` | notice: an item put on the table that cannot go there (`why`: `not_traded`, `none_left`, `table_full`, `fuel_unavailable`, `refused`, `invalid_item`), or a deal turned down (`why`: `deal`) |
| `mining_failed` | `system`, `result`: `not_in_view`, `not_here`, `no_pods`, `not_minable`, `no_deposit` or `already_mined` (the words of a mining rule's answer) | notice: mining was tried and nothing was mined |
| `hold_changed` | `item`, `delta`: what the count gained (less than 0: lost), `why` | notice: the count `hold.count` reads has changed; once for each change, an item at a time in the order of the game's list (in a game without `trade`: the ship's spare parts) |
| `part_fitted` | `bay`, `socket`, `part` | notice: a part is in a socket that held none or another (a ship of the game's own shape only) |
| `part_removed` | `bay`, `socket`, `part`: the part that was there | notice: told before the `part_fitted` of the part that takes its place |
| `standing_changed` | `species`, `old`, `new` | notice: a species' standing has changed |
| `base_beaten` | `system`, `species`, `spared`: the system stays its people's (a rule spared it, or the fight takes none) | moment: a base's fleet beaten, told after the fight's `fight_ended` |
| `system_changed` | `system`, `field`, `declared`, `old`, `new` | notice: a field of a system has changed (see below) |

`why` of `hold_changed` says what changed the count:

| `why` | What |
|---|---|
| `trade` | a deal on a trade page |
| `mined` | mining (told after `deposit_mined`, or after `mining_failed` where a game's mining rule spent anything) |
| `fitted` | the engine room: told as the room is left (the room moves parts between the hold and the sockets, and the hold is brought up to date as it closes) |
| `refit` | the home base's refit of the ship as it arrives there |
| `talk` | a conversation: what its choices and actions change, told after each |
| `fight` | a fight's end, as the cockpit hands the ship back (what was picked up and spent) |
| `game` | anything else the game does (a probe sent, a story event, the escape pod's return): told at the end of the tick it came in |

A script does not change the hold: `hold.count` only reads it. A future way for a script to write it will be told with
`why` `script`.

`system_changed` tells of two kinds of field, with `declared` telling them apart: the fields a conversation may set by its
variables `system.<n>.<field>` (`declared` false: `species`, `color`, `visited`, `surveyed`, `taken`, `kind`), whatever
changed them (a conversation, a base taken, a visit, a survey); and the fields of the game's own `rules/systems.json`
(`declared` true, by their names), which only the game's rules change (the probe's `probed`, say). No script can
change a system: a script's variables are its own (`mod.<id>.*`), and the variables `system.<n>.<field>` are written only
by a conversation. A system's name, and its deposits, are not told.

Order: what a cause tells, it tells as it is done: a deal tells `trade_completed`, then `hold_changed`; mining
`deposit_mined` or `mining_failed`, then `hold_changed`. Where a change tells several of these at once they come in this
order: `part_removed` and `part_fitted` (bay by bay, socket by socket), `hold_changed`, `standing_changed`,
`system_changed` (system by system, the conversation's fields first). What no cause has told is told at the end of the
tick it came in (`why` `game` for the hold), before the screens' `screen_opened` and `screen_closed`. Nothing is told of
what a game starts with, of what a saved game is loaded with, or of a cluster begun. While a fight is on, all of these
are told as anything told in a fight is: its handlers draw no random number and what they ask for waits.

## Marks on the chart

`starspeed.chart_mark(system, mark)` marks a system on the star chart until the mark is taken away; `system` is its
number, as the events give it. A mod has one mark by a system: another takes its place, and nil takes it away. True, or
false with no game being played, no such system, or no room left for the game's texts.

```lua
starspeed.chart_mark(4, { text = "HAUNTED", colour = 12, ring = 8 })
starspeed.chart_mark(5, { text = "SAFE", colour = { 90, 200, 110 } })
starspeed.chart_mark(4, nil)
```

| Entry | What it is |
|---|---|
| `text` | words under the system's name, at most 40 plain letters |
| `colour` | the colour of the words and the ring: a palette entry, 0 to 255 (15), `{red, green, blue}` or a name of `colours.json` ([how a colour is given](packs.md#how-a-colour-is-given)) |
| `ring` | half the width of a box round the system's place, in the chart's units, 0 to 100 (0: none) |
| `name_colour` | the colour, given the same way, the system's name is drawn in while it is not the chosen one |
| `dim` | `true`: the system is drawn dull and faint |

They are drawn where the chart is a *map* or the turning view of *space*
([which chart draws](layouts-chart.md)); the plain list and the original games' chart in the cockpit show none. They
are kept with the saved game, as its texts `mod_mark.<mod>.<system>`.

## After a time, and as the ship flies

A timer counts the cockpit's time down, 70 ticks to a second, and tells the event `timer_ended` as it runs out:

```lua
local ss = starspeed
ss.on("undocked", function() ss.timer.start("gate", 20 * 70) end)
ss.on("timer_ended", function(e)
  if e.mod == "my-mod" and e.name == "gate" then ss.notice("The gate is closed.", { now = true }) end
end)
```

| Name | What it does |
|---|---|
| `timer.start(name, ticks)` | starts the mod's timer `name` (1 to 64 letters, digits, `_`, `-` and `.`), 1 to 100,000,000 ticks long; one of that name that runs starts again. At most 64 of a mod's run at once |
| `timer.stop(name)` | stops it, and nothing is told; true, or false where none of that name runs |
| `timer.left(name)` | the ticks it has left, or nil where none of that name runs |

They count while a cockpit flies, in the drive and in a fight too, and stand still while a page, the pause, a room, a
talk's page or the chart is over it, or there is no cockpit. They are kept with the saved game (as the game's variables
`mod_timer.<mod>.<name>`). With no game being played each raises an error. A room waits with
[`r.wait`](rooms.md#the-rooms-function) instead.

`flight_frame` is told after each frame of a cockpit's flight, about fifteen a second (the pace at which a species'
`think` is called), at the same moments as the timers count. Its handler runs each time, so keep it short and look first
at whether there is anything to do; where a time is all that is wanted, a timer costs less. While a fight is on, a
handler of either event draws no random number, as [any handler then](#events-of-the-screens-and-of-the-scripts-own).

Neither runs in a practice fight, which leaves nothing in the game.

## Lines on the message bar

`starspeed.notice(line)` leaves a line for the message bar of the cockpit. It is shown when the bar is free, after those
left before it. Up to eight wait, and they are kept with the saved game, so a line may be seen long after it was left:
leave only what stays true. True, or false where it was not kept (eight wait, or no game is being played).

`starspeed.notice(line, {now = true})` puts the line on the bar of the cockpit there is, over whatever the bar shows,
and keeps it nowhere: for words whose moment passes ("The gate is closing."). The lines that wait are not touched. False
where there is no cockpit, or its bar holds the cockpit's last words (a fight that ends with them, the ship lost, the pod
away): the line is then not shown at all. With a page or a room over the cockpit, the line is seen as that goes.

Both work in a fight, and in a practice fight (`--fight` too), whose lines are its own: they are not kept with a saved
game, and what a game's own cockpit has waiting is not shown there.

## Calls

A script may have a people call the ship, over the cockpit of a game whose talks are [held there](layouts-talk.md#calls-over-the-cockpit).

```lua
ss.offer_call(5, { story = true, system = 0 })
```

The call rings (`effect.call.ringing`, a light by the view screen and a line on the message bar) until the player answers
it with the hail key, from any view, or it rings out. `opts`, and each of its keys, may be left out:

| Key | What |
|---|---|
| `story` | true: the call matters. It rings during a fight too, and one not answered rings once more after `again` ticks, then at the next arrival |
| `system` | the place of the only system it rings at, from 0 (none: any) |
| `ring` | how long it rings, in ticks (2100) |
| `again` | how long after an unanswered story call it rings again, in ticks (4200) |

One call is offered at a time: a second one is refused until the first is answered, missed or cancelled. A talk with the
species opened another way answers it. The offer is kept with the saved game, and ringing changes nothing of the flight.

### Events

| Event | Its fields | Kind |
|---|---|---|
| `call_hung_up` | `species`, `how`: `key` (the player), `dropped` (no answer in time) or `drive` | notice: a call over the cockpit was hung up; not one talked to its end, nor one ended by the tug's loss |
| `call_missed` | `species`, `story`: it will ring again | notice: an offered call rang out unanswered |

## Game data

Species are numbered as in `games/<game>/species.json`, or, in a pack on the common module, its own `species.json`,
and clusters as in `clusters.json` (or the pack's own).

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
| `view_tipped` | a whole number, 0 to 65535 | how far the fight's view tips its ships' pitch (65536 is a whole turn); drawing only, no rule reads it |
| `fought_unseen` | true or false | choosing a weapon starts the fight with no ship picked out, and the sight shows no box |
| `fading_ships_hold_target` | true or false | the choice of target stays while the third object is one of its fading ships |
| `hits` | `breaks`, `upsets` | its hits knock things out, or turn controls over |

`hailable` (true or false, default false) is read with `never_met_on_journeys`, not by the fight: a fleet of the species met on a
journey holds the ship in its cockpit for ten seconds, whether it attacks or not, and any key hails it. The hail opens the
species' conversation with no system to be at (the variable `talk.on_journey` is 1 while it is open); when the talk ends, a
`hostile` of 2 (set by a talk's actions) opens the fight, anything else lets the ship go on. If the moment passes unused, an
attacking fleet opens its fight and one that does not attack lets the ship go. What the cockpit says while it waits is in
`content/fight_words.json` under `hails`, by the species' name: `{"hails": {"traders": {"closing": "...", "passing": "..."}}}`
(`closing` for a fleet that attacks, `passing` for one that does not).

A pack may let the meeting be flown: with `meeting_still_frames` above 0 in `rules/fight.json` (see
[fight numbers](packs.md#fight-numbers)) the hold is no longer a fixed time. The fleet is not rolled for when it is met.
The ship stands still in the cockpit and the pilot has the throttle (a turn is not made); the probe key, not any key, hails
the fleet. If the ship **approaches** the fleet, which is its speed rising by `meeting_approach_gain` within
`meeting_approach_frames` frames (a turn, or a speed that stays where it is, is not one), a species that is not a `warrior`
hails the ship and asks what it is doing: the `approach` line of its `hails` entry is up for two seconds, and the
species' conversation opens as a hail does. A species with `"warrior": true` (true or false, default false; read with
`hailable`) does not hail: its `approach` line is up for two seconds as a warning and the fight begins. If the ship stands
still (at or below `meeting_still_speed`) for `meeting_still_frames` frames, the species' attack rule is rolled then: an
attack opens the fight, anything else lets the ship go on; while the ship keeps moving the hold does not run. With
`meeting_max_frames` above 0 the meeting is bounded: once it has been held that many frames with no approach and no
standing still (a ship creeping along between `meeting_still_speed` and the rise of `meeting_approach_gain`), the attack
rule is rolled as if the ship had stood. A game that
leaves `meeting_still_frames` at 0 has the fixed hold as above, and a `warrior` does nothing in it.

A game whose meeting may be flown may also warn first: with the rule `meetings_warn_first` in `game.json` (see the
[modding guide](../README.md)) the ship stays in the drive while the fleet is near, warned by the `warning` line of the
species' `hails` entry (`passing` if it has none) and the klaxon, for `meeting_warn_frames`; it drops out into the
meeting above only when the fleet engages (its attack rule, rolled as the warning begins, says it attacks: it engages
`meeting_engage_frames` in, and in the meeting that follows standing still brings the attack with no second roll) or
into the hail when the probe key is pressed. Otherwise the fleet is passed and the journey goes on.

`fighter_launch_in_hail` in `rules/fight.json` (0 or 1, default 0) lets the fighter craft be launched and flown from a ship
that a fleet hails or has a treaty with (`refuses_combat` above, or a treaty), where the lance and the missiles are still
refused with their line; a flown craft's blasters are the lance and are refused too. The originals refuse every weapon there.

A game's species rules may also answer `after_fight(view, vars, species, level)`, run when a fight won against a species
has been counted and before the species take stock; the originals' answer does nothing.

`starting_record` gives the bytes of a species' record that a new game sets, by their offset from 0 to 28 (offset 1 is
the standing) or by the field's name: `{"starting_record": {"1": 12, "treaty": 1}}`. It is replaced as a whole. A game
with [its own species' fields](packs.md#species-and-their-fields) names the fields and gives each a value within its range.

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
| `standing` | when a byte of the species' record, read from -128 to 127, passes the test, and then `chance` passes | `value`; `test` (`at_least`, the default, `above`, `equals`, `not_equals`); `field` (the field's name, or `offset`, the byte, 1 by default: the standing; a game with [its own species' fields](packs.md#species-and-their-fields) gives only `field`, and the field is read as the whole number it holds, with `value` within its range); `chance` |

`chance` is `{"mask": 3, "accept": [0]}`: a random number is drawn, and passes when its bits under `mask` make one of
the numbers in `accept` (here, one time in four). A mask of 0 draws nothing and passes. Or `{"percent": 30}`: it passes 30 times in a hundred (1 to 100; the number drawn is of 15 bits, modulo 100).

**`clusters.json`**: `unlisted_attacks`, the rule for species with none of their own in the cluster (left out, in a game
with the rule `journey_meetings`, a pack's species with no rule attack a quarter of the time, `{"what": "chance",
"chance": {"percent": 25}}`; in the original games they always attack); and `events`,
the story events the cluster runs on each leg of a journey, by name, replacing the list: `first_cluster`,
`second_cluster` and, in Hyperspeed, `third_cluster` and `fourth_cluster`. These exist only in the two original
games' modules; a pack game or a mod of another game names events its own module registers.

    {"clusters": [{"number": 2, "unlisted_attacks": {"what": "always"}}]}

**`game.json`**, beside its `rules`:

`front` (`own_door_colours`, `silent_viewer_end`, `menu_star_rush`) is read too; it is not settled. (The
`cues` object that gave sounds by number is gone: each game's `cues.json` now names its sounds, which a mod
cannot replace yet in Lightspeed or Hyperspeed; in a pack it can, as [sounds by name](sound.md) says. `sound.json` and `mt32.json` still change how an effect is played.) A game's
own `game.json` also has `program`, which says what is read from its files and how its conversations and saved games
keep the world; a mod cannot change that.

`fights` names the species of the fights a game sets up itself: `cockpit` (whose ships the empty cockpit is made
with; a pack's game with `fights` needs it, or the cockpit cannot be made with no fleet at a system, which
`starspeed --walk` reports), `opening` (`{"species": "monad", "level": 3}`, the fight a new game begins in, which needs both; levels 0 to 3) and `development`
(the species of the development title's fights). In `species.json`, a species' `presentation.viewer_models` lists its
ships' models for the ship viewer where the game's data has none.

`talk` may give `panels_mended_var`, the variable a conversation reads once the panels have been mended.

`outcomes` (in a pack's own `species.json`; a mod cannot change it) says what a species' fights leave in the world:
`{"won": {...}, "lost": {...}, "paid": {...}}`, each with `standing` (added to the species' standing, from -24 to 24; the
standing is kept from 1 to 24), `add` (variables of the game, each given a whole number from -32768 to 32767 to add)
and `set` (variables set to such numbers, after the additions); at most 16 variables each, named in lower case letters,
digits, `_` and `.`. `won` is an enemy cleared or fled; `paid` a demand met; `lost` a fight left, fled from or given up,
including by the escape pod. A fight that was never fought (no shooting) leaves nothing. The original games declare
none: what follows their fights stays in their own rules. Not settled yet.

`takes_no_system` (in `species.json`) marks a species whose beaten base takes no system. In `presentation`,
`viewer_pitch`, `viewer_lights` and `viewer_model_lights` (by model number) say how the ship viewer shows its ships.

## What a game's content gives the screens

A game's words, tables, pictures, scenes, models, fonts and colours are asked for by what they are for, from its
content (the original games' content is read from their files; a game made in code or in files of its own gives the
same things). A game started from its parts, with nothing mounted but its own files, reaches its chart without any
file of an original being asked for: the file system can write down every file asked for, and a test checks the log is
empty.

Content a game does not give is left out, and so is what needs it, except the body font and the title's lettering, without which the game does not start. Each screen asks for:

| Screen | What it asks for | Without it |
|---|---|---|
| The chart | a cluster; the body font; the chart's colours, the cockpit picture, the ship tables (angles, flight arithmetic and models) and four words for the fuel lines | a plain chart, without the cockpit around it |
| The system page | the chart's information: its words, names, pictures and the frames they are cut from | the page without its pictures |
| The cockpit | the cockpit's picture, lights, glow shades and blink tables; the ship models and their colours; the angle tables; its layout record (`layouts/cockpit.json` for a pack: see [the cockpit's layout](layouts-cockpit.md)) | the chart instead |
| A fight | the cockpit's content; the collision boxes; the player's weapons; the species' numbers; the ship's fittings; the fleet's models and colours | no fight |
| A conversation | a [dialogue file](dialogue.md) for the species; the talk font and the buttons' picture; the translator's [layout](layouts-talk.md); a terrain picture and the species' scene | no conversation |
| Trade | the trading page: its pictures, places and words; the species' prices | no trade page |
| The engine room | its [layout record](layouts-engine_room.md) (a pack's `layouts/engine_room.json`), and the pictures and font it names | no engine room |
| The status page | the cockpit's picture and the ship models (it is drawn in the cockpit); the status words and goals (and divisors, if the game has them); the resources' picture; the ship's colours | no status page |
| The ending | the ending's words, scene, picture, presence table and fades; the talk font (a pack's words are the `paragraphs` of the outcomes of its layout record) | no ending |
| The opening and the credits | the ship models of the title, a logo, the title's scenes, the bay's doors and the credits' words | the first menu directly |
| The ship viewer | the cockpit's picture and the ship models and colours (it is drawn in the cockpit); the lists of ships to show (a pack's `content/viewer.json`: [the viewer's list](ship-content.md#the-ships-the-ship-viewer-shows-contentviewerjson)) | no viewer |
| The first menus, Pause, Settings and the file dialog | the cockpit's picture and the ship models (they are drawn in the cockpit); the menu pages' words. Pause, Settings and the file dialog (with its words) are drawn without the cockpit by a [layout of the window pages](layouts-window-pages.md) that is not over it | no menus |

A pack's catalogue of screens leaves out the names whose content it lacks, by these rules: `chart`,
`system_page` and `system_view` need cluster 1; `cockpit` and `practice_fight` need the cockpit's picture, the ship models and the
cockpit's [layout record](layouts-cockpit.md) (`layouts/cockpit.json`); `docking`, `main_menu`, `alien_menu`,
`practice_clusters`, `view_clusters`, `ship_view`, `status_page` and `development_title` need the cockpit's picture and
the ship models; `intro`, `opening` and `credits` need the title's models; `talk` the translator's layout
([its layout](layouts-talk.md)), a `talk` font and the buttons' picture; `trade` the trading page
([its layout](layouts-trade.md)) and the species' prices; `engine_room` the engine room's
[layout record](layouts-engine_room.md) with the pictures it names loading, a backdrop with colours of its own and
the font it names holding its index; and `ending` the ending's layout record ([the ending's layout](layouts-ending.md), `layouts/ending.json`; for a pack its words are the
`paragraphs` of the record's outcomes, or what a module's rules write) with its picture (the planet's cut lying inside it), the program's words, the scene and fonts
enough for the record's text and title fonts.

That is what the catalogue lists. A pack that gives no talk or trading layout still has a talk and a trading page: the
system page opens the game's own plain page for each (`starspeed --walk` makes them), so a pack's `subsystems` may list
`talks` and `trade` with none of their files. The ending, the engine room and the cockpit have no such page: without
their files the game cannot make them. (The system view needs a cluster 1, and has the original games' layout without
its file.)

The layout records a game's content may give, one page each:

- [the star chart](layouts-chart.md) (`layouts/chart.json`)
- [the cockpit](layouts-cockpit.md) (`layouts/cockpit.json`)
- [the cinematic views](layouts-cinematic.md) (`layouts/cinematic.json`)
- [the docking ports](ports.md) (`rules/ports.json`)
- [the engine room](layouts-engine_room.md) (`layouts/engine_room.json`)
- [the ending](layouts-ending.md) (`layouts/ending.json`)
- [the system view](layouts-system_view.md) (`layouts/system_view.json`)
- [the conversation](layouts-talk.md) (`layouts/talk.json`)
- [the trading page](layouts-trade.md) (`layouts/trade.json`)
- [the list of items](items.md) (`rules/items.json`)
- [the saved game of a game of its own](saves.md)
- [the parts of a game](subsystems.md) (`subsystems` in `game.toml`)
- [the tables a fight is made from](ship-content.md) (`content/hit_boxes.json`, `content/cockpit.json`, `models/<set>.json`, `content/starting_goods.json`, `content/ship_stats.json`, `content/cockpit.json`), and [what stands in for a picture or a model as the game goes on](ship-content.md#what-stands-in-for-a-picture-or-a-model-as-the-game-goes-on-contentstand_insjson) (`content/stand_ins.json`)
- [a conversation's words](dialogue.md) (`words/<speaker>.json`)
- [a conversation's graph](dialogue-graph.md) (`dialog/<graph>.json` and the index of conversations)
- [encounters at a system](encounters.md) (`encounters/<name>.json`)
- [where a system's bodies stand](system-bodies.md) (`bodies/<name>.json`)
- [the window pages](layouts-window-pages.md) (`layouts/window_pages.json`)
- [the pilot of a new game](pilot.md) (`pilot.json`)
- [the words and choice boxes of 3D scenes](layouts-boxes.md) (`layouts/boxes.json`)

What a game's own words, pictures and tables are called is the game's business; the names the screens ask for are
`ships`, `title`, `chart`, `body`, `talk`, `title.logo`, `title.scene`, `title.doors`, `title.credits`, `bay`,
`ending`, `talk.buttons`, and `fleet.<name>` for a fleet's own models and colours (`<name>` is the fleet's file name, as the game's content gives it).

A game with no original to take its angle arithmetic from can use the tables the program works out in code
(`computed_trig_tables` and `computed_sine_table`). They are worked out with additions, products, quotients and roots
only, so they come out the same on every platform, and they stand for the originals' tables to within a thousandth or
so.

A game made wholly of files, with no original, is a [pack](packs.md); its sounds are named in a `cues.json` ([sounds by name](sound.md)).

A pack is checked, and its files' provenance is checked, with [the pack tool](pack-tool.md) (`starspeed-pack`).
Its scenes' set files can be changed, and a moment of one drawn, with [starspeed-studio](studio.md) ([a first scene and encounter](studio-guide.md)).

A game is tested with [recorded input, replay, state hashes and a list of the files a run may read](testing.md).

## Changing a game's words

A mod changes the words of a game by giving a file of the family under `content/`, holding only what it changes:

| File | What it holds | Schema |
|---|---|---|
| `content/fight_words.json` | what a fight says (approach, demands, surrender, the probe's lines, the words of the view label), and what a beaten fleet leaves | [schema](../schemas/fight_words.schema.json) |
| `content/world_names.json` | what systems and colonies are called, and the words talks give | [schema](../schemas/world_names.schema.json) |
| `content/screen_words.json` | the words of the menus, the status page, the chart, the journey and the refit, and the `rules` list of what a game's own rules say | [schema](../schemas/screen_words.schema.json) |

    {"surrender": "We yield.", "demand": {"met": "Then we are done."}}

Only what is named changes; a list is given whole, and may not be shorter than the game's. Numbers are whole and as small as the table they fill (0-255 for a byte). Text is UTF-8, which the game draws byte by byte, so keep to plain letters. Mods are read in load order, each over the one before. A name the
family does not have, a value of another kind or out of range, a list too short, or a null stops the launcher, which names the mod and the word. The
families hold each game's own words, so a mod that changes them is for one game
([a mod for one game](../README.md#a-mod-for-one-game)).
