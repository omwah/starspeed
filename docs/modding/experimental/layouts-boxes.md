# Layouts: the words and choice boxes of 3D scenes and rooms

*Experimental.* A [3D scene](scenes-3d.md) shows words and offers choices in boxes taken from the game's own
pages: the default talk page's words and answer buttons, and a menu page's plain list. A pack lays them out for its
scenes in `layouts/boxes.json` ([schema](../schemas/boxes.schema.json)). The file is read as the pack is loaded, and
a pack whose file is wrong is refused, naming the box and the key. A scene's set file may give boxes of its own, and a
script's call a box's keys, over these ([words and choices](scenes-3d.md#words-and-choices)).

There are three kinds of box:

- **`words`**: the default talk page's words: a panel with a frame, the speaker's name on its first line, the words
  wrapped to the box, and pages of words turned with Left and Right when they do not fit (the page count at the
  bottom right). No speaker's picture.
- **`answers`**: the default talk page's answer buttons: one to a row, the chosen one filled in the highlight
  colour, scroll arrows on one side when there are more answers than rows, the pointer over a button, a click, the
  wheel three answers a notch, and the player's keys for Up, Down and Return.
- **`menu`**: a plain list of lines as a menu page draws them, the chosen line on a bar.

The file is an object of boxes by name. `words`, `answers` and `menu` are the boxes of those kinds that a scene uses
unless it names another; a box of any other name (1 to 24 of `a`-`z`, `0`-`9` and `_`, starting with a letter)
gives its `kind`:

    {"words":   {"x": 40, "y": 520, "w": 560, "h": 150, "panel": 241, "frame": 246, "speaker_colour": 14},
     "answers": {"x": 640, "y": 520, "w": 600, "rows": 4, "button_h": 28, "step": 34, "arrows": "right"},
     "menu":    {"x": 900, "y": 80, "width": 300, "step": 30, "bar_top": -1, "bar_height": 0},
     "corner":  {"kind": "words", "x": 20, "y": 20, "w": 300, "h": 60, "panel": -1, "frame": -1}}

Every key but a named box's `kind` may be left out: what is left out is the box as the game lays it out for the
scene's space, from the default talk page's measures and colours for the game's body font: the words along the bottom
of the picture (as tall as a speaker's name and three lines), the answers (four buttons at most) or a menu's lines
over them, as many as there is room for (the others scroll). A named box starts from that layout of its kind (not from the keys the file gives `words`, `answers` or
`menu`). Places and sizes are in the units of the scene's space;
colours are palette entries (240 to 255 the toolkit's), and -1 where a part may be left undrawn (`panel: -1` puts the
words straight over the picture). Boxes laid over others (as a scene's own will lie over the pack's) lie over them key
by key where the two are of the same name and kind.

## Words

| Key | What it is |
|---|---|
| `x`, `y`, `w`, `h` | the box |
| `font` | a font of the pack by name, `fonts/<font>.json`, the first it lists (default: the game's body font, in a room [as large as on the game's pages](rooms.md#words-and-choices); a font named here is drawn as it is cut); a pack whose box names a font it has not is refused |
| `colour`, `speaker_colour`, `pages_colour` | the words, the speaker's name and the page count |
| `panel`, `frame` | the fill and the frame (-1: none) |
| `align` | `left` (the default), `centre` or `right` |
| `padding` | the room inside the frame (the words start one unit further in) |
| `speaker` | whether the speaker's name is the first line (default true) |

## Answers

| Key | What it is |
|---|---|
| `x`, `y`, `w` | the box's corner and width; the scroll arrows take a square as wide as a button is high on one side, a margin from the buttons |
| `rows` | buttons shown at once (1 or more) |
| `button_h`, `step` | a button's height, and from one button to the next (no less than `button_h`) |
| `arrows` | `left` (the default) or `right` |
| `font` | a font of the pack by name |
| `colour`, `dim`, `highlight`, `highlight_text` | an answer, one that cannot be taken, the chosen button and its words |
| `button`, `frame` | the fill and the frame of a button that is not chosen (-1: none) |
| `padding` | the answer's words start this and two more units in from the button's left |

## Menu

| Key | What it is |
|---|---|
| `x`, `y`, `width`, `step` | the first line's corner, the lines' width and the step from one to the next |
| `bar_top`, `bar_height` | the chosen line's bar, as a menu page's (`bar_height` no more than `step`; 0: `step`) |
| `font` | a font of the pack by name |
| `colour`, `dim`, `highlight`, `highlight_text` | a line, one that cannot be chosen, the bar and the chosen line's words |

The file is refused for a box name that is not a name, a box called `words`, `answers` or `menu` whose `kind` is
another, any other box without a `kind`, a key its kind does not take, and values of the wrong kind or out of range.

## Rooms

A [room](rooms.md#words-and-choices) lays the words its objects say, and a choice's answers, in boxes of this file
too, in the room's space:

- **`speech`** (of the kind `words`): lies over the box a room's words stand in, key by key. The box stands over the
  object that says the words, as wide as they need and at most its `w` (or two fifths of the room), as tall as their
  lines (four at most, more paged); its `x` and `y`, where given, put it there instead, and its `h` makes it that tall.
- **`strip`** (of the kind `answers`): lies over the strip of a choice along the bottom of the room (four rows at the
  most; its `y`, where given, puts it there).

Without them a room's boxes are laid out from the default talk page's measures for the game's body font, in the
toolkit's colours. `starspeed-pack check` reports a `speech` that is not a words box, or a `strip` that is not an
answers box: the game leaves such a box out.

    {"speech": {"kind": "words", "panel": 241, "frame": 246, "w": 240},
     "strip":  {"kind": "answers", "rows": 3, "arrows": "right"}}
