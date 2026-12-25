# Pages of controls

A script can open a page of buttons, switches, sliders, choices, text fields, lists and tables, read what the player
does there, and change the page as it goes. What is on the page comes from a file of the pack, from the script, or from
both; how it looks comes from a skin and one of twelve [colour schemes](#colour-schemes). `ss` below is `starspeed`.

```lua
ss.controls("stores", function(p, args)
  p.fill("goods", { { "Fuel", ss.hold.count("fuel") }, { "Lamp oil", ss.hold.count("oil") } })
  p.on("goods", function(row) p.set("last", "Row " .. row) end)
  p.on("done", p.close)
end)
ss.register_action("mod.my-pack.stores", { "key:w" }, "chart", "controls.stores")
```

```json
{
  "palette": "frame",
  "controls": [
    {"kind": "list", "id": "goods", "columns": [{"text": "Goods", "share": 3}, {"text": "Aboard"}]},
    {"kind": "words", "id": "last", "text": "Choose a row."},
    {"kind": "button", "id": "done", "text": "Done"}
  ]
}
```

The second is `layouts/controls/stores.json`. The [order book](../../../packs/examples/small-trade/README.md#the-order-book)
of `packs/examples/small-trade` is a whole page to copy.

A pack with such pages says `format = 7` in its `game.toml`. They are for packs and the mods over them: the scripts of
the original games have no `starspeed.controls`.

## Registering and opening a page

`ss.controls(name, opts, fn)` registers a page, in the main script only; `opts` may be left out. The name has 1 to 24
lower case letters, digits and `_`, starts with a letter, and is no other page's. `opts` may have:

- `layout`: the name of the page's file in `layouts/controls/` (the page's own name if left out), or `false` for a page
  the script describes by itself;
- any key of [the file](#what-is-on-a-page), which goes over the file's: `controls`, `palette`, `skin`, `scheme`,
  `theme`, `space`, `shape`, `area`.

The page is the screen `controls.<name>`, and is opened like any other:

| By | How |
|---|---|
| a script's handler | `ss.screen.open("controls.stores", { system = 2, from = "quay" })`, a [request](README.md#what-a-handler-may-ask-for) done at the next safe point |
| a key, over the star chart or a cockpit | `ss.register_action("mod.<id>.stores", { "key:w" }, "chart", "controls.stores")` |
| a line of a menu | `ss.menu_line("pause_menu", { label = "Stores", opens = "controls.stores" })` |
| the game's [flow](game-flow.md), or a button of the trading page | the screen's name, `controls.stores` |

(A key or a line opens the mod's own `page` of that name if it registered one.) Escape, or a gamepad's East, leaves the
page. The key that opened it does not, as it may be a letter the player types.

## The page's function

`fn(p, args)` runs once, as the page opens. `args` is a table of what the page was opened with, by name (`system` is a
number, as the events give a system). It fills the page and says what is to happen; then it is over, and the functions
it gave `p.on` run as the player works the page. `p` holds the page's calls, all by the ids of its controls:

| Call | What it does |
|---|---|
| `p.get(id)` | the control's value: true or false (toggle), a whole number (slider), which one, from 1 (choice, tabs), or a string (text field) |
| `p.set(id, value)` | gives it that value; for words, a button and a panel, the words they show. Runs no function of `p.on` |
| `p.fill(id, list)` | puts new rows in a list, or new names in a choice |
| `p.enable(id, on, why)` | greys a control (`false`) or brings it back; `why` is shown when a greyed one is pointed at |
| `p.show(id, on)` | takes a control, or a panel or row with all in it, off the page (`false`) or puts it back |
| `p.on(id, fn)` | has `fn` run as the player works the control, in place of the one before it; `nil` for none |
| `p.scheme(name)` | draws the page in that [scheme](#colour-schemes); gives back the scheme's name, and with no name only that |
| `p.close()` | leaves the page |

`fn` of `p.on` is given the new value of a toggle, a slider, a choice, tabs or a text field (at each letter), the number
of the row taken from a list, and nothing for a button. The value is already the control's when it runs.

A row for `p.fill` is words, a list of words (one for each column), or a table
`{ cells = { "Fuel", 4 }, enabled = false, why = "None aboard.", tip = "For the drive." }`. Whole numbers stand for
their digits. The page shows plain ASCII, and `?` for any other character.

A page holds nothing after it closes, and is not in a saved game. Keep what the player set in the
[store](../README.md#what-starspeed-holds) (`ss.store`) or in the [variables](README.md#functions) from `p.on`'s
functions, and put it back as the page opens. In a menu before a game is begun (`ss.game.playing()` is false) there are
no variables.

A replay plays a page as it was played: all is decided in the tick from the input alone. The functions may draw random
numbers (`ss.random`) as any handler may, but not over a fight.

An error in a function of the page closes the page and is said in the terminal with the mod's name; the mod goes on.
The calls of `p` work only while one of the page's functions runs.

## What is on a page

The file `layouts/controls/<name>.json` ([schema](../schemas/control_page.schema.json)), and the same keys in `opts`:

| Key | What it is |
|---|---|
| `palette` | the picture of `pictures/` whose palette the page is drawn in; needed |
| `controls` | the list of its controls, from the top |
| `skin` | its look: the name of a file of `layouts/control_skins/`, or the skin itself; colours alone if left out |
| `scheme` | the [scheme](#colour-schemes) it opens in |
| `theme` | single [colours](../../../packs/examples/small-trade/README.md#changing-the-colours) by name, over the scheme's |
| `space`, `shape` | the units it is laid out in (640 by 360 if left out), `"square"` or `"tall"` |
| `area` | x, y, width and height of the part the controls fill (all but a margin if left out) |

Each control has a `kind`, and an `id` where the player works it or the script calls it. The ids are written as a page's
name is, and each is one control's alone.

| Kind | Its keys | Worked by the player |
|---|---|---|
| `words` | `text` | |
| `button` | `text`, `look` (`"danger"`) | yes |
| `toggle` | `text`, `value` (true or false) | yes |
| `slider` | `text`, `low`, `high`, `step`, `value` | yes |
| `choice` | `text`, `choices` (a list of names), `value` (which, from 1) | yes |
| `text_field` | `text`, `letters` (the most it takes, 24), `value` | yes |
| `list` | `lines` (how many rows show at once, 6), `rows`, `columns` (a table: `{"text": "Goods", "share": 3}` each) | yes |
| `tabs` | `tabs` (each `{"text": ..., "controls": [...]}`), `value` (which is on show, from 1) | yes |
| `picture` | `picture`, `cut` (x, y, width, height) | |
| `row`, `column` | `controls`, side by side or one under another | |
| `grid` | `columns` (2), `controls` of one line each | |
| `panel` | `text` (its title), `controls` | |

Every control may have `shown`, `width` (in a row: units, or `"fit"` for as wide as its words; the others share what is
left) and `at` (an exact place, x, y, width and height, outside the rows and columns). One the player works may have
`enabled`, `why` and `tip`.

A page has at most 500 controls, 16 deep, and a list 1000 rows.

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

A page opens in the `scheme` of its file or of `opts`, and `p.scheme` changes it while it is up. No choice of the
player's is behind it: a page that says nothing opens in `midnight` for everyone. To let the player choose, put a
`choice` on the page and keep the answer, as the order book does.

A scheme is written in colours, and drawn in the entries of the page's palette that come nearest to them, so it works
over any palette; the fewer colours the palette has, the more alike the schemes become. Where the nearest entry would
be hard to read, a readable one is taken: words stand 4.5 to 1 from what is behind them, and greyed words, the arrows
and the edges at the focus 3 to 1, wherever the palette has such colours. The colours go, each over the last: the
default's, the skin's `theme`, the scheme's (all of them, but for `midnight`, which leaves the skin its own), the page's
`theme`.

The schemes can be tried on the test page of the controls: `starspeed --data packs/examples/small-trade --ui-test`,
"Scheme" at the bottom. That page's file, `layouts/controls_test.json`, takes `scheme` too, and its `skins` may name
files of `layouts/control_skins/`.

## Skins

`layouts/control_skins/<name>.json` ([schema](../schemas/control_skin.schema.json)) is a look several pages may share:
`row`, `pad` and `gap` (measures), `theme`, `scheme`, `backdrop` (a picture behind the page), `looks` (what each part is
drawn with, pictures among it) and `tint` (which recolours pictures by the theme, so that they follow a scheme). See
[changing the colours](../../../packs/examples/small-trade/README.md#changing-the-colours).

## Checking

`starspeed-pack check` reads every page as opening it would and says what is wrong; it also reports a page a script
opens that none registers, a file no script uses, and a `format` that is too low. `starspeed --walk` opens each page
once with no arguments, its function run.
