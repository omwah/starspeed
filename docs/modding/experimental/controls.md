# Forms

A [page](README.md#pages) of the kind `"form"` is made of the interface's controls: buttons, switches, sliders, choices,
text fields, tabs, lists and tables. The page's function returns a table that says all that is on it, with the values as
they now are; when the player changes something, the item's own function is told, and the page's is asked again. The
script keeps the values, and the page always shows what the script says. `ss` below is `starspeed`.

```lua
local sail, lamps = 40, false

ss.page("rig", function()
  return {
    title = "Rigging",
    kind = "form",
    items = {
      { slider = "Sail", value = sail, min = 0, max = 100, step = 5, change = function(v) sail = v end },
      { toggle = "Lamps", value = lamps, change = function(on) lamps = on end },
      { words = sail == 0 and "The sail is furled." or "The sail draws." },
      { row = {
          { button = "Trim", choose = function() sail = 50 end },
          { button = "Cut loose", look = "danger", enabled = sail > 0, why = "The sail is furled.",
            choose = function() sail = 0; return "close" end },
      } },
    },
  }
end)
ss.register_action("mod.my-pack.rig", { "key:r" }, "chart", "rig")
```

The [order book](../../../packs/examples/small-trade/README.md#the-order-book) of `packs/examples/small-trade` is a whole
page to copy. A pack whose scripts have a form says `format = 7` in its `game.toml`.

## How a form works

A form is registered with `ss.page` and opened as every page is, by the player only: by a menu's line (`ss.menu_line`), a
key over the star chart or a cockpit (`ss.register_action`), or another page's choice (`{open = "rig"}`). A script
cannot open one with a request, nor can a button of the trading page, whose actions are the game's own.

The page's function runs as the page is shown, after each change or choice, and as a page opened over it is left; in
between, its last answer stands. It only says what is on the page. It may read whatever the script and the game have,
but draws no random number (`ss.random` in it switches the script off): do that in an item's function, and keep what
comes of it in a variable.

An item's function, `change` or `choose`, is given what the table below says and returns what a list's `choose` does:
nothing (the page is made anew), `"close"`, or `{open = <page>, arg = <value>}`. An item may have none.

An item whose `value` is given always shows that value: `change` must keep the new one, or the item goes back. One with
no `value` is kept by the page for as long as it is up, which is enough for tabs and for a list's marked row.

Where the player is on the page, what is held, what is typed and where a list is scrolled stay through all this. The page
knows an item again by its `id`, or, with none, by its kind and its words. An item needs an `id` where another of its
kind has the same words, and where its words change as the player works it. (A list and tabs have no words: a second
list on the page needs an `id`.)

A page's variables outlive the page, but not the program: what is to be in the saved game goes in the
[store](../README.md#what-starspeed-holds) (`ss.store`). A replay plays a form as it was played.

A mistake is said in the terminal with the page's name and the item's, and switches the mod off, as in every page ([a picture that cannot be shown](#checking) ends only the page).

## What is on a form

The keys of the table are `title` (heads the page), `items`, from the top, `hold` ([below](#working-it)), and those of [the look](#the-look). An item is
a table with one of these keys, which says what it is:

| Item | Its other keys | Its function is given |
|---|---|---|
| `words = "..."` | | |
| `button = "Go"` | `look` (`"danger"`), `choose` | nothing |
| `toggle = "Lamps"` | `value` (true or false), `change`, `style` ([how it is drawn](#on-and-off)) | true or false |
| `slider = "Sail"` | `min`, `max` (both needed), `step` (1), `value`, `change` | a whole number |
| `choice = "To"` | `choices` (a list of names), `value` (which, from 1), `change` | which, from 1 |
| `text_field = "Note"` | `letters` (the most it takes, 24), `value`, `change` | the text, at each letter |
| `list = { rows }` | `lines` (how many rows show at once, 6), `columns` (a table: `{text = "Goods", share = 3}` each), `value` (the row marked as chosen, from 1; 0 for none), `choose` | the row, from 1 |
| `tabs = { {text = "Cargo", items = {...}}, ... }` | `value` (which is on show, from 1), `change` | which, from 1 |
| `picture = "frame"` | `cut` (`{x, y, width, height}`); [a palette picture or one in full colour](#pictures-in-full-colour) | |
| `row = { items }`, `column = { items }` | side by side, or one under another | |
| `grid = { items }` | `columns` (2); items of one line each | |
| `panel = "Title"` | `items` | |

Every item may have:

- `id`: 1 to 24 lower case letters, digits and `_`, starting with a letter;
- `at`: `{x, y, width, height}`, an exact place on the page, outside the rows and columns (the last one described is on
  top);
- `width`, directly in a row: units, or, for words, a button or a picture, `"fit"` for as wide as it is; the others share
  what is left;
- `enabled = false`, to grey what the player works, with `why`, the reason, shown as it is pointed at. A `row`, `column`,
  `grid` or `panel` greys all that is in it, and its `why` stands for each that has none of its own;
- `tip`, for what the player works: words shown as it is pointed at, or after a while with the focus;
- `colour`, for what has words, and `value_colour`, for what has a value beside them: see [colours of single
  words](#colours-of-single-words).

`false` in place of an item is nothing: `docked and {button = "Undock"} or false`.

A row of a list is words, a list of words (one for each column), or
`{cells = {"Fuel", 4}, enabled = false, why = "None aboard.", tip = "For the drive."}`. Whole numbers stand for their
digits. The page shows plain ASCII, and `?` for any other character. Words that are too long for their place are cut, and
end in `...`; those of `words` go on in the next line.

A form has at most 500 items, 16 deep, and a list 1000 rows.

## Colours of single words

The words of a form are in the colours of its [look](#the-look). An item may have its own:

```lua
{ words = "The hold is on fire.", colour = {255, 90, 60} },
{ slider = "Sail", min = 0, max = 100, value = sail, colour = "gold", value_colour = sail > 80 and "red" or "gold",
  change = function(v) sail = v end },
{ list = {
    { "Fuel", 4 },
    { cells = { "Tea", 0 }, colour = {140, 130, 120} },
    { "Ore", { text = "12", colour = "red" } },
  }, columns = { { text = "Goods", share = 3 }, { text = "Tons", colour = "gold" } } },
```

| Key | Of what | What it colours |
|---|---|---|
| `colour` | `words`, `button`, `toggle`, `slider`, `choice`, `text_field`, `panel`, `list`, `tabs` | its words, label or title; all the rows of a list; all the titles of tabs |
| `value_colour` | `toggle`, `slider`, `choice`, `text_field` | the value beside the label: the box, switch or pair, the number, the name, what is typed. Left out, it is as `colour` says (but what is typed, which stays the look's) |
| `colour` in a column of `columns` | a table | the column's cells (its heading stays the look's) |
| `colour` in a row `{cells = {...}}` | a list | the row, over its columns |
| `{text = "12", colour = ...}` in place of a cell | a list | the cell, over all of these |
| `colour` in a tab `{text = ..., items = {...}}` | `tabs` | the tab's title |

A colour is an entry of the page's palette, `{red, green, blue}` or a name of `colours.json` ([how a colour is
given](packs.md#how-a-colour-is-given)). In a game in true colour it is drawn as it is, however many a page has; in 256
colours the last two are drawn in the nearest colour of the page's palette. What is greyed is greyed whatever its
colour, and where the look writes what has the focus, or is held, in another colour than at rest, it does so here too.

## Working it

Up and down move, left and right change a slider or a choice and move along a row, and Return works what has the focus.
With the pointer, a button acts as it is let go: sliding off it first takes the click back. The thumb of a list's scroll
bar can be dragged. Escape, or a gamepad's East, leaves the page, and so does the key that opened it, but not while a
text field is typed in.

With `hold = true` in the form's table Escape does not leave the page: it opens the Pause menu over it, as it does in a
room that [holds the player](rooms.md). The key that opened the page closes it still, and so does an item that returns
`"close"`: give the player one of the two. The menu's "Save game" is greyed there, as the game is not saved from a page:
it says so where the line is chosen, or gives the game's own refusal where the game could not be saved without the page
either. "Load game" is greyed too in a fight, as in the cockpit's own menu. A page opened from a line of the first menus
or of Pause, and one over a practice fight, is left by Escape all the same.

Tabs with nothing in any of them (`items = {}`) and a place of their own (`at`) fill that place, so that a page whose
picture has its tabs drawn in it takes a click on the whole of each: the page then puts what each shows wherever it
likes, by the `value` it keeps. Other tabs are a strip as tall as a row of the look, with what is in them below it.

## The look

A form that says nothing of its look has the space and the palette of the game's own pages, and plain colours. These
keys of its table change that:

| Key | What it is |
|---|---|
| `layout` | the name of a file of `layouts/controls/` ([schema](../schemas/form_look.schema.json)) that has any of the keys below, for several pages to share; a key in the table goes over the file's |
| `palette` | the picture of `pictures/` whose palette the page is drawn in. It can be left out: the page is then in the palette of the game's own pages, with the colours of [`colours.json`](packs.md#the-colours-file-coloursjson), and so it is if the picture is in full colour (with `format = 12`), which has no palette |
| `skin` | the name of a file of `layouts/control_skins/`, or the skin itself |
| `scheme` | the [colour scheme](#colour-schemes) |
| `theme` | single [colours](../../../packs/examples/small-trade/README.md#changing-the-colours) by name, over the scheme's: an entry of the page's palette, `{red, green, blue}`, a name of `colours.json` ([how a colour is given](packs.md#how-a-colour-is-given)), or -1 for one that is not drawn |
| `toggles` | [how on and off are drawn](#on-and-off), over the skin's |
| `space`, `shape` | the units it is laid out in, `{across, down}`, and `"square"` or `"tall"` |
| `area` | `{x, y, width, height}` of the part the items fill (all but a margin if left out) |

## Pictures in full colour

A `picture` item may name a palette picture or one in full colour (an RGB or RGBA PNG). One in full colour is laid at
one unit to a pixel, as any other, or at the size `at` gives it: `{picture = "map_full", at = {20, 20, 320, 180}}` of a
picture of 640 by 360 shows its finer detail in a window with that many pixels. Where it is clear, the page is seen
through it.

The page's own `backdrop` may be in full colour (with `format = 12`), as [the menus' may](packs.md#the-games-palette).
One may also be drawn over a palette picture: `full_colour` beside `backdrop` in the skin.

```lua
skin = {backdrop = "frame", full_colour = "frame_full"}
```

It is drawn as large as the page, so one of twice the page's size (1280 by 720 for a page of 640 by 360) shows every
pixel in a window that large. The skin's `tint` recolours the palette picture only, and a display of 256
colours shows that picture. A game that says `truecolour = false` under `[display]` never shows it. Both need
`format = 11`.

The pictures a skin's parts are cut from (`picture` in its `looks`: a button's, a panel's, a field's) may be in full
colour too, soft edges and all: what is behind the control is seen through what is clear.

```json
"button": {
  "normal": {"picture": "buttons_full", "cut": [0, 0, 64, 24], "border": 4, "tint": "button"},
  "focused": {"picture": "buttons_full", "cut": [0, 24, 64, 24], "border": 4, "tint": [250, 200, 70]}
}
```

- `cut` and `border` count the picture's pixels, one to a unit of the page, as with a palette picture.
- `tint` is one colour here, not a table of palette entries: a name of the theme (so that the part follows a scheme),
  an entry of the page's palette, a name of `colours.json`, or `[red, green, blue]` from 0 to 255 each. The picture's colours are multiplied by
  it, so paint what is to be tinted in greys, white where the colour is to be seen whole. Without `tint` the picture is
  drawn in its own colours. The skin's own `tint`, beside `backdrop`, is still a table: the backdrop has a palette.
- A display of 256 colours shows the same picture in the nearest colours of the page's palette, made by the game: what
  is less than half opaque is clear there, and the rest is opaque. No palette picture is needed beside it.
- It needs `format = 11`.

## On and off

Something that is on or off can be drawn in three styles:

| Style | What it looks like |
|---|---|
| `check` | the default: a check box, ticked when it is on |
| `switch` | a small switch with "On" or "Off" beside it: off is an empty track with the knob at the left, on a filled one with the knob at the right |
| `pair` | "Off" and "On" side by side, the one that holds filled in |

A skin chooses with `toggles` (`"toggles": "switch"`), a form with a `toggles` of its own over its skin's, and one item
with `style`: `{toggle = "Lamps", style = "pair"}`. The Settings and Pause pages of a pack's game take `toggles` in the
`menu_controls` of `layouts/window_pages.json`. A pack that says nothing has check boxes everywhere.

Return, a click and a pad's South turn any of them over. With the pointer, a click on a side of a `pair` chooses that
side. All three are drawn in the colour of the row's words, so that a greyed one is greyed as its words are, in every
scheme. Where a control is narrow, the box, switch or pair moves left to fit, and its label is cut short.

## Colour schemes

| Name | What it looks like |
|---|---|
| `midnight` | the default: navy with amber at the focus, or the skin's own colours |
| `ember` | dark brown and orange |
| `lagoon` | deep blue-green |
| `forest` | dark green |
| `orchid` | violet |
| `slate` | greys, with white at the focus |
| `brass` | brown and gold |
| `rose` | wine and pink |
| `phosphor` | green on black, like an old terminal |
| `paper` | dark words on a light ground |
| `glacier` | dark words on pale blue |
| `contrast` | white on black with bright edges, for the easiest reading |

A page is drawn in the `scheme` its function gives, or else its file's. No choice of the player's is behind it: a page
that says nothing is in `midnight` for everyone. To let the player choose, put a `choice` on the page and keep the
answer, as the order book does; `ss.control_schemes()` gives the list, each `{name = "midnight", label = "Midnight"}`.

A game in [true colour](packs.md#how-a-colour-is-given) draws a scheme in its own colours, whatever the page's palette.
In 256 colours it is drawn in the entries of the page's palette that come nearest to them, so it works over any
palette; the fewer colours the palette has, the more alike the schemes become. Where the nearest entry would be hard to
read, a readable one is taken: words stand 4.5 to 1 from what is behind them, and greyed words, the arrows
and the edges at the focus 3 to 1, wherever the palette has such colours (in true colour a
lighter or darker shade of the scheme's own is found). The colours go, each over the last: the
default's, the skin's `theme`, the scheme's (all of them, but for `midnight`, which leaves the skin its own), the page's
`theme`.

The schemes can be tried on the test page of the controls: `starspeed --data packs/examples/small-trade --ui-test`,
"Scheme" at the bottom. That page's file, `layouts/controls_test.json`, takes `scheme` too, and its `skins` may name
files of `layouts/control_skins/`.

## Skins

`layouts/control_skins/<name>.json` ([schema](../schemas/control_skin.schema.json)) is a look several pages may share:
`row`, `pad` and `gap` (measures), `theme`, `scheme`, `toggles` ([how on and off are drawn](#on-and-off)), `backdrop` (a picture behind the page), `full_colour` ([one in full colour over it](#pictures-in-full-colour)), `looks` (what each part is
drawn with, pictures among it; a part there is not is refused) and `tint` (which recolours pictures by the theme, so that they follow a scheme; [a part's picture in full colour](#pictures-in-full-colour) takes one colour); a colour of any of these is a name of the theme, or else [a colour as elsewhere](packs.md#how-a-colour-is-given). See
[changing the colours](../../../packs/examples/small-trade/README.md#changing-the-colours).

## Checking

`starspeed-pack check` reads the files of `layouts/controls/` and `layouts/control_skins/`, and reports one no script
names and a `format` that is too low, for a skin's parts in full colour too. It warns of a picture that a script writes out by name for a form
(`picture = "frame"`, `palette`, or a skin's `backdrop` and `full_colour`) and that is not there or cannot be shown; a
name the script puts together (`"face_" .. who`) it cannot see. What is on a form only its function says: `starspeed --walk` opens each page a key
or a menu's line opens, in a new game, and reports one that fails and whatever does not fit on it.

In the game, a form that names a picture that cannot be shown is not opened: the page says which picture it is and
what it must be, and so does stderr. The script goes on. Any other mistake in a form
[switches the script off](#how-a-form-works).
