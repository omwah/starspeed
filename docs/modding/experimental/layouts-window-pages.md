# Layouts: the window pages and the quit question

*Experimental.* The pages the program draws in the cockpit's window are the first menus, the practice menus, Pause,
Settings, the file dialog (save and load), the status page and mods' pages. Where each puts what it shows, and where
the question asked before the game ends puts its frame, is a layout. Lightspeed and Hyperspeed have their own built
in (the originals' places). A [pack](packs.md) gives its own in `layouts/window_pages.json`
([schema](../schemas/window_pages.schema.json)).

Every value the file leaves out keeps the originals' own, which the schema gives as each one's `default`. So a file
can move one thing:

    {"menu": {"first_y": 48}}

or lay the pages out in a space of their own, with no cockpit behind them:

    {"space": [1280, 720], "shape": "square",
     "window": [100, 60, 1000, 560],
     "backdrop": "frame", "clear": 241,
     "menu": {"text_x": 200, "text_w": 880, "title_y": 100, "rule_y": 130, "rule_centre": 640,
              "first_y": 180, "line_step": 40, "lines_a_page": 8, "green": 250, "white": 252},
     "file_dialog": {"list": [40, 100], "column_step": 240, "row_step": 30, "green": 250, "white": 252},
     "quit_prompt": {"margin": 20, "side": 30}}

## The whole of it

| Key | What it is |
|---|---|
| `space`, `shape` | the pages' space, as a menu page's ([packs](packs.md#the-front-end-a-title-menus-and-sequences)): places are in its units, and the pointer is told in them |
| `window` | the view the pages are drawn in: left, top, width and height, inside the space |
| `backdrop` | `"cockpit"` (the default), the name of a picture (`pictures/<name>.png`, drawn at the space's top left corner with its colours), or `""` for nothing |
| `full_colour` | the name of an RGB or RGBA picture drawn over the backdrop as large as the space, in a game drawn in full colour; a palette picture as the backdrop still gives the colours, and with no backdrop this is the backdrop ([the game's palette](packs.md#the-games-palette)) |
| `clear` | the colour behind everything when there is no cockpit |
| `menu` | the menus: the band the lines are centred in (`text_x`, `text_w`; a line of the Settings that is wider than it in the menu's font, as the graphics line with a long card name is, is cut at its end and finished with "..."), the title, the line under it, the first choice and the step to the next, how many choices a page shows, how much higher everything stands with one line more, where the words asking for a key stand, how many letters a line of the Settings holds, and the colours |
| `menu_controls` | the colours, and where the lines stand, of Settings and Pause when they are made of [controls](controls.md) (as they are unless the player's settings say `[menus] new_pages = false`); see [below](#the-colours-of-the-new-menus) |
| `file_dialog` | the dialog: the title, the prompt, the name typed, the list of files (its first place, rows and columns, steps), what went wrong, the longest name, `case_names` and the colours; places are from the window's corner |
| `status_page` | the status page: the planet and its colours, each resource's pile of icons and its words, the lists of species (and the two columns), the time, the cargo, the rating and the rows of the page that congratulates; the planet and the icons are from the window's corner |
| `mod_page` | [mods' pages](README.md#pages): the rows' left, the title and its line, the first row, the grid's cells, the rows shown, the arrow heads and how far beside them a click takes them, and the colours of the words |
| `quit_prompt` | the questions asked before the game ends and before it goes back to the main menu: see [below](#the-question-before-leaving) |

The schema says each key's kind and range. [Colours](packs.md#how-a-colour-is-given) are palette entries,
`[red, green, blue]` or names of `colours.json` (but `planet_colour`, `faint_from` and `shades_from`, which are entries);
in 256 colours the fainter lines and the colours of a mod's words are put in entries the picture leaves free, looked for
downwards from `faint_from` and `shades_from`. A game in true colour draws them as they are.

## The colours of the new menus

Settings and Pause made of controls fill the whole of `window`. They are in the scheme `midnight` unless
`menu_controls` says another: a [ready-made one](controls.md#colour-schemes),

    "menu_controls": {"scheme": "brass"}

or one of the pack's own, `colours`, with all thirteen of `ground`, `panel`, `raised`, `lit`, `edge`, `text`, `dim`,
`quiet`, `heading`, `accent`, `on`, `danger` and `risk`, each `[red, green, blue]` from 0 to 255 or a name of `colours.json`
(the schema says what each is for). In 256 colours they are put in palette entries the backdrop leaves free. As with every scheme, a colour that would be hard
to read on what is behind it gives way to a nearby one that is not. `theme` then changes single colours by name, to an
entry of the backdrop's palette, `[red, green, blue]`, a name of `colours.json`, or to -1 for one that is not drawn: `{"panel": -1, "button_edge": -1}` leaves the
view as it is behind bare words. `toggles` chooses how on and off are drawn: `"check"` (a check box, the default),
`"switch"` or `"pair"` (see [on and off](controls.md#on-and-off)).

The menus of answers in the pack's rooms, its 3D scenes and the default talk page, and the default system and trade
pages, are in the same colours, looked for in the palette those pages are drawn in; they always have their panel, whatever
`theme` says of `panel` and `panel_edge`, since they lie over a picture.

The lines of Settings and Pause stand one unit further apart than the `line_step` of `menu`, and never nearer than 15
units. A page with more lines than there is room for scrolls. They stand from the top of the room under the title;
`"lines": "middle"` puts those of a page that does not fill it in its middle, with the title where it was:

    "menu_controls": {"scheme": "brass", "lines": "middle"}

## The question before leaving

"Quit the game?" and "Return to the main menu?" are asked in a frame over whatever screen is up. With nothing said it is
in the middle of that screen, as large as the words need, in the darkest and the lightest colour there. `quit_prompt`
changes that:

    "quit_prompt": {"window": [140, 300, 920, 260], "side": 40,
                    "fill": [22, 18, 16], "frame": [120, 72, 36], "text": "gold", "text_below": [210, 180, 140]}

| Key | What it is |
|---|---|
| `margin`, `side` | the room above and below the letters, and beside them |
| `window` | the frame itself, `[left, top, width, height]` in the pages' `space`, such as the one Pause is drawn in, with the words in its middle: `margin` is then not used, and words that would come nearer to its sides than `side` go on in the next line. Over a screen laid out in another space, a room say, it takes as large a part of that |
| `line_step` | from one line of the words to the next; left out, as the font's letters need, with some room between |
| `fill`, `frame` | the ground and the line about it, or -1 for one that is not drawn |
| `text`, `text_below` | the question, and the line under it that says what would be lost (left out: the question's colour) |

A colour given as a palette entry is one of the screen the question is over, which may be any: `[red, green, blue]` or a
name of `colours.json` looks the same over all of them. A display of 256 colours shows those in the nearest colour of
that screen.

## Rules

- A layout over the cockpit (`"backdrop": "cockpit"`) has the cockpit's space, 320 by 200.
- A layout with no cockpit draws its pages over its backdrop and `clear` colour, in its own space, with the colours
  of its backdrop picture, and the toolkit's own in 240 to 255.
- A key that is not known, a value of the wrong kind or out of its range, or a window outside the space stops the
  launcher, which names the file and the place in it.

## What a layout gives a pack

A pack has a cockpit only when it gives one (`layouts/cockpit.json`, see [the cockpit's
layout](layouts-cockpit.md)). With a layout of its own that is not over the cockpit, its
menus may have a `settings` line, and its `load_game` line opens the program's file
dialog (laid out by the pack) rather than a list. The program's Pause can be made for it too, though a pack's game is
still played on its chart, which has no way to pause yet. The first menus of the originals, the practice menus, the
ship viewer and the status page still need the cockpit (see
[what a game's content gives the screens](README.md#what-a-games-content-gives-the-screens)).

The file dialog's words are the eleven of `file_dialog` in `content/screen_words.json`. Those a pack leaves out are shown
in the program's own words, and `starspeed-pack check` warns of it:

    "file_dialog": ["Name:", "", "No such game.", "Not while a fleet is near.", "Save game", "", "Load game", "",
                    "That is not a saved game.", "", "The game could not be saved."]

## File names that keep their case

`file_dialog.case_names` (0 or 1, default 0) lets a pack's save dialog keep the case the player types. At 0 the entry takes capitals only and a new save is written in lower case, as the original's. At 1:

- Shift gives capitals; the entry takes letters, digits, `-` and `_` only (Shift with the hyphen, or a space, gives `_`), so no path separator can be typed. `longest_name` still limits the length.
- A new save's file keeps exactly the case typed (`MyGame` is `MyGame.json`), and the list shows the file names as stored.
- Names are matched ignoring case (ASCII), on every file system. Typing `MYGAME` finds and overwrites `MyGame.json`, and the file keeps its stored name; loading `mygame` finds it. The saves folder never gets two files that differ only in case, so nothing differs between case-sensitive and case-insensitive file systems.
- The dialog has no overwrite confirmation; a name that exists is written over, as before.
