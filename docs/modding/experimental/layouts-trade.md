# The trading page's layout

*Experimental.* The trading page draws and hit-tests everything from a layout record: where each piece goes, what
it is cut from, its colours and its words. The original games' record is their own values, so they look and play as
they always have. A [pack](packs.md) gives its own in `layouts/trade.json`
([schema](../schemas/trade_layout.schema.json)).

A game that gives no `layouts/trade.json` is not left without a trading page: it gets the **default page**, one page
laid out for the frame the game runs at ([the pages a pack gets by default](packs.md#the-pages-a-pack-gets-by-default)).
This file is for a page a pack lays out itself, which has the two pages of the original games' (the parts and the tank's
contents, then the goods, reached with the button to the other table) unless it says `"one_page": true` ([one
page](#one-page-for-every-family), below). The default page has one page, with the items of every family under a
heading each, and so has a page laid out with that key. Its words are the `trade_page` group of `content/screen_words.json`
([schema](../schemas/screen_words.schema.json)). The default page's own pack-level setting is the one file
`layouts/trade_buttons.json` ([extra buttons](#extra-buttons-a-page-or-an-action-for-the-pack)).

The page is laid out in a space of its own (`"space": [across, down]`, from 16 to 4096 each, `"shape": "tall"` or
`"square"`): every place in the file is in its units, and so is the pointer. A record made for 1280 by 720 works
as one made for 320 by 200 does; how many pixels a unit takes is the window's business.

## Lists with one entry per item

Three lists need exactly one entry for each item of the game's [list of items](items.md) (`rules/items.json`; 23 in
the original games): `items.pictures` (which cut each item has), `words.items` (the names) and, if the page has it,
`words.about`. A pack with 14 items gives 14 in each. The checker (and the launcher) tells every list of the wrong
length in one message, with the length it found and the number of items the game has. `items.cuts` is not tied to the
item count: it may hold any number of cuts from 1 to 256, and each entry of `items.pictures` must be below that number
(with 2 cuts, a picture is 0 or 1).

## What the record holds

| Key | What it is |
|---|---|
| `space`, `shape` | the page's size in units, and the shape of a unit |
| `pictures` | `sheet` and `backdrop`, pictures of the pack (`pictures/<name>.png`). Either or both may be in full colour (both with `format = 12`), and is drawn a pixel to a unit. The page takes its colours from the backdrop, or the sheet, if the backdrop has none, or the game's palette, if neither has |
| `fonts` | `labels` and `buttons`: a font of the pack by `name` (`fonts/<name>.json`) and `index` among those kept under it |
| `colours` | the colours of the page, each a palette entry, `[red, green, blue]` or a name of `colours.json` ([how a colour is given](packs.md#how-a-colour-is-given)): `background`, `text`, `scroll_bar`, `shadow`, `button_text`, `mark`, `mark_alternate`, `panel`, `value_even`, `value_short`, `value_over`, and, for a page of one page only, `heading` (the colour of the family headings) |
| `pieces` | rectangles of the sheet: `button`, `marked_button`, `marker`, `bar` (a list's scroll bar), `blink_area` and, if the pack wants it, `blinked_button` |
| `items` | `cuts`, the items' pictures as rectangles of the sheet, and `pictures`, which cut each item has: one for each item of the game's [list of items](items.md) (23 in the original games). Optional `unpictured`: which cut is the plain picture of an item without one of its own. The page draws an item by `pictures` alone; the studio gives this cut to an item it adds. Optional `outlines` (with `unpictured`): the cuts of the plain picture's outlines by name, `{"round": 23, "square": 24}`. An item with an [`outline`](items.md) whose entry in `pictures` is the plain picture is drawn with that cut |
| `page` | the components page (below) |
| `value_bar` | the bar under the table: what it clears, its frame, the marker's `marker_places` across (13 in the original games, or an odd number down to 3) and its `marker_y`, and the marker's `light` |
| `resources` | the resources page (not for a page of one page): what it clears (`clear`, and optionally more rectangles in `clear_also`), its panel, title and lines, its lists' rows (`left`, `right`), its table (`offer`, `request`), the `text` of a row from its place, and its click areas (`hits`) |
| `values` | the values view: what it clears, its lines, its four centred words, the places of its entries for components and for resources, and an entry's `picture` and `number` from its place. Left out by a page without the values view, and by a page of one page |
| `words` | the page's words: titles, the buttons' words, the values view's words (not for a page without it), the formats of the lists' rows (`%d`, `%2d`, `%02d`: a number padded to at most 32 places) and the items' names, one for each item |
| `tables` | optional: the families of the page's tables, the components page's and then the resources page's (default `["components", "resources"]`; not for a page of one page) |
| `values_view` | optional, default `true`: `false` for a page without the values view (below); a page of one page has none |
| `one_page` | optional, default `false`: `true` for a page of one page, which lists every family of the game's items in each list under a heading, with no second page and no Other button ([below](#one-page-for-every-family)) |
| `table_tile` | optional, for a page of one page: the size the items' pictures are drawn at on the table (their longer side, 16 to 512; scaled down from the cut), so that the places the rules allow fit the pane; clicks and the marking box follow it. Left out: as large as they are cut |
| `heading_align` | optional, for a page of one page: `"left"` (default) draws a heading from where an item's words start, `"centre"` in the middle of its row |
| `unwanted` | optional: `{"ramp", "text"}`, to list what the species does not buy, greyed (below) |
| `take_back` | optional, default `false`: `true` to let an entry of the table be taken back off it (below) |
| `scroll_arrows` | optional: `{"arrow", "dim", "fill", "outline"}`, to draw the lists' scroll arrows (below) |
| `extra_buttons` | optional: buttons the pack adds after the page's own, each opening a page of the game or running an action a script handles (below) |

A rectangle is `[x, y, width, height]`; corners, or a line's two ends, are `[x0, y0, x1, y1]`; a place is `[x, y]`.
Words that are centred are `{"x", "y", "width"}`: centred across `width` from `x`, their top at `y`.

**The components page** (`page`) has the backdrop's place, the title's and the species' name's, the lines under
them (`heading_lines`), the rows each list shows (`rows`), each list's column (`left_list`, `right_list`: what is
cleared under its rows, where its scroll bar's picture goes and the inside of the bar, filled from its top as far as
the list is seen), each list's rows by their corners (`left_rows`, `right_rows`, at least `rows` of them), a row's
words from its corner (`list_text`), the table's places (`offer`, `request`) and the line between them
(`table_line`), the `buttons` (the page's six, or five without the values view, then the left list's up and down arrows and the right list's), the
moves of the mark between the buttons by the arrow keys (`button_moves`), where a button's picture, words and their
shadow go from its corner (`button_face`), the box round the resting row from its corner (`mark`), and the `caption`
(the name of what the mark rests on). The `words` may also hold `refusals`: six words (`nothing`, `nothing_asked`,
`nothing_offered`, `not_enough`, `too_much`, `no_use`) said in the caption's place when the deal button is pressed and
the deal is refused, until the pointer or the keys move. A page without them says nothing of a refusal.
shadow go from its corner (`button_face`; with `"centre": true` the words are centred on the picture instead), the box round the resting row from its corner (`mark`), and the `caption`
(the name of what the mark rests on).

A click is inside a row or button when it is inside its corners, not on them. The resources page's `hits` are its
buttons' areas (as many as the page has buttons: six, or five), then each row of its left list, then of its right: there
must be exactly 6 + 2 x `resources.rows` of them (5 + 2 x `resources.rows` without the values view). A click on the resources page is taken by these areas, and the mark is drawn round a row's area. (`hit`, a
`[width, height]` from a row's place, must be given as well, but the rows are hit by their areas in `hits`.)

## A line about an item

The caption names the item the mark rests on: in either list, or on the table of a page with `take_back`. With
`words.about` (a line for each item of the game's list) it shows the item's line instead, so a line that should keep
the name begins with it. The line is drawn once, centred in the caption's width, and is not wrapped or cut: keep it
short enough to fit. What the page says of a refusal goes before it, as before the name.

## What the player's list holds

The player's lists are of what the ship's hold counts: the loose parts (the spares of the engine room) and the goods
carried. A part fitted in one of the ship's sockets is not in that count, so it is never listed or offered; taken off in
the engine room, it is loose and listed. The tank's contents are never offered.

On the components page the list leaves out what the species does not buy (the resources page's list holds it, and a
click on it is refused). With `unwanted` both lists hold everything the ship holds: what the species buys first, then
the rest, each in the order of the game's items. The rest is drawn greyed (its picture's colours go by their lightness
to the colours of `unwanted.ramp`, its words to the colour `unwanted.text`) and a click or the keys do not put it on
the table. `words.unwanted_count` is the format of such a row's words (the count; without it, the list's own format)
and `words.not_bought` is said in the caption's place when one is chosen. A species with no goods for the second
table has no button to the resources page, greyed or not.

## Taking an entry back

Without `take_back` only the clear button takes things off the table. With `"take_back": true` a click on an entry's
picture on either side of the table takes that one unit back: one of the player's off the offer, or one of the
species' off what is asked, and the value bar follows. A click is on an entry when it is on its picture, from its
place and of the picture's size. The pointer resting on an entry draws a box round it (`colours.mark`, blinking) and
names it in the caption.

With the keys or a pad, left and right then pass over four columns: the player's list, what is offered, what is
asked and the species' list, passing over what is empty. On the table up and down walk the side's entries and select
takes the marked one back; when a side is emptied the keys are at that side's list again.

## Scrolling the lists

Each list shows `page.rows` rows. The four areas after the page's buttons in `page.buttons` scroll them: over and under
the player's list, then over and under the species'. A click on one moves its list a row, and the keys and a pad scroll a
list as their cursor walks past its first or last row. A notch of the mouse's wheel moves the list the pointer is over a
row (from its first area to its last, and from its scroll bar to its far side). The original games' picture has its arrows painted in it, so the
page draws none.

With `scroll_arrows` the page draws them: while a list holds more than its rows, an arrow's head is drawn in each of its
two areas, in the colour `arrow` where there is more that way and in `dim` where there is not, on the colour `fill` if it
is given (without it the picture shows through), and with an outline one unit wide round the head, in the colour
`outline`, if that is given (drawn under the head, for a picture that shows through and has little contrast with the
arrow; a dim arrow gets it too; it is kept inside the arrow's area, so a head that fills the area has no outline on that side). A list that fits has none. The head is the engine room's: it is drawn in
the middle of the area, no higher than half the area is wide. A click on an arrow then
works even when the keys were used last. After it, or the wheel, the list stays where the pointer put it until the keys are used
again. The resources page does not scroll.

## Extra buttons: a page, or an action, for the pack

A pack can add buttons to the trading page. A button has some words and a target, and does one of two things when it is
pressed (by a click or by Return): it **opens a page** of the game over the trading page (the easy way, with no script),
or it **runs an action** that a script of the pack handles (the advanced way). Escape on the page it opened comes back to
the trading page, with the ship's holdings as that page left them.

### A button that opens a page

    "extra_buttons": [
      {"label": "Engine room", "place": [546, 304], "target": "engine_room"}
    ]

| Key | What it is |
|---|---|
| `label` | the words on the button, drawn in the buttons' font and colours; must not be empty |
| `place` | where the button's picture goes, `[x, y]` in the page's space; its click area starts there |
| `size` | optional: the click area's `[width, height]`, each at least 1. Without it, the size of the page's button picture (`pieces.button`) |
| `target` | a page's name, or `{"action": "<name>"}` (below) |

The pages a button can open are `chart`, `engine_room`, `system` (the page of the system the ship is at), `talk` (a
conversation with the species being traded with), `status` and `ship_view`. The game's own names `system_view` and
`status_page` are accepted too. A page the game cannot make here (no engine room in a game without a ship, a system page
in open space) is not opened; the program says so once on its error stream. A page the pack defines itself is not
reachable this way: use an action, below.

A button is drawn with the page's own button picture and in its own way (the marked colour while the keys or the pointer
are on it), on both pages of the trading page. The page's buttons keep their places: the extra buttons must lie inside the
page's space, clear of the page's own click areas (its buttons and scroll arrows) and of each other.
`starspeed-pack check` says each that does not (see below); one over a list's row (`page.left_rows`, `page.right_rows`, or a click
area `resources.hits`) is a warning, since a click there presses the button and not the row. There may be at most 6.

**Reaching them.** The pointer works as for the page's own buttons: pointing marks, a click presses. With the keys, the
buttons of the page are walked by `page.button_moves`, which does not know the new buttons; so they are added after the
way out, in order: **Right or Down from the way out (the last of the page's own buttons) marks the first extra button,
Right or Down goes on to the next, Left or Up goes back, and Left or Up from the first returns to the way out**. They
cannot be reached from any other button, and they are not in the values view.

### A button that runs an action

    {"label": "Haggle", "place": [546, 336], "target": {"action": "haggle"}}

An action does nothing in the program itself: it tells the scripts. A script of the pack (`script` in `game.toml`) or of
a mod hears the **event `trade_button`** ([the events](../README.md#events)), whose fields are `species` (the number of
the species the page trades with) and `action` (the name, exactly as the pack wrote it). The script does what the name
means:

    starspeed.on("trade_button", function(e)
        if e.action == "haggle" then
            starspeed.log("haggling with species " .. e.species)
        end
    end)

A name is plain: letters, digits, `.`, `-` and `_`, up to 64. Every script that listens hears every button; each does
something only for the names it knows. The page does not change for the press, except that what the ship holds is read
again (a script may have changed it).

### What the pack tool says

`starspeed-pack check` reads the buttons as the game does (a button without `label`, with an empty one, with neither a
page nor an action, or with a page that is not in the list above stops the pack, naming the file and the place:
`layouts/trade.json: extra_buttons[0].target: 'market' is not a page a button can open (one of chart, ...)`), and adds:

| Said | Is |
|---|---|
| `extra_buttons[k] ('label'): the button, W by H at x,y, is not inside the page's space of W by H` | an error |
| `extra_buttons[k] ('label'): overlaps a click area of the page's own (button n)` (or `scroll arrow n`), or `overlaps extra_buttons[j]` | an error |
| `extra_buttons[k] ('label'): no Lua file of the pack handles the action 'name': ...` | a warning, when the pack has a Lua file |
| `extra_buttons[k] ('label'): the pack has no Lua script ... to handle the action 'name', so the button does nothing unless a mod handles it` | a warning, when the pack has none |

A warning does not fail the check. The tool does not run the scripts: it takes a Lua file of the pack to handle an action
when the file mentions `trade_button` and the action's name in quotes, so a script that builds the name in code gets a
warning it can ignore. An action with no script is a warning and not an error because a player's mod may handle it.

## Blinking

The mark on the resting row blinks between `mark` and `mark_alternate`. The marked button blinks with it: the
original does this by swapping the two colours inside the button (`blink_area`), which works for a sheet of palette
entries. A sheet of RGBA art has no palette entries to swap, so it draws the button in its other colour too and names
it as `blinked_button`, which is then drawn instead.

## The page's own shape

The original games' page has two tables (the parts and the fuel, the goods), 13 places of the value marker, six
buttons and the values view. A pack's page may differ, by these keys, none of which changes the original games' record:

* **Marker places.** `value_bar.marker_places` may have any odd number of places from 3 to 13. The middle place is for
  an offer worth what is asked; the marker goes as many places either way as there are on each side of the middle, and
  no further.
* **No values view.** `"values_view": false` gives a page of five buttons: the deal, the clear, the other table (when
  the species has goods for it), the engine room and the way out, and on the resources page the deal, the clear and the
  way back. It has no `values` record, no `value_buttons`, `value_trade`, `value_resources`, `value_other`,
  `value_valued` or `value_offered` words (these keys are refused), five `page.buttons` before the four arrows, `words.buttons`
  of two sets of five, three `resource_buttons` and 5 + 2 x `resources.rows` `resources.hits`.
* **Tables by family.** `tables` names the family of the items on each table: the first for the parts and the tank's
  contents, the second for carried goods. Every item of the game's list must be of one of them, and a carried item
  may not be on the first or a part on the second; the launcher refuses a game whose list and page disagree, naming
  the item. A page named for one family has no resources page (and no button to it), so its game has no carried goods.
* **The items.** The pictures and names are one for each item of the game's [list of items](items.md), and the lists
  and the table are those of the game's items: the parts and the tank's contents on the components table, the carried
  goods on the resources table.

## One page for every family

`"one_page": true` makes the page behave as the default page does, in the layout the pack draws:

* **No second page.** There is no resources page, no Other button and no button for the values view. The page has four
  buttons, in this order: the deal, the clear, the engine room and the way out (`page.buttons` lists them and then the four
  arrows, eight click areas; `words.buttons` is one set of four). The button's place is not drawn and not reached: no
  picture, no mark, no click area is left where the Other button was, and the arrow keys walk the four. A backdrop that
  paints a socket for the missing button simply leaves it bare.
* **Every family in each list.** Each list shows the items of every family of the game's [list of items](items.md), in the
  list's order, under a heading line for each family (the family's name in capitals, with underscores shown as spaces). A
  family with nothing to show on that side has no heading. A heading takes a row of its own and scrolls with its list.
  It is drawn in the lists' own font (`fonts.labels`) in the colour `colours.heading`, from where an item's words start
  (`page.list_text`) or, with `"heading_align": "centre"`, in the middle of its row.
* **Headings are not places.** The keys, the wheel and the pointer pass over a heading: it is never marked, never put on
  the table, and a list the keys have walked to the first item of a family keeps that heading in view above it.
* **One table.** The table takes items of any family (the parts, the tank's contents and carried goods together) and one
  deal settles them: the offer is worth what the species would pay for everything on it. Its places are the page's
  (`page.offer`, `page.request`), as many a side as the layout gives, and the table takes no more than that: give it
  at least the rules' `component_places` and `resource_places` together (`starspeed-pack check` warns of fewer; `table_tile`
  draws the pictures smaller to make room), or a deal they allow cannot be put on it. The parts are drawn first on the table and then the goods, whatever order
  they were put on in, and an entry is taken back by its place in that order. `"one_table"` in a `talk_prices.json` row
  does nothing on such a page, which is always one table.
* **No tables, resources or values.** The keys `tables`, `resources`, `values` and `values_view` (true) and the words
  `resource_title`, `resource_buttons` and `resource_count` have no meaning here and are refused, rather than ignored.
  The number of items the page's lists can show at once is `page.rows`.

`starspeed-pack check` warns of a family whose heading is wider than the room a row leaves it (the narrowest row of either
list, less `page.list_text`'s x unless the headings are centred), naming the family: a long name in `rules/items.json`
runs past the row. It also warns when `colours.heading` is the page's `background`, `panel`, `mark` or `mark_alternate`
(the headings are lost in the ground or under the blinking box) and when the table has fewer places than the rules' two tables together.

## Refusing to trade while something is on the table

A game may have the species refuse to give some items while the player offers others: `rules/trade_refusals.json`
([schema](../schemas/trade_refusals.schema.json)).

```json
{"refusals": [
  {"offered": ["ore"], "refused": ["hull", "coin"], "message": "NO PLATE WHILE ORE IS ON THE TABLE"}
]}
```

Each id is one of the game's [items](items.md). While any item of `offered` is on the player's side of the table, the
species will not give any item of `refused`, and says `message` (1 to 80 characters; the pages cut or overrun what
does not fit, so keep it short). Up to 64 rows; where two refuse an item, the first one's message is said. The tank's
item may be `refused`, not `offered`.

This works on the pages of one table: the default page and a page of [one page](#one-page-for-every-family). A page
with two tables takes none (`starspeed-pack check` warns). The original games have no refusals.

The rows are judged over the whole table after every change of it:

* A refused item is greyed in the species' list; choosing it says the message and puts nothing on the table.
* A refused item **already on the table** is greyed there too, and no deal can be made, however the values stand: the
  deal's button is greyed and the message is said (also while the mark is on the button).
* Taking the offered item or the refused one off the table (a click on it with `take_back`, or Clear) lifts it.

A page of one page greys a picture with the `ramp` of `unwanted` where it has one, and otherwise with the nearest
colours of the page's palette at half the lightness. The message is said where the page says its other refusals: in
the caption below the table, or in the default page's line over its buttons, where a refused item says it as soon as it is chosen. A pack needs `format = 7` to use the file
([pack formats](packs.md#which-starspeed-a-pack-needs)).

A mod may decide more, such as what one species alone refuses, with the Lua rule
[`trade.refuse`](../README.md#overriding-rules), and a C++ module with `trade_rules::refusals`.

## What is fixed

Four scroll arrows (two to each list). Which button does what is the rules' too: the buttons are, in order, the deal, the
clear, the other table (only where the species has goods for it), the engine room, the values view (if the page has one)
and the way out. A page of one page has the deal, the clear, the engine room and the way out.

## What is refused

A key the reader does not know, a value of the wrong kind, a number out of its range (places from -4096 to 4096,
sizes from 0 to 4096, colours that are none), a list of the wrong length or a name that is not plain stops the
launcher, which names the file and the place in it (`layouts/trade.json: page.left_rows[2][0]: must be a whole number
from -4096 to 4096`). Every key is needed except `shape`, `tables`, `values_view`, `one_page`, `heading_align`, `table_tile`, `take_back`, `scroll_arrows` (and its `fill` and `outline`), `extra_buttons`, `unwanted` (and its words), `words.refusals`, `words.about`,
`pieces.blinked_button`, a font's `index`
and a button's `number` (and `values` and the values view's words, which a page without the view leaves out; and
`resources` and the resources page's words, which a page of one page leaves out, and `colours.heading`, which only a page of
one page has and needs).

A pack's catalogue offers its trading page only when it has a layout and the species' prices, which a pack gives in
`prices.json` (see [the game's own data files](packs.md#the-games-own-data-files)).
