# Sprites and rooms: the whole layer in one read

Experimental: a later version may change any of this. This page tells what the 2D layer of sprites and rooms is, how
its files go together, which pack format each part needs, every technical ceiling it holds to, what the checker's
commonest messages mean and how to test a room. The long pages have the whole of each part: [sprites](sprites.md),
[rooms](rooms.md), [rooms drawn in Tiled](tiled-rooms.md), [the pack tool](pack-tool.md), [testing](testing.md) and
[saves](saves.md).

The example pack [`packs/examples/small-rooms`](../../../packs/examples/small-rooms/README.md) has every part in one
place, a five-minute evening at a harbour chandlery: its README says where each part is. Small Trade's lamp wheel and
store room ([`small-trade`](../../../packs/examples/small-trade/README.md)) and Small Flight's warden
([`small-flight`](../../../packs/examples/small-flight/README.md)) are smaller examples of some of them.

## What there is

| Part | What it is | Its files | Long page |
|---|---|---|---|
| A sprite | frames cut from one palette picture, each shown its own ticks, in named runs (tags), with events, points, layers and a hit test | `sprites/<name>.json` and its sheet, or `sprites/<name>.ase` | [sprites](sprites.md) |
| An Aseprite sprite | an `.ase` of indexed colour on the game's palette, read as it is, or imported to JSON and a sheet | `sprites/<name>.ase` | [Aseprite](sprites.md#a-sprite-drawn-in-aseprite-spritesnamease) |
| A sprite speaker | a talk's speaker that plays `idle` while silent and `talk` while it speaks | `scenes/2d/<name>.json` (`kind: "sprite"`), named by a conversation's `pan` | [speakers](sprites.md#a-speaker-that-is-a-sprite-scenes2dnamejson) |
| A room | a picture the player points into: a backdrop and objects over it, run by a script | `rooms/<name>.json` (the set file) and the script's `starspeed.room` | [rooms](rooms.md) |
| Objects and hotspots | sprites in named states, and areas drawn as nothing; a click runs a handler that may wait | the set file's `objects`, the script's `on_click`, `on_frame` | [objects](rooms.md#the-objects) |
| Words, choices and talks | words in a box over an object, answers in a strip, a talk of the game's shown in the room | the script's `r.say`, `r.choice`, `r.talk`; `layouts/boxes.json` (`speech`, `strip`) | [words](rooms.md#words-and-choices), [talks](rooms.md#talks-in-a-room) |
| Actors and walking | objects that walk in a costume, the player's actor walking where the player points, walkable areas with holes, walk-behinds, a scale line | the set file's `walkable`, `walk_behinds`, `scale`, `actors` (format 2) | [walking](rooms.md#walking) |
| Entries and exits | named places a room is entered at; objects that leave it, or go on to another room | the set file's `entries`, an object's `exit` (format 3) | [entries and exits](rooms.md#entries-and-exits) |
| Windows | panes of the backdrop that show what is truly outside: the world, the sun, the ships | the set file's `windows` (format 4) | [windows](rooms.md#windows) |
| Trade over a room | the game's trade page over the room, its trader told as it opens and closes | the script's `r.trade`, `on_trade` | [trade](rooms.md#trade-over-a-room) |
| A room's state from a talk | a conversation's actions that change the room it is shown in | `room_state:` in a graph's `actions` | [room_state](rooms.md#a-rooms-state-from-a-talk) |
| A new game that starts in a room | the room opens first, with nothing under it: the leave key opens the Pause menu | `rules/new_game.json` | [where a new game starts](packs.md#where-a-new-game-starts-rulesnew_gamejson) |
| Saving in a room | the save key in a room at rest; the load enters the room again as it stood | `rules/saving.json` (`"inside": {"room": ...}`, or `"checkpoints": ["room"]`) | [saving](rooms.md#saving-in-a-room) |
| A room drawn in Tiled | a map of the Tiled editor, exported as JSON, made into a set file by the pack tool | `rooms/<name>.tmj` | [Tiled](tiled-rooms.md) |
| The preview | a picture of what a set file says, drawn over its backdrop | `starspeed-pack room preview` | [preview](tiled-rooms.md#the-preview) |

## How the files go together

```
game.toml               format = 6, script = "scripts/<s>.lua"
scripts/<s>.lua         starspeed.room("<room>", {set = "<room>", talks = {...}}, function(r, args) ... end)
  |                       the room's function and its objects' handlers; r.talk shows a talk it names
  +-- rooms/<room>.json   the set file: space, backdrop, objects, walkable, walk_behinds, scale, actors, entries
  |     |                   written by hand, or by `starspeed-pack room import rooms/<room>.tmj`
  |     +-- pictures/<backdrop>.png          a palette picture on the game's palette, or one in full colour
  |     +-- sprites/<sprite>.json | .ase     each object's "sprite" and each actor's "costume"
  |           +-- sprites/<sheet>.png        the JSON's sheet, beside it: a palette picture, or one in full colour
  +-- dialog/<graph>.json  a conversation the room shows: its actions room_state:... change the room
dialog/conversations.json  each conversation's "pan": scenes/2d/<pan>.json, a sprite speaker (kind "sprite")
rules/new_game.json      "starts": {"room": "<room>", "entry": "<entry>"}: a new game starts in it
rules/saving.json        "inside": {"room": "system_view"}: the game may be saved in a room over that checkpoint;
                         "checkpoints": ["room"]: in a room by itself
layouts/boxes.json       the boxes "speech" and "strip" over a room's words and answers (as it likes)
layouts/window_pages.json  where the save and load dialog is drawn, in a game with no cockpit
cues.json                the sounds r.sound and r.music name
ASSETS.toml              each file's entry; an import prints the entry of what it writes (--ledger)
```

- **A room is entered** by a new game's start (`rules/new_game.json`), a conversation's action `room:<room>` or
  `room:<room>:<entry>`, a menu line or a sequence step, a script's `starspeed.room_open` (a request, opened at the
  next safe point), or another room's exit or `r.go_to`. A room entered from a talk shows no talk of its own (rooms do
  not nest); one entered by a script's request as that talk closes may.
- **A set file made from a map** is what the game reads; the map is the author's. `starspeed-pack check` imports the
  map again and warns where the set file is not what it imports to. A map cannot hold an object's `states`: write them
  by hand in the set file once, and each import keeps them.
- **A 3D model** can be [drawn into a sprite](sprites.md#sprites-from-3d-models) with `starspeed-pack sprite render`.
- **An `.ase`** is read as it is where there is no JSON of its name; `starspeed-pack sprite import` writes the JSON and
  its sheet, which the game then reads instead (keeping the JSON's events, layers and `hit`).
- **The palette.** A backdrop may be [in full colour](rooms.md#a-backdrop-in-full-colour); its sprites are then on the game's
  palette, or [in full colour](sprites.md#a-sprite-in-full-colour) themselves. Else a room's picture is shown in its backdrop's palette, entries 240 to 255 given to the toolkit's
  colours: draw a room's pictures and sprites in entries 1 to 239 (0 is clear).

## Which pack format each part needs

A pack says the format it needs in `game.toml` ([pack formats](packs.md#which-starspeed-a-pack-needs)); the check
reports a part a pack's format is too low for, naming the format to say.

| Format | What it brought |
|---|---|
| 3 | sprites (`sprites/`, JSON or Aseprite) and sprite speakers (`scenes/2d/` of kind `"sprite"`) |
| 4 | rooms: set files (format 1) and `starspeed.room`; later under the same format, words, choices and talks in rooms (`r.say`, `r.choice`, `r.talk`, `talks`, `room_choice`, the boxes `speech` and `strip`) |
| 5 | walking: set files of format 2 (walkable areas, walk-behinds, a scale line, actors, an object's `baseline`, `walk_to` and `facing`) and the actors' calls |
| 6 | entries and exits (set files of format 3), a menu line or a sequence step that enters a room, `room:<name>:<entry>`, `room_state:`, saving in a room, and the calls `r.go_to`, `r.entry`, `r.loaded`, `r.var`, `r.set_var` and `r.trade` |
| 7 | windows (set files of format 4), a set file's `outline` and an actor's `pilot` |
| 11 | sprites [in full colour](sprites.md#a-sprite-in-full-colour), with their `dye_mask`; where a new game starts (`rules/new_game.json`) and `room` as a checkpoint of `rules/saving.json`; set files of format 6 (the arrow keys that walk, the `font` of a room's words, objects that are `scaled`), a caption's `font`, and a room over a room (`r.visit`) |

A set file says its own `format` too: 1 for a room, 2 with walking, 3 with entries or exits, 4 with windows. The import writes the
lowest that holds what the map has.

## Technical ceilings

There is no limit to how much a pack may give but these, kept so that a damaged or hostile file or script cannot run
the program out of memory or its numbers' range. Each is said as such where it is met; each row links to the page that
tells it.

| Technical ceiling | Value | Page |
|---|---|---|
| a sprite's frames | 4096 | [sprites](sprites.md#a-sprite-spritesnamejson) |
| a sprite's tags, those `mirror_as` makes counted | 256 | [sprites](sprites.md#a-sprite-spritesnamejson) |
| a sheet, and a frame of an Aseprite file, each way | 4096 pixels | [sprites](sprites.md#a-sprite-spritesnamejson) |
| the pixels of a sprite's frames all told | 67108864 (64 MPx) | [sprites](sprites.md#a-sprite-spritesnamejson) |
| a frame's ticks | 1 to 7000 | [time](sprites.md#time) |
| a tag's `repeat` | 65535 | [tags](sprites.md#tags) |
| events of one tag | 256 | [sprites](sprites.md#a-sprite-spritesnamejson) |
| a sprite's points | 32 | [sprites](sprites.md#a-sprite-spritesnamejson) |
| a sprite's layers | 8 | [sprites](sprites.md#a-sprite-spritesnamejson) |
| a name of a tag, an event, a point or a layer | 32 letters | [sprites](sprites.md#a-sprite-spritesnamejson) |
| a sheet's name and a layer's sprite's name | 64 letters | [sprites](sprites.md#a-sprite-spritesnamejson) |
| a frame's origin, a point's place | -4096 to 4096 | [points](sprites.md#points-and-layers) |
| an Aseprite file | 64 MiB | [Aseprite](sprites.md#a-sprite-drawn-in-aseprite-spritesnamease) |
| an Aseprite file's frames | 4096 | [Aseprite](sprites.md#a-sprite-drawn-in-aseprite-spritesnamease) |
| an Aseprite file's frames times their size | 64 MPx | [Aseprite](sprites.md#a-sprite-drawn-in-aseprite-spritesnamease) |
| an Aseprite file's drawn cels on the canvas, over all its frames | 256 MPx | [Aseprite](sprites.md#a-sprite-drawn-in-aseprite-spritesnamease) |
| an Aseprite file's layers, and the cels of one frame | 64 each | [Aseprite](sprites.md#a-sprite-drawn-in-aseprite-spritesnamease) |
| an Aseprite file's tags | 255 | [Aseprite](sprites.md#a-sprite-drawn-in-aseprite-spritesnamease) |
| an Aseprite file's slices' keys | 128 | [Aseprite](sprites.md#a-sprite-drawn-in-aseprite-spritesnamease) |
| an Aseprite file's palette | 256 entries | [Aseprite](sprites.md#a-sprite-drawn-in-aseprite-spritesnamease) |
| a sprite speaker's `talk_ticks` | 0 to 70000 each | [speakers](sprites.md#a-speaker-that-is-a-sprite-scenes2dnamejson) |
| a sprite speaker's `space` | 1 to 16384 each way | [speakers](sprites.md#a-speaker-that-is-a-sprite-scenes2dnamejson) |
| a set file's size | 16 MiB | [rooms](rooms.md#technical-ceilings) |
| objects and lists inside each other in a set file | 256 deep | [rooms](rooms.md#technical-ceilings) |
| objects and actors of a room at once | 4096 | [rooms](rooms.md#technical-ceilings) |
| states of one object | 256 | [rooms](rooms.md#technical-ceilings) |
| corners of one area (a hotspot's polygon) | 256 | [rooms](rooms.md#technical-ceilings) |
| a place, each way | 65536 units either way | [rooms](rooms.md#technical-ceilings) |
| an object's name, a caption, words said, an answer | 4000 letters and 16000 bytes | [rooms](rooms.md#technical-ceilings) |
| words said up at once, and their bytes | 4096, and 1 MiB | [rooms](rooms.md#technical-ceilings) |
| answers of one choice, and their bytes | 4096, and 1 MiB | [rooms](rooms.md#technical-ceilings) |
| lines of words shown in one box at once (more are paged) | 4 | [words](rooms.md#words-and-choices) |
| captions up at once | 4096 | [rooms](rooms.md#technical-ceilings) |
| sounds that loop at once; sounds and tunes asked for in one tick | 4096; 4096 | [rooms](rooms.md#technical-ceilings) |
| names the frames fire in one tick | 65536 | [rooms](rooms.md#technical-ceilings) |
| threads of a room at once | 4096 | [rooms](rooms.md#technical-ceilings) |
| the ticks of one wait or one caption | 2147483647 | [rooms](rooms.md#technical-ceilings) |
| instructions run in one tick of a room, all its threads together | no limit, or the pack's own ([`script_instructions`](packs.md#a-limit-on-the-scripts-script_instructions)) | [rooms](rooms.md#technical-ceilings) |
| the memory of the script | 64 MiB | [rooms](rooms.md#technical-ceilings) |
| corners of a room's walkable areas, their holes' counted | 256 | [walking](rooms.md#the-set-file-1) |
| holes of one walkable area | 85 | [walking](rooms.md#the-set-file-1) |
| the work of joining the corners of a room's walkable areas, all together | 16000000 edge tests | [walks](rooms.md#walks) |
| walks asked for in one tick of a room | 16 | [walks](rooms.md#walks) |
| the work of the ways found in one tick of a room | 4000000 edge tests | [walks](rooms.md#walks) |
| walk-behinds of a room | 256, of 3 to 256 corners | [rooms](rooms.md#technical-ceilings) |
| the boxes about a room's walk-behinds | 16777216 units all told | [rooms](rooms.md#technical-ceilings) |
| an actor's speed | 65536 units a second | [rooms](rooms.md#technical-ceilings) |
| a scale | 400 percent | [rooms](rooms.md#technical-ceilings) |
| entries of a set file | 256 | [entries](rooms.md#entries-and-exits) |
| rooms gone through one after another at their first tick | 16 | [entries](rooms.md#entries-and-exits) |
| a room's variable | -2147483647 to 2147483647 | [rooms](rooms.md#technical-ceilings) |
| what a saved game keeps of a room | 1 MiB | [saving](rooms.md#saving-in-a-room) |
| a saved room's tick | 9223372036854775807 | [rooms](rooms.md#technical-ceilings) |
| tables inside tables in a saved room's arguments | 64 deep | [saving](rooms.md#saving-in-a-room) |
| objects and lists inside each other in a saved game's text | 256 deep | [saves](saves.md) |
| the walk's playings from one entry of a room; of a room in all | 1024; 16384 | [checking](rooms.md#checking-rooms) |
| the walk's ticks of one playing of a room | 36000 (`--walk-ticks`) | [testing](testing.md#on-the-command-line) |
| a run of `--room` with no window and no `--ticks` | 360000 ticks | [testing](testing.md#on-the-command-line) |
| a map of the Tiled editor | 16 MiB | [Tiled](tiled-rooms.md#technical-ceilings) |
| objects and lists inside each other in a map | 64 deep | [Tiled](tiled-rooms.md#technical-ceilings) |
| layers of a map | 256 | [Tiled](tiled-rooms.md#technical-ceilings) |
| objects of a map | 8192 | [Tiled](tiled-rooms.md#technical-ceilings) |
| properties of a map or of one object | 64 | [Tiled](tiled-rooms.md#technical-ceilings) |
| cells of a tile layer | 1048576 | [Tiled](tiled-rooms.md#technical-ceilings) |
| tilesets of a map | 256 | [Tiled](tiled-rooms.md#technical-ceilings) |
| the pictures of a map's tilesets, together | 16777216 pixels | [Tiled](tiled-rooms.md#technical-ceilings) |
| pixels drawn for a map's layers, all together | 268435456 | [Tiled](tiled-rooms.md#technical-ceilings) |
| a map's width and height in tiles, and its tiles' size | 65536 each | [Tiled](tiled-rooms.md#technical-ceilings) |
| a whole number given as a property | 4294967296 either way | [Tiled](tiled-rooms.md#technical-ceilings) |
| the preview's picture, and the backdrop it reads | 16777216 pixels each | [preview](tiled-rooms.md#the-preview) |
| the preview's `--scale` | 1 to 4 | [preview](tiled-rooms.md#the-preview) |

## Common messages, and what to do

The checker (`starspeed-pack check <pack>`) prints a fault as `file: place: what`, and a warning with `warning:` before
it; the start of each, as it says it:

| Message | What to do |
|---|---|
| `game.toml: format: rooms/<room>.json has entries or exits (its format 3), which pack format 6 brought` | say `format = 6` in `game.toml` (the same for walking and 5, rooms and 4, sprites and 3) |
| `rooms/<room>.json: (file): is not there, and the room '<room>' (registered by mod <id>) is entered with it` | give the set file, import the map, or register the room with `set = false` |
| `rooms/<room>.json: objects[2] (clock).sprite: names the sprite 'x', which cannot be had` | name a sprite of `sprites/` (its `.json`, or its `.ase`) |
| `rooms/<room>.json: objects[2] (clock): 'state' names the state 'x', which the object has not` | name a state of its `states` (written by hand in the set file; an import keeps them) |
| `rooms/<room>.json: actors[0] (captain).costume: the sprite 'captain' has not the tags walk_n` | give the costume `stand_` and `walk_` tags of the four straight ways (`mirror_as` makes `_w` of `_e`) |
| `rooms/<room>.json: walkable[0].holes[0]: is not inside the area's outline, apart from it` | keep each hole inside its outline, touching neither it nor another hole |
| `rooms/<room>.json: objects[1] (pegboard): 'facing' must be one of "s", "sw", ...` | the values are checked as the game reads them: give one it takes |
| `dialog/<graph>.json: ...: names the room 'x', which no script of the game registers` | register the room in the script, or mend the action's name |
| `dialog/<graph>.json: ...: room_state:entered=1: 'entered' is a variable the program keeps` | `entered` is read, not set: use a variable of your own |
| `scenes/2d/<pan>.json: 'talk': the sprite <name> has no tag 'x'` | give the sprite the speaker's `idle` and `talk` tags, or name the ones it has |
| `rules/saving.json: (file): the game says where it may be saved, but cannot show the save and load dialog` | give `layouts/window_pages.json` ([window pages](layouts-window-pages.md)), or a cockpit |
| `warning: rooms/<room>.json: (file): is not what rooms/<room>.tmj imports to (they differ at /seed)` | import the map again, or take it away: the game reads the set file |
| `warning: pictures/<room>.png: (file): is not what the tiles of rooms/<room>.tmj are drawn as` | import the map again: the game shows the picture |
| `warning: rooms/<room>.tmj: (file): is a Tiled map with no set file rooms/<room>.json beside it` | import it (`starspeed-pack room import`), or take it away |
| `warning: rooms/<room>.json: objects[2] (clock).walk_to: is outside every walkable area` | put the `walk_to` on the floor (the actor walks to the nearest point it can reach) |
| `warning: sprites/<name>.json: (file): no speaker ..., no sprite's layer, no room's set file and no suit of pilot.json names it` | a room's script may still make an object of it (`r.object{...}`); else take it away |
| `warning: sprites/<name>.json: (file): is not what sprites/<name>.ase imports to` | import the `.ase` again: the game reads the JSON |

What a room's script does is known only by playing it: an error there ends the room, and the log says why, with the
file and the line. The walk (below) plays every room and says which cannot be made.

## Testing a room

- **`starspeed-pack check <pack>`**: every set file, sprite, speaker and map read as the game reads them, and judged
  against the pack (above). With `--provenance ASSETS.toml`, the ledger too.
- **`starspeed --data <pack> --walk`**: enters each room a script registers, in a new game, as its set file puts its
  actors and then by each of its entries, and acts on each object, answering each choice each way: `walk: room
  (chandlery): made (N clicks)`, or `not made` with why ([checking rooms](rooms.md#checking-rooms)).
- **`starspeed --data <pack> --room <room> [--entry E] [--args JSON] [--clicks "x,y;..."] [--answers N,...]
  [--ticks N] [--shot FILE.png [--shot-tick N]]`**: one room alone, in a new game thrown away, with or without a
  window ([trying a room](rooms.md#trying-a-room)).
- **`starspeed-pack room preview rooms/<room>.json`** (or the `.tmj`): the room's walkable areas, holes, hotspots,
  exits, entries, walk-behinds and scale line drawn over its backdrop, with no game ([the preview](tiled-rooms.md#the-preview)).
- **Recordings**: `starspeed --data <pack> --record FILE` writes what the player did; `--replay FILE --shot FILE.png`
  plays it with no window and prints the screen it ends on and the state's hash, the same on every machine
  ([recorded input](testing.md#recorded-input)). The pointer is told in the room's units, so a recording plays the same
  at any window size. small-rooms' four recordings enter its three rooms, talk, trade, save and load; a line
  `# expect-screen: room.<room>` names the screen each must end on.
- **A save in a room**: save with Alt+G in a room at rest, load with Alt+L; the room comes back as it stood, its
  function run again with `r.loaded()` true ([saving in a room](rooms.md#saving-in-a-room)).
