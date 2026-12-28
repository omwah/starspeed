# Small Rooms

A small example pack of the sprite and room layer: an evening at a harbour chandlery, made of data files and one
short script, with no module. It takes about five minutes to play. Its parts are experimental, as the
[sprites and rooms](../../../docs/modding/experimental/sprites-and-rooms.md) page tells.

You are a courier come to Hollin, a harbour town of one quay. Tamsin Reed, the harbour-master, sends you to the
chandlery on the quay. Maren keeps it; her tide clock has stopped, and its winding key is lost in the workshop behind
the shop. Walk about the shop, talk to Maren, trade with her, find the key in the workshop, set the signal lantern's
shutter, and wind the clock. The game may be saved in either room and loaded back into it.

## Every part, and where it is

| Part | Where |
|---|---|
| A sprite speaker in a talk (a sprite of an Aseprite file, read as it is) | `dialog/conversations.json` (`pan`), `scenes/2d/harbourmaster.json`, `sprites/harbourmaster.ase`: Tamsin, on the talk of Hollin's page |
| A sprite of JSON and a PNG sheet | `sprites/captain.json`, `sprites/maren.json`, `sprites/tide_clock.json`, `sprites/key.json`, `sprites/fire.json` and their sheets |
| A sprite of an Aseprite file in a room | `sprites/lantern.ase`, the workshop's signal lantern |
| A sprite's events and points | `sprites/tide_clock.json` (`events`: `chime`; `points`: `head`), `sprites/maren.json` (`pleased`) |
| Mirrored tags | `sprites/captain.json`: each `_e` tag makes its `_w` (`mirror_as`) |
| Two rooms, each painted with tiles and laid out as a map of the Tiled editor, and imported | `rooms/chandlery.tmj`, `rooms/workshop.tmj` and their tiles, `rooms/tiles/`, imported to `rooms/chandlery.json` and `rooms/workshop.json`; `starspeed-pack check` imports them again and warns where a set file is not what its map imports to |
| Objects with states, and `on_click` handlers that wait | the tide clock (`stopped`, `winding`, `running`, `chime`), Maren (`idle`, `shelf`, `reach`, `back`, `back_nod`, `nod`, some going on to another by `next`), the lantern (`dark`, `red`, `green`, `white`), the fire (`low`, `high`); their states written once by hand in the set files, kept by each import; `scripts/rooms.lua` |
| Backdrops in full colour, drawn by the import from the map's tiles | `pictures/chandlery.png`, `pictures/workshop.png` (how an import draws one unless it is asked otherwise) |
| Hotspots | the door, the window, the curtain, the barrels, the bell and the ship in a bottle; the workshop's doorway, pegboard, stove, workbench and high window |
| An object pointed at by its pixels | the brass key (`sprites/key.json`, `"hit": "pixels"`): the pegboard behind its ring is the pegboard |
| Words said over an object, words in the background, captions | `r.say` (the captain, Maren), `r.say_background` (Maren's greeting), `r.caption` (the high window) |
| A choice in the strip | the barrels (`r.choice`, named `tar`), the lantern's shutters (`shutter`, its default "Close it.") |
| A talk of the game's shown in a room | Maren's conversation (`dialog/maren.json`, `words/maren.json`), registered with the chandlery (`talks`) and shown by `r.talk("maren")` |
| A talk that changes the room (`room_state:`) | `dialog/maren.json`: `room_state:face:captain:e`, `room_state:trade=1`, `room_state:asked=1`, `room_state:walk:captain:curtain`, `room_state:thanked=1`, `room_state:state:maren:nod`, `room_state:state:clock:chime`; its start reads `room.chandlery.thanked` |
| A room's own variables | `visits`, `trade`, `asked`, `thanked` (the chandlery), `shutter` (the workshop): `r.var`, `r.set_var`, saved with the game |
| The game's variables, read by a graph | `mod.small-rooms.key`, `mod.small-rooms.wound` (`ss.vars`), read by Maren's lines' `when` |
| Trade over a room, and its trader told | `r.trade({species = 3, by = maren})`, `maren:on_trade` (she turns to her shelves, and nods after a deal) |
| A walking player's actor | the captain, `actors` of each set file, `"player": true`; costume `sprites/captain.json` |
| A walkable area with holes | each room's floor less the foot of each thing that stands on it (the table, the barrels, the workbench) |
| Walk-behinds | the counter (Maren stands behind it), and each thing on the floor by its shape (`tools/sheets.py`): a table is several, so that the captain's legs are seen between its legs |
| Entries and exits between rooms | the curtain (`exit` to `workshop:shop`), the doorway (`chandlery:workshop`), the front door (`leave`); the entries `street`, `workshop` and `shop` |
| A room entered by a script's request | `ss.room_open("chandlery", {}, {entry = "street"})`, as Tamsin's talk closes (`talk_closed`), after her line set `mod.small-rooms.go_in` (an effect of `dialog/harbour.json`) |
| The rooms' events | `room_clicked` (a door's sound for each exit taken) |
| A thread that blocks nothing | the workshop's fire, flickering at the room's own random times (`r.thread`, `r.random`) |
| Saving in a room | `rules/saving.json` (`"inside": {"room": "system_view"}`); `layouts/window_pages.json` lays out the save and load dialog (a game with no cockpit needs it, or its keys do nothing); a room loaded runs its function again with `r.loaded()` true |
| Sounds | `cues.json`, `audio/` (`tools/sounds.py`): the clock's bell, the key's ratchet, the shutter, the doors |
| The Rooms keys and Talks as menus | the Settings of the title's menu (Keys, Rooms; Display, Talks as menus: Maren's talk is then shown on its own page, her sprite its speaker, `scenes/2d/maren.json`) |
| Pack format 11 | `game.toml` |
| Recordings that play every room, and a save and a load | `recordings/` (below) |

## Try it

From the top of the source tree:

    build/linux-debug/app/starspeed --data packs/examples/small-rooms

New game, then Return on the chart (the ship is at Hollin), Return to talk to the harbour-master, and take her line to
the chandlery. In a room, a click on the floor walks the captain there; a click on a thing walks to it and acts on
it; Tab and Return go through the things and act; Escape leaves the room. Alt+G saves, Alt+L loads.

Check the pack and its ledger, walk every screen and room, enter a room alone, or draw a room's preview:

    build/linux-debug/tools/starspeed-pack check packs/examples/small-rooms \
        --provenance packs/examples/small-rooms/ASSETS.toml
    build/linux-debug/app/starspeed --data packs/examples/small-rooms --walk
    build/linux-debug/app/starspeed --data packs/examples/small-rooms --room workshop --entry shop --shot ws.png
    build/linux-debug/tools/starspeed-pack room preview packs/examples/small-rooms/rooms/chandlery.json --out c.png

| Recording | Ends on | What it does |
|---|---|---|
| `harbour.input` | the chandlery | New game, the page of Hollin, Tamsin's talk (her sprite speaker), her line into the chandlery; a click walks the captain round the counter to stand behind the crates |
| `chandlery.input` | the chandlery | Maren's talk in the room, "Show me your stock.", the trade page over the room, a deal, and Maren told of it |
| `clock.input` | the chandlery | the workshop: the key taken, the lantern set to green; back in the shop the clock wound and chiming; Maren's talk at its "thanks" state, and "Let the clock chime." |
| `save.input` | the workshop | the key taken; Alt+G saves the game in the room, Alt+L loads it, the room comes back as it stood; the lantern's choice |

The walk (`--walk`) enters each room as its set file puts the captain and by each of its entries, acts on every
object from each, and plays the other answers of the choices met (Maren's talk, the barrels, the lantern) once, from
the first entry that meets them: it does not click places of the floor, nor act on one object after another in one
visit, nor play Maren's talk to its end down every loop of it. The recordings play what it does not: the walk behind
the crates, the key carried to the clock, the trade and the save.

Each recording's first line under `# expect-screen:` names the screen it ends on, which the test of the example packs
(`tests/unit/example_pack_test.cpp`) checks; `tests/unit/room_example_test.cpp` plays them through the game's real
screens and checks what each changed.

## What the files are

- `game.toml`: the pack's id, name, format 11, its parts (`chart`, `trade` and `talks`; no travel: Hollin is the
  one place) and the script. The menus and pages are laid out in 640 by 360 units, two
  pixels to a unit; both rooms in 1280 by 720, a pixel to a unit.
- `species.json`, `clusters.json`, `clusters/1.json`, `prices.json`, `rules/items.json`, `rules/numbers.json`,
  `content/`: the game's data. The harbourfolk (2) keep Hollin; species 3 is Maren alone, met only in her shop, so that her name
  heads her talk and her trade.
- `dialog/`, `words/`, `scenes/2d/`: the two conversations, their words and their sprite speakers.
- `menus.json`, `layouts/window_pages.json`: the title's menu, and where the Settings, the save and the load
  dialogs are drawn.
- `rooms/`: each room's map (`.tmj`), what the import made of it (`.json`), and the tiles the maps are painted with
  (`tiles/`).
- `sprites/`, `scripts/rooms.lua`: the people and things of the rooms, and the script that runs them.
- `rules/saving.json`: where the game may be saved: the chart, the page of a system, and a room over that page.
- `pictures/`: the two rooms' backdrops (drawn by the import), the title and the page of Hollin.
- `audio/`, `fonts/`, `recordings/`: the sounds, the typefaces and the recordings above.

The rooms are seen from low down, 12 degrees above level: walls and fronts are upright, and the floor is a shallow
strip along the bottom. The tiles and the people were rendered mostly from [Kenney](https://kenney.nl)'s free 3D models
(CC0; `LICENSE` lists the kits).

## Change a room in Tiled

You need [Tiled](https://www.mapeditor.org) (made with 1.12.2) and `starspeed-pack`. Of the scripts of `tools/`
only the ledger's is needed (step 6).

1. Open `rooms/chandlery.tmj` in Tiled. The tiles come with it.
2. Change what you like. The layers `floor`, `walls`, `fittings`, `furniture` and `goods` are the picture. Each thing
   is whole in the tile sheet: drag a box over it there to pick it up as a stamp, and click to put it down. The
   layers of objects are what the game knows of the room: where a click works (`objects`), where the captain may walk
   (`walkable`, whose holes are the feet of the furniture), and what he goes behind (`walk_behinds`). If you move a
   barrel, move its hole and its walk-behinds too (a thing one sees through has several).
3. Save (Ctrl+S), as it is: the game's tools read Tiled's own JSON maps.
4. Import it, from the pack's folder. This draws the backdrop, `pictures/chandlery.png`, and writes
   `rooms/chandlery.json`:

       starspeed-pack room import rooms/chandlery.tmj

5. Look at it. The preview draws the walkable floor, the hotspots and the walk-behinds over the backdrop:

       starspeed-pack room preview rooms/chandlery.json --out ../preview.png
       starspeed --data . --room chandlery

6. If you keep the ledger, write it anew, or `starspeed-pack check . --provenance ASSETS.toml` says that the map, the
   set file and the backdrop are not the files it lists (Python alone):

       python3 tools/ledger.py

An import writes over the backdrop and the set file, so change the map and not those two. The one thing kept from the
set file is the objects' `states` (the lantern's four shutters), which a map cannot hold: write those by hand, once.
`starspeed-pack check` says when a map was changed and not imported. A room's picture is as large as its map: 20 by 15
tiles of 64 by 48 pixels, 1280 by 720.

## The scripts that made the files

The scripts of `tools/` made the pack's files in the first place, each the same bytes on every run, but for
`render.py`, whose pictures may differ by a hair that no eye sees. Those marked * need nothing but Python; `sheets.py`
needs numpy and Pillow, `fonts.py` Pillow and the DejaVu fonts, and `render.py` runs in Blender (5.3).

- `render/render.py` (with `people.py`, `workshop.py` and `view.py`): renders every tile piece and every frame of the
  people from Kenney's kits. `view.py` holds the angle.
- `sheets.py`: from the renders, `rooms/tiles/`, the sprites of the rooms, `pieces.json` (where each piece is in the
  sheets) and `palette.json` (the palette's colours).
- `palette.py` *: the one palette every sprite, the title and the page of Hollin share: 1 to 215 for what is drawn, 216
  to 239 the menus' colours, 240 to 255 left to the toolkit, which a room puts its colours in.
- `backdrops.py` *: the title and the page of Hollin.
- `figures.py` *: the harbour-master (`.ase`).
- `tiled_rooms.py` *: the maps as they were first laid out (`--check`: whether they still are). Once you change a map
  in Tiled, do not run this: it would write the map as it was.
- `sounds.py` *: `audio/`; `fonts.py`: `fonts/`.
- `ledger.py` *: `ASSETS.toml`, run last (`--check`: whether it is as written).

`draw.py`, `pngio.py` and `aseio.py` are the canvas, the PNG writer and the Aseprite writer the scripts share.

To make the pictures again, from the pack's folder, with Kenney Game Assets All-in-1 unpacked in `<bundle>` and an
empty folder of yours for `<renders>`:

    blender -b --factory-startup --disable-autoexec -noaudio -P tools/render/render.py -- <bundle> <renders>
    python3 tools/sheets.py <renders>
    python3 tools/backdrops.py
    python3 tools/figures.py
    python3 tools/tiled_rooms.py
    starspeed-pack room import rooms/chandlery.tmj
    starspeed-pack room import rooms/workshop.tmj
    python3 tools/ledger.py

## Make it your own

1. Change `id` and `name` in `game.toml`.
2. Paint a room with the tiles of `rooms/tiles/`, or with a tile sheet of your own, as "Change a room in Tiled" tells.
3. Register the room in `scripts/rooms.lua` with `starspeed.room` and give its objects their handlers.
4. `starspeed-pack check`, `starspeed --walk`, and `starspeed --room <name>` to try it alone.

`ASSETS.toml` and `LICENSE` say where each file comes from and its licence: the pack is CC0-1.0, except the font
atlases, made from the DejaVu fonts (`fonts/LICENSE-DejaVu.txt`). The rooms' tiles and people are rendered mostly from
Kenney's CC0 kits, listed in `LICENSE`.
