# The pack tool: `starspeed-pack`

*Experimental.* A command line program that checks a [pack](packs.md), checks where its files came from, and writes the
smallest pack that starts, brings a picture onto a pack's palette, finds (and moves) the files that lie in the wrong
folder, writes the sprite an Aseprite file is as its JSON and sheet, makes a room's set file from a map drawn in the
Tiled editor, and draws a picture of a room for its author. It is built with the game (`starspeed-pack` next to `starspeed-import`) and uses the readers the
game itself loads a pack with, so a pack it passes is a pack the game reads, and a file it refuses is refused for the
reason the game would give.

    starspeed-pack check <dir> [--provenance <ledger.toml>] [--script-limit N] [--unused <trace>...]
    starspeed-pack new <dir>
    starspeed-pack picture <in.png> <out.png> --palette <picture.png | palette.json | colours.json>
                           [--size WxH] [--fit contain|stretch] [--entries 1-239] [--pad clear|black] [--dither]
    starspeed-pack palette <dir> [--reference <picture.png>]
    starspeed-pack cuts <dir> <out dir>
    starspeed-pack folders <dir> [--fix] [--all] [--ledger <file.toml>]...
    starspeed-pack sprite import <file.ase> [--out <dir>] [--palette <picture.png>] [--ledger --licence <id>]
    starspeed-pack sprite render <model.glb> --clip <clip>[=<tag>]... [--once <clip>[=<tag>]]... [--still <tag>]
                                 [--mesh <set>:<mesh>] [--no-marks]
                                 [--name <sprite>] [--out <dir>] [--replace] [--ways s,se,e,ne,n,nw,w,sw | --turn DEGREES]
                                 [--down DEGREES] [--height PIXELS | --scale PIXELS] [--fps N] [--feet]
                                 [--light ROUND,UP] [--light-strength PERCENT] [--ambient PERCENT]
                                 [--licence <id>] [--source <text>]
    starspeed-pack room import <file.tmj> [--out <dir>] [--palette <picture.png>] [--paletted] [--ledger --licence <id>]
    starspeed-pack room preview <rooms/name.json | file.tmj> [--out <file.png>] [--scale 1-4] [--paletted]

| Exit status | Meaning |
|---|---|
| 0 | nothing is wrong (`new`: the pack was written); warnings may have been printed |
| 1 | problems were found (printed, one to a line), or `new`, `picture`, `palette`, `sprite import`, `sprite render`, `room import` or `room preview` could not do what was asked |
| 2 | the command line is not understood (the usage is printed) |

## `check`

The check runs the pack's scripts, as the game does when it starts. A call into one that never ends is a fault it
reports: it lets each call run 1,000,000,000 instructions, some seconds, whatever the game allows. `--script-limit N`
sets another number for the run, and 0 none; see [a script that never ends](testing.md#a-script-that-never-ends).

Prints one line for each problem, in the form `file: place: what`: the file as a path in the pack, the place in it (a
key, a page, a step, a node, or `(file)` for the whole of it) and what is wrong. A **warning** is printed as `warning:
file: place: what`: the game runs with it (words that are cut off on the screen, a name the page cannot say, a file
nothing reads), so it does not make the check fail (the exit status is 0 if there are only warnings), and a pack that
is clean has none. It reads and judges:

- **`game.toml`**: the keys, their kinds and ranges (`script_instructions` among them), the `module` named, the `script` and the bundled `mods` (each with a
  readable `mod.toml`, ids not repeated).
- **Folders**: every JSON file of the pack and of the mods it bundles is judged as [`folders`](#folders) judges it (the
  same lines, as `file: (file): what`). A file whose content belongs in another folder, and any JSON file directly in
  `scenes/`, is a problem; a file that fits two kinds, a file where something is read that fits no kind, and a file
  where nothing reads it are warnings.
- **Every data file the pack readers know** ([the table of a pack's files](packs.md#what-a-packs-files-hold)): the
  clusters, the words in `content/`, the fonts and the pictures they name, `cues.json`, `menus.json`, the sequences and the
  layouts, each by the reader the game uses (so its schema and its bounds apply). A reader stops at the first fault in the
  file it reads, so a pack with several faults in one file shows them one run after another. The files of the words and
  the layouts are read together as the game reads them: the first fault in any of them is shown, naming its file. The
  exceptions are the lists of the trading page that need one entry for each item of the game (`items.pictures`,
  `words.items`, `words.about`) and the trading page's items that are on the wrong table or on none: each kind is
  reported together, with the number found and the number the game has.
- **The game's own data files** (`species.json`, `clusters.json`, `encounters.json`, `prices.json`, `talk_prices.json` and
  `game.json`, whichever module the pack runs on; see [the game's own data
  files](packs.md#the-games-own-data-files)): read by the readers the launcher uses, in its order and after the numbers,
  the items, the species' fields and the systems, with the game's modules loaded over them, so a fault is told with the
  file and the key as the game would tell it, and a name the data gives that the program does not know is told as well.
  Every species a system of `clusters/<n>.json` names must be one of `species.json` (0 is no one, 1 the player's
  people), and a price names an item of the pack's list. What a single system changes in the prices (`systems` of
  `prices.json`) is a warning where it does not come out as written: a `change` to an item the people there do not trade,
  or one that would take a price below 1 or above 127. The data files of the mods the game bundles (`mods` in `game.toml`) are
  judged as well, laid over the pack's as the launcher does, and a fault is told with the mod's file
  (`mods/extra/species.json`), even when the pack gives none of these files itself.
- **Data files of the pack's own** ([`data/`](packs.md#data-files-of-the-packs-own)), and those of the mods it bundles:
  each is JSON, and as the schema beside it says, where it has one; a schema has only the features the studio knows; a
  file that a script names in `starspeed.data("name")` is there; and a pack whose script uses the call says
  `format = 13`. Warnings: a file that no script reads (not told where a script puts a name together), a file whose
  name no script can give, and a schema without its file. A pack of an earlier format that does not use the call may
  have a folder `data/` for something else, and is told nothing of it.
- **Screens the game cannot make**: the talk, the trading page, the ending, the engine room, the cockpit and the system
  view are each made from files of the pack (the talk from `layouts/talk.json`, `fonts/talk.json` and its buttons'
  picture; the ending from `layouts/ending.json`, `scenes/2d/ending.json` and `pictures/ending.png`). A screen is
  reported, as `screen '<name>'`, when its subsystem is one the game has and the pack gives some of its files but not
  all it needs, or when `subsystems` lists its subsystem and the pack still lacks what the screen needs. The problem
  names what is missing, for example `the game will have no ending: there is no scenes/2d/ending.json, the ending's scene;
  give or fix what is missing, or leave 'ending' out of 'subsystems'`. What is wrong is told in the reader's words when the file is there and bad. The talk and the trading page are not reported for
  having none of their files: the game has a plain page of its own for each, which a system's page opens. A pack
  that gives some of their files must give all they need. Nothing is reported for a subsystem the game leaves out,
  or when the pack's numbers or content could not be read (that is told on its own).
- **Cinematic views**: where the pack gives `layouts/cinematic.json`, the file is read as the game reads it, and a pack
  whose fights are not in the wide world, or a view `for` craft in a game that launches none, is a problem. Warnings: a
  camera at the point it aims at or very far from the ship, a view nothing ever shows, a key that would do nothing, two
  views started by the same event, `photo_mode` without `allowed`; see [the cinematic views](layouts-cinematic.md).
- **3D scenes** (see [3D scenes](scenes-3d.md#checking-scenes)): every set file of `scenes/3d/` (the pack's and its
  bundled mods') is read as the game reads it and judged against the game as the launcher loads it (the pack with
  its bundled mods over it): a model whose set or mesh the game has not, a `palette_species` that is no species, a
  camera made from a view `layouts/cinematic.json` has not, a cockpit of the game's own in a game with no cockpit, a
  craft's cockpit in a game with neither the craft's own panel nor a missile's panel the size of the cockpit's space,
  a named layout of `layouts/cockpits/` or its picture that is not there, a system no cluster has (by name, or by
  cluster and place), a box's font the game has not, a box the set gives off the scene's space (as it is laid over
  the pack's), a clip (`animate`) the body's model has not, a part (`held`) the model of the body that holds it has not, and a game whose fights are not in the wide world. Of the
  scripts' text, a clip or a part named in a timeline or after `s.body("<id>"):` that the body's model has not. Warnings: an `owner` that is no species (the body
  is no one's), a craft's kind past `launch_types` (the missile's panel is shown), and a `words`, `answers` or `menu`
  box of `layouts/boxes.json` that a scene lays off its space (drawn cut at the edge). With the game's scripts loaded as the launcher loads them: a scene a
  script registers whose set file is not there, a menu line, a sequence step or a conversation's action
  (`scene3d:`, `scene3d_after:`) that names a scene no script registers, and (a warning) a set file no scene is
  played with.
- **Benchmark sequences** (see [benchmarks](benchmarks.md#the-checker)): every `benchmarks/*.json` reads (no unknown,
  missing or misplaced key, no value out of range), names a scene or room a script registers and an entry its set file
  has, a recording that reaches the end of what is measured, and a species the game has. Warnings: a scored sequence
  under 600 frames, one with no `expect`, two with one title. No sequence is played.
- **System pictures**: where `layouts/system_view.json` gives a `picture` area, the system page looks for
  `pictures/<folder>/<name>.png`, `name` the system's name in lower case or else its plain form ("Hale's Reach":
  `hales-reach`; the rule is in [the system view's layout](layouts-system_view.md)), and reads it only at a plain
  path, as `check` does. Each system of each cluster whose picture the pack lacks is one problem, naming the
  cluster's file, the system and the path (the plain form), and a file there by the name as it is (`pell's
  landing.png`) that the page would not read. A game that leaves the system view out, or whose
  layout gives no `picture`, is told nothing.
- **Pictures a screen cannot draw** (see [the game's palette](packs.md#the-games-palette)): one that
  says no colours where a screen needs them is a problem that says what the picture is and what to do: a grey
  `background` in `menus.json` or `backdrop` of the engine room. The `picture` of a flip-book of `scenes/2d/` that a
  conversation of `dialog/` names (`pan`) may be in full colour, in a pack that says `format = 12` or later (a `pan`,
  `terrain` or `ship_terrain` that names a scene that is not there is a problem too). A terrain may be in full colour, in a
  pack that says `format = 11` or later; a *warning* is given where such a pack has no palette for the talk's words, or
  the terrain gives `turns`, as its colours do not turn. A scene that cannot be read is told in its reader's words,
  naming its file.
  So is a grey picture that would stop the game: the trading page's backdrop or sheet where the other is no palette picture either.
  A main picture of a screen in full colour, with no palette picture beside it, is a problem in a pack that does not say `format = 12` or later.
  A `full_colour` beside one of these, in the cockpit or in a form's skin, that is not there or is not an RGB or RGBA
  picture is a problem too, and one of another shape than the palette picture or coarser than it is a warning.
  A part of a form's skin, or the `sheet` of `rules/fight_effects.json`, that is in full colour in a pack that does not
  say `format = 11` or later is a problem (one of the cockpit's needs `format = 12`), and so is a picture of [the ending](layouts-ending.md#an-ending-in-full-colour).
  In a game that says `truecolour = false`, and with no room or sprite in full colour, such an ending is a warning: it is
  shown in the nearest colours. So is a
  `pictures/ending.png` in full colour in a pack that has no palette for the colour numbers of its layout. A
  `pictures/ending_glow.png` that is not in full colour or not as large as `pictures/ending.png`, and a scene an outcome
  names that is not there or cannot be read, are problems. A `sheet` or its `.cuts.json` that is not there or cannot be read, or that
  lacks a strip a look names, is a warning: the fight is drawn without those sprites.
  A **warning** is given for a palette picture of `pictures/` or `scenes/` whose palette differs from the pack's (the entries
  its [colours file](packs.md#the-colours-file-coloursjson) gives, and those of the picture behind the menus) in some entries, naming them, and for a picture drawn whole (a page's `background`,
  the chart's `map`, the engine room's and the trading page's `backdrop`) or a cut of the talk's buttons that is more
  than twice as wide or as high as the space it is drawn in: the game draws a picture at its own size in the
  layout's units. Twice the space or less is not warned of.
  A **warning** is also given for a picture a menu page or a sequence draws (a page's `background`, a sequence's
  `picture` step) whose pixels name entries 240 to 255 in colours other than the toolkit's: where the game draws a
  menu page or a sequence those entries are the toolkit's own, so those pixels are drawn in other colours than the
  picture's (a dark `shadow` entry there turns white). The message names the entries and how many pixels use each,
  and the fix: `starspeed-pack picture` with `--entries` (the default, 1 to 239, keeps off them).
- **Cuts and sizes that do not fit** (the numbers a layout or a scene gives, against the pictures they are cut from and
  the places they are drawn in; the game draws a cut or a picture at its own size in the layout's units and never
  scales it, so a picture made by an image generator at another size is the usual cause). Each message names the file,
  the key, both sizes and the fix. A picture is told to be rescaled (the `starspeed-pack picture <in.png> <out.png>
  --palette <ref> --size WxH --fit stretch` command) only when the picture and the cuts' reach are in the same
  proportions, as one canvas at two scales; otherwise the message gives the picture's size and the cuts' reach side by
  side and says to change the layout's cuts to the picture's own size, or to redraw the sheet to the layout's grid, as
  scaling it would move the cuts that lie inside it. A size within 2 units of its place is not told. A cut that reaches
  past the edge of its picture is a *warning* (the game draws the rest clear, so the part inside is shown); a cut that
  misses the picture altogether is an *error*. In a pack that gives the layout:
  - **The trading page** (`layouts/trade.json`). *Error or warning*, as above: a cut outside the sheet `pictures.sheet`
    names (`pieces.button`, `marked_button`, `blinked_button`, `marker`, `bar`, each `items.cuts[n]`).
    *Warnings*: a sheet more than twice the extent the cuts reach in either axis (`the cuts reach only 221 by 244 of
    the sheet ... (5% of it)`); a button piece (`button`, `marked_button`, `blinked_button`) that is not the size of the
    click areas (`page.buttons[0..]`, the first five or six, and the extra buttons) it is drawn on, with both sizes (an
    area is `x1 - x0` by `y1 - y0`); a `blink_area` that is not inside the marked button (not told where
    `blinked_button` is given); a button's word (`words.buttons`, `resource_buttons`, `value_buttons` where the layout
    has the values view, an extra button's `label`) wider, in the buttons' font, than the button's click area or picture
    (centred on the picture, or set from `button_face.words`; an extra button's area begins at its picture, so
    `button_face.picture` counts as room); the second `words.buttons` set only where there are two tables; a row's
    count or price (`words.count`, `unwanted_count`, `price`, measured with the widest numbers a row holds: a count of
    99 and a price of -128; `resource_count` against the left list only, as the right list draws prices) that runs past
    its row; and an item's name or line (`words.items`, `about`), a refusal or `not_bought` wider than the caption.
  - **The talk page** (`layouts/talk.json`). *Error or warning*, as above: a `sprites` cut outside the buttons' picture
    (`buttons_picture`). *Warning*: a cut whose size is not that of the places it is drawn in (`places`: right minus left
    by bottom minus top; `button` and `button_lit` against the choices' places, `right_button` and its lit one, or
    `button` where they are not given, against both the choices' and the buttons' places, the unlit scroll cuts against the
    `scroll_up_at` and `scroll_down_at` places they are drawn at, the lit ones against the scroll places). A choice's label is
    also measured to the right edge of its button's picture when that is nearer than the place's edge (the talk-text
    check below). A lit button in full colour with nothing near the colour that flashes (`choice_colour`) is a warning.
  - **A speaker scene** (`scenes/2d/<name>.json` with `frames`). *Error*: a frame not wholly inside the picture (the check's
    message, which replaces the scene reader's, and the fix; the game stops on it, and another fault of the same scene
    is still told). *Warnings*: frames that cover less than half of the
    picture in either axis (`the frames cover only 3% of the picture ...: scale the sheet to 384 by 150 or change the
    frames`: the game cuts from the picture's own pixels, so the rest is never shown), and a frame that is entirely
    clear (`frame 3 of quayfolk shows nothing: it is all clear`) or entirely one colour.
  - **A sprite** (`sprites/<name>.json`, or an Aseprite file `sprites/<name>.ase`) and **a sprite speaker**
    (`scenes/2d/<name>.json` with `kind: sprite`). Each is read as the game reads it. *Errors*: what the reader refuses,
    naming the file and the place (a cut outside the sheet, a frame without ticks, a tag's frames out of the sprite, an
    event outside its tag, a layer's sprite missing, a speaker's sprite without its `idle` or `talk` tag; an Aseprite file
    that is in grey, is cut short or spoilt, or whose palette is not the game's; the list is in
    [sprites](sprites.md#what-starspeed-pack-check-says)). *Warnings*: a sprite that no speaker, no terrain, no layer, no suit of `pilot.json` and no room's set file names (as an object's `sprite` or an actor's
    `costume`), a
    `sprites/<name>.json` that is not what the `sprites/<name>.ase` beside it imports to, and such an `.ase` that cannot
    be read (the game reads the JSON). A pack with sprites that does not say `format = 3` or later is a fault, as is one with a
    sprite in full colour that does not say `format = 11` or later.
  - **A suit's cloths** ([`pilot.json`](pilot.md#a-suits-colours)). *Warning*: a cloth whose `mask` colour the costume's dye mask
    shows nowhere, as its schemes then change nothing.
  - **The lists of meshes** (`models/*.json`): one that cannot be read is an *error*, in the reader's words.
  - **What a model does in flight** ([`moves`](ship-content.md#what-a-model-does-in-flight-moves) of a mesh): a clip or a part the
    model does not have is an *error* that names those it has, and a pack that has any must say `format = 13`.
  - **A ball's picture** (`ball` in a list of `models/`, see [the lists](ship-content.md)). *Errors*: one that is not there, is
    no PNG, is damaged or is not the six sides of a cube, and one in full colour, or a `ball_night`, in a pack that does not say
    `format = 11` or later. *Warning*: a `ball_night` beside a picture with a palette, which does not use it.
  - **A room** (`rooms/<name>.json`, see [rooms](rooms.md#checking-rooms)). Each is read as the game reads it.
    *Errors*: what the reader refuses, naming the file and the place (a key it does not know, two objects of one id, a
    hotspot without an area or a name, a state's `next` that is no state); a backdrop the pack has not; an object's
    sprite the pack has not, or without a tag one of its states plays (`objects[2] (wheel).states.spin: plays the tag
    'whirl', which the sprite 'lamp_wheel' has not (it has: idle, lose, spin, win)`); with the game's scripts loaded, a
    room registered (`starspeed.room`) with a set file that is not there, and a conversation's action `room:<name>`
    that names a room no script registers; a room's talk (its options' `talks`) of a species the game's list of
    conversations has none of; a box `speech` of `layouts/boxes.json` that is not a words box, or `strip` that is not
    an answers box; a pack with rooms that does not say `format = 4`. Of [walking](rooms.md#walking): a walkable area or
    walk-behind the reader refuses (a polygon with too few corners, a corner twice in a row, no area, edges that cross
    or touch, a hole out of its outline or touching it or another hole, too many holes, an area whose corners take
    too much work to join: `walkable[0].outline: has edges that cross or touch: from [0, 0] and
    from [10, 0]`); an actor's costume the pack has not, or without the tags an actor stands and walks by (`actors[0]
    (captain).costume: the sprite 'lamp_wheel' has not the tags stand_s, ...`); a set file of format 2 in a pack that
    does not say `format = 5`. Of [entries and exits](rooms.md#entries-and-exits): an exit, a menu line (`"action":
    "room"`) or a sequence step (`{"room": ...}`) that names a room no script registers; a room named by an entry its
    set file has not (an exit's, a menu line's or a sequence step's `entry`, a talk's `room:<name>:<entry>`:
    `objects[0] (doorway).exit: goes to the room 'lamp_wheel' by the entry 'attic', which rooms/lamp_wheel.json has
    not`); a conversation's `room_state:` action that cannot be read; and a set file of format 3, a menu line or a
    sequence step that enters a room, `room:<name>:<entry>`, `room_state:` or a room inside a checkpoint of
    `rules/saving.json` in a pack that does not say `format = 6`; and a `rules/saving.json` in a game that cannot
    show the save and load dialog (no cockpit and no `layouts/window_pages.json`: the keys would do nothing). Of
    [windows](rooms.md#windows): a `glass` that is no picture of the pack's, no grey picture, or not the size of the box
    about the corners; a `system` the pack has not, or a body it has not there; and a set file of format 4 in a pack
    that does not say `format = 7`. Of [where a new game starts](packs.md#where-a-new-game-starts-rulesnew_gamejson): a
    place of `rules/new_game.json` the game does not have (a room, an entry, a 3D scene, a sequence, a screen, a page of
    the menus), a `system` that is not in the cluster, and the file, or `room` as a checkpoint, in a pack that does not
    say `format = 11`.
    *Warnings*: a game that draws the save and load dialog and gives it no words, or fewer than its eleven
    (`file_dialog` of `content/screen_words.json`; the program's own stand in for the rest), an object wholly off the room's space, a backdrop not of the size of the
    room's space, a set file no room is entered with, a room's talk said by an object its set file has not (its script
    may make it first), an actor outside every walkable area, a player's actor with no walkable area, a `walk_to` off
    the walkable areas or out of the player's actor's reach, a `walk_to` with no player's actor, a room whose 3D models
    walk [on the floor as its camera sees it](rooms.md#walking-on-the-floor-as-it-is-seen) where that camera sees none, walk-behinds with
    no backdrop, a walk-behind whose shape reaches past the backdrop's edges, and, of a map of the Tiled editor beside a set file (`rooms/<name>.tmj`, see [`room
    import`](#room-import)): a set file that is not what the map imports to (`is not what rooms/store_room.tmj imports
    to (they differ at /walk_behinds/0/baseline)`), a map that cannot be imported, a map with no set file beside it, and a backdrop that is
    not what the map's tiles are drawn as.
  - **A terrain scene** (`kind: terrain`). *Warning*: a picture that is not the size of the scene's `size` note, or that
    is larger than the talk page's space from the layout's `scene` corner. The game does not refuse such a picture: it
    draws a terrain whole at its own size and what lies past the space is cut off (only the top left shows), and a
    smaller one leaves the rest of the scene clear. So it is a warning; the fix is a picture of the size drawn.
- **Which chart draws**: where `layouts/chart.json` gives a `mode` (`plain`, `map` or `cockpit`) that can never draw (a
  `map` mode whose picture is not there, a `cockpit` mode in a game with no cockpit or with fewer than four
  `chart.labels`), or a `plain` mode that gives no `plain` in a space other than 320 by 200; and, with no `mode`,
  where the layout's keys suggest a chart other than the one that draws (a `plain` the cockpit's chart makes useless, a
  `map` whose picture is missing, a `cockpit` place for a chart that is a list). See
  [the chart's layout](layouts-chart.md).
- **Names that lead nowhere**: a picture a menu page, a sequence or a layout names must be in `pictures/`; a font a
  layout names must be in `fonts/`; a line that starts a game in a cluster must name a cluster the pack has; a sound a
  sequence plays must be a cue of `cues.json`; a recording, MIDI file or SoundFont a cue names must be a file of the
  pack, and a MIDI file a cue plays on the MT-32 (`mt32`) is read as the game reads it (it must be a MIDI file of format
  0 or 1 within the limits of events, length and system-exclusive size; a file that loops must play for at least
  250 ms) and is warned of if it strikes notes on more than eight melodic channels, or on channel 1 and on no other
  melodic channel (with no system message to assign the parts), has a system-exclusive message longer than a real
  MT-32 takes (1000 bytes) or one that is not for an MT-32, asks for more short messages a second than a real
  MT-32's input takes (about 1300, counted over any quarter of a second), or has no length; where `content/world_names.json` lists the species' `symbols` (one entry for each species, from 0), a species a
  cluster's system names needs an entry there, and the problem tells how many entries it needs and how many there are
  (leave `symbols` out and no species is checked); a sequence a line plays and a page a line opens must exist.
- **Pictures and fonts that decode**: every `pictures/*.png` is decoded and every `fonts/*.json` is read with its
  picture. The `body` font is needed, and lists two fonts (the first for messages, the second for the game's words),
  as the game requires.
  A glyph with ink below the font's `height` rows (the tail of a g drawn below them) is a
  problem: the game does not draw it. The message lists the glyphs and their rows and says what
  `height` and `descender` to set ([a font's measures](drawing.md#a-fonts-measures)).
- **Conversations** in `dialog/*.json`, in either form (a graph of `nodes` and a `start`, or a conversation of `states`):
  each file reads, every node or state can be reached from the start, a link to a node that does not exist is
  refused, and in a graph a choice must have a `target` (a node with no choices is how a talk ends). The index a
  game's `[program] conversations` names (`dialog/<name>.json`) must exist, be JSON and be a list of conversations;
  each is told under that file, with what to do.
- **Strings that fit**: the text of a menu line must be no wider than the page's `lines.width` in the `body` font,
  and any words put on a menu page or in a sequence must lie inside the page's space, by the place they are put
  against (left, centre or right).
- **Talk that fits its window** (warnings): the `words/*.json` of the game's conversations are measured against
  `layouts/talk.json`, in the species' font of `fonts/talk.json` (the conversation index's `font`, else the species' number
  less 2, as the game takes it; a words file the index does not name is measured in the first). The translator draws
  each line of a node's `prose` as it is given, from `text_x` to the window's right edge, and does not wrap it, so:
  a line that ends past the window's right edge is told with its node, the line, its width and by how much it is too
  wide (`words/kethri.json: nodes[1] ('hub') prose line 2: '...' is 482 units wide in the 'talk' font: it starts at x
  338 and ends at 820, past the window's right edge, 632, by 188 units, and the end of the line is cut off`; a `prose`
  that is one text is one line unless it has `\r` in it, as the game takes it); a node with more lines than the window
  shows (`text_depth` over the font's line height, plus one) is told that the rest is reached only by scrolling (not for a
  layout with `captions`, which turns through all the words); and a
  choice's label that ends past the right edge of its button (from where `left_label` or the right-hand label's place
  starts it, in the layout's `label_font`) is told by the node and the side. A game with no `layouts/talk.json` is not
  measured. Words the game puts into a line when it is shown are measured as written. At most twelve places of a
  file are told, then how many more there are.
- **The system page's deposits** (warnings): each kind of deposit that `rules/systems.json` names and
  `system_page.deposit_kinds` of `content/screen_words.json` gives no name for is told (the page shows `TYPE n`), and
  where the pack lays the system page out itself (`layouts/system_view.json`), the status line is told if its words
  overlap a place of the deposit list: the rectangles are given as `[x, y, width, height]` in the page's units (the
  status line is as wide as its lead and the longest word for a kind of place, a place of the list as wide as the longest
  deposit word and `(MINED)`, and the list has the `places` of `rules/systems.json`, 11 without them).
- **The game starts**: when nothing above is wrong, the pack is loaded as the launcher loads it (its saved games go to
  a folder made for the purpose and removed), which finds what no check looks for.
- **Files that are not JSON**: a file the game reads as JSON and cannot is told with where it goes wrong: `is not JSON
  (line 3, column 14, <what the parser says>, near `<the words there>`)`, the line and column counted from 1 and the
  words cut short round the place with `...` (a `]` where a `}` belongs, a comma too many, a text cut off). The game
  tells it the same way when it starts with `--data` (the three words `is not JSON` start the message, as they did).
- **Git LFS pointers**: a file whose first line is `version https://git-lfs.github.com/spec/v1` is a pointer left where
  the large file should be, and is told as `LFS pointer, not the file` (and nothing else is said of that file).

### `--unused`

    starspeed-pack check <dir> --unused <trace>...

Also says which files of the pack no run reads, as warnings (`warning: scenes/2d/old.png: (file): no run read this file`),
from the traces of runs: files that `starspeed --trace-files <file>` writes, one request to a line (where the file was
found, a tab and its path in lower case), for a run of the walk and for each recording the pack's tests play:

    starspeed --data <dir> --walk --trace-files walk.txt
    starspeed --data <dir> --replay recordings/trade.input --no-sound --trace-files trade.txt
    starspeed-pack check <dir> --unused walk.txt trade.txt

A file that is not in any of the traces is listed, so the list is as long as what the runs did not reach: it is a
list to look through, not a list of files to delete (a picture of a screen no recording opens is on it). The author's
own files are left out: the README, the licences (a file named `LICENSE...` or `LICENCE...` in any folder), the ledger
(`ASSETS.toml`), the schemas in `data/`, and everything in `tests/`, `tools/`,
`recordings/` and `docs/`. Without the option nothing of this is said.

### `--provenance`

Also checks the pack's files against a ledger: a TOML file that lists **every file the pack ships** (every file under
the directory, the ledger itself excepted) with its hash, its licence and what made it. A problem is printed for:

- a file of the pack that is not listed;
- a listed file that is not there;
- a hash that is not the file's SHA-256 (the line shows both);
- a licence that is not in the ledger's own `allowed` list;
- a `generator` that is empty.

The ledger's form ([schema](../schemas/provenance_ledger.schema.json)):

    [ledger]
    version = 1                     # must be 1
    allowed = ["CC0-1.0", "OFL-1.1"]   # the licences (SPDX names) the pack may ship; a file under another one is refused

    [[file]]
    path = "music/ebb.sf2"          # inside the pack, written with '/'
    sha256 = "bd3420633dbeb1c11a7a866960af5dbd90df62fa45d93d4253056887d0903c2c"   # 64 lower-case hex digits
    licence = "CC0-1.0"
    generator = "tools/bank.py"     # what made the file: a script, a program, or "by hand"
    command = "python3 tools/bank.py"   # optional: how to make it again
    inputs = []                     # optional: the files the generator reads
    seed = 11                       # optional

Any other key (a comment is no key: a credit can be written as one), a `version` that is not 1, a path that leaves the pack or is listed twice, and a ledger larger than 8 MiB
or with more than 200000 files are refused, each naming the ledger and the place in it.

## `picture`

`starspeed-pack picture <in.png> <out.png> [--size WxH]` brings any PNG (full colour or with alpha, as an image generator
gives them, a palette picture or grey) to the size a screen wants, and writes it in **full colour**, with its alpha. It

- scales the picture by **averaging** the pixels each new pixel covers, to `--size WxH` (default: its own size). It
  never crops. `--fit contain` (the default) keeps the proportions, centres the picture and pads the rest, clear or with
  `--pad black` in black; `--fit stretch` makes the picture exactly the size, whatever its proportions. A picture made
  larger is averaged in the same way: by a whole number of times it repeats its pixels, and by any other ratio a new
  pixel where two old ones meet is the average of both. The size is at most 16384 by 16384 and at most 67108864 pixels in
  all (8192 by 8192), the most the game reads of a picture. Entry 0 of a palette picture is clear.

With `--palette <picture.png | palette.json | colours.json>` it writes an 8-bit palette PNG instead, for a pack that
keeps its art on one palette. It then

- maps each pixel to the **nearest** colour (red, green and blue weighted 2, 3 and 1) among the entries `--entries` allows
  (runs of 1 to 255, as `1-239` (the default) or `1-63,96-215`). An opaque pixel never takes entry 0, which is clear; a
  pixel that is less than half opaque (after scaling) is clear. `--pad black` pads with the allowed entry nearest to
  black. Name only the scenic entries (the example's `tools/palette.py` lists them), so that scenery does not take the
  colours of the drawn parts or the ending's ramp;
- writes the **whole 256-entry palette** of `--palette`, unchanged, so that all of a pack's pictures stay on the same
  palette. `--palette` is a picture of the pack (a palette picture; its palette is the one used) or a `.json` list of 1 to
  256 `[red, green, blue]`, entry 0 first, the entries it does not give black, or a pack's `colours.json`, for [the palette](packs.md#the-colours-file-coloursjson)
  of the pack it is in. No colours are made up and no median cut is
  done: a picture of colours the palette lacks is drawn in the palette's nearest ones;
- does not dither unless `--dither` is given (an ordered 4 by 4 dither, which hides the steps between entries in
  gradients and adds a texture to flat paint).

It prints what it wrote, for example `wrote pictures/title.png: 1280 by 720, a full-colour picture`, or on a palette
`wrote pictures/title.png: 640 by 360, palette picture on pictures/chart_table.png,
60 of 239 entries used, mean error 36.8` (the mean distance of a pixel's colour from the entry it took, in red, green and blue steps; at most
about 442). The input and output may be the same file: the picture is written beside it and moved over it, so that a
failure leaves the old one. The command's exit status is 0 when it wrote the picture, 1 when it could not
(the picture or the palette cannot be read, nothing is written), and 2 for a command line it does not understand.

For the example `small-trade`, whose entries 216 to 255 are its drawn parts and 64 to 95 the ending's ramp, bring a
painted scene on with `--entries 1-63,96-215`. `packs/examples/small-trade/tools/pictures.py` makes its own palette from
eight originals instead (it is the way to make a palette; this command is the way to use one).

## `palette`

`starspeed-pack palette <dir> [--reference <picture.png>]` tells which pictures of the pack in `dir` (the `.png` files
of `pictures/` and `scenes/`, folders below them included) are not on the pack's palette. The pack's palette is that of
`--reference` (a path in the pack, or any path) or, without it, the one its `colours.json` states or, with no such file, that of the picture behind the menus (the `background` of
the page `menus.json` starts at, or else of the first page that has one), or, with no menus background, of the first
palette picture. For each picture that is not a palette picture it says so (`a full-colour picture`, `a full-colour
picture with alpha` for an RGBA one that is not wholly opaque, `a grey picture without a palette`), and for each palette
picture on another palette it names the entries in which they differ (`in entries 216-239`). Pictures on the palette
are not listed; the last line counts all. Exit status 0 whenever it can tell (a picture that is full colour is not an
error here: every screen takes one), 1 if the pack or the reference cannot be
read.

## `cuts`

`starspeed-pack cuts <dir> <out dir>` writes, as PNG files in `<out dir>`, every picture cut the pack's layouts and
scenes use, so that a person or a model can look at what the game really draws from them: the trading page's pieces and
item pictures (`trade_pieces_button.png`, `trade_items_cuts_3.png`, named by their key), the talk page's button sprites
(`talk_button.png`), each frame of each speaker scene (`speaker_<scene>_<n>.png`) and each terrain's picture
(`terrain_<scene>.png`). Each is scaled up 2 times by nearest neighbour (a terrain is scaled to be 640 wide), a clear
pixel (entry 0) is transparent, and `contact.png` tiles them all on a mid-grey ground with a gap of one unit (2 pixels)
between them. It prints a line for each file: the cut's rectangle, the picture it is cut from, the place it is drawn
into and whether the two sizes agree (within 2 units, as `check` takes them):

    trade_pieces_button.png: pieces.button [0, 40, 28, 28] of pictures/trade_sheet.png, is 28 by 28, drawn into the page's buttons (page.buttons, extra_buttons) (63 by 24, 64 by 24): sizes differ

A cut that lies outside its picture is told as `not drawn` and no file is written for it (the game draws what lies
outside a picture as clear), and one that only reaches past it is written with the part outside clear and told so. A
layout that cannot be read is told in its reader's words. Two keys that make one file name get a number after the
second (`terrain_a_b.png`, `terrain_a_b_2.png`), and files already in `<out dir>` are left alone.

The tool keeps its memory bounded: a source picture of more than 16 million pixels is refused (before anything is
written), each picture is read once and let go, a terrain is scaled to fit 640 by 640 and a cut to no more than 1280 by
1280, `contact.png` is tiled from thumbnails of at most 640 by 640 and is no higher than 16384 (a line says how many
cuts it tiles), and a scene whose `picture` is not a plain file name is skipped. The exit status is 0 when the files
could be written, 1 when the pack's directory is not one, a file cannot be written or memory runs out, and 2 when the
command line is not understood or the tool refuses (an oversize picture, an `<out dir>` that is the pack or its
`pictures`, `scenes` or `layouts` folder).

## `folders`

`starspeed-pack folders <dir>` finds the JSON files of a pack that lie in the wrong folder, by what they hold, and says
where each belongs. It changes nothing unless asked (`--fix`). It prints one line for each file it has something to say
of, then a count:

    error: scenes/orrow.json looks like a 2D scene (flip-book): move to scenes/2d/orrow.json (with orrow.png)
    error: sequences/arrival.json looks like a 3D scene: move to scenes/3d/arrival.json
    error: rules/prices.json looks like the species' prices: move to prices.json
    warning: layouts/extra.json fits the chart's layout, a cockpit's layout, ... and the ship viewer's list: not moved; rename it by hand
    warning: content/stations.json: no run reads it, and it looks like no file the program knows
    warning: layouts/talk.json does not look like the talk page's layout; its reader will say why
    note: also mentions scenes/orrow.json: tools/pictures.py:120
    folders: 3 to move, 1 unclear, 1 unknown, 1 unlike their place

*The 2D scenes' folder.* The game reads its 2D scenes (the speakers' and the terrains' flip-books, the ending's, the
bay's and the title's) and the pictures they name from `scenes/2d/` (pack format 2), and `scenes/3d/` holds the 3D
scenes' set files. A JSON file left directly in `scenes/` is an error here and in `check`, and the launcher refuses the
pack (or a mod over it) that has one, telling each file where it goes:

    scenes/orrow.json: picture scenes are in scenes/2d/ now: move it (and orrow.png) to scenes/2d/orrow.json; 'starspeed-pack folders --fix <pack>' does it

`starspeed-pack folders --fix <pack>` moves them, with their pictures and the ledgers' paths.

### How a file is judged

Two things are known of each kind of pack JSON file (the table is `games/wide/pack/json_kinds.cpp`; for a kind with a
[schema](../schemas/) its keys are the schema's, and a test holds them to it):

- **where the program reads it**: a path (`menus.json`, `rules/saving.json`, `layouts/cockpit.json`), or a folder by
  name (`sequences/<name>.json`, `scenes/2d/<name>.json`, `scenes/3d/<name>.json`, `layouts/cockpits/<name>.json`,
  `words/<name>.json`, `dialog/<name>.json`, `fonts/<name>.json`, `models/<name>.json`), by number
  (`clusters/<n>.json`) or by an ending (`pictures/**/<name>.cuts.json`);
- **what its reader takes**: the keys that must be there, every key it reads (a file with any other key does not fit,
  as the readers refuse keys they do not know), and for a key two kinds share, what it holds (a sequence's `steps` is a
  list, the chart's an object; `species.json`'s `species` is a list of entries, `prices.json`'s a table by name).

A file **fits** a kind when it has the shape, the keys that must be there and no other keys. It fits **strongly** when
it also has a key no other kind takes with such a value, or a value only that kind gives a key (`"kind": "terrain"`),
or when it has every key the kind must have and fits no other kind; otherwise **weakly** (it has only keys others share,
as `space`, `shape` or `picture`). A file is then:

| Verdict | When | Told as |
|---|---|---|
| right | it fits the kind read where it lies | nothing |
| to move | it does not, and exactly one kind fits it strongly | `error:`, with where it goes |
| unclear | two or more kinds fit it strongly, or none strongly and some weakly | `warning:`, never moved |
| unlike its place | something reads it where it lies, but nothing fits it | `warning:` (the reader, as `check` runs it, says why) |
| unknown | nothing reads it where it lies, and nothing fits it | `warning:` |

Every JSON file directly in `scenes/` is an error, whatever it is. A kind whose reader takes keys of its own choosing
(`content/starting_goods.json` by item, `content/ship_stats.json` by species, a picture's `.cuts.json`) is judged only
where it lies, and no file is moved to it. `sound.json` and `mt32.json` hold the same keys: each is right where it is,
and either one elsewhere is unclear.

**The 3D scenes' set files.** A file in `scenes/3d/<name>.json` holds a 3D scene's set: `format`, at least one of
`bodies`, `cameras` and `cockpits`, and of the other keys only `seed`, `system`, `sky`, `space`, `shape`,
`palette_species`, `boxes` and `paths`. What happens in the scene, and when it is played, is the pack's script's: a file
with `timeline` or `steps` is not a set file.

### What it looks at

The pack's top-level `*.json` files, and every `*.json` file below `clusters/`, `content/`, `dialog/`, `fonts/`,
`layouts/`, `models/`, `pictures/`, `rules/`, `scenes/` and `sequences/` and `words/`. Every other folder of the pack is
its own (`tools/`, `lua/`, `scripts/`, `ledger/`, `tests/`, `audio/`, `music/`...) and is left alone, as are hidden
files and folders. With `--all` the tool also looks in the pack's own folders, and tells there (as `note:` lines,
never errors, never moved) only of files that look like a file of the program. Each mod that `game.toml`'s `mods`
bundles is judged as a pack of its own (its lines name it as `<mod>/...`), and a mod's folder may be given as `<dir>`.

### `--fix`

With `--fix` each file to move goes to its one place, the folders made as needed:

- Inside a Git work tree (asked of `git rev-parse --is-inside-work-tree`, run with no shell) a file is moved with `git
  mv`, so that the history shows a rename and a picture kept in Git LFS stays a pointer; a file Git does not hold, and
  any file outside Git, is renamed.
- A 2D scene takes along the picture its `picture` names from its own folder. A picture also named by a file of that
  folder that stays, or that goes elsewhere, is not moved, and neither is the scene (`not moved: its picture anvil.png
  is also named by layouts/talk.json, which stays`).
- Nothing is overwritten or deleted: a file whose new place (or whose picture's) is taken is not moved (`not moved:
  scenes/2d/orrow.json exists`), and the others go on. Two files that would go to the same place (two
  `arrival.json` from two folders, two pictures of one name) do not both go: the first takes the place and the other
  is not moved (`not moved: scenes/3d/arrival.json is where layouts/arrival.json goes`). A file Git does not hold is
  moved by a rename that never replaces a file.
- The ledgers follow: each line `path = "<old path>"` of the pack's `ASSETS.toml` and `ledger/*.toml` (and of each
  `--ledger <file>`, its paths read from the pack's folder) becomes the new path; nothing else in them changes, and the
  files' bytes (so their hashes) are the same. A mod's ledgers follow its own paths.
- Any other text file of the pack that names an old path is told of, not changed: `note: also mentions
  scenes/orrow.json: tools/pictures.py:120`. Generators and notes are the author's to change. Names the game looks a
  file up by (a scene's name in `dialog/conversations.json`, a sequence's in `menus.json`) do not change with a folder.

It prints `moved <old> to <new>` or `not moved: <why>` under each file, a line for each ledger changed, and a count of
what was moved.

| Exit status | Meaning |
|---|---|
| 0 | nothing is to move and nothing is unclear (with `--fix`: after the moves); warnings may have been printed |
| 1 | a file is to move (or was not moved), a file is unclear, or a file lies in `scenes/` itself |
| 2 | the command line is not understood, `<dir>` is not a folder, or a `--ledger` file is not there |

## `sprite import`

`starspeed-pack sprite import <file.ase> [--out <dir>] [--palette <picture.png>] [--ledger --licence <id>]` reads an
Aseprite file as the game reads `sprites/<name>.ase` ([sprites](sprites.md#a-sprite-drawn-in-aseprite-spritesnamease))
and writes the same sprite as `<name>.json` and its sheet `<name>.png` (a palette picture, or one in full colour where the file is, the frames in rows), in the
file's own folder or in `--out`. The `events`, `layers`, `dye_mask` and `hit` of a `<name>.json` there before, and the `next` and
`mirror_as` of each of its tags the file has too, are kept: what an Aseprite file cannot hold is written once, by hand,
and the file can be drawn again and imported again. A `<name>.json` there before that cannot be read (not JSON, not an
object, past 16 MiB) refuses the import, naming it, and nothing is written: mend it, or take it away. The game reads the
JSON where both are there, and `check` warns when
the JSON is no longer what the file imports to.

The file must be named `.ase` (the game reads `sprites/<name>.ase`; rename a `.aseprite` file). The palette a file of indexed colour is held
to is `--palette` (a palette picture, or a `.json` list of colours), else, for a file in a pack's `sprites/` folder,
the pack's as the game finds it in the pack's files (that of its `colours.json` and of the picture behind its menus), else none (the file's own),
as also where that picture is full colour or grey. The import does not mount the pack's bundled mods, as the game and
`check` do: where a bundled mod puts another picture behind the menus, name it with `--palette`. What is
written is first read as the game reads it, its layers' sprites with it: a layer or an event kept from the JSON that
the new frames and tags do not allow is told, and nothing is written. A file the game would refuse is refused with the
same words.

With `--ledger`, it also prints the entries of the two files for the pack's provenance ledger (see `--provenance`
above), naming the import as what made them and the Aseprite file as their input; `--licence` gives the licence they
name:

    [[file]]
    path = "sprites/warden.json"
    generator = "starspeed-pack sprite import"
    command = "starspeed-pack sprite import sprites/warden.ase"
    inputs = ["sprites/warden.ase"]
    sha256 = "..."
    licence = "CC0-1.0"

`packs/examples/small-flight` brings its warden in this way (`tools/sprites.py` draws `sprites/warden.ase`; its ledger
lists the two files the import writes).

## `sprite render`

`starspeed-pack sprite render <model.glb>` draws the clips of a 3D model into a sprite
([sprites from 3D models](sprites.md#sprites-from-3d-models)). At least one of `--clip`, `--once` and `--still` is
needed; each may be given several times.

| Option | Meaning | Default |
|---|---|---|
| `--clip <clip>[=<tag>]` | a clip that goes round for ever, and the tag it becomes | the clip's own name |
| `--once <clip>[=<tag>]` | a clip played once, which stays at its end | the clip's own name |
| `--still <tag>` | one frame of the model as its file leaves it | |
| `--ways s,e,...` | the ways it faces: `s` is to the viewer, `e` to the right. Each clip is drawn for each, as the tag `<tag>_<way>` | one way, with no name |
| `--turn DEGREES` | in place of `--ways`: how far the model is turned, 90 being to the right | 0 |
| `--down DEGREES` | how far the viewer looks down on it | 0 |
| `--height PIXELS` | how high the model is, standing as its file leaves it | 96 |
| `--scale PIXELS` | in place of `--height`: the pixels to a unit of the model. Give several models the same to keep their sizes beside each other | |
| `--fps N` | frames a second, 0.1 to 70 | 12 |
| `--feet` | the sprite's origin is under the middle of the model | the model's own origin |
| `--light ROUND,UP` | where the light comes from, in degrees round the model (0: the viewer's side, 90: the right) and up | -45,35 |
| `--light-strength`, `--ambient` | the light from there, and the light on every face, in per cent | 65, 35 |
| `--mesh <set>:<mesh>` | the model of a list (`models/<set>.json`) whose shared clips and marks are used, where several name the file | the first that names the file, by the lists' names |
| `--no-marks` | the marks of the clips do not become events of the sprite | they do |
| `--name <sprite>` | the sprite's name | the model file's |
| `--out <dir>` | the folder written into | `sprites/` of the model's pack |
| `--licence <id>`, `--source <text>` | the licence, and who made the model and where it is from | what the ledger has for the model |
| `--replace` | write over a sprite that this command did not make | refused |

If the pack has a ledger (`ASSETS.toml`, or files in `ledger/`), the command writes the entries of the two files there,
in the place of those they had. It takes the licence from the model's own entry. For a model that the ledger does not
list, give `--licence` and `--source`. For one drawn with a shared clip of another licence, give `--licence`. A pack
with no ledger gets none: with `--licence`, the entries are printed.

The two files and the ledger are written together, or none of them. The command in the entry draws the sprite again from
the pack's folder.

## `room import`

`starspeed-pack room import <file.tmj> [--out <dir>] [--palette <picture.png>] [--paletted] [--ledger --licence <id>]` reads a map
drawn in the Tiled editor and exported as JSON, and writes the room's set file `<name>.json` it makes, beside the map or
in `--out` ([rooms drawn in Tiled](tiled-rooms.md) tells what each layer, shape and property becomes). What is written
is first read by the game's reader of set files, and nothing is written where the game would refuse it: the reader's
words are told with where in the map the part came from. The backdrop (the map's image layer) must be a
picture of the pack's `pictures/`: in [full colour](tiled-rooms.md#full-colour), or a palette picture on `--palette`, else
on the pack's palette (for a map in a pack's `rooms/`); with `--paletted` only a palette picture will do. An
object's `states`, which a map cannot hold, are kept from the set file there before; one there that cannot be read
refuses the import, and the set file is written whole (into a file beside it, then put in its place) or not at all. With `--ledger`, it also prints
the set file's entry for the provenance ledger, naming the import as what made it and the map as its input, as `sprite
import` does. `check` warns where a `rooms/<name>.tmj` beside a set file no longer imports to it.

A map with tile layers has its backdrop drawn from them, from tilesets in the map or in `.tsj` and `.tsx` files, and
written as `pictures/<name>.png` with an entry of its own for the ledger ([tiles](tiled-rooms.md#tiles)): in full
colour, or with `--paletted` (or the map's property `paletted`) [on the palette](tiled-rooms.md#on-the-palette). A picture there
that the import did not draw is never written over.

## `room preview`

`starspeed-pack room preview <rooms/name.json | file.tmj> [--out <file.png>] [--scale 1-4] [--paletted]` draws a room's backdrop with
its sprites as the room is entered and, over them, its walkable areas and holes, objects' areas, hotspots, exits,
entries, windows, walk-behinds, baselines and scale line, each in a colour of its own with a small label, and writes it as a
full-colour PNG (by default `<name>_preview.png` here; 2 pixels to a unit unless `--scale` says otherwise). It is a
picture for the room's author, with colours outside the pack's palette and a tiny font of its own, the same bytes
every time: see [the preview](tiled-rooms.md#the-preview). A picture of more than 16777216 pixels is refused (a
technical ceiling: give a lower `--scale`).

## `new`

`starspeed-pack new <dir>` writes the smallest game that starts into an empty (or not yet made) directory, and refuses
a directory that has anything in it. It writes a `game.toml` (its `id` made from the directory's name, and `format`, the pack format the program
writes packs for), the first
cluster, a `body` font whose letters are placeholder boxes (`fonts/body.json` and `fonts/body.png`), the empty folders
of the pack's scenes (`scenes/2d/` and `scenes/3d/`) and a `README.md` that says what to fill in. The new pack passes `starspeed-pack check`, and `starspeed --data <dir>` shows its chart.
