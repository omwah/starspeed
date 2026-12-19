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
| Two rooms, each drawn as a map of the Tiled editor and imported | `rooms/chandlery.tmj`, `rooms/workshop.tmj` (written by `tools/tiled_rooms.py`), imported to `rooms/chandlery.json` and `rooms/workshop.json`; `starspeed-pack check` imports them again and warns where a set file is not what its map imports to |
| Objects with states, and `on_click` handlers that wait | the tide clock (`stopped`, `winding`, `running`, `chime`), Maren (`idle`, `shelf`, `nod`), the lantern (`dark`, `red`, `green`, `white`), the fire (`low`, `high`); their states written once by hand in the set files, kept by each import; `scripts/rooms.lua` |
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
| A walkable area with a hole | the chandlery's floor less the barrels' foot; the workshop's floor less the workbench's |
| Walk-behinds | the counter (Maren stands behind it), the barrels; the workbench's top and its two trestles |
| A scale line | `scale` of each set file: the captain smaller at the back of the room |
| Entries and exits between rooms | the curtain (`exit` to `workshop:shop`), the doorway (`chandlery:workshop`), the front door (`leave`); the entries `street`, `workshop` and `shop` |
| A room entered by a script's request | `ss.room_open("chandlery", {}, {entry = "street"})`, as Tamsin's talk closes (`talk_closed`), after her line set `mod.small-rooms.go_in` (an effect of `dialog/harbour.json`) |
| The rooms' events | `room_clicked` (a door's sound for each exit taken) |
| A thread that blocks nothing | the workshop's fire, flickering at the room's own random times (`r.thread`, `r.random`) |
| Saving in a room | `rules/saving.json` (`"inside": {"room": "system_view"}`); `layouts/window_pages.json` lays out the save and load dialog (a game with no cockpit needs it, or its keys do nothing); a room loaded runs its function again with `r.loaded()` true |
| Sounds | `cues.json`, `audio/` (`tools/sounds.py`): the clock's bell, the key's ratchet, the shutter, the doors |
| The Rooms keys and Talks as menus | the Settings of the title's menu (Keys, Rooms; Display, Talks as menus: Maren's talk is then shown on its own page, her sprite its speaker, `scenes/2d/maren.json`) |
| Pack format 6 | `game.toml` |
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
| `harbour.input` | the chandlery | New game, the page of Hollin, Tamsin's talk (her sprite speaker), her line into the chandlery; a click walks the captain round the barrels' foot to stand behind them |
| `chandlery.input` | the chandlery | Maren's talk in the room, "Show me your stock.", the trade page over the room, a deal, and Maren told of it |
| `clock.input` | the chandlery | the workshop: the key taken, the lantern set to green; back in the shop the clock wound and chiming; Maren's talk at its "thanks" state, and "Let the clock chime." |
| `save.input` | the workshop | the key taken; Alt+G saves the game in the room, Alt+L loads it, the room comes back as it stood; the lantern's choice |

The walk (`--walk`) enters each room as its set file puts the captain and by each of its entries, acts on every
object from each, and plays the other answers of the choices met (Maren's talk, the barrels, the lantern) once, from
the first entry that meets them: it does not click places of the floor, nor act on one object after another in one
visit, nor play Maren's talk to its end down every loop of it. The recordings play what it does not: the walk round
the barrels, the key carried to the clock, the trade and the save.

Each recording's first line under `# expect-screen:` names the screen it ends on, which the test of the example packs
(`tests/unit/example_pack_test.cpp`) checks; `tests/unit/room_example_test.cpp` plays them through the game's real
screens and checks what each changed.

## What the files are

- `game.toml`: the pack's id, name, format 6, its parts (`chart`, `trade` and `talks`; no travel: Hollin is the
  one place) and the script. Every screen and both rooms are laid out in 640 by 360 units, two pixels to a unit.
- `species.json`, `clusters.json`, `clusters/1.json`, `prices.json`, `rules/items.json`, `rules/numbers.json`,
  `content/`: the game's data. The harbourfolk (2) keep Hollin; the chandlers (3) are Maren's people, met only in
  her shop.
- `dialog/`, `words/`, `scenes/2d/`: the two conversations, their words and their sprite speakers.
- `menus.json`, `layouts/window_pages.json`: the title's menu, and where the Settings, the save and the load
  dialogs are drawn.
- `rooms/`, `sprites/`, `scripts/rooms.lua`: the rooms, their sprites and the script that runs them.
- `rules/saving.json`: where the game may be saved: the chart, the page of a system, and a room over that page.
- `pictures/`, `audio/`, `fonts/`: drawn and made by the scripts of `tools/`, all with the Python standard library
  but `tools/fonts.py`, which needs Pillow and the DejaVu fonts. Each script makes the same bytes on every run:

| Script | What it makes |
|---|---|
| `tools/palette.py` | the one palette every picture and sprite shares: ramps of sixteen by what is drawn in them, entries 216 to 239 the menus' colours; 240 to 255 left to the toolkit, which a room puts its colours in |
| `tools/layout.py` | where things stand in the rooms, shared by the backdrops and the maps |
| `tools/backdrops.py` | `pictures/`: the two rooms' backdrops, the title, the page of Hollin |
| `tools/figures.py` | the captain, Maren (JSON and sheets) and the harbour-master (`.ase`) |
| `tools/props.py` | the tide clock, the key, the fire (JSON and sheets) and the signal lantern (`.ase`) |
| `tools/tiled_rooms.py` | the rooms' maps, `rooms/*.tmj` (`--check`: whether they are as written) |
| `tools/sounds.py` | `audio/` |
| `tools/fonts.py` | `fonts/` |
| `tools/ledger.py` | `ASSETS.toml`, run last (`--check`: whether it is as written) |

`draw.py`, `pngio.py` and `aseio.py` are the canvas, the PNG writer and the Aseprite writer the scripts share.

To make the files again, from the pack's folder: `python3 tools/backdrops.py`, `python3 tools/figures.py`,
`python3 tools/props.py`, `python3 tools/tiled_rooms.py`, `starspeed-pack room import rooms/chandlery.tmj` and
`rooms/workshop.tmj`, `python3 tools/sounds.py`, then `python3 tools/ledger.py`.

## Make it your own

1. Change `id` and `name` in `game.toml`.
2. Draw a backdrop on the pack's palette (`starspeed-pack picture` brings a full-colour picture onto it), open a map
   of `rooms/` in Tiled, draw the floor, its holes, the walk-behinds and the hotspots over it, export it as JSON and
   `starspeed-pack room import` it. `starspeed-pack room preview` draws what the set file says.
3. Register the room in `scripts/rooms.lua` with `starspeed.room` and give its objects their handlers.
4. `starspeed-pack check`, `starspeed --walk`, and `starspeed --room <name>` to try it alone.

`ASSETS.toml` and `LICENSE` say where each file comes from and its licence: the pack is CC0-1.0, except the font
atlases, made from the DejaVu fonts (`fonts/LICENSE-DejaVu.txt`).
