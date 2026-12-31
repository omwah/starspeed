# The engine room's layout

*Experimental.* The engine room is the ship's circuit board: every fitted item is drawn at its place, the items that
work move, the spare parts in the hold are shown down one side, and the player takes items off and fits spares with
the pointer or the keys. Where all of that is, and what it is drawn with, is the room's **layout record**. Lightspeed
and Hyperspeed have theirs built in (the originals' own places); a [pack](packs.md) gives its own in
`layouts/engine_room.json`, and then its catalogue of screens offers `engine_room`. A pack with
`ship` in its `subsystems` must give the file: there is no default room for a ship of the pack's own
shape, and `starspeed-pack check` says `the game will have no engine room` without it (only the
check says so: `--walk` makes the screens the game has and the room is not one of them).
`packs/examples/small-flight` is a small one (`tools/room.py` writes it, with its three pictures,
for a ship of five bays).

The file is checked as the game starts: a key that is not known, a value of the wrong kind or out of range, a
picture or list that is not there, or a picture or font the pack does not have stops the launcher, which names the
file and the place in it (`layouts/engine_room.json: board 3: 'slot' must be a whole number from 0 to 12`). The
[schema](../schemas/engine_room_layout.schema.json) describes every key.

## The space

`"space": [across, down]` and `"shape": "tall"` or `"square"`, as for [menus](packs.md#the-front-end-a-title-menus-and-sequences)
(320 by 200 and tall unless it says otherwise). Every place in the file is in the room's units, and so is the pointer:
a room laid out in 1280 by 720 is clicked and stepped through in those units, whatever size it is shown at.

## Pictures, font and colours

| Key | What it is |
|---|---|
| `pictures` | `backdrop`, `sheet_a` and `sheet_b`: names of pictures in `pictures/`. Each may be in full colour (with `format = 12`) or a palette picture on [the game's palette](packs.md#the-games-palette); a backdrop in full colour fills the page from `backdrop_at`, and the room's colours are then the game's, else the backdrop's. `full_colour` may name [the same picture in full colour](packs.md#the-games-palette), which is drawn over the backdrop, under the fans, the parts and the words. With [`fans`](#fans), also `fans`, the picture their frames are cut from. |
| `font` | `name` (fonts in `fonts/<name>.json`) and `index`, which of them (default 0) |
| `clear` | the palette entry under everything (default 0) |
| `backdrop_at` | where the backdrop's corner goes (default `[0, 0]`) |
| `cuts_a`, `cuts_b` | the pictures cut from each sheet, each `[x, y, width, height]`; they are numbered from 0 in this order. Index 0 of a sheet is clear. |
| `offset_a`, `offset_b` | where a sheet's picture goes from the place it is drawn at (default `[0, 0]`) |

The first sheet holds the pieces, their frames, the lights and the spares; the second the marks a piece leaves when it
is knocked out and the places lit up. Each colour is a palette entry, `[red, green, blue]` or a
name of `colours.json` ([how a colour is given](packs.md#how-a-colour-is-given)).

## The board

`lists` are the frame lists pieces move through, one frame each time the room is drawn:
`{"still": 4, "start": 0, "frames": [5, 6, 7]}`, where `still` is the picture a piece stands at while it is not
working.

`board` is the list of places, drawn in its order. Each is a fitting of the ship, `group` (0 to 4) and `slot` (below
the group's size: 10, 12, 13, 13 and 7), drawn at `at`:

| Key | What it is |
|---|---|
| `style` | `animated`: moves through its list; `kinds`: through the list of the kind fitted (one list each for kinds 1 to 3); `fixed`: shows `picture` |
| `lists` | the list numbers: one, or one for each kind |
| `checked` | stands at its list's still picture while it is not working |
| `only_one` | shown only while the fitting is of kind 1 |
| `ghost` | the picture (second sheet) left where the fitting was knocked out |
| `empty` | optional: the picture (second sheet) drawn while the socket is empty and no hit emptied it, such as a faint shape of what goes there |
| `empty_about` | optional: what the tip says of this socket while it is empty, in place of the tip's `empty_about` |
| `broken` | optional: the pictures (first sheet) of the fitting broken, one for each kind (at most three, -1 for none). Where the fitting was knocked out, the one of the kind that was lost is drawn in place of `ghost`; of the first kind when the ship does not say which was lost or the kind lost has none. A place without it, or with neither, draws `ghost` |
| `flash` | the place, 0 to 7, that can be lit up there: then `flash_pictures.lit` shows while it is lit, `flash_pictures.hit` when it is knocked out, and it cannot be filled while lit |
| `line` | a line drawn after the place: `{"from": 100, "to": 110, "y": 77, "colour": 19}` |
| `outline` | optional: the socket's outline, `{"picture": 12, "at": [300, 200]}`: a picture of the second sheet drawn at `at` whatever is fitted there or not. All the outlines are drawn straight after the backdrop (and its fans), under every fitting, so an outline is a band round the place's picture, clear inside. A game gives the sockets of one kind of part one outline, in a colour of its own, so that a socket says which part it is for |

`lights` are drawn after the board: each of `places` shows `off`, and one of `lit` at a time shows `on`, a step each
frame, in a turn of `cycle` frames (the steps past the end of `lit` show none).

## The spares

`columns` are the eleven columns of spare parts, in the order of the game's parts (the rules' model: eleven kinds of
part with three rows each). Each may have:

| Key | What it is |
|---|---|
| `area` | the box (`[x0, y0, x1, y1]`, both corners in) clicked to turn the column to its next row that has something |
| `cells` | three entries, one for each row: `{"at": [x, y], "picture": 12}` where the row is shown while it is turned to and has something, or `null` |
| `tiers` | what the part is called, `{"one": "Laser ", "many": "Lasers"}`: one line each is listed while the pointer is on the column |
| `follows_row` | with one tier: the line counts the row the column is turned to |

The words for one and for many are the pack's own, so any language's plurals can be written.

## Picks, names and words

`picks` has a list for each of the five groups: where its fittings are picked, `{"area": [x0, y0, x1, y1], "slot":
3, "column": 4}`, with the column of spares the fitting is taken from. A click on a pick that is filled takes the item
off into the spares it came from; on an empty one, fits a spare of the row its column is turned to. `pick_order` is
the order the groups are tried in when boxes overlap (default `[0, 1, 2, 3, 4]`).

`zones` are parts of the board named while the pointer is on them (and not on a column): `{"area": [...], "name":
"WEAPONS"}`. The name is written centred across `zone_name.width` from `zone_name.x`, its top at `zone_name.y`, in
`zone_name.colour`.

`listing` says where a column's lines go: the first at `at`, each next `step` down, in `colour`, or `shown_colour` for
the tier of the row the column is turned to. A line is the count, the `separator` and the name.

## The tip

A record may have a `tip`, which says in words what the pointer is on. A column of spares may have `about`, words telling
what the part is and does. With a tip, a part pointed at in its socket is written as its bay's name, `joiner` (default
`" - "`) and its name (the column's first tier, less any padding spaces), at `x`, `y` in `name_colour`; under it, a
`step` lower each, its column's `about` is written in `colour`, wrapped into lines no wider than `width`, at most `lines`
of them. A column of spares pointed at keeps its listing line (put it at the same place) and has its `about` written under
as well. An empty socket reads `empty` and then `empty_about`, or the place's own `empty_about`. A record without a `tip` names only the bay, as before. The
parts a game's ship has are found by the column: a part with no column has no words.

A socket can take several parts, and its words may be written for the first. With `also_takes`, words with `{}` in them
(`"It also takes: {}."`), an empty socket that takes more than one part ends with them, the names of its other parts (their
columns' first tier) in place of the `{}`, with a comma between two. With `takes` (`"This socket takes: {}."`), a socket whose own words are missing because its first part
has none says this instead of `empty_about`, with the names of all its parts. Both are for a ship of the game's own shape.

## A part without a picture

A part may be in the game before it is drawn. With `unpictured`, three pictures of `cuts_a`, a room for a ship of the
game's own shape shows it all the same:

| Key | What it is |
|---|---|
| `fitted` | drawn in the socket of a `kinds` place when the place has no list for the part fitted, or the part is past the third the socket takes |
| `broken` | drawn there, for the same part, when a hit knocked it out (in place of the first part's `broken`) |
| `spare` | drawn in a [rack](#a-rack) for a column of spares that has `tiers` and no cell, and for a keepsake that has no `picture` and the glyph `plain` or none |

    "unpictured": {"fitted": 55, "spare": 56, "broken": 68}

So a new part needs only its name and words in `columns`: `{"tiers": [{"one": "Tide coil", "many": "Tide coils"}],
"about": "It turns the tide."}`. A record without `unpictured` shows nothing where such a part is fitted. The Long Ebb has one plain
sealed module for all of them, drawn by its `tools/unpictured_art.py`.

The plain picture may come in several outlines, so that a part looks right in its socket. `outlines` names them, each with its
own three pictures:

    "unpictured": {"fitted": 55, "spare": 56, "broken": 68, "outlines": {
      "round": {"fitted": 54, "spare": 57, "broken": 67, "bays": [0]},
      "square": {"fitted": 55, "spare": 56, "broken": 68, "bays": [1, 3]}}}

An item says which it has with [`outline`](items.md) in `rules/items.json`; without it, it has the usual three. `bays` (optional)
are the bays whose sockets have that shape: the studio gives a new part the outline of its sockets by it. The room does not read it.

A `kinds` place shows its `lists` and `broken` by the order in which the socket takes its parts. With `parts`, the ids of the
parts the lists are of (`"parts": ["spin_coil"]`), it shows them by the part, so that a part put before another in `takes`
does not change what either looks like. A part no place has a list for is shown with the plain picture. In a place that is `animated` or
`fixed` a part other than the first is shown with the plain picture too, if the record has one.

## Keepsakes

A record may have `keepsakes`: things the ship holds that are no part of it, such as loans, each shown in its own box while the
hold has one, so that the player sees it is aboard. `frame`, `fill`, `glyph` and `text` are colours, and `slots` a
list of at most 16: the `item` (its id in the game's items; each once), the `area` box it is drawn and pointed at in, its
`name` (written in the box), `about` (written under the name in the tip while the pointer is on the box) and the picture in
the box's left square, which is either the room's own drawing named by `glyph` (`plain`, `chart`, `weld`, `line` or `ice`) or, when
`picture` names a cut of `cuts_a`, that picture (drawn 4 units in from the box's corner, as the sheet's offset places a picture). A slot with `count` true writes how many the hold has after the name ("Ballast ice x3"). A box is drawn only while the hold has at least
one of the item; a box that is not shown is not pointed at. Keepsakes are for show: a click on one does nothing, and the room
never fits, sells or drops what it shows. While a box that reaches down to the tip's rows is shown the tip's words are wrapped no wider
than it allows (so put such boxes where `tip.width` can spare the room). A record without `keepsakes` is drawn as it always was.

An item that is a loose part of a ship of the game's own shape is counted in the ship's spares, and the tank's item
is the fuel aboard.

## Counts on the spares

With `spare_count` (`colour` and `fill`) each column of spares that has something also says how many, over its
bottom right corner. A record without it shows only the pictures.

## A rack

With `rack` the room has one column of places for everything loose, in place of a place of its own for each:

| Key | What it is |
|---|---|
| `cells` | the places, from the top: 1 to 32 boxes |
| `up`, `down` | the boxes of the two arrows |
| `arrow`, `dim` | the colours of an arrow (and the outline of the place the pointer is on), and an arrow that can go no further |
| `choose` | optional palette entry: parts can be chosen in the rack, and the chosen one is outlined in it |

What stands in it is every column of spares that has a cell and has something, in the columns' order, and then every
keepsake that is held, in theirs. Each takes the next place from the top, so there are no gaps, with its picture in the
middle and how many in the bottom right corner (a column by `spare_count`, a keepsake by its `count`). Pointing at a
place tells of what stands there as pointing at a column or a keepsake does. A record with a rack gives no `area` to a
column or a keepsake and no `at` to a column's cell, and its `rows` is 1 (it is for a ship of the game's own shape).

When more stand in the rack than it has places the arrows are drawn and it scrolls, a place at a time: a click on an
arrow (or the select key with the pointer on it), a notch of the mouse's wheel with the pointer on the rack, or the up
and down keys, which move from place to place in the rack and at its first and last place scroll it. It opens at the
top. Parts are moved by clicking the sockets, which give a part back to the spares or take one from them. Without
`choose` a click on what stands in the rack does nothing. With it a click on a part that some socket takes chooses
it, and a second click lets it go; an empty socket that takes the chosen part (and whose pick names no column) is
given that part, and any other empty socket the first part it takes that the hold has, as before. The choice is let go
when the last of that part has been fitted.

## The hull's gauge

`hull` is a gauge of how sound the ship's hull is, from 100 hundredths down to 0. A record has one only if it wants
one (the original games' rooms have none). It is drawn by the room, over the backdrop, so the backdrop needs only a
dark bed for it:

| Key | What it is |
|---|---|
| `area` | the box it is pointed at and clicked in; its frame, two units wide, is drawn just inside it |
| `bar`, `segments`, `gap` | the row of lamps (default 10, 2 units apart). As many are lit as the hundredths come to, rounded up: any hull at all lights one, and none is lit at 0 |
| `number` | `{"x": 711, "width": 139, "y": 827}`: the number with a `%`, centred across `width` |
| `low` | at this many hundredths and under it warns (default 30): the lit lamps, the number and the frame turn `warn` |
| `fill`, `warn`, `dim`, `frame`, `point`, `armed`, `text` | the colours of a lit lamp, the warning, an unlit lamp, the frame, the frame while it is pointed at, the frame while a click would mend the hull, and the number |
| `label`, `about` | what the tip says while it is pointed at: the label and the number, then the words |

The room knows no hull. The game's code tells the room's screen (`engine_room_screen::set_hull`) three things: the
number to show, asked before each drawing (the gauge stands at 100 until it is told); what a click on the gauge does,
and the sound it makes; and whether a click would mend the hull now, which the frame shows. It may also name the item
that mends: a click on that item in the rack then chooses it (its cell is outlined in `armed`; a second click lets it
go), and the gauge mends and shows `armed` only while it is chosen. A ship [with a hull](packs.md#the-ship) is given
all of this by the program, with the hull's plating as the item. The pointer reaches the
gauge as it reaches a socket, with the mouse or with the keys and the pad, and the choosing key clicks it.

## Fans

`fans` are pieces of the backdrop that turn by themselves, whatever the ship does: a vent fan, a turning dish. A
record has them only if it wants them (the original games' rooms have none, and are drawn as they always were), and
then `pictures` names the picture their frames are cut from, as `fans`. Each fan (at most 8) is

| Key | What it is |
|---|---|
| `at` | where its pictures' corner goes |
| `frames` | its pictures in turn, each `[x, y, width, height]` of the picture `fans` (1 to 64). Entry 0 is clear, so a round fan's pictures cover only its disc |
| `hold` | how many ticks of the game's clock each picture is shown (default 1) |
| `start` | the picture shown as the room opens (default 0) |

A fan is drawn over the backdrop and under everything else, and it is turned by the game's clock (70 ticks a second
unless the player's settings say otherwise), not by how often the room is drawn; after its last picture comes its
first. Give two fans different numbers of pictures, `hold` or `start` and they do not turn in step. Drawing one costs
one picture.

## The button of a practice fight's room

A game whose ship gives [`practice`](packs.md#the-ship) opens the room from a practice fight, and there the record's
`refit` button is shown, when it has one: `area` (a box), `label`, an optional `about` for the tip, and the
colours `colour` (the words, and the frame while it is pointed at), `fill` and `frame`. A click on it fits every socket as
a new ship's from the spares at hand and makes the practice ship that later fights copy as at first. No other room shows
it.

## A ship of the game's own shape

A game whose [ship](packs.md#the-ship) is its own (`rules/ship.json`) lays the room out for that ship, and the record is
read with other bounds: `group` is a bay's number (up to 16 bays) and `slot` the socket's place in it (up to 64), `picks`
has a list for each bay, `columns` has one column of spares for each of the parts the room shows (up to 64), in the order
of the ship's parts (the game's fitted items, less the currency, which is no part), and `"rows": 1` is the default (a part
has no tiers: one `cells` entry and at most one `tiers` entry for each column). For the original games' room `rows` is 3
and only 3 is read; for a ship of the game's own shape the reader takes 1 to 3, and the launcher refuses a record whose
`rows` is not 1. A `pick`'s `column` is the part it fits (its place among the ship's parts), or -1 for the first
part its socket takes that the hold has. A click on an empty socket fits the part of the pick's `column`, or without one
the part chosen in the [rack](#a-rack); if the hold has none of it, the first other part the socket takes that the hold has
(but none that another pick of the same socket is for). In a socket just emptied it begins after the
part taken out, so that clicks go through all that fit. A click where nothing fits is refused. A place's
`kinds` style shows the list of the part's place among those its socket takes (1 to 3). The record is checked against the
ship as the game starts: a bay, a socket or a part it names that the ship does not have stops the launcher. The plating is
not shown, and the places that can be lit up (`flash`) are never lit (the ship has no ramming panels).

## The pointer

`leave_actions` (default none, at most 4) names input actions that leave the room as the back key does, for a game whose key that opens the room should also close it (Alt held with the key does not count). `key_step` is how far a key moves the pointer (default 8); `pointer_start` is where it is when the room opens
(default the middle of the space).

## An example

    {
      "space": [320, 200],
      "pictures": {"backdrop": "room", "sheet_a": "parts", "sheet_b": "marks"},
      "font": {"name": "body"},
      "cuts_a": [[0, 0, 12, 8], [12, 0, 12, 8], [24, 0, 6, 6], [30, 0, 6, 6], [36, 0, 10, 4]],
      "cuts_b": [[0, 0, 12, 8], [12, 0, 12, 8]],
      "offset_a": [1, 1], "offset_b": [1, 1],
      "lists": [{"still": 0, "frames": [0, 1]}],
      "board": [{"group": 1, "slot": 0, "at": [40, 20], "style": "animated", "lists": [0],
                 "checked": true, "ghost": 0, "flash": 0}],
      "flash_pictures": {"lit": 1, "hit": 0},
      "lights": {"places": [[100, 10], [100, 20]], "lit": [[100, 20], [100, 10]], "off": 2, "on": 3, "cycle": 4},
      "columns": [{"area": [250, 20, 270, 30], "cells": [{"at": [252, 22], "picture": 4}, null, null],
                   "tiers": [{"one": "Shield ", "many": "Shields"}]},
                  {}, {}, {}, {}, {}, {}, {}, {}, {}, {}],
      "picks": [[], [{"area": [40, 20, 52, 28], "slot": 0, "column": 0}], [], [], []],
      "zones": [{"area": [0, 0, 90, 60], "name": "SHIELDS"}],
      "zone_name": {"x": 160, "width": 110, "y": 180, "colour": 2},
      "listing": {"at": [160, 170], "step": 6, "colour": 2, "shown_colour": 10, "separator": " ... "},
      "tip": {"x": 20, "y": 150, "width": 280, "step": 8, "lines": 2, "name_colour": 10, "colour": 2,
              "empty": "Empty socket", "empty_about": "Click to fit a spare part."}
    }
