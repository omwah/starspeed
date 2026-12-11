# Pack quickstart

*Experimental.* A pack is a game made of files; one that flies and fights also needs a short Lua
script. This page takes you from nothing to a pack that is checked, walked and replayed, by copying
a small complete one. The long pages are linked.

## 1. What you need

`starspeed` and `starspeed-pack` (built, or from a release). The commands below assume both are on
your path; if not, write their folders (for example `build/linux-debug/app/starspeed`). The example
pack is `packs/examples/small-trade` in the source tree: files alone, it trades and talks. For a
game that flies, copy `packs/examples/small-flight` instead: files and one Lua script (section 11).

## 2. Copy the example

    cp -r packs/examples/small-trade mygame     # or packs/examples/small-flight, if it flies

Open `mygame/game.toml`; change `id` (lower case letters, digits, `-`, `_`) and `name`. Keep
`format = 1`. Then `starspeed-pack check mygame` prints nothing and exits 0: the pack is good.

## 3. The loop

Edit a file, then run all three. Each must end as shown.

    starspeed-pack check mygame
    starspeed --data mygame --walk
    starspeed --data mygame --replay mygame/recordings/trade.input

- `check` prints nothing. A problem is one line: the file, the place, what to do.
- `--walk` makes every screen the game has. It prints `walk: ... made` lines, then
  `walk: 11 made, 0 not made` (for the example), exit 0.
- `--replay` plays a recording with no window and prints `replayed 400 ticks, ... screen trade`.
  Add `--shot out.png` to write the last picture, and look at it.

`starspeed --data mygame` opens the game in a window.

## 4. The files

| File or folder | What it is | Long page |
|---|---|---|
| `game.toml` | id, name, `format`, `subsystems`, `[display]` | [packs](packs.md) |
| `species.json`, `clusters/`, ... | people, systems | [data](packs.md#the-games-own-data-files) |
| `rules/items.json` | the goods | [items](items.md) |
| `layouts/*.json` | where each screen puts things | [trade](layouts-trade.md) |
| `dialog/`, `words/`, `scenes/` | talks, backdrops | [files](packs.md#what-a-packs-files-hold) |
| `menus.json`, `sequences/` | title, menus | [packs](packs.md) |
| `fonts/*.json`, `fonts/*.png` | the letters and their measures | [fonts](drawing.md#fonts) |
| `recordings/` | recorded input that proves each screen | [testing](testing.md) |

[The pack tool](pack-tool.md) says what `check` looks at. The example's README lists every file.

## 5. Recordings and key codes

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
  (travel), and `key:escape` goes back to the menu. The example's chart is a map: the pointer
  chooses the system it is put on and a click on the chosen system travels. The trade page takes
  `key:up`, `key:down`, `key:left`, `key:right`, `key:return` and `key:escape`; on a system page
  `key:down` and `key:return` move to a line and choose it. The original games' keys (`key:.`,
  `key:,`, `key:s`, `key:a`, `key:c`) still work on a page with a layout of the pack's own.
- Every code is in [the controls](../../controls.md) and printed by `starspeed --controls`.
- The pointer: `pointer X Y` (pixels of the picture, put in two steps one tick apart), then
  `mouse:left`. `trade.input` and `talk.input` do this.

`--keys` taps one key a tick and draws once, so it cannot wait out a screen that needs ticks (a
`--shot` of a talk may be half drawn). For more than one screen use `--replay`.

## 6. Three rules that catch people

1. `layouts/trade.json` has three lists with one entry for each item of `rules/items.json`:
   `items.pictures`, `words.items` and `words.about`
   ([lists](layouts-trade.md#lists-with-one-entry-per-item)).
2. Every outcome of `layouts/ending.json` needs `paragraphs` (its `prompt` goes with it), or its
   picture alone (`scene` or `cut`, no words page). `check` does not see this; `--walk` does.
3. Species numbers start at 2 (1 is the player's people).

## 7. `format`

`format = 1` in `game.toml` says which pack format the game needs. A starspeed that is too old says
`there is nothing called 'format'`: use a newer one. One that knows the key but not the number says
`this game needs pack format N`. See
[which starspeed a pack needs](packs.md#which-starspeed-a-pack-needs).

## 8. What files alone cannot do

A pack of files alone (no `script` in `game.toml`) charts, travels, trades, talks and ends. It has
no code of its own, so no new rules, and **no fights**: a cockpit and a fight (`fights` in
`subsystems`) need a Lua `species_maker` for each enemy species, because the program has no
data-defined enemy ships yet. A pack with `fights` is files plus a script (section 11). A pack
that must have no Lua has no fights. See [what a game outside the program can and cannot
do](packs.md#what-a-game-outside-the-program-can-and-cannot-do).

## 9. Messages and what to do

The start of each message, as `check` or `--walk` prints it.

| Message | What to do |
|---|---|
| `there is no scenes/ending.json, the ending's scene` | add it, or drop `ending` in `subsystems` |
| `there is no layouts/ending.json, the ending's layout` | the same, for the layout |
| `has no 'paragraphs' and no picture` | give the outcome `paragraphs`, or a `cut` |
| `'prompt' goes with 'paragraphs'` | give the outcome `paragraphs` |
| `the game has 6 items (rules/items.json), and these lists need one` | fix the list it names |
| `there is no such file; [program] conversations in game.toml` | fix the name or add the file |
| `this game needs pack format 2, and this starspeed reads packs up to` | use a newer starspeed |
| `there is nothing called 'formt'` | a misspelt name; fix it |
| `'id' must be 1 to 40 lower-case letters, digits, '-' or '_'` | rewrite `id` |
| `a species needs a "number" from 2 and a "name"` | number from 2 |
| `the system page looks for the picture pictures/systems/` | add that picture (`--walk` too) |
| `this game cannot show the settings` after another line | fix the other line first |

## 10. Draw a font so that no letter is cut

The game draws only the first `height` rows of each glyph's cell, counted from row 0 at the top.
`descender` is extra blank rows after them (space between lines); `height + descender` is at most
`cell_height`. So `height` must reach the lowest row any glyph uses, tails of g, j, p, q and y
included. A g in an 8 by 12 cell, with `height` 11 and `descender` 1:

    row 4   ...####.   top of the body
    row 8   ...####.   last row of the body: the baseline (a capital H ends here)
    row 9   ......#.   the tail, below the baseline
    row 10  ...###..   the lowest row used: `height` is 11
    row 11  ........   the `descender` row: space only

With `height` 9 the tail is cut and `Quit` shows as `Ouit`. `check` says `the font of body.png: 20
glyphs have ink below its 'height' of 9 rows ...: 'g' rows 9-10; ...` and the `height` and
`descender` to set. Details: [a font's measures](drawing.md#a-fonts-measures).

## 11. A pack that flies and fights

`packs/examples/small-flight` has a cockpit, a ship, an engine room, 3D models and raiders that
fight, with a short Lua script and no C++. Copy it as in section 2. Its README lists what such a
pack needs and the messages that say it is missing (`launch_types`, `layouts/engine_room.json`,
a species maker). What a recording proves, and what it does not:
[testing](testing.md#a-recording-and-what-it-proves).
