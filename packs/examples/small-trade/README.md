# Small Trade

A small, complete example pack: a game made of data files and two short scripts, with no module. You fly a cargo ship
between five systems of one cluster, talk to the people at two of them, trade lamp oil, glassware, copper wire, moss
tea and spun cloth, try your luck at a lamp wheel in the back room of a stall, trade with the stall's storekeeper in
the store room behind it, and end the game by taking a berth at a colony. Everything but the lamp wheel, the store
room and the order book is data alone; the first two are rooms and the third a form, run by scripts.

It shows one of each part a pack can give:

| Part | Where |
|---|---|
| Title and menu | `menus.json`, `sequences/title.json`, `sequences/credits.json`, `pictures/title.png` |
| Star chart and travel | `clusters/1.json`, `layouts/chart.json`, `game.json` |
| System page | `layouts/system_view.json`, `content/screen_words.json`, `pictures/systems/` |
| Trade, with one list for each item | `rules/items.json`, `prices.json`, `layouts/trade.json` |
| Conversations that open trade and a special table | `dialog/`, `words/`, `scenes/2d/`, `layouts/talk.json`, `talk_prices.json` |
| Ending with words | `layouts/ending.json`, `scenes/2d/ending.json`, `pictures/ending.png` |
| A room with a sprite and hotspots, run by a script | `rooms/lamp_wheel.json`, `sprites/lamp_wheel.json`, `pictures/lamp_hall.png`, `scripts/wheel.lua` |
| An actor who walks in the room | `rooms/lamp_wheel.json` (its `walkable`, `scale` and `actors`), `sprites/captain.json` |
| A second room, gone to by an exit, with a trader and the trade page over it, saved in | `rooms/store_room.json`, `sprites/keeper.json`, `pictures/store_room.png`, `rules/saving.json` |
| A room drawn in the Tiled editor and imported | `rooms/store_room.tmj`, `tools/tiled_rooms.py` |
| Sounds | `cues.json`, `audio/` |
| Recordings that prove each part | `recordings/` |
| A form, a page of controls a script describes: a table, a slider, a text field, a choice | `scripts/order_book.lua`, `layouts/controls/order_book.json` |
| A page to try the game's controls, in two skins and twelve colour schemes | `layouts/controls_test.json`, `layouts/control_skins/pictures.json` |

## Try it

From the top of the source tree:

    build/linux-debug/app/starspeed --data packs/examples/small-trade

Check the pack, and its ledger of files:

    build/linux-debug/tools/starspeed-pack check packs/examples/small-trade \
        --provenance packs/examples/small-trade/ASSETS.toml

Make every screen the game has, and say which it cannot make, or write the ending as a picture:

    build/linux-debug/app/starspeed --data packs/examples/small-trade --walk
    build/linux-debug/app/starspeed --data packs/examples/small-trade --ending --shot ending.png

Replay a recording and write the last picture:

    build/linux-debug/app/starspeed --data packs/examples/small-trade --replay packs/examples/small-trade/recordings/trade.input --shot trade.png

The first line of each recording under `# expect-screen:` names the screen it ends on, which the test of this pack
(`tests/unit/example_pack_test.cpp`) checks. Each recording says in its comments what it does; the pointer is put in
two steps, one tick apart, so the screen sees it move, before it is clicked.

| Recording | Ends on | What it does |
|---|---|---|
| `chart.input` | the chart | New game; chooses Quay on the map with the arrow keys, then Ember by pointing at it |
| `system.input` | a system's page | travels to Quay |
| `talk.input` | the conversation | talks to Pell at Quay |
| `trade.input` | the trading page | trades goods with the Quayfolk and deals |
| `ledger.input` | the trading page | the talk's second choice opens the Quayfolk's special table |
| `ending.input` | the ending | travels to Wick, takes the berth the Wickers offer |
| `wheel.input` | the lamp wheel's room | the talk's third choice enters the room; the pointer shows the wheel's name, a click pulls it, Return skips its words, a click on "Pull again." pulls it again, Return leaves it be, then Tab twice and Return read its rules |
| `walk.input` | the lamp wheel's room | the captain walks: a click on the floor walks round the wheel's foot, a click on the wheel walks back to its lever and pulls it, Return twice, a click on the window walks there and the captain says what is out there, a click on the floor walks to the right |
| `store.input` | the store room | the way at the lamp hall's right edge goes on to the store room; a click on Dobb walks to the counter, "Show me the goods." opens the trade page over the room, a deal, Escape, and Dobb goes along the counter; Alt+G saves the game in the room as "room", Alt+L loads it, the room comes back as it stood, and a click reads the ledger |
| `order.input` | the order book | W opens the order book over the chart; Glassware is chosen in its table, eight are wanted, a note is typed, and the page is put in another colour scheme |

## The controls' test page

    build/linux-debug/app/starspeed --data packs/examples/small-trade --ui-test

One page with words, buttons, a check box, a slider, a choice, a grid, tabs, a scrolling list, a table, a text field, a
picture and tips, to try by pointer, keys and pad. "Skin" at the top changes between a plain skin and one cut from the
pack's own pictures, and "Scheme" at the bottom between the twelve
[colour schemes](../../../docs/modding/experimental/controls.md#colour-schemes); Escape leaves. The page is
`layouts/controls_test.json`, which holds the plain skin and names the other, `layouts/control_skins/pictures.json`.
The game's own page of these controls is [the order book](#the-order-book).

### Changing the colours

`"scheme": "ember"` at the top of `layouts/controls_test.json` opens the page in a ready-made scheme. Every colour of
both skins has a name, and `theme` in the same place sets it, as an entry of the palette of the picture `palette` names
(0 to 255; -1 draws nothing, but words, the background and the scroll bar must have a colour):

    "theme": { "button": 236, "button_edge": 235, "focus_edge": 233 }

A name left out keeps its colour: the plain skin's is built in, and the picture skin says its own in its `theme`.
The one at the top of the file goes over both, and over the scheme.

| What | Names |
| --- | --- |
| Ground and backdrop | `background`, `backdrop_mid`, `backdrop_low`, `star`, `star_dim` |
| Words | `text`, `text_greyed`, `heading`, `mark` (the arrow at the focus, and a choice's arrows) |
| Panels and tips | `panel`, `panel_edge`, `panel_shade`, `tip`, `tip_edge`, `tip_text` |
| Buttons | `button`, `button_edge`, `button_text`, `highlight` |
| With the focus | `focus`, `focus_edge`, `focus_text`, `focus_highlight` |
| Held down | `pressed`, `pressed_edge`, `pressed_text` |
| Greyed | `greyed`, `greyed_edge`, `greyed_highlight`, `text_greyed` |
| A button of the look `danger` | `danger`, `danger_edge`, `danger_focus`, `danger_text` |
| List rows and settings | `row_text`, `row_focus`, `row_focus_edge`, `row_focus_text`, `row_pressed`, `row_pressed_edge` |
| On and off | `switch_on` (the filled track of a switch), `switch_off` (the words on the filled side of a pair) |
| Slider | `slider_track`, `slider_edge`, `slider_thumb`, `slider_thumb_edge`, `slider_thumb_focus` |
| Text field | `field`, `field_edge`, `field_focus_edge`, `field_typing`, `field_typing_edge`, `field_text` |
| Tabs | `tab`, `tab_edge`, `tab_text`, `tab_current`, `tab_current_edge`, `tab_current_text`, `tab_focus`, `tab_focus_edge` |
| Scroll bar | `scroll_bar`, `scroll_track` |

A check box, the default, takes the colour of the row's words; a skin's or a page's `toggles` chooses `switch` or
`pair` instead (see [on and off](../../../docs/modding/experimental/controls.md#on-and-off)). The names `switch_edge`,
`switch_on_edge`, `switch_knob`, `switch_knob_edge`, `switch_knob_focus` and the part `toggle_knob` are no longer used:
a pack that gives them is still read, and they colour nothing.

Some names (`highlight`, `panel_shade`, the backdrop's, the `_highlight` ones) colour only what pictures have.

A skin may also give `looks` of its own: for a part of a control (`button`, `slider_thumb`, `tab_current`), at rest
(`normal`), `focused`, `held` and `greyed`, its `text`, `fill`, `frame` and `mark` (a number or a theme name), or a
`picture` with its `cut` and the width of its `border`. A picture is recoloured by `tint`, which says for an entry of
its palette the colour it is drawn in: `"tint": { "247": "button" }`.

## What the files are

- `game.toml`: the pack's id, name, the parts of the campaign it has (`chart`, `travel`, `trade`, `talks`, `ending`)
  and its 1280 by 720 true-colour display. Every screen is laid out in 640 by 360 units, two pixels to a unit.
- `species.json`, `clusters.json`, `clusters/1.json`, `encounters.json`, `prices.json`, `talk_prices.json`, `game.json`,
  `rules/`, `content/starting_goods.json`: the game's data. Quayfolk (2) and Wickers (3) are the two species; the
  player's people are 1.
- `content/screen_words.json`: the words of the screens (names of species, the chart, the journey, the system page).
- `dialog/`, `words/`: each conversation's graph and its words. The Quayfolk's graph opens the trading page (`trade`)
  and a special table (`trade_special:quay_ledger`); the Wickers' graph ends the game (`signal_colony_ship`).
- `layouts/`: where everything goes on each screen. `layouts/trade.json` has the three lists with one entry for each
  item of `rules/items.json` (`items.pictures`, `words.items`, `words.about`). `layouts/talk.json` is written by
  `tools/talk_layout.py`.
- `scenes/2d/`: what is behind the talk (a picture of the system, and the speaker, a sprite) and the ending's scene.
- `fonts/`, `pictures/`, `audio/`: the fonts, pictures and sounds.
- `tools/`: the scripts that made the pictures, fonts, sounds, the talk's layout, the store room's Tiled map and
  `ASSETS.toml`. The scripts use
  only the Python 3 standard library, except `tools/fonts.py`, which needs Pillow and the DejaVu fonts.
- `rooms/`, `sprites/`, `scripts/wheel.lua`: the lamp wheel and the store room (see below). `sprites/quayfolk.*` and
  `sprites/wickers.*` are Pell and Ila, who speak in the talks: full colour with soft edges, painted by
  `tools/speakers.py`, four frames each, played by the tags `idle` and `talk`.
- `layouts/controls/`, `scripts/order_book.lua`: the order book (see below).
- `rules/saving.json`: where the game may be saved: the chart, a system's page, and a room inside a system's page.
- `ASSETS.toml`, `LICENSE`: where each file comes from and its licence. The pack is CC0-1.0, except the font atlases,
  which are made from DejaVu fonts (`fonts/LICENSE-DejaVu.txt`).

## The trading page

The page is one page (`"one_page": true` in `layouts/trade.json`): there is no second page and no Other button. Each of
the two lists shows the items of every family of `rules/items.json`, `ship` and `cargo`, under a heading for each (in
the colour `colours.heading`, from where an item's words start); a family with nothing to show has no heading. The
keys, the wheel and the pointer pass over a heading, which scrolls with its list, and the one table takes fuel and
goods together and settles them in one deal. Its six places a side are the places `rules/numbers.json` gives the two
kinds of item together (3 and 3): the check warns when a side of the table has fewer places than the rules allow. The four buttons are Deal, Clear, the engine room (without a word, as there
is no engine room) and Leave. A list of more lines than its six rows has an arrow over and under it
(`scroll_arrows`, drawn straight over the picture with a dark outline of palette entry 216). (A pack that gives no layout of
its own gets a page like this too, and may add buttons to it: see [`small-flight`](../small-flight/README.md) and
[the trading page's layout](../../../docs/modding/experimental/layouts-trade.md). A layout like this one adds buttons with
`extra_buttons`, each with a `place`.) A pack's trading page is the one game's page with its own layout:
`layouts/trade.json` gives the places of the buttons, the rows and the bars, the pictures of the items and the words of
the buttons and of the lines under the table. To make a game of your own, change the items in `rules/items.json`, then
make each of the three lists of `layouts/trade.json` the same length, and check the pack: the tool says which list does
not fit, and which family's heading is too wide for a row.

## Make it your own

1. Change `id` and `name` in `game.toml`.
2. Change the items in `rules/items.json`, their prices in `prices.json` and `talk_prices.json`, and the three lists of
   `layouts/trade.json` to match.
3. Change the systems in `clusters/1.json` and their words in `content/screen_words.json`.
4. Change the conversations' words in `words/` and their graphs in `dialog/`.
5. Replace the pictures. They share one 256-colour palette (`tools/palette.py` says which colours are for what), because
   the game puts up each picture's palette ([the game's palette](../../../docs/modding/experimental/packs.md#the-games-palette)).
   A generated picture is full colour and must be brought onto it: `tools/pictures.py` does it for the eight painted
   pictures below, and `starspeed-pack picture <in.png> <out.png> --palette pictures/title.png --size 640x360
   --entries 1-63,96-215` does it for any one picture (`starspeed-pack palette .` lists those not on the palette).

## The lamp wheel

The Quayfolk's talk has a third choice, "Try the lamp wheel.", whose action `room:lamp_wheel` enters a
[room](../../../docs/modding/experimental/rooms.md): a picture the player points into, whose objects a script runs. The
room's set file, `rooms/lamp_wheel.json`, gives its space (640 by 360, as the game's screens), its backdrop
(`pictures/lamp_hall.png`, the back room of Pell's stall) and four objects: the wheel, a sprite
(`sprites/lamp_wheel.json` and its sheet) in four states (`idle`, `spin`, `win`, `lose`, the last two going back to
`idle` as their tags end), and three hotspots, boxes drawn as nothing: the door, the plate of the wheel's rules and
the window.

The script, `scripts/wheel.lua` (the pack's `script` in `game.toml`), registers the room with `starspeed.room` and gives
the objects their handlers. A click on the wheel (or Tab to it and Return, or a pad's shoulders and South) spends a
token and decides the pull at once, from the room's own numbers (`r.random`), keeping it in the game's variables
`mod.small-trade.wheel_pulls` and `mod.small-trade.wheel_wins`; then the reels turn for a second and a half
(`r.wait(105)`), stop on three lamps or on no match, and the wheel's lights flash (its frames fire `chime`, which
plays the deal's sound) or go dark. The wheel says how the pull came out in a box over itself (`r.say`: a click,
Return, Space or a pad's South skips its words), and while there are tokens left offers another pull in a strip at the
bottom of the room (`r.choice`: "Pull again." or "Leave the wheel be.", the second taken first). The player starts with
five tokens, and three lamps pay three. The plate says the rules, and the door (or Escape) leaves the room, back to
the talk. (The room is entered from Pell's talk, so it shows no talk of its own: a room opens no talk over another.)

**The captain** walks in the room: the set file's one actor (`actors`), the player's (`"player": true`), whose
costume, `sprites/captain.json`, stands, walks and talks facing south, north and east (west is east mirrored). A
click on the floor walks the captain there by the shortest way in the room's walkable area (`walkable`: the floor,
less a notch about the wheel's foot), the captain drawn over the wheel while in front of its foot and smaller further
back (`scale`: 92 percent at the back of the floor, 108 at the front). The wheel and the window have a `walk_to`: a
click on either (or Tab to it and Return) walks the captain there first, turns the captain the way their `facing`
says, and runs their `on_click` as the captain arrives, so the wheel is pulled with the captain at its lever. At the
window the script turns the captain back to the room (`a:face`) and the captain says what is out there (`r.say` by
the captain: its `talk_s` plays). See [rooms](../../../docs/modding/experimental/rooms.md#walking).

## The order book

W over the star chart opens a [form](../../../docs/modding/experimental/controls.md): a book in which the captain writes
how many of each good they mean to have aboard. The script, `scripts/order_book.lua` (which `scripts/wheel.lua`
requires), registers it with `starspeed.page` and gives the key its page with `register_action`.

The page's function describes the whole page each time it is asked, as the page opens and after everything the player
does: a table of the goods with what the hold carries (`hold.count`) and what is wanted, a panel with a slider and a text
field for the good chosen in the table, a choice of the page's colours, and two buttons. The items' functions only write
down what the player did; the words at the foot, the panel's title and whether "Clear all" is greyed follow by themselves.
What is written is in `starspeed.store.orders`, so it is saved with the game.

How the page looks is `layouts/controls/order_book.json`: where on the screen it lies, its palette, and the look of the
controls' test page (`"skin": "pictures"`).

## The store room

The lamp hall's right edge is a way to Pell's store room: a hotspot (`back`) whose `exit` names the room `store_room`
and its entry `hall` (the set file's format 3). Acting on it walks the captain there, and the store room takes the
hall's place, the captain at its doorway; the doorway's exit goes back to the hall by its entry `store`, and Escape in
either goes back to Pell's talk. The store room, `rooms/store_room.json`, has shelves, a ledger on the counter, and
Dobb, the keeper: an actor of its own costume (`sprites/keeper.json`) who stands behind the counter (the counter is a
walk-behind, and he has a walkable strip of his own there). A click on Dobb walks the captain to the counter; he asks,
and "Show me the goods." opens the trade page over the room (`r.trade`), at the Quayfolk's prices. As it opens he is
told (`on_trade`) and turns to his shelves; as it closes he is told how many deals were made, and after one he goes
along the counter to put the goods away while he says so. The room counts the captain's visits in a variable of its
own (`r.set_var`, the game's `room.store_room.visits`), which the ledger reads.

`rules/saving.json` names the room inside the page of a system (`"inside": {"room": "system_view"}`): the game can be
saved in a room at rest with Alt+G and loaded with Alt+L, and a load opens Quay's page with the room over it as it
stood (the room's function runs again, `r.loaded()` true, and counts no visit). See
[rooms](../../../docs/modding/experimental/rooms.md#entries-and-exits).

The backdrops and the wheel's sprite are drawn by `tools/room_art.py`, and the captain and Dobb by
`tools/actor_art.py` (a figure of rounded shapes, lit from the upper left, six frames to a walk; Dobb the same figure
in other colours). The three sprites are in full colour, with soft edges and a soft shadow on the floor, painted with
`tools/soft.py`. The backdrops are on the pack's palette, in entries below 240 (in a room the game puts the toolkit's
colours in 240 to 255). Rooms came with pack format 4, walking in them with format 5, and entries, exits, saving in a
room and the trade page over it with format 6, the order book with format 7, and the sprites in full colour (the
rooms' and the talks' speakers) with format 11, which `game.toml` says.

The store room's set file is made from a map of the [Tiled](https://www.mapeditor.org/) editor:
`rooms/store_room.tmj`, which `tools/tiled_rooms.py` writes (open it in Tiled to see the room's floor, counter,
hotspots, entry and actors drawn over its backdrop), and `starspeed-pack room import rooms/store_room.tmj` writes
`rooms/store_room.json` from it, which the ledger says. Change the map and import it again: `starspeed-pack check`
warns while the set file is not what the map imports to. `starspeed-pack room preview rooms/store_room.json` draws
the room with its walkable areas, hotspots, exits, entry and walk-behind marked. See [rooms drawn in
Tiled](../../../docs/modding/experimental/tiled-rooms.md).

## The ship

`ship` is not in `subsystems`: that part owns the engine room, which would need a layout of its own
(`layouts/engine_room.json`), and this game's ship has no parts to fit. The trading page's engine button is left
without a word for that reason. Add `ship` and an engine room layout to give the game one.

## The pictures

The eight painted pictures (the title, the ending's dock, the station at Quay, the moon at Wick, the harbour world of
Lantern, the rendering colony of Tallow, the volcanic outpost of Ember and the star chart's table) were generated for
this pack with an image-generation tool, from the prompts in `tools/prompts.json`. The original images are far larger
than the pack and are not in it: `tools/pictures.py` read them from a folder you give it, averaged them down to 640 by
360, shared one palette between all eight and wrote the pictures the pack holds. Run again with the eight originals
(`title.png`, `ending.png`, `station.png`, `moon.png`, `lantern.png`, `tallow.png`, `ember.png`, `navmap.png`) in a folder it gives the same files.
The star chart is a map (`layouts/chart.json`, its `map` key) drawn on `pictures/chart_table.png`, a starless table
of grid lines and range rings: the chart itself draws each system as a dot (`dots`) where `clusters/1.json` puts it,
with its name, the course to the chosen system, the ship and the two fuel lines. The arrow keys choose a system,
Return travels, Escape leaves, and the pointer chooses by pointing and travels by a click on the chosen system. Everything else drawn
(the trading page, the talk's buttons, the frames, the icons, the speakers, the planet and the lamp wheel's room) and the
fonts are drawn by the scripts in `tools/` and make the same files each time.
