# Layouts: the words and choice boxes of 3D scenes and rooms

*Experimental.* A [3D scene](scenes-3d.md) shows words and offers choices in boxes taken from the game's own
pages: the default talk page's words and menu of answers, and a menu page's plain list. A pack lays them out for its
scenes in `layouts/boxes.json` ([schema](../schemas/boxes.schema.json)). The file is read as the pack is loaded, and
a pack whose file is wrong is refused, naming the box and the key. A scene's set file may give boxes of its own, and a
script's call a box's keys, over these ([words and choices](scenes-3d.md#words-and-choices)).

There are three kinds of box:

- **`words`**: the default talk page's words: a panel with a frame, the speaker's name on its first line, the words
  wrapped to the box, and pages of words when they do not fit, with the page count at the bottom right and, where
  there is room beside it, a word on how to turn them. Left and Right, Page Up and Page Down and the wheel turn them;
  a click in the box goes to the next, and one on the left half of the count to the one before. No speaker's picture.
- **`answers`**: the default talk page's menu of answers: buttons on a panel, one to a row, the chosen one lit and
  marked with an arrow's head. The menu is as wide as its longest answer (never narrower than ten times the height of
  its letters, never wider than its `w`); an answer longer than that goes on in a second line of a taller button. A
  scroll bar stands on one side when there are more answers than are shown. The pointer over a button, a click, the
  wheel three answers a notch, and the player's keys for Up, Down and Return choose. It is drawn as the game's Settings and
  Pause menus are: in the colours of the pack's [`menu_controls`](layouts-window-pages.md#the-colours-of-the-new-menus),
  or of the scheme `midnight` where it gives none.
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
of the picture (as tall as a speaker's name and three lines), the answers (four buttons at most, their menu no wider
than two thirds of the picture) or a menu's lines (as wide as they need) over them, as many as there is room for (the
others scroll). A named box starts from that layout of its kind (not from the keys the file gives `words`, `answers`
or `menu`). Places and sizes are in the units of the scene's space;
colours are palette entries (240 to 255 the toolkit's), `[red, green, blue]` or names of `colours.json` ([how a colour
is given](packs.md#how-a-colour-is-given)), and -1 where a part may be left undrawn (`panel: -1` puts the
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
| `x`, `y`, `w` | the menu's top left corner, and the widest it grows (the scroll bar included): it is as wide as its answers need. `w` is at least 32 more than four times `padding`. With `x` and no `w` the menu grows no further than the edge |
| `rows` | buttons shown at once (1 or more) |
| `button_h`, `step` | the height of a button of one line, and from one button to the next (no less than `button_h`) |
| `arrows` | the side the scroll bar is on: `left` (the default) or `right` |
| `font` | a font of the pack by name |
| `colour`, `dim`, `highlight`, `highlight_text` | an answer, one that cannot be taken, the chosen button and its words |
| `button`, `frame` | the fill and the frame of a button that is not chosen (-1: none) |
| `panel` | the fill under all the buttons (-1: none) |
| `padding` | the answer's words start twice this in from the button's left (the chosen one's mark is before them) |

A colour left out is the scheme's. The scheme's colours are looked for in the palette of the scene or the room, and one
that would be hard to read there gives way to one that is not. The same holds between a colour the box gives and one it
leaves out: a box that gives only `button` has words that can be read on it, and one that gives only `colour` a button
they can be read on. Two colours the box gives itself are drawn as it says.

## Menu

| Key | What it is |
|---|---|
| `x`, `y`, `width`, `step` | the first line's corner, the lines' width (left out: as wide as they need) and the step from one to the next |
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
- **`strip`** (of the kind `answers`): lies over the menu of a choice at the bottom of the room (four rows and half the
  room's height at the most, and two thirds of its width). It stands in the middle, or at the left or the right where the
  middle would hide the face or the words of who speaks; its `x` and `y`, where given, put it there instead.

Without them a room's boxes are laid out from the default talk page's measures for the game's body font, the words in
the toolkit's colours and the menu in those of the scheme.
`starspeed-pack check` reports a `speech` that is not a words box, or a `strip` that is not an
answers box: the game leaves such a box out.

    {"speech": {"kind": "words", "panel": 241, "frame": 246, "w": 240},
     "strip":  {"kind": "answers", "rows": 3, "arrows": "right"}}
