# The system view's layout

*Experimental.* The system view is the page a system opens on when there is no cockpit to show it from: the
system's name, a frame with its owner, status, position and deposits, what mining said, and a menu (talk, trade,
mine, fly, view the ship, leave). A pack lays it out with `layouts/system_view.json`; without that file a pack is
shown [a default page](packs.md#the-pages-a-pack-gets-by-default) laid out for its frame (the original games have
their own layout). The [schema](../schemas/system_view_layout.schema.json) lists every key.

Every key may be left out, and what is left out keeps the original games' value. Places are in units of the
page's space (`"space": [across, down]`, from 16 to 4096 each, and `"shape": "tall"` or `"square"`; 320 by 200
and tall by default), and every place must lie inside it: the frame and the title's width must end inside, the
menu's width too. A file with a key the page does not know, a value of the wrong kind or a number out of range
stops the game, saying the file and the place. The original games' places are laid out for a space 320 units wide,
so a file that makes the space smaller restates the places that would lie outside it (the title, the frame, the
deposits, the menu...): `{"space": [200, 150]}` alone is refused, naming `title`.

    {"space": [1280, 720], "shape": "square",
     "title": {"x": 0, "width": 1280, "y": 32},
     "frame": {"x": 48, "y": 80, "width": 1184, "height": 480},
     "owner": {"x": 80, "y": 112}, "status": {"x": 80, "y": 152}, "position": {"x": 80, "y": 192},
     "deposits_heading": {"x": 80, "y": 248},
     "deposits": {"x": 104, "y": 288, "columns": 2, "across": 560, "down": 36},
     "nothing": {"x": 104, "y": 288},
     "message": {"x": 80, "y": 528},
     "menu": {"x": 1000, "y": 600, "width": 200, "step": 18},
     "colours": {"text": 250, "highlight": 252}}

| Key | What it places | The original games' |
|---|---|---|
| `title` | the system's name, centred across `width` units from `x` (never left of `x`), at `y` | 0, 320, 8 |
| `frame` | a one-unit frame: `x`, `y`, `width`, `height` | 12, 20, 296, 120 |
| `owner`, `status`, `position`, `deposits_heading` | where each line's words start: `x`, `y` | 20, 28; 20, 38; 20, 48; 20, 62 |
| `fuel` | where the fuel aboard is told (the second of `chart.labels` in `content/screen_words.json`, `FUEL ABOARD: ` if left out, then the number): `x`, `y`; left out, not told | none |
| `deposits` | the first deposit at `x`, `y`; then `columns` to a row (1 to 11), `across` units apart, the rows `down` apart | 26, 72, 2, 140, 9 |
| `nothing` | the word for no deposits | 26, 72 |
| `message` | what mining said | 20, 132 |
| `menu` | the first line's words at `x`, `y`; each line `width` across, its bar two units left of the words and one up; the lines `step` apart (0: the font's line height) | 30, 150, 120, 0 |
| `pointer` | where the pointer is at home on the menu's lines: `true` for the lines' bars, or `x`, `y` (the first line's area), `width` and `step` (0: the font's line height), a key left out following the menu; see below | none |
| `picture` | a picture of the system: the rectangle `x`, `y`, `width`, `height` of the page, and the `folder` of the pack's pictures; see below | none |
| `description` | the game's line for the system, word-wrapped across `width` units from `x`, `y`, at most `lines` lines (1 to 16, default 1), `step` apart (0: the font's line height); see below | none |
| `font` | `{"size": "large"}` or `{"size": "small"}`: which of the game's two body fonts the whole page is set in (the large one, or the small lettering of the cockpit's messages) | large |
| `hide_unvisited` | `true`: a system the ship has not been to (its `visited` mark is not set; arriving sets it, and it is saved) shows only its name, its position and the `unvisited` word of the page's words (at `message`'s place); its owner, kind, deposits, description and picture are not drawn, and its talk, trade and mine lines are dimmed (the owner's name on them is the word's second item, `?` when not given). The flying, looking and leaving lines stay | false: every page shows everything |
| `scan_probes` | `1` or `2`: with `hide_unscanned`, how many probes a scan takes. `2` has the first probe read who is there and the second the deposits, `1` has the first read both. A people in feud that refuse the scan are not asked twice: a refused probe reads who is there only, and a later probe may try again | 2 |
| `hide_unscanned` | `true`: a system whose deposits have not been scanned (a scan sets the system's third trailer byte) shows the `unscanned` word of the page's words where its deposits would be (its second item, instead, when the scan was refused), and its mining line is closed. Without the layout key the deposits are always shown | false |
| `leave_by_flow` | `true`: the leaving line, Escape, and the end of a conversation begun from the page take the page's place with the screen the game's [flow](game-flow.md) names for the `fly` event (a page brought up by the probe has nothing under it to go back to) | false: leaving pops the page |
| `menu_without` | a list of menu lines to leave out and close up, of `talk`, `trade`, `mine`, `fly`, `ship` (the line for leaving stays). In a pack's game the lines the game cannot do are left out and closed up as well, without being listed (see below); the list adds to them | none |
| `show_closed_lines` | `true`: a pack's page keeps the lines its game cannot do, dimmed, as the original games' page does | false |
| `colours` | the colours ([how a colour is given](packs.md#how-a-colour-is-given): a palette entry, `[red, green, blue]` or a name of `colours.json`) of `background`, `text`, `dim`, `highlight` (the name, the message and the menu's bar), `highlight_text` (the chosen line) and `frame`; one left out is the toolkit's own | the toolkit's |

**Lines the game cannot do.** In a pack's game the page leaves out, and closes up, the menu lines
the game has nothing behind, whatever the layout: `Talk to` without the `talks` subsystem, `Trade
with` without `trade`, `Mine a deposit` without `mining`, `Fly` without `fights` and a cockpit (the
cockpit's picture and the ship's models), `View ship` without `ship` and its models. The line for
leaving stays, the cursor starts on the first of talking, trading and mining that works, or else on the last line (the
default page: on the first line of any kind that works, and on `Back` only where it is alone), and the keys and the
pointer's places follow the lines that are shown (the pointer's places, if the layout gives them
apart from the bars, start at the first shown line). `menu_without` leaves out more; the union is
closed up. A layout that wants the lines shown anyway says `"show_closed_lines": true`. The original
games' page is not changed: it keeps its lines, dimmed when they cannot apply.

**The pointer.** Unless the record has `pointer`, the page has no places for it: its menu is moved through with the keys,
as in the original games. With `"pointer": true` each menu line's area is its bar (from two units left of its words
and one up, `width` across, `step` high), so moving the pointer over a line chooses it and a click takes it, as on the
other laid-out pages; a click anywhere else does nothing, and a line that cannot be chosen (a dimmed one) is not
chosen by the pointer either. `{"x": 960, "y": 590, "width": 240, "step": 20}` places the areas apart from the bars
(each of the four may be left out and then follows the menu), for a page whose lines are drawn over a picture. The keys
work as before in either case. The areas must lie inside the space, as the menu must. Places and the pointer are in
the page's units, whatever size the picture is shown at.

**The picture.** With `picture` the page draws, in the rectangle, the picture `pictures/<folder>/<name>.png` of the
pack, where `name` is the system's file name (below): a palette picture (an 8-bit indexed PNG, not a full-colour one) on [the game's palette](packs.md#the-games-palette), the 256 colours every picture of the pack shares (index 0 shows what is behind it), drawn first so that
the page's words and frame lie over it, at the size of its own pixels (so a picture meant to fill the rectangle is made
`width` by `height` units' worth of pixels). `folder` is one plain name (letters, digits, `.`, `-`, `_`).

The system's file name is its name in lower case where that is a plain file name and the pack has that picture;
otherwise it is the name's plain form: in lower case, each space turned to `-`, and every other character that is
not a letter, a digit, `.`, `-` or `_` left out (an apostrophe, a bracket, a letter with an accent), with no `.` at
its start. So "Hale's Reach" has its picture at `hales-reach.png`, "Salt Quay" at `salt-quay.png`, and
"Wick" at `wick.png` as ever. A file named with the spaces or the apostrophe (`hale's reach.png`) is never read:
the pack's files are read only at plain paths. `starspeed-pack check` looks for each system's picture as the page
does, and says which file a system lacks (and a file by the name as it is that the page would not read).

A system whose file is not there is drawn without a picture, and the game says so once on its error output (naming
the plain form); so is a picture that is full colour (`check` says so too, and `starspeed-pack picture`
makes a palette picture of it). The picture's palette is installed before the page is drawn (the toolkit's last sixteen entries stay the
toolkit's, unless the picture carries them), so a page of a game whose colours are its own is drawn in them whichever screen
was drawn before it; name those entries in `colours`, not the toolkit's, which a picture's palette can leave black. The rectangle must lie inside the space; the layout does not keep the words off the picture, so a game
places the two apart.

**The description.** With `description` the page writes, under the places above, the line the game's words give for the
system: `descriptions` in `system_page`, by the system's number in its cluster; a system with no such line, or an empty
one, has nothing written. The line is broken at spaces to `width` units and cut after `lines` lines.

Its other words are the game's own and are not part of the layout.

`starspeed-pack check` also warns when the `status` line lies over a place of the list of deposits (the places are
`deposits.x`, `deposits.y`, `columns` to a row, `across` and `down` apart, as many as the game's `rules/systems.json`
gives `places`, 11 without it), giving the two rectangles as `[x, y, width, height]`.

Open this page by itself from a game's flow with the screen name `system_view` and a system (`.system`); see
[game flow](game-flow.md). The name is in the catalogue beside `system_page` (the chart with the system's
information up), belongs to the `chart` subsystem and needs cluster 1.

## The page's words

A pack gives the page's words in the `system_page` object of `content/screen_words.json` (a mod changes them the
same way, by name). Every word may be left out, and a word left empty, or a list shorter than its places, keeps the
original games' word (the default page has words of its own in small letters, `Held by: `, `Trade with `, `Return to ship` for the flying line, `Back` for the leaving one). The [schema](../schemas/screen_words.schema.json) lists every key.

| Key | What it says | The original games' |
|---|---|---|
| `owner`, `status`, `position`, `deposits` | what stands before the owner's name, the kind of place, the position, and the deposits' heading | `OWNER: `, `STATUS: `, `POSITION: `, `DEPOSITS:` |
| `nobody` | the owner of a place that has none | `NONE` |
| `player` | the owner of a place of the player's own people, and what they are called on this page. The default page tells whose such a place is only when this is given | the first species' own name |
| `unheld` | the whole line of the owner at a place that has none, in place of `owner` and `nobody`, for example `Uninhabited`. The talking and trading lines, which name the owner, are then left out of the menu there | none |
| `kinds` | up to three words for a home, a colony and an uninhabited place | `HOME`, `COLONY`, `UNINHABITED` |
| `deposit_kinds` | up to 32: what each kind of deposit is called, by its number (`starspeed-pack check` warns of a kind of `rules/systems.json` that has no name here) | `TYPE n` |
| `mined_mark` | what follows a deposit that is mined | ` (MINED)` |
| `nothing` | what is written when the place has no deposit | `NOTHING` |
| `menu` | up to six: what stands before the owner's name on the talking and trading lines, then the mining, flying, ship and leaving lines | `TALK TO `, `TRADE WITH `, `MINE A DEPOSIT`, `FLY`, `VIEW SHIP`, `LEAVE` |
| `species_names` (beside `system_page`, in the same file) | up to 64: what every screen of a pack calls the species, from the first alien (species 2) on | `SPECIES n` |
| `ending` (beside `system_page`, in the same file) | up to 256: the words of the game's own ending pages, one list the game's rules read by place | none |
| `unvisited` | up to two: what a hidden page says in the place of the facts (when the layout has `hide_unvisited`), then what stands for the owner's name on its talking and trading lines | none, `?` |
| `unscanned` | up to two: what is written where the deposits would be before a scan (when the layout has `hide_unscanned`), then when the scan was refused | none |
| `descriptions` | up to 256: what the page says of each system under its facts (when the layout has a `description`), by the system's number in its cluster | none |
| `messages` | up to four: what mining says when it mines, has no pod, has nothing left, and cannot mine here | `MINED TYPE n, n PODS LEFT`, `NO PODS LEFT`, `NOTHING LEFT TO MINE`, `CANNOT MINE HERE` |