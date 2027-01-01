# Packs: a game made of files

*Experimental.* A pack is a directory that holds a whole game: its words, its places, its pictures and its sounds, with no
copy of an original game. `starspeed --data <pack>` starts it. This page says what a pack's files may hold and which
formats they are in. To make one by copying a small complete example, start with the
[pack quickstart](pack-quickstart.md).

A directory is a pack when it has a `game.toml`:

    id = "my-game"          # for saves and files: lower-case letters, digits, '-' and '_'
    name = "My game"        # shown in the window's title
    api = 1                 # the version of this page's contract
    format = 1              # optional: the pack format the game needs (see below)
    module = "starspeed.common"   # optional: the common module, or a built-in module a game may name
    script = "game.lua"     # optional: the game's own Lua script
    script_instructions = 50000000   # optional: a limit on each call into a script ([see](#a-limit-on-the-scripts-script_instructions)); default none
    mods = ["mods/extras"]  # optional: mods the game bundles
    own_rules = false       # optional: the game has its own rules (see below)
    subsystems = ["chart", "talks"]   # optional: the parts of the campaign the game has ([see](subsystems.md)); default all

    [bindings]              # optional: the game's own default keys ([see](#the-games-own-keys-bindings))
    "flight.heave_up" = ["key:w", "pad:dpad_up"]

    [program]               # the game's options, named as the tables of a game's own game.json are
    save_layout = 0

Anything else in the file stops the launcher, which says what it did not understand. The file's keys are
described by [its schema](../schemas/game.schema.json). A saved game of a pack names the
pack (`pack:my-game`), and another pack, or a game of an original, refuses it. A pack keeps its saved games in a
folder of its own (`packs/<id>` in the saves directory).

## Which starspeed a pack needs

A pack may say the pack format it needs: `format = N` in `game.toml`, a whole number from 1. A starspeed reads packs up
to a format of its own, and refuses a pack that needs a later one, before it reads anything else in the file:

    game.toml: this game needs pack format 6, and this starspeed reads packs up to format 5: use a newer starspeed

The format is read first, so a pack written for a later format is refused for that reason even when it also
holds keys this starspeed does not know. A starspeed reads every format up to its own. The format is raised when a pack
can hold something an earlier starspeed would not read. A pack that leaves `format` out is read as before; `starspeed-pack
new` writes the key.

| Format | What a pack may hold |
|---|---|
| 1 | this release, with the pack's own `species.json`, `clusters.json`, `encounters.json`, `prices.json`, `talk_prices.json` and `game.json` |
| 2 | the 2D scenes (and the pictures they name) in `scenes/2d/` instead of `scenes/`, so a pack that has left the old layout (or never had it) says `format = 2` or later: this starspeed reads `scenes/2d/` whatever the format, but one from before format 2 looks only in `scenes/` and would show none of them, where the format has it refuse the pack with a word; a JSON file left directly in `scenes/` of the pack or of a mod it bundles is refused at launch and by `starspeed-pack check`, and `starspeed-pack folders --fix <pack>` moves it; a player's mod with one is left out (and any mod that needs it), with the same words |
| 3 | sprites (`sprites/`, JSON or Aseprite files, see [sprites](sprites.md)) and a talk's speaker that is one (a scene of `scenes/2d/` of kind `"sprite"`); a pack with either must say `format = 3`, or `starspeed-pack check` reports it: a starspeed from before sprites reads such a pack all the same and shows its talks without their speakers, saying nothing |
| 4 | rooms (`rooms/`, and a script's `starspeed.room`, see [rooms](rooms.md)): a picture the player points into, whose objects a script runs; a pack with a set file in `rooms/` or a room its scripts register must say `format = 4`, or `starspeed-pack check` reports it: a starspeed from before rooms switches the game's script off at `starspeed.room`, and plays the game without the rooms (and without what else the script does), saying so only in its log. Speech, choices and talks in rooms (`r.say`, `r.choice`, `r.talk`, a room's `talks`, the event `room_choice`, the boxes `speech` and `strip`) came later under the same format: a starspeed from before them misreads no file; it switches the game's script off as it loads where its main chunk uses them (a room's `talks` in `starspeed.room`'s options, `on("room_choice", ...)`), saying so only in its log, and otherwise refuses the calls as they are made, which ends the room with an error in its log |
| 5 | walking in rooms (a set file of `rooms/` of format 2: walkable areas, walk-behinds, a scale line and actors, and an object's `baseline`, `walk_to` and `facing`, see [rooms](rooms.md#walking)); a pack with such a set file must say `format = 5`, or `starspeed-pack check` reports it: a starspeed from before walking reads the pack, and refuses the set file only as its room is entered, in the middle of the game (the room is not entered, and the error stream says why). Its calls (`r.actor`, `r.player`, an actor's `walk_to`, `face`...) it refuses as they are made, which ends the room with an error in its log |
| 6 | rooms entered by their entries and left by their exits, saved in, and changed from a talk (see [rooms](rooms.md#entries-and-exits)): a set file of `rooms/` of format 3 (`entries`, an object's `exit`), a menu line `"action": "room"` and a sequence step `{"room": ...}`, a conversation's action `room:<name>:<entry>` or `room_state:`, and a room inside a checkpoint of `rules/saving.json` (`"inside": {"room": ...}`); a pack with any of them must say `format = 6`, or `starspeed-pack check` reports it: a starspeed from before refuses the menus, the sequence or `rules/saving.json` as the game starts, the set file as its room is entered (in the middle of the game), and says of `room_state:` that nothing knows it; it refuses the calls of entries, exits and the trade page over a room (`r.go_to`, `r.entry`, `r.loaded`, `r.var`, `r.set_var`, `r.trade`) as they are made, which ends the room with an error in its log |
| 7 | the trading table's refusals, `rules/trade_refusals.json` (see [the trading page](layouts-trade.md#refusing-to-trade-while-something-is-on-the-table)); a pack with the file must say `format = 7`, or `starspeed-pack check` reports it: a starspeed from before leaves the file unread, saying nothing, and trades what the pack means it not to; also with format 7 came the pilot of a new game (`pilot.json`, see [the pilot of a new game](pilot.md)), what stands in for a picture or a model (`content/stand_ins.json`, see [stand-ins](ship-content.md#what-stands-in-for-a-picture-or-a-model-as-the-game-goes-on-contentstand_insjson)), a talk held over the cockpit (`live_call` of `layouts/talk.json`, see [the talk's layout](layouts-talk.md)) and a room's keys `outline` and, of an actor, `pilot` (see [rooms](rooms.md)), the call `r.pilot_looks` (see [changing the looks later](pilot.md#changing-the-looks-later)), the calls `r.hold` and `r.skipped` (see [rooms](rooms.md#time-and-threads)), [the places of a system's bodies](system-bodies.md) (`bodies/` and `bodies.<id>.place` of an encounter), [the windows of a room](rooms.md#windows) (a set file of `rooms/` of format 4) and the scripts' forms (a page of the kind `"form"`, `starspeed.control_schemes`, `layouts/controls/`, `layouts/control_skins/`, see [forms](controls.md)): a pack with any of these says `format = 7`, as an earlier starspeed refuses or passes over them |
| 8 | lighting (`content/lighting.json`, see [the lighting schema](../schemas/lighting.schema.json)): a pack with the file must say `format = 8`, or `starspeed-pack check` reports it: a starspeed from before leaves the file unread. The file asks for [lighting](lighting.md) (`{}` is the usual look) and may give the strengths `sun`, `shade`, `lamps`, `shine`, `particles` and `shadow_edge`, each a whole number from 0 to 200 in per cent, the way to the sun where a system shows none (`sun_from`) and the models that keep their own light (`own_light`). Also lamps on models (`content/model_looks.json`, see [lighting](lighting.md#lamps)) and particles (`content/particles.json`, see [lighting](lighting.md#particles)), in 3D scenes and [in rooms](rooms.md#particles) (a set file of `rooms/` of format 5) |
| 9 | [textures](textures.md) (`textures/textures.json`, and `texture`, `marks`, `areas` and `same_as` in `content/model_looks.json`): a pack that has them must say `format = 9`, or `starspeed-pack check` reports it: a starspeed from before refuses such looks |
| 10 | the [star map in three dimensions](layouts-chart.md) (`"mode": "space"` in `layouts/chart.json`): a pack that has it must say `format = 10`, or `starspeed-pack check` reports it: a starspeed from before refuses the mode; also with format 10 came [how that map looks](layouts-chart.md#how-the-star-map-looks) (`content/star_map.json`), a mesh's [`smooth`](ship-content.md) and a texture's [`strength`](textures.md) above 100, which `starspeed-pack check` reports in the same way: a starspeed from before refuses the list of meshes, or the looks |
| 11 | sprites [in full colour](sprites.md#a-sprite-in-full-colour) (a sheet of `sprites/` that is an RGB or RGBA PNG, its `dye_mask` and [the cloths of a suit](pilot.md#a-suits-colours) it shows, or an Aseprite file in full colour): a pack that has one must say `format = 11`, or `starspeed-pack check` reports it: a starspeed from before refuses the sprite as its room is entered; also with format 11 came [where a new game starts](#where-a-new-game-starts-rulesnew_gamejson) (`rules/new_game.json`) and `room` among the `checkpoints` of [`rules/saving.json`](saves.md#where-a-game-may-be-saved-rulessavingjson), and [a picture in full colour behind the menus](#the-games-palette) (`full_colour` of `menus.json` and `layouts/window_pages.json`), and [on the chart, in the engine room, in the cockpit and on a form](#the-games-palette), and a form's `picture` item [in full colour](controls.md#pictures-in-full-colour) and the pictures of its skin's parts, and [the sprites of a blow](fight-world.md#sprites-of-a-blow-in-full-colour), and the picture of [a ball](ship-content.md) in full colour with its `ball_night`, and [the terrain of a talk in full colour](layouts-talk.md#a-terrain-in-full-colour) and [the sprites that move in one](layouts-talk.md#what-moves-in-a-terrain), reported in the same way, and the lines of a menu as [buttons](#the-front-end-a-title-menus-and-sequences) (`buttons` of `menus.json`, and `align` of its `lines`), and parts of [see-through glass](lighting.md#glass) (`glass` in `content/model_looks.json`), which a starspeed from before refuses, and [the game's own keys](#the-games-own-keys-bindings) (`[bindings]` of `game.toml`) and [those it shares on purpose](#keys-that-are-shared-on-purpose-shared_keys) (`[shared_keys]`), and [a limit on the scripts](#a-limit-on-the-scripts-script_instructions) (`script_instructions` of `game.toml`), and set files of `rooms/` of format 6 ([the arrow keys that walk](rooms.md#walking-with-the-arrow-keys), the `font` of a room's words, an object that is `scaled`), a caption's `font`, [a room over a room](rooms.md#a-room-over-a-room) (`r.visit`) and [the weapons a game leaves out](#weapons-the-game-leaves-out) (`without` of `rules/fight_shape.json`), reported in the same way; also with format 11 came [the colours file](#the-colours-file-coloursjson) (`colours.json`), which a starspeed from before leaves unread, and [a colour given as red, green and blue or by its name](#how-a-colour-is-given) in menus, layouts, rooms and scripts, which it refuses |
| 12 | pictures [in full colour with no palette picture beside them](ship-content.md#a-cockpit-in-full-colour) in the cockpit (its own, its dials', a craft's panel, the target's bracket) and as [the main picture of any other screen](#the-games-palette), in the frames of [a speaker that is a flip-book](ship-content.md#scenes2dnamejson-a-flip-book-scene), as the `background` of [the pilot's page](pilot.md) and as the `palette` of [a form](controls.md#the-look), and the cockpit's [`glows`](layouts-cockpit.md#glows), and [colours given by name or by red, green and blue](#how-a-colour-is-given) in the cockpit, its radar and `rules/fight_effects.json`: a pack that has one must say `format = 12`, or `starspeed-pack check` reports it: a starspeed from before refuses the pack as it loads. The colours of a form's [single words](controls.md#colours-of-single-words) and its `hold`, and in `layouts/window_pages.json` the window and colours of [the question before leaving](layouts-window-pages.md#the-question-before-leaving) and the `lines` of `menu_controls`, came later under the same format: a starspeed from before refuses the layout, or switches the script off, naming the key it does not know |
| 13 | [what moves in a 3D model](scenes-3d.md#models-that-move): a body's `animate` in `scenes/3d/`, a script's `b:animate`, `b:turn_part`, `b:slide_part`, `s.wait_clip` and `s.wait_part`, the `blend` of each, a timeline's clips of the kinds `animate` and `hold`, a body [`held`](scenes-3d.md#held-by-a-part-of-a-model) by a part of another and `b:follow` with a `part`, `s.wait_mark` and `s.on_mark`, the `clips` that [meshes share](scenes-3d.md#clips-that-several-models-share), the [`marks`](scenes-3d.md#marks-in-a-clip) of clips and the [`expressions` and the `mouth`](scenes-3d.md#faces) of a mesh in `models/<set>.json`, the [`moves`](ship-content.md#what-a-model-does-in-flight-moves) of meshes in flight, with a script's `starspeed.flight` and the event `flight_mark`, a body's `expression`, `b:express`, `b:shape`, a timeline's clips of the kind `express`, the `body` and the `letters_per_second` of `s.say` and `s.choice`, and the [`node`](lighting.md#a-lamp-or-an-emitter-on-a-part) of a lamp or an emitter in `content/model_looks.json`: a pack that has one must say `format = 13`, or `starspeed-pack check` reports it: a starspeed from before refuses the set file or the looks, and stops the scene at the call; [3D models in rooms](rooms.md#3d-models-in-a-room) (a set file of format 7) and the `actions` of a mesh; [speakers that are 3D models](sprites.md#a-speaker-that-is-a-3d-model), and the [`expression`](dialogue-graph.md#the-look-of-the-speaker) of a conversation's state; a script's [`r.action`](rooms.md#the-game), at which a starspeed from before ends the room with an error, reported in the same way; and [data files of the pack's own](#data-files-of-the-packs-own), which a script reads with `starspeed.data`: a starspeed from before has no such call, and switches the script off at it |

A starspeed from before formats existed says `game.toml: there is nothing called 'format'` to a pack that gives the key.
That message means the starspeed is too old for the pack: use a newer one.

## The window and the picture: `[display]`

A pack may say how it is shown, in a table of `game.toml`:

    [display]
    width = 1920         # the reference picture, in pixels: 160 to 7680 (default 320)
    height = 1080        # 160 to 7680 (default 200)
    truecolour = true    # draw in true colour at that picture's size (the default; false: in 256 colours)
    soft_text = true     # blend the edges of the letters of a soft font (default true)
    smooth = true        # the window filters the picture where it scales it (default false)

A game is drawn in true colour whatever its `format`, or with none, and whether or not it says so here;
`truecolour = false` keeps it to 256 colours. Palette pictures are drawn in true colour as they are in 256 colours, and
[palette effects](drawing.md#two-planes) work on them. Only a game on a `module` of the original games is in
256 colours unless it says `truecolour = true`, as true colour does not show those games' models.

Without `[display]` a game's window is the original games': a multiple of 320 by 200 (`--scale`, or Settings, Display,
Window size), and the pack's screens are drawn as many whole pixels to a unit as fit 320 by 200, one at least. With it:

- **The window** shows the reference picture whole, scaled up or down to fit and letterboxed with bars where the
  window's shape is not the picture's, so any window size and shape works. Its size is a percent of the reference
  picture (`video.window_percent` in the settings, 25 to 400; half until the player chooses, so a 1920 by 1080 game
  opens as 960 by 540). Settings, Display, Window size steps through 25, 50, 75, 100, 125, 150, 200, 300 and 400
  percent, up to the largest the display holds. `--scale` and the original games' multiples play no part.
- **`truecolour`** gives the game the truecolour presentation, [drawn as that page says](drawing.md), whose frame is
  `width` by `height` pixels. Each screen is drawn at the whole number of pixels to a unit that fills the frame: a
  screen laid out in a space of 960 by 540 units is drawn 2 pixels to a unit, one in 1920 by 1080 at 1, so both fill
  a frame of 1920 by 1080 and screens of the two sizes may follow one another. (A space that does not divide the
  frame evenly is drawn at the whole pixels that fit, and shows bars round it. The pixels to a unit never go above
  16.) Places, sizes and the pointer are in each screen's own units. A mod may not replace the presentation of a game
  in true colour.
  The meshes a pack lists in `models/<set>.json` are drawn with that presentation: the cockpit draws the ships of a
  fight and the target's display the chosen target on a layer of the frame's pixels that goes over the cockpit's picture
  where the view and the target's display are (and under the sight, the radar and the displays). The models of a pack
  are coloured by the palette of its cockpit's picture, which the indexed models and the fleets without colours of their
  own use.
- **`soft_text`** (default true) says whether a [soft font](drawing.md#fonts) is drawn with blended edges; false draws
  its pixels whole, as a font that is not soft is.
- **`smooth`** (default false) makes the window scale the picture with a linear filter instead of repeating its pixels.
  Shown at half size (the default for a game that names its own picture size), each pixel of the window is then the
  mean of four of the picture's, which is what keeps thin strokes whole; the original games keep their blocks.
- With `truecolour = false` the picture stays the original games' indexed one, shown in the window of this size: the game
  picks what it draws, and the window follows. Only a [room's backdrop in full
  colour](rooms.md#a-backdrop-in-full-colour) and [sprites in full colour](sprites.md#a-sprite-in-full-colour) are shown in
  colours of their own, and in a game that has one of those, [an ending in full
  colour](layouts-ending.md#an-ending-in-full-colour) too.

The original games take none of this: their pictures are the same at every window size.

## A limit on the scripts: `script_instructions`

The engine does not limit how long a script runs: a call into one (a handler, a page, a run of a scene from one wait to
the next) runs until it is done, and the game stands still meanwhile. A pack may set a limit of its own:

    script_instructions = 50000000

- **The unit is Lua instructions**, the steps Lua's own machine takes: a turn of a short loop is some two to five of them,
  and a usual computer runs a few hundred million in a second, so that this example is some tenths of a second. It is not
  a time. A limit in seconds would end a script in one place on a fast computer and in another on a slow or a busy
  one: a recording would then not play the same twice, nor on two machines. A count of instructions ends a call at the
  same place everywhere.
- It is a whole number, 10000 or more, and the count is looked at every 1000. Leave the key out for no limit.
- It holds for each call by itself, from nothing: for the game's script, the mods it bundles and the player's mods over
  it, as they load and as they are called. In a [room](rooms.md), what all its threads and handlers run in one tick
  counts as one call.
- A call that runs past it ends in an error that `pcall` does not catch. The log says `the call ran too long: past the
  50000000 instructions the game lets one call run`; the mod is switched off, or the scene or the room ends, as after
  any other error, and the game goes on. While the game loads, the error stops the launcher.
- What Lua's own functions do is counted as [the modding guide](../README.md) says: the long loops of `table` and
  `string.rep` are, matching a pattern is not.
- A pack that has the key says `format = 11`. `starspeed-pack check` reports one that does not, and a number that is not
  one.

A recording made of a pack plays the same only while the pack's limit stays as it was, as with any other change to the
pack.

## The game's own keys: `[bindings]`

A pack may say which keys and buttons work the program's actions in its game, in a table of `game.toml` that has the
form of the settings file's (see [the controls](../../controls.md), which lists the actions, their default keys and how
a key is written):

    [bindings]
    "flight.heave_up" = ["key:w", "pad:dpad_up"]
    "flight.heave_down" = ["key:s", "pad:dpad_down"]
    "flight.sway_left" = ["key:a"]
    "flight.sway_right" = ["key:d"]
    "flight.spindrive" = ["key:j"]     # S was its key: moved
    "flight.airplane" = []             # A with Alt was its key: it has none

- The list takes the place of the action's default keys, all of them; an action that is not named keeps its own. An
  empty list leaves the action without a key until the player gives it one. The menus alone always keep the left click
  that chooses (`ui.select`), and the right click and Escape that go back (`ui.back`).
- They are defaults: what the player chose in the settings goes over them, for this game as for every other, and
  restoring the defaults in the Settings comes back to them.
- The maneuvering thrusters (`flight.sway_...`, `flight.heave_...`, `flight.surge_...` and `flight.roll_...`) have no
  keys until a game or the player gives them some, so a pack whose ship has
  [thrusters](fight-world.md#maneuvering-thrusters) gives them here. Several letters are taken: S is the spindrive, E
  the engine room, F the fighter, R the recall, and A and D with Alt held the airplane steering and the detail. Move or
  clear those whose key you want.
- A key of the game's own script (`register_action`) is given in the script, not here.
- A pack that has the table says `format = 11`. `starspeed-pack check` reports one that does not, and warns of an action
  there is none of, a code that is not written as the controls say (a key's name in lower case, with `_` for a space; a
  gamepad's or the mouse's button by its name there), and two actions used on the same screen that share a
  key because of the table. The game starts all the same, without the entries it cannot use.

### Keys that are shared on purpose: `[shared_keys]`

Where two actions used on the same screen have the same key, the game says so as it starts, and so does
`starspeed-pack check`: `key:tab is bound to both room.act and room.next`. Both actions hear the key. A pack that means
it so says which actions share which key, in a table of `game.toml`:

    [bindings]
    "room.act" = ["key:tab", "key:return", "mouse:left"]

    [shared_keys]
    "key:tab" = ["room.act", "room.next"]

- Each key or button has a list of two actions or more, the program's or those a script registers
  (`mod.<id>.<action>`). Nothing is said of that key on any two of them. Every other sharing is told as before, that of
  the same two actions on another key among them, and so what a player's own choice of keys brings.
- It only silences the warning: it gives no action a key.
- A pack that has the table says `format = 11`. `starspeed-pack check` reports one that does not, and warns of an action
  in a list that does not have the key.

## A game's own module, script and mods

`module` names the module the game runs on besides the common one. `starspeed.common` (the default) brings the
pack's own front end, described below. Another name must be of a built-in module the program lists as one a game
may run on; any other name stops the launcher with a message that names `game.toml` and the names it may take. A
game's own module does not get the pack's front end unless it brings it (it can call the pack module's
`load_module`).

`script` names a Lua file inside the pack. It runs as a mod that belongs to the game: its id is the pack's `id`,
it is always on, and it is loaded before the game's bundled mods and the player's. It has the same functions as any
Lua mod's script (see [the modding guide](../README.md)) and is told it is experimental, so the notices that
tell a mod to say so are not given. The file must be inside the pack (no `..`, no drive, no absolute path, a name
that ends in `.lua`); a name that is not stops the launcher. The script's files are the game's own, so the pack's
directory is not mounted a second time over itself. A saved game does not list the script among the mods.

Every `.lua` file of the pack's `scripts/studio/` (where [starspeed-studio](studio.md) writes its scenes) is part of
that script too, with no line of the pack's naming it: after `script` has run, each is required as
`scripts.studio.<name>`, in the order of the names' bytes, and one the script has required already is not run again.
Its `scripts/movements/`, which registers [movements](scenes-3d.md#movements-and-timelines), is loaded the same way,
before them. A pack with such files needs no `script`. A file's name is of letters, digits, `_` and `-` (with `.lua`); hidden
files and folders within it are left alone. A pack without the folder loads as before.

`mods` lists directories of the pack (at most 16), each with a `mod.toml` (of any kind of mod). They are mounted
over the pack's files and enabled at launch whatever the player's settings enable, and each is listed at launch as
the game's (`mod: <id> (the game's)`). Their ids may not be the pack's `id` or another mod's. A saved game lists
them with their versions, as it lists the player's mods. They load before the player's mods, in the order of
their dependencies and then of their ids; a bundled mod that needs a module the game does not run is left out
and the launcher says so.

## The game's own data files

*Experimental.* A pack brings its own species, clusters, who is met, prices and rules as files at its top, whichever
module it runs on, so a game of files alone needs no code and no change to the program:

| File | What it gives |
|---|---|
| `species.json` | the game's species: a species' `number` (from 2; 1 is the player's people), its `name` and its traits, as [a mod's `species.json`](README.md) gives the fields of a species (here the file gives them whole, since the game has none before it) |
| `clusters.json` | the clusters' own data (their events, the rule for a species a cluster does not list, their names on the menus), by `number`; the clusters' systems are in `clusters/<n>.json` |
| `encounters.json` | who is met on a journey, by cluster |
| `prices.json` | what each species charges and pays, by the species' `name` in `species.json`; a price names an item of the game's [list of items](items.md). Its `systems` changes prices at [single systems](#prices-of-a-single-system) |
| `talk_prices.json` | the special rows a conversation's offer opens the trade page with ([the schema](../schemas/talk_prices.schema.json)) |
| `game.json` | the rules, talk and front options of the game (`rules`, `talk`, `fights`, `front`, `program`) |

A conversation that opens a trade table by name (`trade_special:<name>`) must name a table of `talk_prices.json`: for a
pack on the common module, the launcher otherwise stops, naming the conversation's file and the table.

The launcher reads them with the pack's other data, in this order and after `rules/numbers.json`, `rules/items.json`,
`rules/species_fields.json` and `rules/systems.json` (the species and the prices name what those give): `species.json`,
`clusters.json`, `encounters.json`, `prices.json`, `talk_prices.json`, `game.json`. Their keys and
ranges are in the schemas ([species](../schemas/species.schema.json), [clusters](../schemas/clusters.schema.json),
[encounters](../schemas/encounters.schema.json), [prices](../schemas/prices.schema.json),
[talk prices](../schemas/talk_prices.schema.json), [rules](../schemas/game_data.schema.json)). Each goes through the reader a mod's
file does, so a fault stops the launcher with a message that names the file and the key (`prices.json: "sells" has no
item 'pepper'`). A file the pack leaves out changes nothing: a game without `prices.json` trades at the program's
prices, and one without `game.json` keeps the program's rules. The files of the pack itself count, not a mod's copy over
them. The pack's own script and the mods it bundles, and the player's mods, change this data afterwards, as they change
any game's. The names the data gives (a species' fight or handler, say) must be known to the program, which is told as
the game loads.

**A pack that names a module of the program** (`module = "starspeed.long_ebb"`, say) is read the same way: the files it
has are the game's data. A module may ship a copy of such a file of its own; it stands in only where the pack has no
file of that name, and the launcher then says so (`the pack has no prices.json, so the program's own copy of that file is
used`), as does `starspeed-pack check`. A file that is there and is wrong always stops the launcher with its name: the module's copy never takes its
place. So a changed price or a changed chance of an attack takes effect the next time the game is started, with no new
build of the program.

### Prices of a single system

`prices.json` may say under `systems` what single systems change in the prices of the people who trade there:

```json
{
  "species": {"wardens": {"sells": {"fuel": 2, "cell": 6}, "buys": {"scrap": 5}}},
  "systems": {
    "Ashgate": {"change": {"buys": {"scrap": 1}}, "price": {"sells": {"probe": 3}}}
  }
}
```

- `change` is added to the people's price (a number below 0 lowers it), so it stays right when the people's list is
  changed. The price comes out as 1 at the least and 127 at the most. It does nothing to an item the people do not trade
  on that side.
- `price` is the price itself, from 0 to 127. With 0 the item is not traded at this system, and with a price a system
  can sell or buy what its people do not trade elsewhere.
- One item has a `change` or a `price` on one side, not both.
- A system is named as its cluster file names it; capital letters do not count. A name no system has is refused.

The order is: the people's list (with what a conversation has changed in it), then the system's changes, then the game's
own price rule or script, then the special table a conversation opens. The changes hold for whoever trades there while
the ship is at the system. A fleet met on a journey trades at its people's list. The changes are not kept in saved games:
they are worked out as the trading page opens, so they reach games already begun. A mod's `prices.json` may give
`systems` too: what it gives for a system stands in place of what the pack gives for that system.

`starspeed-pack check` reads and judges these files as the launcher does, loads the game's modules over them, and tells
besides when a system of `clusters/<n>.json` names a species that `species.json` lacks (0 is no one, 1 the player's
people).

## What a game outside the program can and cannot do

A game kept outside the program's repository is a pack that the program is given with `--data <pack>`. What it can do
depends on what it is made of. There are three levels. Each asks for more of the program than the one before.

**With files alone** (a pack on the common module: no `module` key, or `module = "starspeed.common"`), a game can
have its own:

- items, numbers, species, clusters and systems (`rules/items.json`, `rules/numbers.json`, `species.json`,
  `clusters.json` and `clusters/<n>.json`, `rules/systems.json`, `rules/species_fields.json`), who is met
  (`encounters.json`), prices and talk prices (`prices.json`, `talk_prices.json`) and the rule switches of `game.json`
  (see [the game's own data files](#the-games-own-data-files));
- fight numbers, the ship and where it may be saved (`rules/fight*.json`, `rules/ship.json`, `rules/saving.json`); the
  fight numbers are only used by a game that has `fights`, which needs a script (below);
- words, conversations (`dialog/`), fonts, pictures, scenes, sounds, menus and sequences, and the display;
- the layouts of the pages it gives: the chart, the cockpit, the engine room, the ending, the system view, the talk,
  the trade page and the window pages (see [the files a pack holds](#what-a-packs-files-hold), and
  [the ending](layouts-ending.md) for what an ending needs);
- which parts of the campaign it has (`subsystems`), the mods it bundles (`mods`) and the pack format it needs
  (`format`).

Such a game plays by the original games' rules, set by those numbers and switches. Its screens are made from its
files, except that the talk and the trading page have a plain page of the game's own when the pack gives no layout.
`starspeed-pack check` judges the files (see [the pack tool](pack-tool.md)) and `starspeed --data <pack> --walk` makes
every screen it can and says which it cannot.

What files alone cannot do is fight. A game with `fights` in `subsystems` (the cockpit, the flown fight, the practice
fights) needs, for each species that is fought, a Lua `species_maker` that sets up the enemy ships and thinks for them. The ships'
numbers and fleets may be in a [data file](#the-ships-of-other-peoples), but it takes a script to fly them, so a pack with
`fights` and no script has fights nothing can start.
A game that must be made of files with no Lua is a game of the chart, travel, trade, talks, mining and an ending
(copy [`packs/examples/small-trade`](../../../packs/examples/small-trade/README.md)). To make a game that flies, copy
[`packs/examples/small-flight`](../../../packs/examples/small-flight/README.md) instead; for one of rooms the player
points into, [`packs/examples/small-rooms`](../../../packs/examples/small-rooms/README.md) ([sprites and
rooms](sprites-and-rooms.md)).

**With a Lua script** (`script` in `game.toml`, or a bundled mod of kind `lua`) it can also:

- override the rules of [the table of overrides](../README.md#overriding-rules): the cost of a leg, a journey's legs,
  encounters, who attacks, prices, what a trade accepts, the damage unit, what a hit does, mining, where the game ends,
  a conversation's actions and inserted words, and what happens when a leg is flown, a system is reached or a fight
  is won;
- handle the actions of its conversations, register keys, show [pages](README.md#pages) and menu lines, and listen to
  [events](../README.md#events);
- give a species' ships their own way of thinking and setting up a fight (`species`,
  `species_maker`). With the ship and the cockpit of the files above that is a game that flies and
  fights with no C++: see
  [`packs/examples/small-flight`](../../../packs/examples/small-flight/README.md).

A script cannot add a species or a cluster (the files do that), and it cannot replace what the table has no
override for. Among those are the ship's rules, the game's flow, the pages of the port (title, Pause, Settings, file
dialog) and the game's pages, which have no override at all, and parts of other rules, such as the ending's outcome
and what a hit does to the ship's systems. It has no files, programs or network (see
[the sandbox](../README.md#the-sandbox)). Its pages are shown in the cockpit's dark view.

**Only with a C++ module built into the program** can a game:

- have a module of its own, which brings what no script can: replacing a rule that has no Lua override, or the whole
  of the originals' rules. `module` in `game.toml` must name the common module or a module the program lists for packs.
  Today that is `starspeed.long_ebb`; any other name stops the launcher, which says which names are allowed.
- set `own_rules = true`. Every rule of the originals that the game reaches then stops the program unless the module
  has replaced it (`campaign::inherited_rules()` lists those left, [see above](#rule-numbers-and-own-rules)). A script
  can replace only some of them, so a game with its own rules needs a module as well. Without one, a pack that gives
  the files `own_rules` asks for stops at the first original rule it reaches, with
  `the game has its own rules, but has not replaced the rule "species_rules" of the original games`.

To add a module, the module's sources are written and two files of the program are changed:
`games/builtin_modules.cpp` (one more entry in its table, with `for_packs` true so that a pack may name it) and
`games/CMakeLists.txt` (a library of the module's sources, as `starspeed_game_long_ebb`, linked by `starspeed_game_modules`
and given the wide layer in `cmake/layers.cmake`). The program is then built again.
That makes the game part of the program, not a game outside it. A game that is to stay outside the program must stay
within files and a script.

## Rule numbers and own rules

`rules/numbers.json` gives the sizes the program used to fix. A number the file leaves out is the original games'.

| Key | What it sets | Original games | Range |
|---|---|---|---|
| `tank` | fuel in a full tank: the level a deal for fuel fills to, a species offers fuel only below it, and a new ship, a refit and a base won start with it; the cockpit's gauge shows the tank full whatever its size | 500 | 1 to 32767 |
| `craft_store` | launched craft a new or refitted ship carries | 10 | 0 to 32767 |
| `component_places`, `resource_places` | places a side has on the trade table for components and for resources (the trade page is laid out for 12 and 8, so these are at most that) | 12 and 8 | 1 to 12 and 1 to 8 |
| `starting_pods` | mining pods a new ship has, and a refit fills | 3 | 0 to 32767 |

The file is refused, naming it and the key, if it is not a JSON object, holds a key that is not in the table, a value that
is not a whole number in its range, or no key at all. Only the pack's own file counts: a mod cannot change the numbers.

`own_rules = true` in `game.toml` says the game has rules of its own. The launcher then refuses the game unless
`rules/numbers.json` gives every one of the five numbers, `rules/items.json` gives its list of items, and `rules/species_fields.json` and `rules/systems.json` exist. Every rule of the original games that the program installs
(travel, trading, combat, fights, mining, endings, the game's flow, the species' standings and talks, the world's
events, and the pages: status, ending, port pages, menu lines and page keys) stops the program, with an error naming the
rule and saying the game has not replaced it, as soon as the game reaches it. A module replaces a rule by decorating its
service and never calling what it wraps; one that calls it reaches the original. `campaign::inherited_rules()` lists, by
name, the rules a started game still has as the originals', which is empty once a game has replaced them all.

The launcher also refuses a game with `own_rules = true` whose own `layouts/talk.json` does not give the translator's
`choices` and `buttons` (the places of its panel; see [the conversation's layout](layouts-talk.md)), or whose own
`layouts/ending.json` declares an outcome that is not an object with a `name` (the endings are declared by name; see
[the ending's layout](layouts-ending.md)).

## Species and their fields

*Experimental.* The original games keep each alien species in a record of 29 bytes with a row of 23 counters, the
aliens numbered from 2, the player's people 1; a pack without `rules/species_fields.json` has those. The pack's own
`species.json` (a pack on the common module has one: see [the game's own data files](#the-games-own-data-files); a pack
on a module of the program has that module's species) may name a record's bytes by position (`offset`, the keys of
`starting_record`) or by the name the original games give them (`standing` at 1, `treaty` at 8, `met` at 10 and so on)
with `field`.

`rules/species_fields.json` ([schema](../schemas/species_fields.schema.json)) describes a game's own instead:

    {"aliens": 3,
     "fields": {"grievance": {"min": 0, "max": 24}, "treaty": {"min": 0, "max": 1}}}

| Key | What it sets | Range |
|---|---|---|
| `aliens` | how many aliens the game has room for; they are numbered from 2, so no species may have a number past `aliens + 1` (the original games' room is 29) | 1 to 64 |
| `fields` | what each alien keeps about itself, by name (small letters, digits and underscores), each with the `min` and `max` of the whole numbers it may hold | 1 to 64 fields, each bound from -32768 to 32767 |
| `saved_variables` | optional: the variables the conversations keep that an original saved game holds in a field of its own (`byte_b`, `byte_e`, `byte_f`, `long_h`, `long_a`), by field | |

A game with this file has no records, rows or positions: a field is the variable `species.<number>.<name>`.
`species.json` then names the fields (`"field": "grievance"` in an attack rule of `what` `standing`, and the keys of
`starting_record`) and may not use offsets; an attack rule compares the field as the whole number it holds, and every
value it gives is refused if it lies outside the field's range. The file is read before the species and only from
the pack itself, so a mod cannot change it. A file that is not an object, has a key that is not in the table, a
value that is not a whole number in its range, a `min` above a `max`, a bad name or no field is refused, naming
the file and the place. With `own_rules = true` the launcher also refuses a game that gives no such file.

A conversation holds each species' field called `standing` to the range the game gives it, as a talk opens and as it
ends (the original games' records are held to 1 to 24, which a game of its own fields no longer is: a standing with
`"min": 0` may be 0).

## Systems and their deposits

*Experimental.* The original games' systems have eleven places for deposits, written out in the cluster file whether
used or not, each of one of five kinds by number (0 to 4); a pack without `rules/systems.json` has those, and its
cluster files keep the form above.

`rules/systems.json` ([schema](../schemas/systems.schema.json)) describes a game's own:

    {"places": 3,
     "kinds": [{"name": "ice", "yields": "ballast_ice"}, {"name": "dust"}],
     "fields": {"drowns_on": {"min": 0, "max": 60}}}

| Key | What it sets | Range |
|---|---|---|
| `places` | the most deposits a system may have | 0 to 32 |
| `kinds` | the kinds of deposit, in order; each has a `name` (small letters, digits and underscores) and may have `yields`, the id of the item a pod of it gives (kept as written; the hold's own resources are the original games') | 1 to 16 kinds |
| `fields` | optional: what a system keeps about itself, by name, each with a `min` and `max` | up to 16 fields, each bound from -32768 to 32767 |

A cluster file of a game with this file gives each system's `deposits` as a list of at most `places`, each
`{"type": "<a kind's name>", "mined": true or false}`, and its `fields` as an object of whole numbers within the
ranges the game gave (one left out is 0, or the nearest its range holds); a numbered `type` or a `null` place is refused.
The ship's mining hold keeps one stock for each kind. The file is read only from the pack itself, so a mod cannot
change it; a file that is not an object, has a key that is not in the table, a bad name or number, or a `min` above a
`max` is refused, naming the file and the place. With `own_rules = true` the launcher also refuses a game that gives
no such file.

### A system's id, and systems taken out

*Experimental.* Other files find a system by its name: its look in `content/cockpit.json`, its docking ports, its own
prices, its encounters, its picture. A system of `clusters/<n>.json` may have three more keys:

    {"name": "Far Reach", "id": "Harbour", "position": [10, 20, 0]}
    {"name": "Margin", "position": [95, 70, 10], "retired": true}

| Key | What it does |
|---|---|
| `id` | what other files and `starspeed.system` find the system by, in place of its name. The `name` is then only what is shown, and can be changed freely. Large and small letters count the same, except in an encounter's `at`, which is spelled as here. No other system of the cluster may be found by the same name. A saved game keeps it |
| `formerly` | a list of names the system was shown by before, as `["Harbour"]`. A game saved while the system had such a name and no `id` still finds its look, its prices and its docking places. The studio's `system.rename` adds the old name where it is needed; add it yourself when you change by hand the name of a system that had no `id` from the beginning |
| `retired` | `true`: new games do not have the system. Games already begun keep it, so what other files say of it stays in the pack |

A system's number is its place in the list, from 0, and saved games, events and scripts go by it. So a system is not
deleted from the list, which would change the number of each one after it: it is `retired`, and the others keep theirs.
A new one goes to the end. The first system, where a game begins, cannot be retired.

A system that a game renames as it goes on (a colony founded, a world taken) is found by its new name from then on.
A starspeed from before these three keys refuses a cluster file that has them.

## Fight numbers

*Experimental.* `rules/fight.json` gives the numbers a fight is made of that the program used to fix: how the player's ship and the craft it
launches are made (sizes, hulls, speeds, turn rates, how far under the ship they leave from), the escape pod and the probe,
the main gun, the cannon and the blasters (damage, speed, size, how long a bolt lives, how far it is aimed), what a
collision costs, how far a craft may stray, how far a ship sees and flees, the warning before an attack, the demand's
counts and clocks, the score and salvage a fight gives, the length of the slow beat, and the seven `meeting_` numbers of a fleet met on a journey that may be flown
(`meeting_still_frames`, `meeting_still_speed`, `meeting_approach_gain`, `meeting_approach_frames` and `meeting_max_frames`: the original games'
are 0, 0, 0, 30 and 0, which leave the fixed hold; see [the species' `hailable` and `warrior`](README.md); and
`meeting_warn_frames` and `meeting_engage_frames`, 150 and 45, read only by a game with the rule `meetings_warn_first` (a game with own rules may leave both out): how long the
warning in the drive lasts and the frame of it a fleet that attacks engages at), and `fighter_launch_in_hail` (0 or 1, original games 0: 1 lets the
fighter craft be launched and flown while a fleet hails the ship or a treaty holds, where the lance and the missiles are still refused), and the two of the
blaster turret, `turret_guided_launch` (0 or 1, original games 0: 1 lets a guided missile be launched at the chosen target from the turret's view) and
`turret_sight_range` (original games 0, which is `bolt_range`: how near a thing ahead must be for the sight's box in that view), and the two of a flown
craft's blasters, `blaster_life_extra` (original games 0: ticks added to a frame's for their bolts to live) and `blaster_sight_range` (original games 0, which
is `bolt_range`: the sight's box in the view of a craft that has blasters). A number the file leaves out is the
original games'; the schema lists every key with its range and the original games' value. A number counted in ticks is
multiplied by the ticks of a frame, as the program does.

The file is refused, naming it and the key, if it is not a JSON object, holds a key that is not in the schema, a value that is
not a whole number in its range, or no key at all (`demand_spread_mask` must also be one less than a power of two). Only the
pack's own file counts: a mod cannot change the numbers. A game with `own_rules = true` that gives the file gives every
number of it; a game that gives none is listed by `campaign::inherited_rules()` as still having the originals' (as
`fight_numbers`).

## Meetings on a journey

*Experimental.* A pack on the common module meets fleets on its journeys by the engine's own
flow, with no Lua. The rule `journey_meetings` in `game.json` turns it on or off: on by default
for such a pack, off in the original games, which keep their own meeting.

The flow needs a table for the cluster in `encounters.json` (see
[the game's own data files](#the-games-own-data-files)) and species whose `fight` it can open.
A pack that gives no table meets nobody; a pack without fights has nothing to ambush with.

The flow:

1. The journey is cut into equal legs of at most `leg_length` units. Nothing is rolled after
   the last leg: the ship arrives.
2. After every other leg the program rolls the chance, from the table's data alone: one in
   `meet_one_in`, or `meet_percent` in a hundred. The rules (the hook `travel.roll_encounter`,
   below) are asked after it and are told whether it passed (`met`). No: the next leg, unless a
   rule meets someone whatever the chance says (a gauntlet, a people sent after the ship).
3. Yes: the encounter roll, made once. It picks the species from the table. Not met: a species
   the ship has a treaty with, one with no system left (a species none of whose systems is on the
   chart, one that never had a system as well: give a species that ambushes ships a system, a lair,
   even if `takes_no_system` says it cannot be taken), one marked `never_met_on_journeys`, and one
   whose range's `when` fails. No species means no meeting: the next leg. (A game that
   cannot fly a fight at all, with no `fights` subsystem or no cockpit, meets no one: there
   would be nothing to ambush it with and no cockpit to meet it in.)
4. Then the attack decision, made once, by the species' `attacks` rule for the cluster, and
   kept for the whole meeting.
5. The ship stays in the drive. The meeting is in warp: the drive view stays up, the stars rush
   on at the drive's speed, the species' `passing` line is up, the klaxon sounds once a second,
   and the target's display shows one of the fleet's ships turning, at every graphics detail (the
   rule `meeting_scanner_off` in `game.json` turns that off). The ship is not flown in warp; the
   pause menu and the save and load keys answer, so the meeting never blocks them; its time
   (below) stands still only for the pause menu. The chart
   opens too, to read the fuel and the distances (it does not save: a save there would lose the
   journey and the meeting, so the pause menu and the file keys of the cockpit are the ways to
   save in a meeting), and the meeting's time goes on under it, but every journey chosen on it, the plain
   spindrive and the emergency one, is refused with the line `fleet_near` ("A fleet is near.",
   `content/fight_words.json`) and changes nothing, not even the journey's destination. The ship
   drops out of warp only for the two things below: there is no other way out of the meeting.
6. The hail has a key of its own, O, and the gamepad's right shoulder button (the action `flight.hail`; rebindable in Settings,
   Controls). It is by radio and costs nothing, ever: no buoy, whatever `probe_item` in
   `rules/fight_shape.json` and the rules `warning_probe_spends` and `probes_always_spend` say.
   The hail buoys are for probing the properties of a system, which is the probe key (P): a probe
   spends a buoy and brings up the system's page, and in a meeting P does nothing (no probe is sent
   from the drive). A hail is made once: pressing O again does nothing more, and a save keeps that
   it was made.
7. A hail is answered, and then and only then the ship drops out of warp, when the fleet decided
   not to attack, has a conversation (a species that is not `hailable` has none to open), and
   the rules say it answers (the hook `travel.answers_hail`, below). Its conversation opens and the
   talk's own result decides: if it ends with `hostile = 2` the fight opens; otherwise the journey
   goes on in warp, from the next leg. Any other hail, whether the fleet has no conversation, the
   hook says no, the species cannot be hailed, or the fleet decided to attack and ignores it
   (unless the hook says it answers), is not answered: the console says the no-reply line
   (`hail_no_reply`, "No reply to the hail."; the probe's own line is `probe_no_reply`), the
   ship stays in warp, nothing is spent, and
   the meeting carries on to its end. The line goes after a few seconds and the fleet's own line
   comes back.
8. When `meeting_seconds` have run in warp, a fleet that did not decide to attack lets the ship
   go and one that did opens its fight, an ambush: the ship drops out of warp into it, the fleet
   in view from the drop-out. The time is counted from the meeting's start, whatever was done in
   it (a hail at the ninth second still has the ambush at the tenth). The time stands still
   only while the pause menu is open (the Settings opened from it too): any other screen over the
   meeting, the chart, a save or load dialog or a page of the game's own, leaves it running, and
   on coming back the seconds that went by are counted, so a meeting that ran out under the chart
   ends as the screen is left (its let-go or its ambush, as the fleet decided when the meeting
   began). The meeting ends in the
   step that runs its last frame, and a hail pressed in that very step is read in it: a fleet
   that answers still answers (its talk opens in place of the let-go); any other hail gets the
   no-reply line and the let-go or the ambush comes as it was to.
9. After a let-go, or a talk that ends in peace, the drive view carries on for the legs that are
   left (with its hum, the stars rushing, for the time of those legs: the journey's whole rush
   shared out among its legs), further meetings being rolled at each leg end as before, and the
   ship arrives at the end of it. A meeting adds no time and no fuel to a journey: each leg is
   paid for once, as it is flown.

In short: the ship is in warp, the drive view up, until a hail is answered (its talk), or the
time ends in an ambush; a let-go or a peaceful talk puts it back in warp for the rest of the
journey.

### The numbers

All are in `encounters.json`, by cluster.

| Key | Meaning | Default |
|---|---|---|
| `leg_length` | units in a leg | 60 |
| `meet_one_in` | one leg in this many meets | one of these two is needed |
| `meet_percent` | or this many in a hundred (1 to 100) | |
| `meeting_seconds` | seconds before the meeting ends (1 to 600) | 10 |
| `pick_modulus`, `ranges`, `near_from`, `near_radius`, `default_species` | the pick | needed |

With no table for the cluster nobody is met and the legs are the program's own.
The flow's legs are these equal legs; the `travel.legs` hook is not asked for them.

### Node: the encounter roll (who is met)

Data. Each entry of `ranges` may have a `when`, an attack rule (below), tested for the species
after the pick:

    {"clusters": {"1": {"meet_percent": 33, "pick_modulus": 8, "near_from": 7,
      "near_radius": 60,
      "ranges": [{"low": 0, "high": 4, "species": 4},
                 {"low": 4, "high": 7, "species": 3,
                  "when": {"what": "standing", "field": "standing", "test": "at_least",
                           "value": 5, "chance": {"percent": 50}}}]}}}

The species 4 are met on picks 0 to 3. The species 3 are met on picks 4 to 6, but only when
their standing is 5 or more, and then half the time. A pick whose `when` fails meets nobody.
Default with no data: nobody is met.

The table roll honours treaties (a species the ship has a treaty with is not met) and the
species that have no system left. A hook is not bound by them: one that answers a species
itself (a gauntlet, a people sent after the ship, `forced`) meets it whatever the table, the
chance, a treaty or a system left say, and the program does not check the answer against them.

Hook `travel.roll_encounter`. Input: `cluster`, `position`, `systems` (each `x`, `y`, `z`,
`species`, `lives`, `number`), `treaties`, `forced`, and `met`: whether the leg's chance passed (the
program rolls it from `meet_one_in` or `meet_percent` before the hook is asked, so the chance is
plain data and a hook does not have to own it; the hook is asked even when it failed). Output:
`species` (-1 for nobody), `level` (0 to 3) and `forced`. `base(args)` is the table roll above,
which meets no one when `met` is false; a hook that wants "always meet" ignores `met` and answers
a species itself. Default: the table roll. (A leg's chance draws one number, and the pick one
more when it passes; a hook that answers before `base` leaves the pick undrawn. The chance is
drawn as a 15-bit number modulo 100 for `meet_percent`, which is a very slight bias, 68 numbers
in 32768 being one more likely, and is not changed.)

### Node: the attack decision

Data. The species' `attacks` entry for the cluster in `species.json`:

- `{"what": "always"}` or `{"what": "never"}`;
- `{"what": "chance", "chance": ...}`;
- `{"what": "standing", "field": ..., "test": ..., "value": ..., "chance": ...}`.

A `chance` is `{"mask": 1, "accept": [0]}` (the bits of a random number under the mask must be
one of `accept`) or `{"percent": 30}` (30 times in a hundred). Example:

    "attacks": {"1": {"what": "standing", "field": "standing", "test": "at_least", "value": 20}}

The species attacks when its standing is 20 or more. Default with no entry, in this flow: a
chance of 25 percent (`{"chance": {"percent": 25}}`), the same as a species whose cluster
gives no rule for those without one. The cluster's rule for species that have none of their
own is `unlisted_attacks` in `clusters.json`, an attack rule as above:

    {"clusters": [{"number": 1, "unlisted_attacks": {"what": "never"}}]}

A rule you give, in either place, is used as it is; the 25 percent is only for a pack that
gives neither. (The original games, which do not use this flow, keep their own default: a
species with no rule attacks.)

Hook `travel.attacks`. Input: `cluster`, `species`. Output: `attacks`. `base(args)` is the rule
above. Default: the rule. The answer is final: the program does not check it against the
species' rule or a treaty.

### Node: whether the hail is answered

Hook `travel.answers_hail`. Input: `cluster`, `species`, `attacks` (the decision above).
Output: `answers`. Default: it answers if it does not attack. What the talk then decides is the
conversation's own, by its menus and the game's rules (`hostile = 2` is a fight). A game that
wants a talk with a fleet that attacks answers true here. A hail that is not answered (no, or no
conversation to open, or a species that is not `hailable`) leaves the ship in warp, and the
meeting goes on to its end: a fleet that did not decide to attack lets the ship go, one that
did ambushes it. The hook is asked once for each hail (a hail is made once in a meeting). The
hail is free: it is not a probe.

### Node: the time

Data: `meeting_seconds`. Hook `travel.meeting_seconds`. Input: `cluster`, `species`, `seconds`
(the cluster's number). Output: `seconds`, 1 to 600. Default: the cluster's number. The hook is
asked once for each meeting, as the meeting begins, and what it said is kept for the meeting
(a save keeps it too, so a hook that does not answer the same each time cannot change a meeting
that is on). The number in `encounters.json` is held to the same range, 1 to 600; a file that
gives another is refused.

Every hook is an override as in [Overriding rules](../README.md#overriding-rules). A save made
in a meeting keeps how far it has run, how long it lasts, whether a hail has been made and whether
the fleet is to attack; a load is in warp, with the meeting as far run.

### Hailing at a system

In a pack on the flow, O away from a meeting (a cockpit at a system, nothing hostile) is the same
radio hail: free, it opens the conversation with the people of the system the ship is at, as the
probe does in the original games, and with no one to answer the console says the hail's no-reply
line (`hail_no_reply`).
It does not show the system's page: that is the probe's (P), which spends a buoy. In a game
without the flow, O does nothing.

## Fight shape

*Experimental.* `rules/fight_shape.json` gives the shape of a fight: `objects`, the places in the table of objects (3 to
64; the original games' is 30, the first two are always the player's, and the third is read by the species' fights; the
Lua `fight.size` reports it), and `launch_types`, one to three kinds of launched craft, each with `damage`, `parts`,
`guidance` and `speed`, in the order of the keys that choose them. A pack with `fights` and `ship`
must give at least one kind, even if the ship never launches it: the program has no table of weapons
without it and makes no fight, and `starspeed-pack check` says so. A part the file leaves out is the
original games'. A
kind of craft may also give `launch_at`, three whole numbers (-4000 to 4000) for where it starts relative to the ship's
centre, in the ship's own axes and units (x across, y ahead, z up, as in `content/hit_boxes.json`): the craft is turned
with the ship and starts there, so a bay on the ship's keel can launch its own craft; it keeps the ship's heading and
its view. The pack must keep the place clear of the ship's boxes: the engine does not check it. In the wide fight a kind
may also give `eject_frames` and `eject_speed` (whole numbers, 0 to 1000 and 0 to 255; both 0 when left out): the craft is
pushed out of its bay, so for that many frames its drive is off and its steering locked and it goes on with a push of that
speed (in speed units) straight down in the ship's own frame, plus the ship's velocity where the pack's `shots_inherit_velocity` is 1, then its drive lights and it
is flown as any craft is, from a speed of 0 up to its own. With `eject_release_frames` too (0 to 1000, 0 when left out) the push's drift is then taken back in that many equal steps, one a frame, so that the craft goes where its nose points (relative to the ship's way at the launch) instead of off it by the angle of the push. Without them it flies from the first frame. In the wide fight a kind may give `top_speed` and `accel` together (1 to 2000): it leaves at `speed` (which is what the ship's recoil is of) and its drive then adds `accel` speed units a frame up to `top_speed`, which must not be below `speed`; not for a kind with `eject_frames`. It may give a `turn_rate` (1 to 65535, instead of the fight number `missile_turn_rate`) and, for a kind that homes, a `turn_gain` (1 to 64, 1 when left out): how many times what is left to turn it asks for each frame, within its turn rate. A frame takes a fifteenth of what is asked, so with a gain of 1 it closes on its mark slowly however fast it may turn, and with 15 it turns all the way that its rate allows. With `steer_after` (0 to 1000, 0 when left out) a kind that homes flies straight on for that many frames before it steers, so that it is clear of the ship it left before it turns. In the wide fight a kind may give a `missile_mass` (1 to 1000000) of its own in place of the fight world's, in the same thousandths of a mass unit: the ship's recoil at the launch, the craft's bumps, its strike and blasts use it. In the wide fight a kind may give a `model` (0 to 127, a mesh of the player's side's `models/ships.json`; it must be one of them where the pack has the file) that it is drawn as and tested with, instead of the one missile model every craft that does damage has; left out, the choice is as before. Without `launch_at` every kind
leaves from one place under the ship, as in the original games. A kind of craft may also name an `item` (the id of an
item the ship fits) and the file a `probe_item`: with them a launch of that craft, or of the probe, spends one of the
ship's spares of the item and is refused when there is none, a craft given back (or still flying when a fight is won)
returns aboard as one, and the cockpit (and the pages that show the craft) count the craft the ship holds in all: the
spares of the items, and the ship's one store as well for any kind that names no item; without any the one store serves,
as in the original games. In a pack on the flow of [Meetings on a journey](#meetings-on-a-journey) the hail of a fleet is by radio and spends nothing: the
item is the probe's alone. A wide fight whose eye is far from the ship's centre gives `probe_ahead` (a fight number) so that
the probe leaves from that far ahead of the eye, to be seen going. The ids are checked against the game's list of items when the pack is read, and a pack that
names an item here must give its own `rules/items.json` and `rules/ship.json` (whose spares hold the item), or it is
refused. A species' own set-ups still place their ships by index, so a table smaller than a species needs keeps what
fits: when the table is full the last place is handed out again, whatever is in it, as the original games do.

### Weapons the game leaves out

A game whose ship carries no arms, or not all of them, names those it leaves out in `without`:

```json
{"without": ["gun", "turret", "kamikaze", "guided_missile", "fighter"]}
```

| Weapon | What goes with it |
|---|---|
| `gun` | the fire key does nothing in the ship's own view, and the cockpit's gun meter is not drawn |
| `turret` | there is no turret to look from: the view key goes from the ship to the craft in flight |
| `kamikaze`, `guided_missile`, `fighter` | the key that launches the craft: the first, the second and the third of `launch_types`. With all three left out the missiles' crosses are not drawn, and `launch_types` need not be given |

- The Settings' Keys page does not offer a key that is left with nothing to do: with neither a kamikaze nor a fighter,
  the recall and the matching of speeds go too; with no turret either, the next view; and with no gun either, the fire
  key. The guided missile's key stays, as it is the save key with Alt held, and is called that.
- Such keys are free: [`[bindings]`](#the-games-own-keys-bindings) may give them to something else, and
  `starspeed-pack check` does not say they are shared.
- The meter and the crosses are left as the cockpit's picture has them, as with `"shown": false`
  ([the cockpit](layouts-cockpit.md)): paint the panel there as you like. A dial, a bar or words that the layout itself
  puts in the cockpit stay.
- Nothing else changes: what others shoot, a script's shots, and a part of the ship that flies or fires by itself. A
  pack that has the key says `format = 11`.

The file is refused, naming it and the key, for an unknown key, a value that is not a whole number in its range, an empty
file or more than three kinds. Only the pack's own file counts. A game with `own_rules = true` that gives it gives both parts;
one that gives none is listed by `campaign::inherited_rules()` as still having the originals' (as `fight_shape`).

## The ships of other peoples

*Experimental.* `rules/fleet_ships.json` gives, for each people the game fights, the numbers of its ships and which of
them come in a fleet. The pack's [script](#what-a-game-outside-the-program-can-and-cannot-do) reads the file, sets the ships up and flies
them, so a number counts as far as the script reads it. With the numbers in this file they can be changed without
touching the script, by hand or with [`starspeed-studio`](studio.md#other-ships-and-their-fleets). A pack without the file
is as it was: its script has the numbers itself.

```json
{
  "peoples": {
    "raiders": {
      "ships": {
        "raider": {
          "hull": 120, "radius": 160, "top_speed": 160, "turn_rate": 1400, "model": 256,
          "weapons": {"bolt": {"damage": 20, "reach": 2400, "cooldown": 30, "life": 40, "model": 3}}
        }
      },
      "fleets": [
        [{"kind": "raider", "place": [-60, 2800, 20]}],
        [{"kind": "raider", "place": [-60, 2800, 20]}, {"kind": "raider", "place": [70, 3200, -20], "heading": 32768}]
      ]
    }
  }
}
```

A people is named as in `species.json`. It has one to 16 kinds of ship, and one to four `fleets`, the smallest first, each
a list of one to 16 ships in the order they are set up. A fight's level is 0 to 3: level 0 has the first fleet, the small
one, and level 1 the second, the full one. A level past the last fleet has the last one. Journeys meet only these first
two: a third and a fourth fleet come only in a fight that asks for level 2 or 3, such as a practice fight.

| Of a ship | What it is | Range | Left out |
|---|---|---|---|
| `hull` | what the ship takes: it is gone after this many points of damage times `damage_per_hull` of `rules/fight.json` | 1 to 32767 | needed |
| `radius` | its size, which the gaps between ships are counted from; what a shot hits are the boxes of its model (`content/hit_boxes.json`) | 1 to 32767 | needed |
| `top_speed` | in speed units | 0 to 32767 | needed |
| `accel` | the most its engines change its velocity in a frame, in speed units | 0 to 2000 | 0: it does not fly by thrust |
| `turn_rate` | a frame turns it by at most a fifteenth of this, 65536 to the turn | 0 to 32767 | needed |
| `model` | 256 is the first model of its people's list (`models/fleet.<name>.json`), 257 the second; the check refuses one the list does not have | 256 to 511 | needed |
| `mass`, `hold_mass` | what a bump, a shot and a blast weigh it at, and what its hold on its attitude is reckoned for | 0 to 65535 | 0: its hull; its mass |
| `weapons` | at most eight, by name: `damage`, `reach` (the gap under which it fires), `cooldown` and `life` (frames), `model` (from the player's side's list), `speed` (0 or left out: `bolt_speed` of `rules/fight.json`) | as the schema says | none |

Of a ship in a fleet, `place` is where it starts from the player's ship (across, ahead and up), `heading` the way it faces
(32768, back toward the player, where left out) and `pitch` how far its nose is up or down (0).

`paced` of a people says whether its script takes speeds, reaches and starting places at the [pace of the
fights](fight-world.md#the-pace-of-a-fight), and the ships' own speeds at `ship_speed_percent` too (true where left out). It
does not make the script do so: it tells the script, and the studio, what the numbers mean.

In the script:

```lua
local ships, fleets, paced = starspeed.fleet_ships("raiders")
print(ships.raider.hull, ships.raider.weapons.bolt.damage, fleets[1][1].place[2])   -- 120  20  2800
```

`starspeed.fleet_ships(people)` may be called as the script loads. It gives new tables with every value in them, those left
out as the table above says. It is an error where the game has no such file, or the file has no ships of that people.

The file is refused, naming the place, for an unknown key, a value out of its range, a people that is not in `species.json`
and a fleet with a ship that is not among the people's `ships`. Only the pack's own file counts, and a mod cannot change it.
`starspeed-pack check` also refuses a fleet with a kind the script's `kinds` do not name, or with more of one than its
`most`, and a `model` that is not in the list it is drawn from. The file is not kept in saved games: a change to it reaches games already begun, at their next fight.

### How a ship behaves

A pack's script can fly its ships as it likes. If it flies them by *behaviours*, which one a ship has and with what values
is data too, and [`starspeed-studio`](studio.md#how-a-ship-behaves) can change it. A behaviour is a function that flies one
ship for one frame, with the values it takes. A file in `scripts/behaviours/` registers it, and does nothing else:

```lua
starspeed.register_behaviour{
  name = "my_pack.close_in", version = 1, title = "Close in", about = "Flies at the player's ship and stops short of it.",
  needs = { "engines", "turning" },
  params = {
    { name = "gun", type = "weapon", title = "Fires" },
    { name = "near", type = "number", unit = "distance", title = "Stops at", default = 250, min = 0, max = 5000, around = true },
  },
  think = function(i, v, group, ship)
    local s, look = fight.object(i), fight.aim_at(i, 0)
    s.want_yaw, s.want_pitch = look.yaw_error, look.pitch_error
    s.speed = look.gap > v.near and s.top_speed or 0
  end,
}
```

A kind of ship has it by its `behaviour` in `rules/fleet_ships.json`. `version` is 1 where left out, and what `values` leaves
out is the default:

```json
"raider": {"hull": 120, "...": "...", "behaviour": {"name": "my_pack.close_in", "version": 1, "values": {"near": 400}}}
```

The script takes the behaviours' files and lets a people's ships be flown by them:

```lua
local behaviours = require("starspeed.behaviours")
require("scripts.behaviours.close_in")
local raiders = behaviours.fleet("raiders")   -- ships, fleets and paced, as starspeed.fleet_ships gives them
-- as a fight is set up:                         raiders:begin()
-- for each ship, once it has its place at `n`:  raiders:add(n, "raider")
-- in the species maker:                         think = function(_, i, _) raiders:think(i) end
```

| Of a behaviour | What it is |
|---|---|
| `name`, `version` | two words and a dot, and a number. A behaviour that has been released stays as it is, and a better one takes the next version, so that the ships that have the old one keep it |
| `title`, `about` | what a person reads |
| `needs` | what a ship must have: `engines` (a `top_speed`), `thrust` (an `accel` too) or `turning` (a `turn_rate`) |
| `params` | its values, in the order a form shows them: `name`, `type`, `title` and, where there is more to say, `about` |
| `think(i, v, group, ship)` | flies the ship `i` for a frame. `v` has its values by name; `group` is a table the ships of its people share in this fight and `ship` one of its own, both new with each fight |
| `notes(v, ship, player)` | gives a list of sentences on values that do not go together, such as a ship that never fires, which the studio tells. They stop nothing. `ship` has the `radius`, `top_speed`, `accel` and `turn_rate` of the ship, and `player` the `radius` and `top_speed` of the player's |

A `number` has `default`, `min` and `max`, and a `unit`: `distance`, `speed`, `frames`, `angle`, `percent` or `ships`. A distance
and a speed reach `think` at the [pace of the fights](fight-world.md#the-pace-of-a-fight), where the people is `paced`.
`around = true` says that a distance is one from the player's ship, which the studio draws round it. A `flag` and a `choice`
(with `choices`) have a `default`. A `weapon` is one of the ship's weapons, with its numbers, and a `ship` another kind of ship
of its people. These two have no default: left out, it is the only one there is, and where there are several the file says
which.

A ship that nothing `add`ed, such as one a mod puts into the fight, is flown as the people's usual kind: that of the first
ship of its smallest fleet.

Every ship of a people that is flown so needs a behaviour. One that lacks what its behaviour needs, or has a value that will
not do, stops the script as the game starts, with a sentence that says what is needed: the ship `kite` has no engines, and
the behaviour needs them. `small-flight` has [one behaviour](../../../packs/examples/small-flight/scripts/behaviours/close_and_hold.lua),
and The Long Ebb [four](../../../games/long_ebb/scripts/behaviours).

### A behaviour made of phases

A behaviour can also be made with no Lua. `behaviours` in `rules/fleet_ships.json` puts it together from *phases*, and
[`starspeed-studio`](studio.md#a-behaviour-of-your-own) has an editor for them. A script that calls `behaviours.fleet`
has them at once. A ship has the one named `jab` as `built.jab`:

```json
"behaviours": {
  "jab": {
    "title": "Jab and break away",
    "phases": [
      {"name": "close_in", "do": "approach", "ends": [{"when": "nearer_than", "value": 1400}]},
      {"name": "hold", "do": "hold_off", "values": {"gap": 1200}, "ends": [{"when": "after", "value": 90}]},
      {"name": "away", "do": "break_away", "ends": [{"when": "after", "value": 45, "go": "close_in"}]},
      {"name": "flee", "do": "run"}
    ],
    "always": [{"when": "hull_under", "value": 30, "go": "flee"}]
  }
}
```

A ship begins in the first phase. The first of its phase's `ends` to come true leads to the phase that `go` names, or to
the next in the list where `go` is left out (from the last, the first). The ends under `always` are looked at before
those, whatever the phase is. Each of them needs `go`, and counts once when it comes true. A ship changes its phase once
a frame at most. A behaviour has one to 12 phases, a phase and `always` at most 6 ends, and a pack at most 32 behaviours.

| `do` | What the ship does | Its `values`, with the usual ones |
|---|---|---|
| `approach` | flies straight at the player's ship | `speed` 100, `fires` true, `fire_within` 1536 |
| `circle` | flies round it at a gap | `gap` 2600, `speed` 50, `side` "either" |
| `dart` | lines up and flies at it | `speed` 75, `takes_turns` true, `fires` true, `fire_within` 1536 |
| `break_away` | turns away and flies off | `speed` 100, `side` "either" |
| `keep_formation` | goes with a ship of another kind | `gap` 1400, `fires` true, `fire_within` 1536 |
| `hold_off` | comes no nearer than a gap | `gap` 1500, `speed` 100, `fires` true, `fire_within` 1536 |
| `run` | leaves the fight, and its people with it | none, and no ends |

| `when` | It comes true when | `value` |
|---|---|---|
| `nearer_than`, `farther_than` | the gap to the player's ship is under or over it | a distance |
| `after` | that long has gone by since the phase began | frames, 15 to the second |
| `has_fired` | the ship has fired so many shots in the phase; not in `always` | 1 to 100 |
| `hull_under` | less than that of its hull is left | percent |
| `ships_lost` | so many ships of its people are gone | 1 to 16 |
| `rammed` | it has run into another ship | none |
| `leader_gone` | nobody is left to go with; for `keep_formation` only | none |

`speed` is in percent of the ship's top speed. Distances go by the pace of the fights, as a ship's other distances do. A
ship that has such a behaviour gives two values at most: `weapon`, where a phase fires, and `follow`, the kind of ship it
goes with, where one keeps formation. Names that begin with `built.` are for these alone: a script cannot register one.
They need a game with the [wide world](fight-world.md).

## The ship

*Experimental.* `rules/ship.json` describes the player's ship: its `bays` (one to 16, each with a plain `name` and one to 64
`sockets`, 256 sockets in all), which items each socket `takes` (ids of items of kind `fitted` in the game's
[list of items](items.md); `repeat` writes a run of sockets alike), what a `new_ship` is fitted with (`fitted`, by bay name,
an item id or null for each socket in turn), carries (`spares`, counts by item id) and its `plating`, and a `hit_table`, the
names of the bays a hit goes to (a bay named more often is hit more often; without a table every bay is as likely as another;
a ship with a `hull`, below, may name that too).
The file is read after the list of items, whose ids it uses. A game that gives none has the original games' ship, with their
routines.

What the ship's parts give (the gun's delay and damage, the power gauge, the shields, the fuel a leg takes), what a hit and a
demand take away, what a talk takes and restores, are the arithmetic of the game's *ship rules* (`hooks::ship_rules`); a game
that gives a ship and no rules has a simple stand-in: a hit knocks out one part of a bay for each point, then the plating, then
the spares; a demand takes the plating and spares first, then the parts of a bay picked evenly; the gun's delay is 780 less 120
for each working part of the last bay (five at most), its damage 150 and 50 for each working part of the fourth bay (or the last
if there are fewer), the power gauge 5 for each working part, the shields one for each working part of the second bay (even
sockets the front, odd ones the back, eight at most), and the drive the working parts of the fourth bay (eight at most).

A game with `own_rules = true` may give `above_count`, which says what working parts past a count add on top of what its
rules make of the ship. Each of its entries is optional and names a `part` (an item id), the count it is `above` and the
`percent` each working part past that count adds (0 to 100):

| entry | what it adds, with n working parts past the count |
|---|---|
| `gun_rate` | the gun fires faster: its wait, a whole number of ticks, is the rules' wait times 100 / (100 + n x percent), to the nearest tick and at least one tick shorter for each of the n |
| `drive` | top speed and the main drive's thrust, each times (100 + n x percent) / 100; the attitude hold and the maneuvering and roll thrusters go by the power alone |
| `turn` | the turn rate, times (100 + n x percent) / 100; a steering key asks for as much more, so that the keys turn faster too |
| `shield_front`, `shield_back` | n x percent of every hundred hits from that side turned aside over and above the shield, out of those the shield lets by |

Only fitted parts that work count, so a hit that knocks a part out takes its share with it at once. The ebb of fuel on a
journey, the turret's barrels and everything else a part does are not changed by it. Thrust, the turn rate and the hits
turned aside are of the wide world's fights. A game that gives no `above_count` is as it would be without these parts.

Two more keys of the file are for a game that has changed. `refit_saved_ships` (default false) lets a saved game made when
the sockets took other parts be read: each part in a socket that no longer takes it moves to an empty socket of its bay
that does (one never hit before one that was), or else is held loose, and nothing is made or lost; the mark of a hit that
broke a part the socket does not take is dropped. The bays and the number of sockets in each must be the same as before.
Without it such a save is refused as of another description. `numbers` gives numbers by name to a game's own ship rules
(the program's rules read none): The Long Ebb takes `gun_delay`, `delay_per_emitter`, `most_emitters` (the gun's wait in
ticks is the first less the second for each working emitter up to the third), `power_per_cell` and
`radar_percent_per_eye` from it.

A game with `own_rules = true` may give `practice`, which gives it a practice ship with an engine room of its own, opened
from inside a practice fight by the key that opens the engine room in a game. The practice ship starts as a new game's,
with the loose things a new game starts with, and is stocked besides with spares of every part some socket takes (as many
of each as there are sockets that take it), at least `craft` of each item the fight's launched craft are, and at least
what `stores` counts by item id (items a ship fits, as `new_ship`'s spares are); the parts `without` lists are not
stocked. It is kept while the program runs and is
no part of a game: nothing done with it is saved or touches a game's ship, hold or story. A practice fight flies a copy of
it as it is fitted, with the craft and other things it carries but not its spare parts. In the fight the room has those
spare parts to hand while the fight holds still; what is moved there changes the ship flown at once and stays fitted in
the practice ship for later fights. What the fight itself breaks or spends does not: the next fight's copy has it again.
A part broken in the fight is seen as broken and is mended only with a spare; the plating, the craft and the other harm
stay as they are. The layout may give the room a [button](layouts-engine_room.md#the-button-of-a-practice-fights-room)
that fits the ship as new. A game without `practice` has no such room in a practice fight, and its practice fights fly a
new ship.

A game with `own_rules = true` may give `hull`, which gives the ship a hull integrity from 100 percent down to 0, kept
between fights and in saves (a save made without it loads at 100). The `hit_table` may then name `hull`, the bare hull,
as well as bays (no bay may be named so). A hit that gets past the screens is dealt to what the table draws: a bay loses
one of its working parts for each of the hit's parts, each picked at random among them, and every point that broke no part
(all of a hit on the bare hull, what a bay had nothing left to give, and the points short of a whole part) wears the hull,
one percent for each `points_per_percent` points, to the nearest percent. A hit that turns parts over instead of breaking
them draws among the bay's working parts and those a hit knocked out, and wears the hull for what finds neither. No hit
takes the plating or a spare. At `low` percent or under (default 30) the fight warns once; at 0 the ship explodes and the
game is over (a practice fight goes back to its menu), and nothing of that ship is saved. The escape pod, once launched,
carries the player away whatever the hull comes to. One piece of the item `plating` names mends `plating_percent` percent:
in the engine room the player picks it in the rack and then clicks the room's hull gauge
([layout](layouts-engine_room.md)). What else mends the hull is the game's own rules' to say. A game without `hull` has
none of this.

The file is refused, naming it and the place, for an unknown key, a count out of range, a bay named twice, an id that is no
item or no fitted item (or the currency), a `fitted` key that names no bay, a part fitted in a socket that does not take it, or a table that names no bay. Only the pack's own file
counts. A game with `own_rules = true` that gives none is listed by `campaign::inherited_rules()` as still having the
originals' (as `ship_shape`), and one that gives a ship must also replace the `ship_rules` service. The saved game of a ship of
the game's own shape is written by item id, not by position (the schema of the save comes with the saved games' own).
`roles` says which place does what where the cockpit and the talks read the ship, each part with a default: `navigator`
(a bay and a socket; the emergency spindrive needs its part to work; default none), `gauges` (the bay each bar of the cockpit's
gauges shows, null for none; default bar i shows bay i), `lights` (the socket each light of the panels shows; default the
sockets in order), `turret` (a `bay` whose first four sockets are the barrels, or the four `sockets` names, a `volley` of 1 to 3, `cooled`, `heavy` parts, and a `mind`, the item that works the turret by itself where the wide fight's [`gunner_reach`](fight-world.md#a-turret-that-works-by-itself) is above 0), `fighter` (a `mind`, the item that flies a launched fighter craft by itself where [`wingman_range`](fight-world.md#a-fighter-that-flies-by-itself) is above 0, and holds the ship while the player flies one where [`wingman_tug_look`](fight-world.md#the-ship-held-while-a-fighter-is-flown) is;
default no turret), `weapon_jam` (a socket and the part that jams a species' weapons while it is fitted; default none) and
`refit` (`bays` and `spares` that a refit clears in what a conversation counts as carried and not fitted; default nothing). A list of `lights`, `heavy` parts, or the `refit`'s `bays` or `spares` names each place or item once (a repeat is refused as given twice); the part of `weapon_jam` must be one its socket takes, and a `heavy` part one that one of the turret's barrel sockets takes.
A game with its own ship has an engine room only if it gives a [layout record](layouts-engine_room.md#a-ship-of-the-games-own-shape)
laid out for it (a group for each bay, a column of spares for each part); the launcher refuses a record that does not fit the ship.
`ship_rules` is listed as inherited only for a game that gives a ship. The money (the item marked `currency`) is a store of the
hold and is neither fitted nor carried as a spare. The hold's counts of fitted items and the ship's spares are one store: a new
game starts with the ship's `new_ship.spares` plus the game's starting goods. A conversation's variables that name the spares
(`hs_spare.<row>.<column>`) number the parts of a ship of the game's own shape in the order of the ship's parts (the game's fitted items, less the currency),
two to a cell, with no cell for the plating.

## What a pack's files hold

| Path | What it is | Schema |
|---|---|---|
| `content/fight_words.json`, `content/world_names.json`, `content/screen_words.json` | the game's words, in the forms [mods change them](README.md#changing-a-games-words) | [schemas](../schemas) |
| `clusters/<n>.json` | the systems of cluster `n`: name, position, species, kind (`home`, `colony`, `empty`), `surveyed`, `visited`, `taken`, and 11 `deposits` (null or a `type` from 0 to 4 and `mined`); optionally [`id` and `retired`](#a-systems-id-and-systems-taken-out); a game with [its own systems](#systems-and-their-deposits) gives its deposits as a list and its `fields` | [cluster](../schemas/cluster.schema.json) |
| `fonts/<name>.json` and the PNGs it names | the fonts kept under one name: a list, each with an `atlas` (a PNG in `fonts/`), cell sizes, `height`, `descender`, `spacing` and `fixed_width` or `widths`, and `detail` for a font [finer than a unit](drawing.md#fonts). A pixel is ink when its index (or grey value) is not 0, or its alpha is not 0; with `"soft": 1` it is instead how much ink, 0 to 16 (a colour picture's alpha scaled to that), which a truecolour game blends at the edges of the letters ([fonts](drawing.md#fonts)) (so draw the glyphs on a clear
  background in a colour picture) | [fonts](../schemas/fonts.schema.json) |
| `pictures/<name>.png` | a picture | |
| `encounters/<name>.json` | a meeting that an arrival at a system finds, one file each: see [encounters](encounters.md) | [encounter](../schemas/encounter.schema.json) |
| `bodies/<name>.json` | where a system's world, second body and sun stand, in place of where the scenery puts them: see [where a system's bodies stand](system-bodies.md) | [system bodies](../schemas/system_bodies.schema.json) |
| `dialog/conversations.json` (the name is `[program] conversations`), `dialog/<graph>.json`, `words/<speaker>.json` | the list of conversations, each one's graph (which node is shown, what each choice does, the variables it reads and sets) and its words: see [a conversation's graph](dialogue-graph.md) and [its words](dialogue.md) | [index](../schemas/conversations.schema.json), [graph](../schemas/dialog.schema.json), [words](../schemas/dialogue.schema.json) |
| `species.json`, `clusters.json`, `encounters.json`, `prices.json`, `talk_prices.json`, `game.json` | the game's species, clusters' data, journeys' encounters, prices, talk prices and rules, for a game on the common module; see [the game's own data files](#the-games-own-data-files) | [talk prices](../schemas/talk_prices.schema.json) |
| `rules/numbers.json` | the numbers of the game's rules the program used to fix: `tank`, `craft_store`, `component_places`, `resource_places`, `starting_pods`; see [rule numbers](#rule-numbers-and-own-rules) | [rule numbers](../schemas/rule_numbers.schema.json) |
| `rules/items.json` | the items the game trades in: an id, a family, a kind and optionally a name and the currency flag each; see [the list of items](items.md) | [items](../schemas/items.schema.json) |
| `rules/systems.json` | the game's own systems: the places for deposits, the kinds of deposit and what each yields, the fields a system keeps; see [systems and their deposits](#systems-and-their-deposits) | [systems](../schemas/systems.schema.json) |
| `rules/species_fields.json` | the game's own species and their fields, by name with a range each; see [species and their fields](#species-and-their-fields) | [species fields](../schemas/species_fields.schema.json) |
| `rules/fight.json` | the numbers of a fight: see [fight numbers](#fight-numbers) | [fight numbers](../schemas/fight_numbers.schema.json) |
| `rules/fight_shape.json` | the places of the table of objects and the launched craft: see [fight shape](#fight-shape) | [fight shape](../schemas/fight_shape.schema.json) |
| `rules/fleet_ships.json` | the ships of the peoples the game fights, for its script: their numbers and weapons, and which ships a fleet has and where they start; see [the ships of other peoples](#the-ships-of-other-peoples) | [fleet ships](../schemas/fleet_ships.schema.json) |
| `rules/fight_world.json` | that the fights are flown in the wide world (`"world": "wide"`: a pack without it flies none; the original games' world is refused) and its numbers: see [the wide world](fight-world.md) | [fight world](../schemas/fight_world.schema.json) |
| `content/lighting.json` | asks for [lighting](lighting.md) and says how strong it is (format 8) | [lighting](../schemas/lighting.schema.json) |
| `content/model_looks.json` | [lamps](lighting.md#lamps) on models, which of their parts [shine](lighting.md#shine) or are [glass](lighting.md#glass) (format 11), and where [particles](lighting.md#particles) leave them (format 8) | [model looks](../schemas/model_looks.schema.json) |
| `textures/textures.json`, `textures/<name>.png` | the [textures](textures.md) models may wear; `content/model_looks.json` says which do (format 9) | [textures](../schemas/textures.schema.json) |
| `content/star_map.json` | [how the star map in three dimensions looks](layouts-chart.md#how-the-star-map-looks) (format 10) | [star map](../schemas/star_map.schema.json) |
| `content/particles.json` | the kinds of [particles](lighting.md#particles) (format 8) | [particles](../schemas/particles.schema.json) |
| `rules/ports.json` | the docking ports of the bodies of the systems: the terms of docking at each; wide-world games only ([docking ports](ports.md)) | [ports](../schemas/ports.schema.json) |
| `rules/new_game.json` | the place a new game starts in, any place the game has; see [where a new game starts](#where-a-new-game-starts-rulesnew_gamejson) (format 11) | [new game](../schemas/new_game.schema.json) |
| `rules/saving.json` | where the game may be saved: its checkpoints, the pages inside them and where a save made elsewhere resumes; see [the saved game](saves.md) | [saving](../schemas/saving.schema.json) |
| `rules/ship.json` | the player's ship: bays, sockets and what they take, a new ship's fitting and stores, the table of hits: see [the ship](#the-ship) | [ship](../schemas/ship.schema.json) |
| `cues.json` | the game's sounds by name: which recording, MIDI file (on a SoundFont, or on the MT-32) or SoundFont each plays, looping, priority and volume | [sounds by name](sound.md) |
| any path `cues.json` names | the recordings (WAV, OGG, FLAC, MP3), MIDI files (`.mid`; named by `midi` for the SoundFont or by `mt32` for the emulated MT-32, which plays it note for note, system-exclusive messages included) and SoundFont it plays (`audio/` and `music/` are good places) | |
| `colours.json` | the pack's colours by name, and which entries of the palette they take; see [the colours file](#the-colours-file-coloursjson) (format 11) | [colours](../schemas/colours.schema.json) |
| `menus.json` | the menus: their pages, what is on them, and what each line does | [menus](../schemas/menus.schema.json) |
| `sequences/<name>.json` | a sequence: timed steps of pictures, words, sounds, waits and keys (`title` is played as the game starts) | [sequence](../schemas/sequence.schema.json) |
| `sprites/<name>.json` | a sprite: frames cut from a palette picture beside it, each shown for its own ticks, in named tags, with points and layers; a talk's speaker and a room's object may be one ([sprites](sprites.md)) | [sprite](../schemas/sprite.schema.json) |
| `sprites/<name>.ase` | a sprite drawn in Aseprite, of indexed colour on the game's palette, read as it is where there is no `sprites/<name>.json` (frames, tags, the slice `origin` and other slices as points; [sprites](sprites.md#a-sprite-drawn-in-aseprite-spritesnamease)) | |
| `rooms/<name>.json` | a room's set: its space, its backdrop and the objects it starts with (sprites in named states, hotspots); the room itself is a script's function and the objects' handlers ([rooms](rooms.md)) | [room](../schemas/room.schema.json) |
| `scenes/3d/<name>.json` | a 3D scene's set: the bodies, cameras, cockpits, paths, star system and boxes it starts with; the scene itself is a script's function ([3D scenes](scenes-3d.md)) | [3D scene's set](../schemas/scene3d.schema.json) |
| `benchmarks/<name>.json` | a sequence the benchmark measures: a 3D scene, a room or a recording of this pack ([benchmarks](benchmarks.md)) | [benchmark](../schemas/benchmark.schema.json) |
| `layouts/chart.json` | the star chart's layout and its information page: the view, the bar under it, the plain chart's places, the steering, and which chart draws (`mode`) ([the chart's layout](layouts-chart.md)) | [chart layout](../schemas/chart_layout.schema.json) |
| `layouts/cockpit.json` | the cockpit's layout: its space, the view's window, the instruments, the radar, the missile's panel ([the cockpit's layout](layouts-cockpit.md)) | [cockpit layout](../schemas/cockpit_layout.schema.json) |
| `layouts/cockpits/<name>.json` | a cockpit of a 3D scene's other than the game's own, with the keys of the cockpit's layout ([the cockpits](scenes-3d.md#the-cockpits)) | [cockpit layout](../schemas/cockpit_layout.schema.json) |
| `layouts/cinematic.json` | the cinematic views of the fights: cameras outside the ship, shots that start by themselves, and a free camera; wide-world games only ([the cinematic views](layouts-cinematic.md)) | [cinematic](../schemas/cinematic.schema.json) |
| `layouts/engine_room.json` | the engine room's layout, with the pictures and the font it names ([the engine room's layout](layouts-engine_room.md)) | [engine room layout](../schemas/engine_room_layout.schema.json) |
| `layouts/ending.json` | the ending's layout: its words, the planet's path, its colours and fades ([the ending's layout](layouts-ending.md)) | [ending layout](../schemas/ending_layout.schema.json) |
| `layouts/system_view.json` | the system view's layout: the system, its planets and the page's lines ([the system view's layout](layouts-system_view.md)) | [system view layout](../schemas/system_view_layout.schema.json) |
| `layouts/talk.json` | the conversation's translator: the scene, the window, the panel's places and the keys' moves ([the conversation's layout](layouts-talk.md)) | [talk layout](../schemas/talk_layout.schema.json) |
| `layouts/trade.json` | the trading page's layout, the pictures and fonts it names, and its words ([the trading page's layout](layouts-trade.md)) | [trade layout](../schemas/trade_layout.schema.json) |
| `layouts/trade_buttons.json` | buttons the default trading page has besides the deal and the clear: each opens a page of the game or runs an action a script handles; for a game with no `layouts/trade.json` ([extra buttons](layouts-trade.md#extra-buttons-a-page-or-an-action-for-the-pack)) | |
| `layouts/boxes.json` | the words and choice boxes of the pack's 3D scenes: the default talk page's words and menu of answers and a menu page's list, placed and coloured freely ([the boxes](layouts-boxes.md)) | [boxes](../schemas/boxes.schema.json) |
| `pilot.json` | what a new game asks of its pilot: the suits and their colour schemes, the suggested names and the words of the page ([the pilot](pilot.md)); a pack without it asks nothing | [pilot](../schemas/pilot.schema.json) |
| `layouts/window_pages.json` | where the pages drawn in the cockpit's window (the menus, Settings, the file dialog, Pause, the status page, mods' pages) and the quit question put what they show, in a space of their own; see [the window pages' layout](layouts-window-pages.md) | [window pages](../schemas/window_pages.schema.json) |
| `data/<name>.json`, `data/<name>.schema.json` | what the pack's scripts read of their own, as prices and lists, and a schema of it: see [data files of the pack's own](#data-files-of-the-packs-own) (format 13) | the pack's own |

What a pack does not give is left out, and so are the screens that need it: see
[what a game's content gives the screens](README.md#what-a-games-content-gives-the-screens). The smallest pack that
starts is a cluster and a `body` font, which gives a plain chart: with no `menus.json`, a new game starts at once.
Mods' `content/*.json` files go over a pack's, as they go over an original game's, and a mod's `menus.json` or
sequence takes the place of the pack's.

## Data files of the pack's own

What a script works with, as fees, odds, a list of errands or the words of a scene, need not stand in the script. A pack
may keep it in JSON files in its folder `data/`, and its scripts read them:

```json
{
  "fee": 12,
  "chance": 30,
  "errands": [{"to": "harbour", "pays": 40, "words": "Take this to the harbour, please."}]
}
```

```lua
local harbour = starspeed.data("harbour")   -- data/harbour.json
local fee = harbour.fee
for _, errand in ipairs(harbour.errands) do print(errand.to, errand.pays) end
```

- **The call** is `starspeed.data(name)`, in the main script, in a handler, in a room or in a scene. It is
  [experimental](README.md). The name leaves out `data/` and `.json`; a file in a folder of its own is
  `starspeed.data("fees/harbour")`. Names have letters, digits, `-`, `_` and `.`, so a script reads nothing outside `data/`.
- **It gives new tables** each time. What a script does to them changes neither the file nor what another call gives. An
  object is a table with the keys as they are written, a list begins at 1, and a `null` is `nil`.
- **A file** is an object or a list, with lists and objects no more than 64 deep in one another, as in the tables a script
  [stores](../README.md). The game reads it when a script first asks for it. One that is not there or not JSON is an error in
  the script, which says what is wrong.
- **Mods** go over it as over the pack's other files: a mod's `data/harbour.json` takes the place of the pack's whole file.
  A mod that brings files of its own for its own script keeps them in a folder named after it, as
  `data/my-mod/fees.json`, so that they are in no one's way.
- A pack whose script uses the call says `format = 13`.

**A schema** may stand beside a file: `data/harbour.schema.json` for `data/harbour.json`. `starspeed-pack check` judges the
file by it, and [starspeed-studio](studio.md#any-value-of-a-data-file) shows what each value means and may be, and refuses
what the schema does not allow. The game does not read it.

```json
{
  "$schema": "https://json-schema.org/draft/2020-12/schema",
  "description": "What the harbour asks and pays.",
  "type": "object",
  "required": ["fee", "errands"],
  "additionalProperties": false,
  "properties": {
    "fee": {"type": "integer", "minimum": 0, "description": "What docking costs, in credits."},
    "chance": {"type": "integer", "minimum": 0, "maximum": 100, "default": 30, "description": "How often an errand is offered, in per cent."},
    "errands": {"type": "array", "items": {"$ref": "#/$defs/errand"}}
  },
  "$defs": {
    "errand": {
      "type": "object",
      "properties": {
        "to": {"type": "string", "description": "The id of a system."},
        "pays": {"type": "integer", "minimum": 1},
        "words": {"type": "string", "description": "What the harbour master says."}
      }
    }
  }
}
```

A schema is a [JSON Schema](https://json-schema.org) with these features, which are those the studio shows. Any other, as
`pattern` or `minItems`, is an error of the check, because it would be passed over in silence.

| Feature | What is taken |
|---|---|
| `type` | `object`, `array`, `string`, `integer`, `number`, `boolean`, `null`, or a list of them. An `integer` is written without a point: `12`, not `12.0` |
| `enum`, `const` | the values there may be, the one value there may be |
| `minimum`, `maximum` | the least and the most a number may be |
| `properties`, `required`, `additionalProperties` | an object's keys, which of them must be given, and whether there may be others (`false`, `true`, or the schema of the others). A key that begins with `_` is a note, and always allowed |
| `patternProperties` | only as `{"^_": {}}`, which says the same of notes to other programs |
| `items` | the schema of each entry of a list |
| `oneOf`, `anyOf` | several schemas of which the value fits one, or at least one. Beside `properties` they only say which keys must be given, as `{"required": ["fee"]}` |
| `$defs`, `$ref` | schemas with a name, at the top of the file, and `"#/$defs/<name>"` in the place of one. Beside a `$ref`, or a `oneOf` or `anyOf` without `properties`, only the notes below may stand |
| `title`, `description`, `default`, `$schema` | notes: the studio shows the `description`, and the `default` as what a value is where it is left out. The script gives that value itself, as the game puts nothing in |

The example pack [`small-outpost`](../../../packs/examples/small-outpost/README.md) keeps the words of a scene in
`data/watch.json`.

## The pages a pack gets by default

A game on the common module that gives no layout for a screen is shown a default page for it, laid out for the frame
the game is drawn in. A game in true colour with a `[display]` has its `width` by `height` as the frame; any other
game has the original games' 320 by 200. The page's space is the frame divided by whole pixels to a unit, as many as
set about thirty lines of the game's `body` font to the frame's height (a 1920 by 1080 game with a font twelve rows
high gets 640 by 360 units, 3 pixels to a unit, and one with no `[display]` gets 320 by 200), so it is not the
original games' places scaled up. The pages use the game's `body` font. The system and the trade page are in the
colours of the pack's menus ([`menu_controls`](layouts-window-pages.md#the-colours-of-the-new-menus)); a trade page over
a room is in the room's space and in the font of its words.

| Screen | Default page | Replaced by |
|---|---|---|
| `system_view` | one framed page: the system's name, its picture (or a planet) beside what is known of it, the menu as rows of buttons | `layouts/system_view.json` (a layout of the game's gives the original games' six lines, each dimmed where it does not apply) |
| `chart` (no cockpit) | the systems as a list, `>` before the chosen one, a line of keys; a list longer than the page scrolls and the heading says where in it the chosen system is | `layouts/chart.json` |
| `trade` | over a [room](rooms.md), one panel at the side with every good on a line; with no room behind it, a framed page of what you have, the table and what they have. Both have the deal, the clear, the pack's extra buttons and the way out | `layouts/trade.json` |
| `talk` | a scene panel and the words side by side, the replies as buttons under them, a line of keys | `layouts/talk.json` |

**Pictures.** The program has a small set of pictures of its own for the system and the trade page, so that a pack
with none still has a page to look at: twenty-one goods, ten planets, the marks of the menu's lines and the ornaments of the frame
(they are CC0; `games/common/art` has them, with the ledger of where each is from). A pack's own picture always goes
first:

- a good: `pictures/goods/<id>.png`, the item's id in [`rules/items.json`](items.md). Without one, a built-in picture
  of the item's id, or else of its family: `books`, `bottle`, `bread`, `bucket`, `canvas`, `cheese`, `chest`, `coins`,
  `crate`, `crystal`, `fish`, `fuel`, `hammer`, `lantern`, `letters`, `oil`, `part`, `planks`, `rope`, `stone` or `tar`; else the fuel for
  a `tank` item, a machine's part for a `fitted` one and a crate for any other. A picture is fitted to its place in
  proportion; a square of 96 pixels or more with a clear ground (`rgba`, or entry 0 of a palette PNG) looks best;
- a system: `pictures/systems/<name>.png`; without one, one of the planets before stars, always the same for the system.

The chart and the talk page are drawn with plain panels: a picture the pack has is drawn scaled to fit its panel, in
proportion, and a page the pack has no picture for has no picture. In a space under 480 units wide they keep a plainer
arrangement, without the scene.

- The system page has the name above (on two lines when it is long), the picture on the left, what is known on the right
  and the menu under them. What is known is a line each for the owner, the status, the position, the fuel aboard and the
  deposits, then the game's line about the system. A line is there only when it has something to say: the fuel in a game
  that has the `travel` subsystem, the deposits in a game that has `mining`, and the owner of a place of the player's own people only
  when the pack has a name for them (`system_page.player` of `content/screen_words.json`). What does not fit scrolls, by the
  wheel or by going up from the menu. The menu's buttons are two or three to a row, or one where their words need the
  width; more rows than fit scroll. The picture fills its place, cut at the edges where its shape is another. It is the
  pack's `pictures/systems/<name>.png`, the system's name in lower case, with a space turned to `-` and an
  apostrophe or any other character not plain left out ("Hale's Reach": `hales-reach.png`; the
  rule is in [the system view's layout](layouts-system_view.md); the same file
  `layouts/system_view.json` names with `picture`; `starspeed-pack check` says each system whose
  picture the page looks for and does not find).
- The chart (the list of systems) tells the journey to the chosen system in the right half beside
  the list: the fuel it needs, the fuel aboard and how far it is, with the first, second and fifth
  of the `chart` words of `content/screen_words.json` before them (`FUEL TO CROSS: `, `FUEL
  ABOARD: ` and `DISTANCE: ` where the pack gives none). The fuel needed is what the drive would
  burn, the same number the chart's map shows and the journey asks for; it is drawn in the warning
  colour when the ship has less. Nothing is told while the ship is at the chosen system. A pack's
  own `plain` layout tells the same lines where it gives their places (see [the chart's
  layout](layouts-chart.md)). A game that has the `travel` subsystem also has the fuel aboard in
  the system page's facts (`Fuel aboard: ` where the pack gives no words for it).
- The talk page has a scene panel on the left and the words in a panel on the right, with the
  speaker's name above them; the replies are a menu of buttons under them, one to a row, as wide as the
  longest needs (one longer than two thirds of the page goes on in a second line), the chosen one lit and
  marked, in the colours of the pack's Settings menu
  ([`menu_controls`](layouts-window-pages.md#the-colours-of-the-new-menus)). When there are more replies than fit, a
  scroll bar shows to the left of the buttons (a click on an arrow of it moves the choice three
  replies, like a turn of the wheel). The scene holds the pack's picture `pictures/talk/<the
  speaker's name>.png` (the name in lower case, or else its plain form as a system's picture has it:
  "Old Hal's Folk" at `old-hals-folk.png`) if it has one, else its
  `pictures/systems/<system>.png` when the talk is at a system, else the speaker's name alone in the
  panel. A conversation whose `pan` names a [sprite speaker](sprites.md) has that in the panel instead,
  fitted to it, idling and talking.
- The trade page is one page, laid out in one of two ways.
  - Opened from a **room**, it is one panel at the left of the room, which stays in view. Each good that either side
    would trade has one line: its picture, its name, how many you have aboard, what they pay for one, what they ask for
    one, and what is on the table of it (`Give 2`, `Take 1`). In a small space the panel goes without the pictures, and
    then without the count aboard, rather than cut the names.
  - With **no room behind it**, it is a framed page: what you have with what they pay on the left, what they have with
    what they ask on the right, and between them the table, with the pictures of what is given and taken, a bar that
    shows which way the deal leans, and the fuel aboard. In a small space (320 by 200, say) the frame holds the one list
    of the room's page instead.

  In both, the goods are under a heading for each family of the game's list of items ([`rules/items.json`](items.md)),
  its name with the underscores spaces, in the order the families first occur in the list; a family with nothing to
  trade has no heading. Headings are not lines to choose, and a long list scrolls with its headings. The table holds
  items of any family at once, and the deal settles them all together: what is offered must be worth at least what is
  asked. A line over the buttons says how the deal stands (`Offer 3 more.`), or why something was refused; a good they
  will not trade now is grey, and says why when it is chosen. Money is told only when the game has an item that is its
  `currency`, and the fuel only in a game that has the `travel` subsystem or where they sell it. The words are the
  `trade_page` group of `content/screen_words.json`.
  A pack may add buttons after the clear (at most four), each opening a page of the game or running an
  action a script handles, with the file `layouts/trade_buttons.json`:

      {"extra_buttons": [
        {"label": "ENGINE ROOM", "target": "engine_room"},
        {"label": "HAGGLE", "target": {"action": "haggle"}}
      ]}

  A button takes `label` and `target` only: the page puts the buttons between the clear and the way out, in up to
  three rows, so there is no `place`. Right goes along the buttons from the deal. What a target may be, how a script hears an action and what `starspeed-pack check` says are in
  [the trading page's layout](layouts-trade.md#extra-buttons-a-page-or-an-action-for-the-pack). A pack that
  gives its own `layouts/trade.json` has the original games' page, with their two pages (or, with `"one_page":
  true`, one page like the default page); it puts the extra
  buttons in that file (`extra_buttons`, with a `place` each) and the file `layouts/trade_buttons.json` is
  not used (the check says so).

A default menu offers only what the game has and what can apply: no `Mine a deposit` without the `mining`
subsystem, no `Return to ship` without `fights` and a cockpit (the cockpit's picture and the ship's models; the line opens the
cockpit at the system, which a game that names no cockpit species, `fights.cockpit` of `game.json`, cannot make: the
line does nothing there and `starspeed --walk` says so), no `Look at the ship`
without `ship` and the models, no `Talk to` or `Trade with` at a system whose owner has no conversation or prices
(or in a game without `talks` or `trade`). Such a line is not shown, not dimmed; `Back`, the line that leaves, is always there. The menu
opens with its first working line highlighted (`Return to ship` or a line the game added, say), and with `Back` only where there is no other. Its words are the page's own (`Trade with `, `Back`) where the pack gives none in `system_page.menu` of
`content/screen_words.json`.
A pack's own system page layout has the same lines left out and closed up for what the game cannot
do (not those a single system cannot, which stay dimmed), whether or not its `menu_without` lists
them; see the [system view's layout](layouts-system_view.md).

These pages are moved with the arrow keys alone, and the choosing and back keys: Up and Down move (in a list, a menu
or the chart), Return chooses (on the chart it travels to the chosen system), Escape goes back, and Left and Right go
between buttons, between pages of a long chart list, or between pages of words in a talk. On the trade page Down from
the last good goes to the buttons, Up from them goes back, and:

- in the one list (over a room, or in a small space), Left gives one of the good (or puts back one that was taken) and Right
  takes one (or puts back one that was given); Return puts on one more, the way the good already goes;
- on the page of two lists, Left and Right go from one list over the goods on the table to the other list; Return on a
  good of a list puts one on the table, and Return on one on the table takes one back.

They are the menu actions (`ui.up`, `ui.down`, `ui.left`, `ui.right`, `ui.select`, `ui.back`), so
the player's own bindings for them apply, and the gamepad's d-pad and face buttons work as in the
menus.

The mouse works as in the menus too: moving the pointer over a line of a list, a choice or a button
chooses it, a left click on a line does what Return does on it (on the chart it travels), a click on
empty space or on a dimmed line does nothing, and the wheel moves the chosen line of a list three
lines at a time (on the chart the list scrolls to follow it; on the system and the trade page the wheel scrolls the
list and leaves the choice). In the trade page's one list, a click on the arrows at a line's end gives or takes one. A list longer than its page has a scroll bar at
its side: a click on one of its arrows moves the chosen line as a notch of the wheel does, and one above or
below its block moves it a page. A pointer at rest where a page opens
chooses nothing.

The letters, numbers, comma and period of the original games' pages (S, A, C, Tab, `,` `.`) do
nothing on a default page. A page the pack gives a layout for takes the same arrow keys, the mouse
and the wheel where the layout gives the lines (the chart's `plain` list, the system page's menu),
and keeps the original games' keys besides, so the help line a layout shows may name either.

## The front end: a title, menus and sequences

A pack's game starts with its sequence `title` (if it has `sequences/title.json`) over the first page of its menus.
Every page and sequence is laid out in a space of its own (`"space": [across, down]`, from 16 to 4096 each, with
`"shape": "tall"` or `"square"` for the shape of a unit; 320 by 200 and tall unless it says otherwise), so a page is
laid out for whatever size it is shown at, and the pointer and the places on it are in its units. Words are drawn in
the `body` font. [A colour](#how-a-colour-is-given) is a palette entry, `[red, green, blue]` or a name of `colours.json`;
of the entries, 240 to 255 are always the toolkit's own (250 is its text, 241 its dark background), and a picture's
colours take the others ([the game's palette](#the-games-palette)).

    {"first": "main_menu",
     "pages": {
       "main_menu": {
         "background": "title",
         "words": [{"text": "MY GAME", "x": 160, "y": 30, "align": "centre"}],
         "buttons": {"x": 100, "y": 70, "width": 120},
         "choices": [
           {"label": "New game", "action": "new_game", "cluster": 1},
           {"label": "Load game", "action": "load_game"},
           {"label": "Story", "action": "sequence", "sequence": "story"},
           {"label": "Quit", "action": "quit"}]}}}

A page has `choices` (1 to 32 lines), and may have a `background` picture drawn at its corner with its colours, a
colour to `clear` to, `words` to show, where its `buttons` go, or its `lines` and their `colours`, and what backing
out (Escape) does:
`quit` (the question whether to end the game; the first page's way out unless it says otherwise), `back` (the
others') or `none`. `first` names the page the game starts at (`main_menu` unless it says otherwise). The screen of a
page reports the page's name, as the screen of a sequence reports `sequence.<name>`.

The lines are **buttons** on a panel, as those of Settings and Pause are, each with its words in its middle, in the
colours of those menus ([`menu_controls`](layouts-window-pages.md#the-colours-of-the-new-menus)). `buttons` says where
the panel goes: the corner `x` and `y`, and its `width`, each of which may be left out (the page then puts the panel in
the middle, below the `words` in its upper half, as wide as the longest line needs). The panel is as high as the lines
need, and scrolls where the page has no room for them all. The keys, a pad and the pointer work as in those menus.

A page that says `lines` or `colours` has its lines as **words** instead, laid out by those two, with a bar behind the
chosen one. The rest of this part is about such pages.

Where the lines are more than there is room for from `lines.y` to the bottom of the page, as many as fit are shown,
the chosen one always among them, with a scroll bar beside them (left of the lines, or to their right where there is
no room for it) in the page's `colours`: the mouse's wheel moves the lines three a notch.

The chosen line is drawn on a bar, `width` across, two units left of the line's words, `step` high and starting one
row above the line's top, so that the bars of the lines meet. That suits a font whose letters, tails of g, j, p, q and
y included, lie within the `step` rows from the row above the top of the line (a font of `height` 9 on a `step` of 10).
Where the letters are taller or stand lower in their cells (a font with `height` 35 whose capitals start at row 4 and
tails end at row 32, on a `step` of 30), the tails would hang out below the bar. Set `lines.bar_top` (rows from the
line's top to the top of the bar, default -1) so that the bar covers the rows with ink, and if the letters need fewer
rows than `step`, `lines.bar_height` (default 0: `step`; never more than `step`) to make the bar shorter. Where the
rows with ink are more than `step` the lines are too close together for a bar to cover a whole line: raise `step`.
The pointer is over a line where its bar is.

The words of the lines start at the bar's left. `"align": "centre"` in `lines` puts each line's words in the middle of
the bar's width instead (`"left"` is the default); words wider than the bar start at the left all the same.

| Action | What choosing the line does |
|---|---|
| `new_game` | a new game, in `cluster` (default 1), at the place [`rules/new_game.json`](#where-a-new-game-starts-rulesnew_gamejson) names if the pack has the file; the line cannot be chosen if the pack has no such cluster |
| `load_game` | the program's file dialog, where the game can draw it (it has the cockpit, or a [layout of the window pages](layouts-window-pages.md)); else the list of saved games (laid out as the page, the newest first); one of them is loaded; the line cannot be chosen while there are none |
| `settings` | the program's settings; only in a game that can draw them: one whose content has the cockpit, or that gives a [layout of the window pages](layouts-window-pages.md) not over it (a line is refused otherwise) |
| `menu` | the page named `page`, over this one |
| `back` | back to the page under this one |
| `sequence` | the sequence named `sequence` (`sequences/<sequence>.json`), over this page |
| `scene3d` | the [3D scene](scenes-3d.md) named `scene3d` (one the pack's script or a mod registers), over this page, played with no arguments and with no game in hand; one that cannot be played (none of that name, its set file wrong) opens nothing, and the error stream says why |
| `room` | the [room](rooms.md#entering-a-room) named `room` (one the pack's script or a mod registers), over this page, by its entry `entry` where one is given, with no arguments and with no game in hand; one that cannot be entered opens nothing, and the error stream says why (pack format 6) |
| `screen` | the game's screen named `screen`, as the catalogue of screens makes it: only one that needs no game being played and no system or species named (`intro`, `opening`, `credits`, `main_menu`, `alien_menu`, `practice_clusters`, `view_clusters`, `ship_view`, `practice_fight`, `development_title`), and that the game can show |
| `quit` | the question whether to end the game |

A `screen` line may give `with`, the numbers the screen is asked for by name: `{"species": 3, "level": 1}` for
`practice_fight` (the species' number, and the level of its fleet: the hardest if `level` is left out). Any line may
give `locked_until`, the name of a variable of the game (a story flag): until the game in hand has set it (not zero) the
line is greyed and cannot be chosen, and reads `locked_says` (what unlocks it) in place of its label if that is given. A
game not begun has set nothing, so a locked line stays locked in a menu before a game is loaded. A practice fight of a
game with its own rules is fought in a new ship of its own and leaves the game as it is: its ship, hold, world, the
species' standing, and what its flow is told, are not touched. Nor does the drive take that game anywhere from it, or
a save be made from it. With a [practice ship](#the-ship) it flies a copy of that ship.

Leaving a game (Escape on the chart) goes back to the page it was started from. Mods may add lines under a pack's
pages (the program adds none of its own there: a pack's lines are its own).

### Where a new game starts: `rules/new_game.json`

A new game starts where the pack says, in any place a game can have:

```json
{"starts": {"room": "quay", "entry": "boat"}}
```

`starts` is one place, named by one of these keys:

- `room`: a [room](rooms.md) a script registers, with `entry` (one of the entries of its set file) and `arguments` (an
  object the script is given) if you want them;
- `scene3d`: a [3D scene](scenes-3d.md) a script registers, with `arguments`;
- `sequence`: a sequence of the pack, `sequences/<name>.json`;
- `screen`: a screen of the game, such as `chart`, `system_view`, `cockpit`, `talk` or `trade`, with `with`, what it is
  asked for by name: `{"screen": "talk", "with": {"species": 3}}`;
- `page`: a page of `menus.json`.

`starts` may also be a list of 1 to 16 places. Each opens as the one before it is left, so a sequence can lead into a
room:

```json
{"starts": [{"sequence": "arrival"}, {"room": "quay", "entry": "boat"}], "system": "Hollin"}
```

`system` is the system the ship is at, by its name; without it that is the first of the cluster.

- When the last place is a room, nothing lies under it, and [the leave key opens the Pause
  menu](rooms.md#a-room-with-nothing-under-it). To let the game be saved there, name `room` a checkpoint in
  [`rules/saving.json`](saves.md#where-a-game-may-be-saved-rulessavingjson). When the last place is something else and
  is left, the game goes back to its title.
- The file stands before a [flow](game-flow.md)'s answer to `game_started`. Without the file a new game starts as
  before: where the flow says, else in the opening fight or on the chart.
- [The pilot](pilot.md) is asked for before the first place opens.
- Only the pack's own file counts. A mod cannot change it.
- `starspeed-pack check` refuses a place the game does not have, and says which kinds of place there are;
  `starspeed --walk` opens each place and has a line for it (`new game (room quay, entry boat)`). A place that cannot be
  opened while playing is told on the error stream, and the next one opens.

**What a pack cannot do yet.** A pack that gives no cockpit (a picture, the ship models and `layouts/cockpit.json`) is
played on its plain chart. The journey is made there, by the drive, and the chart opens a system's page, where the game
trades and talks (the Salt Run test pack, `tests/fixtures/own_data_pack`, does so). The Pause menu is the cockpit's, so
the chart has none. The chart can save and load only where
[`rules/saving.json`](saves.md#where-a-game-may-be-saved-rulessavingjson) lists `chart`. With a [layout of the window pages](layouts-window-pages.md), a pack has the program's Settings and its
file dialog (from its menus), and the program can make its Pause. Alt-Q asks whether to end the program from anywhere,
in the frame the layout gives the question.

A sequence's steps are objects of one kind each:

| Step | What it does |
|---|---|
| `{"label": "top"}` | a place a jump goes to |
| `{"clear": 0}` | everything shown goes, and the page is of that colour |
| `{"picture": "logo", "x": 10, "y": 20, "colours": true}` | shows a picture, putting up its colours (unless `colours` is false) |
| `{"text": "WORDS", "x": 160, "y": 90, "colour": 250, "align": "centre"}` | shows words, their top at `y` and their left, middle or right at `x` |
| `{"sound": "music.title"}` | starts the sound of that name |
| `{"wait": 60}` | holds what is shown for that many ticks |
| `{"input": 300, "then": "top"}` | waits for a key, a pad's button or a click, then goes on at the label `then` (or at the next step); after that many ticks (0: never) it goes on without one |
| `{"jump": "top"}` | goes on at a label |
| `{"scene3d": "flyby"}` | plays the [3D scene](scenes-3d.md) of that name over the sequence, with no arguments; the sequence goes on as it ends (at the next tick where it cannot be played) |
| `{"room": "store_room", "entry": "hall"}` | enters the [room](rooms.md#entering-a-room) of that name over the sequence, by its entry `entry` where one is given, with no arguments; the sequence goes on as it is left (at the next tick where it cannot be entered; pack format 6) |

When its steps are over, or the player backs out (Escape) at any step, a sequence goes and the screen under it is back.
A sequence shows at most 4096 pictures and pieces of words at once; past that the oldest goes. A loop that shows a
picture or words each time round must have a `clear` in it, or a `wait` (of at least a tick), an `input` or a
`scene3d` or `room` step: one that has none is refused. The files are checked as the game starts: a
key that is not known, a value of the wrong kind or out of range, a label given twice, a jump to none, or a page,
picture or sequence that is not there, a screen a menu cannot open, the settings where they cannot be drawn, or a
layout that is wrong, stops
the launcher, which names the file and the place in it.

### Screens a pack cannot show

A pack's catalogue of screens (what a line's `screen` opens) lists only the screens its content can make. The chart and
the system page need a cluster; the cockpit, the engine room, the ending, the opening scenes and the screens drawn in
the cockpit need the files the table of
[what a game's content gives the screens](README.md#what-a-games-content-gives-the-screens) names. Asking for another
gives nothing, and asks for none of its files.

The talk and the trading page are different. A pack that gives no `layouts/talk.json` or `layouts/trade.json` still
has them: the game has a plain page of its own for each, which a system's page opens. A pack that gives some of their
files must give all they need.

Two tools say which screens a game cannot make. `starspeed-pack check` reports, as `screen '<name>'`, a talk, trading
page, ending, engine room, cockpit or system view that the pack gives some of the files for but not all. For the
ending, the engine room, the cockpit and the system view it also reports one whose subsystem `subsystems` lists while
the pack lacks what the screen needs. It names what is missing (see [the pack tool](pack-tool.md)).
`starspeed --data <pack> --walk` makes every screen the game can be asked for, with no window, and says which it cannot.
Without a `subsystems` key a game has every subsystem, so a pack with no ending files passes `check` and `--walk`
still says the ending cannot be made.

## The game's palette

Most screens are drawn with a palette of 256 colours, the entries 0 to 255, each one colour. A screen
puts up the palette of the picture it shows, and the colour numbers of `menus.json` and of the
layouts (a `colour`, a `text_colour`, the ending's `fades`, ...) are entries of that palette. A pack
therefore has **one palette**: every palette picture of the pack carries the same 256 entries, so
that a colour number means the same colour on every screen. "The game's palette" in these pages is
that palette, the 256 entries of the pack's palette pictures (the example's is made by
`tools/palette.py` in `packs/examples/small-trade`, which says what each range is for).

A pack can say what its colours are in [a file](#the-colours-file-coloursjson). What the file does not say is taken
from the picture behind the menus (the `background` of the page `menus.json` starts at, or else of the first page that
has one), where that is a palette picture.

- **Pictures are in full colour, or on the palette.** An RGB or RGBA PNG is **full colour**: it is drawn in its own
  colours, and brings none for a screen's words, which then have the game's palette. A **palette picture** is a PNG of
  colour type 3 (an indexed picture) with 8 bits to a pixel, which carries its table of 256 colours (`file picture.png`
  says `8-bit colormap`); its pixels are entry numbers. Every screen takes either.
- **Entry 0 is clear**: a picture's pixel of entry 0 is not drawn, so no opaque pixel of a picture
  uses it. On a menu page entries 240 to 255 are the toolkit's own (see the front end below).
- **The main picture of a screen in full colour.** The `background` of a page of `menus.json`, the `backdrop` of
  `layouts/window_pages.json` (Settings, Pause, the save and load window) and of [a form's
  skin](controls.md#pictures-in-full-colour), `map.picture` and `map.dim.picture` of
  [`layouts/chart.json`](layouts-chart.md), the pictures of [`layouts/engine_room.json`](layouts-engine_room.md), of
  [a system](layouts-system_view.md) and of [the trade page](layouts-trade.md) may be RGB or RGBA PNGs, with
  `format = 12`. A backdrop is drawn as large as its page, so one of twice the page's size (1280 by 720 for a page of
  640 by 360) shows every pixel in a window that large; the trade page's pictures are drawn a pixel to a unit. A display of 256 colours shows it in the nearest colours of the
  game's palette. So may [the cockpit's](ship-content.md#a-cockpit-in-full-colour) (`format = 12`), [a room's
  backdrop](rooms.md#a-backdrop-in-full-colour), [a talk's terrain](layouts-talk.md#a-terrain-in-full-colour), a
  [sprite's](sprites.md#a-sprite-in-full-colour) sheet, [the ending](layouts-ending.md#an-ending-in-full-colour), a
  skin's parts and [the sprites of a blow](fight-world.md#sprites-of-a-blow-in-full-colour) (`format = 11`), and the frames of
  [a speaker that is a flip-book](ship-content.md#scenes2dnamejson-a-flip-book-scene) and the `background` of
  [the pilot's page](pilot.md) (`format = 12`). No picture has to be a palette picture.
- **`full_colour`, the older spelling.** Each of those backdrops, the cockpit's `picture` and `map.picture` may have
  `full_colour` beside it: `"background": "title", "full_colour": "title_full"`. With a palette picture under it, that
  one gives the page its colours and is what a display of 256 colours shows, and the one in full colour is drawn over
  it, as large. It needs `format = 11`. With none under it, it is the backdrop itself, and needs `format = 12`.
- **What is still told.** A grey picture with no palette says no colours: behind a menu its words are drawn in the
  colours the last screen left, the engine room cannot be made of one, and a trade page with neither a palette picture
  nor two in full colour stops the game as it loads.
  `starspeed-pack check` says so for each. A picture in full colour takes no part in palette effects
  ([drawing](drawing.md)).
- **All on the same 256 entries.** A palette picture whose table differs draws the entries the
  layouts name in other colours on its own screen; `check` warns, and `starspeed-pack palette <dir>`
  lists the pictures that differ.
- **Sizes.** A picture and a cut of a sheet are drawn at their own pixel size in the layout's units
  (a page's `space`), never fitted to it. Make each at the size of its place. `check` warns of one
  that is more than twice as wide or as high as the space it is drawn in.

An image generator gives full-colour pictures, much larger than the screen. `starspeed-pack picture`
scales one to the size asked for, and with `--palette` writes it on the palette of a picture of the pack
([the pack tool](pack-tool.md#picture)); the example's `tools/pictures.py` does the same for its
eight painted pictures.

### The colours file (`colours.json`)

`colours.json`, beside `game.toml`, gives the pack's colours names, so that a pack needs no palette picture to say what
a colour is:

    {
      "named_colours": {
        "gold": [240, 200, 60],
        "rust": [150, 70, 40],
        "panel": {"rgb": [20, 24, 40], "entry": 17}
      }
    }

- **A name** has letters, digits, `_` and `-`, and begins with a letter. There may be any number of names.
- **A colour** is its red, green and blue, each 0 to 255. Where a colour number already in use must mean it, give it
  as `{"rgb": [...], "entry": N}`: entry `N` (1 to 255) of the game's palette is then that colour. Entry 0 is what is
  clear in a picture, and cannot be given. The interface puts its own colours in 240 to 255 on most screens, so keep to
  1 to 239. Two names may share an entry only if they are the same colour.
- **The game's palette** is made in this order: the entries the file gives; then the palette picture behind the menus,
  if the pack has one; then a built-in set (1 to 15 plain colours, 16 to 231 a cube of six steps each of red, green and
  blue, 232 to 239 greys, 240 to 255 the interface's own).
- **A colour with no `entry`** takes one that is that colour already. With no palette picture behind the menus it is else
  given a free one, from 239 down to 16. Do not count on its number: give an `entry` to a colour that is used by number.
- The palette is used where a screen has none of its own: a [room](rooms.md#a-backdrop-in-full-colour) whose backdrop
  is in full colour, a [talk](layouts-talk.md#a-terrain-in-full-colour) whose terrain is, a sprite [drawn in Aseprite](sprites.md#a-sprite-drawn-in-aseprite-spritesnamease) in indexed
  colour, and the pack tool. A screen that shows a palette picture still puts up that picture's palette, so
  `check` warns of a picture whose entries differ from those the file gives. `--palette mygame/colours.json` brings a
  picture onto it.
- The names are for [the keys that take a colour](#how-a-colour-is-given). In a game of 256 colours `check` warns of a
  name whose colour can get no entry of the game's palette.
- A pack with the file must say `format = 11`. A mod's `colours.json` takes the place of the pack's. A pack without the
  file is as it was.

### How a colour is given

A colour is written in one of three ways:

- **a palette entry**, `250`: the colour that entry has on the screen it is drawn on;
- **red, green and blue**, `[240, 200, 60]`, each 0 to 255 (`{240, 200, 60}` in a script);
- **a name** of the pack's [`colours.json`](#the-colours-file-coloursjson), `"gold"`: that colour, whatever entry the file gives it.

The last two came with format 11: a layout or menu that uses one must say `format = 11`. They are taken by:

- `menus.json` (`clear`, the `colours` of the lines and the `colour` of `words`) and a sequence's `clear` and `colour`;
- the boxes of words and choices ([`layouts/boxes.json`](layouts-boxes.md), those of a 3D scene's set, and those a script gives);
- [`layouts/window_pages.json`](layouts-window-pages.md): `clear`, the colours of the words and windows, `menu_controls`;
- a [room](rooms.md)'s `colour`, and the `colour` of `r.caption` and `r.say`;
- in a [3D scene](scenes-3d.md), the `colour` of `s.caption` and `s.rect`, and the `to` of `s.fade`;
- the `theme`, `tint`, `clear` and looks of a [form](controls.md) and its skin, and the `colour` and `value_colour` of
  [its single words](controls.md#colours-of-single-words);
- every single colour of the layouts of the [chart](layouts-chart.md), the [system page](layouts-system_view.md), the
  [trading page](layouts-trade.md), the [talk](layouts-talk.md), the [engine room](layouts-engine_room.md) and the
  [ending](layouts-ending.md), and the `colour` and `name_colour` of a script's
  [mark on the chart](README.md#marks-on-the-chart).

With format 12 so do the cockpit ([`layouts/cockpit.json`](layouts-cockpit.md), `layouts/cockpits/` and
[`content/cockpit.json`](ship-content.md), the radar's colours among them) and what a blow shows
([`rules/fight_effects.json`](fight-world.md)). There a colour is put in an entry below 192 that no picture, model or
number of the cockpit, the fights and the layouts is drawn in: it is the same entry on every screen of the cockpit.

A key that names a **run** of entries still takes numbers alone, as it says what is in the palette: the chart's
`star_colours` and the `colours` of its planets, the ending's `glow` and the `colours` of its `fades`, the `first` of a
terrain's `turns`.

**A game in true colour** (every one that does not [say otherwise](#the-window-and-the-picture-display)) draws
`[red, green, blue]` and names in that very colour, however many a screen has and whatever its pictures use. So are the
colours of a scheme of controls. One place still puts them in entries: the cockpit and the fights (below 192, as above).

**In 256 colours**, and in that one place, the game draws in palette entries all the same. A colour the screen's
palette already has is drawn in the entry it has there; any other is put, while the screen is up, in an entry below 240
that no picture or number on the screen uses. Where none is left it is drawn in the nearest colour there is, and `check`
warns of it where it can tell before the game is played (menus, sequences, the window's pages, forms, a room's backdrop,
the layouts of the game's own pages). A palette picture that leaves some entries unused has room for them.

## Formats the game reads

The readers are vendored (no build downloads them), and each takes a file's bytes and refuses what is cut short, of a
kind it does not know, or larger than it will read.

- **PNG** (`lodepng`). A picture with a palette and at most 8 bits to a pixel is read as its **indices and palette**:
  a colour given twice stays two entries, so a game that changes one palette entry changes only the pixels that name it.
  A grey picture of at most 8 bits is its values; anything else (a 16-bit grey included) is 8-bit colour with alpha.
  Pictures up to 16384 pixels either way and 64 million in all.
- **Recordings** (`dr_wav`, `stb_vorbis`, `dr_flac`, `dr_mp3`): WAV, Ogg Vorbis, FLAC and MP3, told apart by their
  first bytes and read, a piece at a time, as 16-bit samples at the file's own rate, up to ten minutes at 48000 frames a second.
- **Models** (`cgltf`): glTF as a binary `.glb` (or a text file with its data inside it): the triangles of the meshes
  with their nodes' places applied, normals, texture coordinates, base colours and pictures, a material's emissive
  factor and its colour run (`extras.colours`, see the notes on drawing). A file whose data is in
  another file is refused. At most a million triangles and four million points; accessors must have data behind them.
  A model keeps glTF's axes (+y up, +z the nose, +x its left): the game turns it half a turn about the up axis where
  it draws it, so that a ship with a heading of 0 (flying away from the camera) shows its stern and one flying at the
  camera shows its bow. A model needs no turning of its own.
- **Music** (Standard MIDI Files, format 0 or 1): the tracks' events as the game's own writer keeps them (system-exclusive
  messages too), played on a SoundFont 2 bank (`.sf2`) by TinySoundFont, or note for note on the emulated Roland MT-32
  when a cue says `mt32` and the player has chosen that device.

The recordings and MIDI files a pack's `cues.json` names are played, mixed, as [sounds by name](sound.md) says.
How models and pictures are drawn is on [drawing](drawing.md). A pack lists the meshes of a set in `models/<set>.json` (see [the tables a fight is made from](ship-content.md)); the launcher does not give the presentation a source of them, so they are drawn where a game's module does, with the content's `meshes`.
