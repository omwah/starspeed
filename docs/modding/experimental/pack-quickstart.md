# Pack quickstart

*Experimental.* A pack is a game made of files; one that flies and fights also needs a short Lua
script. This page takes you from nothing to a pack that is checked, walked and replayed, by copying
a small complete one. The long pages are linked.

## 1. What you need

`starspeed` and `starspeed-pack` (built, or from a release), on your path or written with their
folders (for example `build/linux-debug/app/starspeed`). The example pack is
`packs/examples/small-trade` in the source tree: files, it trades and talks (and a short script
runs its lamp wheel, a [room](rooms.md)). For a game that flies, copy
`packs/examples/small-flight` instead: files and a Lua script (section 12). For rooms the
player points into, `packs/examples/small-rooms` has every part (section 14).

## 2. Copy the example

    cp -r packs/examples/small-trade mygame     # or packs/examples/small-flight, if it flies

Open `mygame/game.toml`; change `id` (lower case letters, digits, `-`, `_`) and `name`. Keep
its `format` (6 for small-trade). Then `starspeed-pack check mygame` prints nothing and exits 0:
the pack is good.

## 3. The loop

Edit a file, then run all three. Each must end as shown.

    starspeed-pack check mygame
    starspeed --data mygame --walk
    starspeed --data mygame --replay mygame/recordings/trade.input

- `check` prints nothing. A problem is one line: the file, the place, what to do.
- `--walk` makes every screen the game has. It prints `walk: ... made` lines, then
  `walk: 11 made, 0 not made` (for the example), exit 0.
- `--replay` plays a recording with no window and prints `replayed 400 ticks, ... screen trade`.
  Add `--shot out.png` to write the last picture, and look at it. `starspeed --data mygame` opens
  the game in a window.

## 4. The files

| File or folder | What it is | Long page |
|---|---|---|
| `game.toml` | id, name, `format`, `subsystems`, `[display]` | [packs](packs.md) |
| `species.json`, `clusters/`, ... | people, systems | [data](packs.md#the-games-own-data-files) |
| `rules/items.json` | the goods | [items](items.md) |
| `rules/ports.json` | where a ship can dock, for a game that flies | [docking ports](ports.md) |
| `layouts/*.json` | where each screen puts things | [trade](layouts-trade.md) |
| `dialog/`, `words/` | talks | [files](packs.md#what-a-packs-files-hold) |
| `scenes/2d/` | 2D scenes (format 2) | [format](packs.md#which-starspeed-a-pack-needs) |
| `sprites/` | a talk's speaker that idles and talks; Aseprite files too | [sprites](sprites.md) |
| `rooms/` | a picture to point into, run by a script; actors who walk | [rooms](rooms.md#walking) |
| `rooms/` (format 3) | entries, exits, trade over a room | [exits](rooms.md#entries-and-exits) |
| `rooms/` (format 4) | windows that show what is outside | [windows](rooms.md#windows) |
| `rooms/*.tmj` | a room drawn in the Tiled editor, imported | [Tiled](tiled-rooms.md) |
| `scripts/` | a room's words, choices and talks | [speech](rooms.md#words-and-choices) |
| `menus.json`, `sequences/` | title, menus | [packs](packs.md) |
| `fonts/*.json`, `fonts/*.png` | the letters and their measures | [fonts](drawing.md#fonts) |
| `recordings/` | recorded input that proves each screen | [testing](testing.md) |

[The pack tool](pack-tool.md) says what `check`, `picture` and `palette` do. The example's README
lists every file.

## 5. Pictures and the palette

Most screens draw in one 256-colour palette ([the game's palette](packs.md#the-games-palette)): a
screen puts up the palette of the picture it shows, and every colour number in `menus.json` and the
layouts is an entry of it. So the menu's `background`, `pictures/systems/*`, the chart's map, the
engine room's backdrop, `pictures/ending.png` and every picture a `scenes/2d/*.json` names must be
**8-bit palette PNGs carrying the same 256 entries**. A full-colour one (RGB or RGBA) is not drawn:
the system page and the map are left out, and a menu's words come out in the wrong colours. (The
backdrop of a room is the exception: it [may be in full colour](rooms.md#a-backdrop-in-full-colour).)

An image generator gives full-colour pictures, far larger than the screen. Scale each to its place
(640 by 360 for a background) and put it on the palette (the example's scenic colours are entries
1-63 and 96-215; 216-255 are its drawn parts):

    starspeed-pack picture art/title.png mygame/pictures/title.png \
        --palette mygame/pictures/chart_table.png --size 640x360 --entries 1-63,96-215
    starspeed-pack palette mygame     # pictures that are full colour or on another palette

Make a sheet that layouts cut (buttons, icons) at the size they cut, not the layout to fit it.

## 6. Recordings and key codes

A recording is a text file ([format](testing.md#recorded-input)): the line `starspeed-input 1`,
then `seed 3` and `intro 0`, steps such as `10 down key:return` and `11 up key:return`, and
`400 end`. A comment line `# expect-screen: trade` names the screen it must end on. Copy a file from
`mygame/recordings/`, change the steps, replay it, and compare the screen it prints with
the comment.

Which codes work depends on the page. Replayed on the example and on a pack made with
`starspeed-pack new`:

- A page the pack gives no layout for (a default page: chart, system, trade, talk) takes the arrow
  keys (`key:up`, `key:down`, `key:left`, `key:right`), `key:return` to choose or travel, and
  `key:escape` to go back. Letters do nothing there.
- A page with a layout of the pack's own takes the same arrow keys. In the example the chart takes
  `key:down` and `key:right` (next system), `key:up` and `key:left` (previous) and `key:return`
  (travel), and `key:escape` goes back to the menu; its map is chosen by the pointer, and a click
  on the chosen system travels. The trade page takes the arrows, `key:return` and `key:escape`; on
  a system page `key:down` and `key:return` move to a line and choose it. The original games' keys
  (`key:.`, `key:,`, `key:s`, `key:a`, `key:c`) still work on a page with a layout of its own.
- Every code is in [the controls](../../controls.md) and printed by `starspeed --controls`.
- The pointer: `pointer X Y` (pixels of the picture, put in two steps one tick apart), then
  `mouse:left`. `trade.input` and `talk.input` do this.

`--keys` taps one key a tick and draws once, so it cannot wait out a screen that needs ticks: for
more than one screen use `--replay`.

## 7. Three rules that catch people

1. `layouts/trade.json` has three lists with one entry for each item of `rules/items.json`:
   `items.pictures`, `words.items` and `words.about`
   ([lists](layouts-trade.md#lists-with-one-entry-per-item)).
2. Every outcome of `layouts/ending.json` needs `paragraphs` (its `prompt` goes with it), or its
   picture alone (`scene` or `cut`, no words page). `check` does not see this; `--walk` does.
3. Species numbers start at 2 (1 is the player's people).

## 8. `format`

`format = N` in `game.toml` says which pack format the game needs (2 for 2D scenes in
`scenes/2d/`, 3 for sprites, 4 rooms, 5 walking in them, 6 entries, exits and saves in rooms:
`check` names the one to say). 2D scenes left in `scenes/*.json` are refused: move them
(`starspeed-pack folders --fix`) and say format 2 or more. A starspeed
too old for it says `there is nothing called 'format'` or `this game needs pack format N`: use a
newer one
([details](packs.md#which-starspeed-a-pack-needs)).

## 9. What files alone cannot do

A pack of files alone (no `script` in `game.toml`) charts, travels, trades, talks and ends, with
no new rules and **no fights**: `fights` in `subsystems` needs a Lua `species_maker` for each enemy
species (section 12): [what a game outside the program can and cannot
do](packs.md#what-a-game-outside-the-program-can-and-cannot-do).

## 10. Messages and what to do

| Start of a message, as `check` or `--walk` prints it | What to do |
|---|---|
| `there is no scenes/2d/ending.json` (or `layouts/ending.json`) | add it, or leave `ending` out |
| `has no 'paragraphs' and no picture` | give the outcome `paragraphs`, or a `cut` |
| `the game has 6 items (rules/items.json), and these lists need one` | fix the list it names |
| `there is no such file; [program] conversations in game.toml` | fix the name or add the file |
| `there is nothing called 'formt'` | a misspelt name; fix it (`format`: section 8) |
| `'id' must be 1 to 40 lower-case letters, digits, '-' or '_'` | rewrite `id` |
| `a species needs a "number" from 2 and a "name"` | number from 2 |
| `the system page looks for the picture pictures/systems/` | add that picture (`--walk` too) |
| `this game cannot show the settings` after another line | fix the other line first |
| `is a full-colour picture` | convert it on the pack's palette (section 5) |
| `palette differs`, `toolkit's own colours` | `starspeed-pack picture` again (section 5) |

## 11. Draw a font so that no letter is cut

The game draws only the first `height` rows of each glyph's cell, from row 0 at the top;
`descender` is extra blank rows after them, and `height + descender` is at most `cell_height`. So
`height` must reach the lowest row any glyph uses (tails of g, j, p, q, y), or `Quit` shows as
`Ouit`; `check` says which glyphs and rows and the `height` and `descender` to set. A worked glyph:
[a font's measures](drawing.md#a-fonts-measures).

## 12. A pack that flies and fights

`packs/examples/small-flight` has a cockpit, a ship, an engine room, 3D models, raiders that fight
and a [3D scene](scenes-3d.md#a-first-scene), with a short Lua script and no C++. Copy it as in
section 2. Its README lists what such a pack needs and the messages that say it is missing. What a
recording proves, and what it does not: [testing](testing.md#a-recording-and-what-it-proves).

## 13. Scripting a scene

A scene is a short Lua function over a set of bodies and cameras, played at a moment of the game.
It needs the pack's fights in the wide world (section 12) and a script (`script` in `game.toml`).
The steps, with the example's `ashgate_hail` as the model:

1. **Set file**: `scenes/3d/NAME.json` lists the bodies (`id`, `model` as `"set:mesh"`, `at`,
   `turn`), the cameras and, if wanted, a cockpit to look out of.
2. **Register** it in the script under the same name, with the function that runs it:
   `starspeed.scene3d("NAME", { skip = "escape" }, function(s, args) ... end)`.
   Inside, `s.view(s.camera("x"))` picks a camera, `body:move{...}` and `body:face{...}` move
   bodies, `s.drive(level)` sets the stars' rush, `s.say{...}` and `s.choice{...}` put up words,
   `s.wait(ticks)` waits, `s.fade{...}` ends it.
3. **Place** it at a moment: `starspeed.on("drive_exit", function(e) ...
   starspeed.play_scene3d("NAME", {system = e.system}, {place = "instead"}) end)`.
   `place` is `before`, `after` or `instead`.
   To play a scene only once, read what the game has done: `starspeed.system_visited(index)`,
   `starspeed.ship_system()`, or a game variable of your own.
4. **Try and check**: `starspeed --data PACK --scene3d NAME --args '{"system": 2}'` plays it alone
   (add `--shot FILE --shot-tick N` for a picture); `starspeed-pack check PACK` reads the set and
   plays each scene in the walk.

A glow on a body (`b:glow(level)`) draws the drive's burn behind the hull. Every call and the set
file's fields are in [3D scenes](scenes-3d.md).

## 14. A first room

A room is a picture the player points into, its objects run by a short Lua script. The example
`packs/examples/small-rooms` has every part of rooms in one place (its README says where), and
[sprites and rooms](sprites-and-rooms.md) tells the whole layer in one read. To add a room:

1. In `game.toml`: `format = 6`. A pack with a script already (small-trade's is
   `scripts/wheel.lua`) adds the room to it; one with none says `script = "scripts/rooms.lua"`.
2. A backdrop: a 640 by 360 palette picture, `pictures/shop.png`, on the pack's palette and in
   entries 1 to 239 (a room gives 240 to 255 to the toolkit's colours). Bring a picture there with
   `starspeed-pack picture art/shop.png mygame/pictures/shop.png --palette
   mygame/pictures/title.png --size 640x360 --entries 1-239` (section 5). Or leave it in full
   colour as it is, scaled to 640 by 360: a backdrop may be.
3. Its set file, `rooms/shop.json`: the room's space, its backdrop and a hotspot (a box and a
   name). Or draw it in the Tiled editor and `starspeed-pack room import rooms/shop.tmj`
   ([Tiled](tiled-rooms.md)).

       {"format": 1, "space": [640, 360], "backdrop": "shop",
        "objects": [{"id": "door", "name": "The door", "area": {"box": [24, 70, 76, 166]}}]}

4. In the script (`scripts/wheel.lua`, or your own), the room and what a click on the door does:

       starspeed.room("shop", function(r, args)
         local door = r.object("door")
         function door:on_click() r.leave() end
       end)

5. Enter it: a conversation's action `room:shop`, or `starspeed.room_open("shop")` from a handler.
6. Try it: `starspeed-pack check mygame`, then `starspeed --data mygame --room shop --shot
   shop.png` (the room alone), `--walk` (every object clicked), and `starspeed-pack room preview
   mygame/rooms/shop.json` (its areas drawn over the backdrop).

Sprites in states, words and choices, a player's actor who walks, exits to other rooms, trade and
saving in a room are in [rooms](rooms.md).
