# The conversation's layout

*Experimental.* A conversation with a species is drawn as a translator: the species' scene (a terrain picture with
the species' animation over it), a window with what the species says, and a panel of buttons for the player's choices.
Where each part goes is the layout's. Lightspeed and Hyperspeed have their own as part of their content; a
[pack](packs.md) gives its own in `layouts/talk.json`. The file's form is in the
[schema](../schemas/talk_layout.schema.json).

The layout has a space of its own (`"space": [across, down]`, from 16 to 4096 each, and `"shape"`, `"tall"` or
`"square"`; 320 by 200 and tall unless it says otherwise). Every position is in its units, from its top left corner,
and so are the pointer and the places it hits: a layout for 1280 by 720 is laid out in 1280 by 720 units. Colours
are palette entries (0 to 255), `[red, green, blue]` or names of `colours.json`
([how a colour is given](packs.md#how-a-colour-is-given)). A point is `[x, y]`, a rectangle `[x, y, width, height]`.

## The panel's places

The panel has ten places. 1 and 2 scroll the words up and down; 3 to 8 are the choices of the left-hand list; 9 and 10
are the right-hand buttons. A node shows as many of 3 to 8 as it has left-hand choices and as many of 9 and 10 as it
has right-hand ones; a place it does not use cannot be pointed at.

A layout may give another number of places: `choices` (1 to 90, default 6) and `buttons` (1 to 3, default 2). There are
then two scrolls, the choices, and the buttons, numbered in that order (a panel of 5 choices and 2 buttons has nine
places, the buttons being 8 and 9). A node of the dialogue file has room for six choices on the left (only
[a script's answers](dialogue-graph.md#answers-a-script-gives) fill more places than that), so a game's
dialogue may have no node with more choices than the layout has places for: such a file stops the game, naming the node.
A game with `own_rules` must give both counts.

| Key | What it is |
|---|---|
| `choices`, `buttons` | the number of left-hand and right-hand places (the original panel's 6 and 2 when left out) |
| `places` | the places (2 + `choices` + `buttons`), in order: `left`, `right`, `top` and `bottom` (the pointer is on the place when it is strictly between them) and `corner`, where its button is drawn |
| `probe` | where a key's move looks, from the corner of the place it leads to, for the place it lands on |
| `arrangements` | for a node with `l` choices on the left and `r` on the right, the arrangement at `l * (buttons + 1) + r` (that is `l * 3 + r` for two buttons; at most `(choices + 1) * (buttons + 1)` numbers) |
| `moves` | for each arrangement, for each of the places, where up, down, right and left lead: a place's number, or 0 for nowhere |

A click takes the place under the pointer; the arrow keys move along `moves`; Return takes the place the pointer is on.

## The scene

| Key | What it is |
|---|---|
| `scene` | where the scene's corner is |
| `clear_colour` | the colour under it (default 0) |
| `scene_colours` | how many of the palette's first entries the species' animation sets (default 256; the others are the terrain picture's) |
| `terrains` | the colours that turn while a terrain is shown: for a `terrain` number, `turns` (runs of `first`, `count` and `way`, 1 or -1), turning a step at every other tick; with `"flickers": true` they turn in bursts that start at random instead |

## The window, the bar and the buttons

| Key | What it is |
|---|---|
| `window`, `window_colour` | the window the words are in, and its ground (default 0) |
| `text_x` | where a line starts, across the screen; lines go down from the window's top, each a font's height |
| `text_depth` | a line that would start lower than this, from the window's top, is not drawn (and the words can be scrolled) |
| `centred_width`, `text_colour` | the width a species' centred words are centred in, from `text_x`; the words' colour |
| `bar`, `button_area` | rectangles filled afresh with each node's choices: `{"area": [...], "colour": n}` |
| `sprites` | the rectangles of the buttons' picture that hold `scroll_up`, `scroll_down`, `button` (a choice's), and each `..._lit` (drawn where the pointer is); `right_button` and `right_button_lit`, given together, are the right-hand buttons' own, where they are not the choices' size |
| `buttons_picture` | the name of that picture (default `talk.buttons`; a pack's file `pictures/talk_buttons.png` is `talk_buttons`) |
| `scroll_up_at`, `scroll_down_at` | where the scroll buttons are drawn |
| `left_label` | where a left-hand choice's label is, from its place's corner |
| `right_label_x`, `right_label_dy` | where the right-hand labels start across the screen, and how far down from their places' corners |
| `right_label_dx` | given, where a right-hand label starts from its place's own corner instead of `right_label_x` (for buttons side by side) |
| `label_font` | the font the labels are drawn in: 0 the message font (default), 1 the body font |
| `label_over_lit` | `true`: the lit place's label is drawn again over its lit picture, for a lit picture that covers the whole button (default `false`: the lit picture is drawn over the label, as in the original games) |
| `shadow`, `label_colour`, `label_shadow` | where the labels' shadows are from the labels, and both colours |
| `lit_inset` | the lit place flashes from this far in from its left and top to its right and bottom |
| `choice_colour`, `choice_flash` | in a lit choice's place, the first colour flashes as the second |
| `arrow_colour`, `arrow_flash` | in a lit scroll button's place likewise, while there are words that way |
| `more_above`, `more_below` | the scroll arrows' lights while there are words above or below: `{"area": [...], "from": n, "to": n}` |

The buttons' picture may be a palette picture or [in full colour](packs.md#the-games-palette) (an RGB or RGBA PNG). In
a palette picture what flashes is found by its entry (a colour given as red, green and blue is the entry of the picture
that has just that colour). In full colour, a pixel of the lit button (or, for
`more_above` and `more_below`, of the scroll button) in just the first colour takes the second, and
one near it changes as far as it is near, so that a smooth edge stays smooth. Draw what is to flash in that colour:
`starspeed-pack check` warns of a lit button that has nothing near it.

The words are drawn in the species' font of the `talk` fonts, the labels in the font `label_font` names; the buttons'
picture is `buttons_picture`.

The window does not wrap a line: each line of a node's `prose` is drawn from `text_x` as it is given and what lies
past the window's right edge (`window`'s `x` plus its width) is cut off, and the lines below the first
`text_depth` / (a line's height) + 1 are reached only by scrolling. `starspeed-pack check` measures every line of the
`words/*.json` of a game's conversations, and every choice's label against its button, and warns of each that does
not fit, naming the file, the node, the line and by how many units (see [the pack tool](pack-tool.md)).

## Captions

A layout may show the talk as a call with captions instead of the panel: `captions`, an object (the
[schema](../schemas/talk_layout.schema.json) lists its keys, all needed but `review_label` and `choice_rows`). The other keys of the
layout are still needed and checked, but the panel, its window and the scroll buttons are not drawn.

The screen then has a thin bezel with the speaker's name, a signal light and the button of the list; the scene at
`captions.scene`; and what the speaker says in two lines at a time over a soft shade, in the speaker's font of the
`talk` fonts. The words are broken by their measured width (`width`), whatever line breaks the file gives them.
Where they take more than one page, a figure says which page is shown: Return, Space, a click, the right or the down arrow, Page
Down, the wheel turned down or a gamepad's south button turns to the next, and the left arrow, Page Up or the wheel
turned up goes back. Under the last page are the choices, one to a line, in the font `label_font` names, standing as
one block in the middle of their area, which runs from `choices_top` to the bezel; past `choice_rows` of them they go
on in a column beside. The chosen one has a mark before it and another colour: Up and Down choose, Return takes it, and
the pointer chooses the line it is over and takes it with a click.

The list shows what the talk has said and what was answered since it was opened; a saved game does not keep it. Its
button, or one of `review_keys` (input codes, such as `key:r`), opens it at its end, and either of them or Escape
closes it. Up, Down, Page Up, Page Down and the wheel move it.

Of the palette entries, 240 to 255 hold the program's own colours while they are shown.

## Calls over the cockpit

`live_call`, an object (its keys, all optional, are in the [schema](../schemas/talk_layout.schema.json)), holds the talk
a hail places over the live cockpit, in place of leaving it. It needs `captions`, and a translator scene for the
people hailed.

The view screen darkens and the caller comes up out of the dark on it (the cockpit's window), with the captions along
its foot, broken into the same lines as at full screen and turning by themselves; the picture grows from there to the
whole screen when the call is answered, and goes back the same way as it ends. Meanwhile the tug flies on, and the other keys are the cockpit's still. When the words are all said the caller waits.
The hail key again, from the pilot's seat, takes the call to the whole screen, at the page it was showing, where the
pages are turned and the choices made as in any talk with captions. There the keys are the talk's: Escape held, or the
gamepad's east button, hangs up, as does Q at a tap, and P or Start opens the Pause menu (the actions
`talk.hang_up_hold`, `talk.hang_up` and `talk.pause`).

A fight that begins does not cut the call: the captain talks while flying. The tug holds its course while the caller has
the whole screen, so a strip along the top of the picture and of the small window says what goes on (the hull, a hit,
the fight, a collision), and a choice that opens trade is greyed, with the reason, while a fight is on or counting down.
The drive hangs a call up, and the loss of the tug ends it.

When the words are all said and a reply is wanted the caller waits `wait_ticks` ticks (2100, which is 30 seconds; 0:
for ever), and then drops the call, which counts as hanging up. A script hears `call_hung_up` for a call hung up or
dropped (not for one talked to its end; see [calls](README.md#calls)).

The call is heard as well as seen. `effect.call.placed` sounds as the player hails and `effect.call.answered` as the
caller comes up; while the caller speaks, `effect.call.live` every `live_ticks` ticks (280; 0: never); while it waits,
`effect.call.waiting` every `ring_every_ticks` ticks (210), every 140 in the last ten seconds and every 70 in the last
three, the last two with `effect.call.urgent` where the game has it; `effect.call.hung_up` for a call hung up or
dropped, and `effect.call.ended` for one talked to its end. A call coming in rings `effect.call.ringing`. Each sounds
where the game's `cues.json` has it. The cockpit's message bar says that the caller waits, once as it begins to and once
with ten seconds left.

The words of all this are the layout's, so that a pack may word them its own way: `waiting_words`, `ringing_words` (both
with `%s` for the caller's name), `ringing_light`, `hull_words` (with `%d`), `hit_words`, `fight_words`,
`collision_words` and `no_trade_words`.

A game saved while a call is held keeps it: the speech it was at, and whether it had the screen. The time a caller has
waited is not kept: it begins again.

## Checks

The file is read as the game starts. A key that is not known, a value of the wrong kind or out of range, a part that
is missing (all are needed but `space`, `shape`, `clear_colour`, `scene_colours`, `terrains` and `window_colour`), a
terrain given twice, a run of colours past the last one, or an arrangement that names no list of moves stops the
launcher, which names the file and the place in it. So does a place that lies more than the space's size outside the
space: a place may lie off the space, as far as its width to the left or the right and its height above or below,
and no further (the scene, the ten places, the bar, the buttons' area, the window, the arrows, the scroll buttons,
the labels and `text_x`). A sprite's cut is never larger than the buttons' picture: what lies past the picture is
clear.

## The scene a pack gives

A conversation's index (`dialog/<name>.json`, named by `[program] conversations` of `game.toml`) gives each entry
`pan`, the name of the species' scene (`scenes/2d/<name>.json`, kind `speaker`, or kind `sprite` for a
[speaker that is a sprite](sprites.md) or a [3D model](sprites.md#a-speaker-that-is-a-3d-model), drawn over the terrain), and may give `terrain`, the name of a
terrain scene (`scenes/2d/<name>.json`, kind `terrain`) with `terrain_number` (default 1), the number the layout's
`terrains` turn colours under. A terrain scene is `{"kind": "terrain", "picture": "<file>.png", ...}`: a
picture [in full colour](#a-terrain-in-full-colour) or a palette picture on [the game's palette](packs.md#the-games-palette), the size the scene is drawn at (the game draws it whole, at its own size, from the layout's `scene` corner, and cuts off what lies past the page's space; `starspeed-pack check` warns of a picture that is larger than the page's space there or is not the `size` note's); `sprites` gives [what moves in it](#what-moves-in-a-terrain); the other keys (`system`, `space`, `size`, `at`, `turns`) are
notes that are checked and not used. A game may show another in its place as it goes on ([stand-ins](ship-content.md#what-stands-in-for-a-picture-or-a-model-as-the-game-goes-on-contentstand_insjson)). A terrain an entry names that cannot be read stops the launcher.

An entry may also give `ship_terrain`, the name of a second terrain scene (the same kind, the same size as the first)
for a talk that is a call from ship to ship: one opened by a fleet hailed on a journey. It is shown in place of
`terrain` (and under the same `terrain_number`), and only for an entry that gives `terrain`. Such a call also leaves out
the offers to trade: a button, or a line of a state's own list, whose choice runs an action that starts with `trade`
(`trade`, `trade_special:...`) is not shown, and the buttons after it move up. A talk at a system, and every entry
without `ship_terrain`, is as before. A ship terrain an entry names that cannot be read, that is not the size of the entry's `terrain`, or that comes with no `terrain`, stops the launcher.

A game that keeps variables the words read (what the ship holds, where it is) may make them afresh as a talk opens and
before each choice: `talk_actions::refresh` is told the variables and does so.

### A terrain in full colour

The picture may be an RGB or RGBA PNG: nothing more is said in the JSON, and each pixel is shown in its own colour
(where it is clear, the layout's `clear_colour` shows). A pack with one says `format = 11` or later. The words and the
buttons' labels keep the colours the layout names, whose numbers are then entries of [the game's palette](packs.md#the-games-palette),
that of [the colours file](packs.md#the-colours-file-coloursjson) and of the picture behind the menus. Where the colours file is
all there is, the entries it does not give are those of the first of the terrain's sprites that has a palette; a game with
neither has a built-in set. The speaker's palette then sets the layout's first `scene_colours` entries, as over any terrain:
give fewer than 256 where the words' colours are to stay the game's.
A picture made of 256 colours alone shows the nearest colour of that palette for each pixel; it is worked out by the game.

A speaker of any kind is drawn over it: a [sprite](sprites.md), which may be in full colour too, a
[3D model](sprites.md#a-speaker-that-is-a-3d-model), or a flip-book
(`kind: "speaker"`), whose frames may be [in full colour](ship-content.md#scenes2dnamejson-a-flip-book-scene) as well.

The colours of such a terrain do not turn (the layout's `terrains`): what moves in it is a sprite.

### What moves in a terrain

A fire, water or a light that blinks is a [sprite](sprites.md) that loops, played over the terrain and under the speaker:

```json
{"kind": "terrain", "picture": "camp.png",
 "sprites": [{"sprite": "fire", "at": [412, 300]}, {"sprite": "stream", "at": [0, 96], "tag": "flow"}]}
```

| Key | What it is |
|---|---|
| `sprite` | the sprite, `sprites/<name>.json` (or `sprites/<name>.ase`); needed |
| `at` | where its origin is put on the terrain's picture, from the top left corner (each from -4096 to 4096); needed |
| `tag` | the tag it plays, from the moment the talk opens (default `"idle"`); the sprite must have it. One without a `repeat` plays for ever |

They are drawn in the order given, a pixel of the sheet to a pixel of the terrain, and cut off at its edges. A sprite in full
colour may have soft edges, so that a flame glows over what is behind it. Draw only the part that moves, and give each its
own number of ticks to a frame, so that two of them do not keep step. The terrain may be of either kind. A pack with
`sprites` in a terrain says `format = 11` or later. A terrain whose sprite cannot be read stops the launcher, as one whose
picture cannot be read does. The schema is [terrain scene](../schemas/terrain_scene.schema.json).
