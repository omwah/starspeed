# The ending's layout

*Experimental.* The ending shows a scene over drifting stars, a page that tells how the expedition went, then the new
colony's planet rising while its colours change to those of the outcome, and, in a game that has them, closing words
and a last scene. Where all of that goes, and in which colours, is the ending's **layout record**. Lightspeed and
Hyperspeed have their own, built in; a [pack](packs.md) gives one in `layouts/ending.json`
([schema](../schemas/ending_layout.schema.json)).

Places are in the units of the record's `space` (with `shape`, as a [menu page](packs.md#the-front-end-a-title-menus-and-sequences)
has them), so a record for 1280 by 720 lays the ending out for that size; how many pixels a unit is drawn with is not
the record's business. Colours are palette entries; shades are the red, green and blue of an entry, each from 0 to 63.

This is the record of the original games, as a pack would write it, but for its fades: the originals' 13 come from
their program, and one made-up fade, run by every outcome, stands for them here:

    {"space": [320, 200], "shape": "tall",
     "text_colour": 10, "text_shade": [0, 63, 0],
     "fonts": "talk", "text_font": 8, "title_font": 3,
     "stars": {"centre": [159, 99], "field": [320, 200], "spread": 1},
     "scene": [0, 0],
     "page": {"at": [0, 0], "width": 320},
     "narration": {"at": [0, 20], "width": 320},
     "closing_title": [95, 1], "closing_line": [0, 190],
     "planet": {"cut": [40, 0, 238, 198], "x": 40, "start": 125, "stop": 1, "gone": -200},
     "glow": [64, 95],
     "fades": [{"from": [0, 0, 0], "to": [63, 40, 0], "colours": [64, 79]}],
     "outcomes": [{"name": "foothold", "passes": [[0], [0]]}, {"name": "safe_haven", "passes": [[0], [0]]},
                  {"name": "supremacy", "passes": [[0], [0]]}]}

| Key | What it says |
|---|---|
| `space`, `shape` | the units across and down (16 to 4096 each), and the shape of a unit (`tall`, the default, or `square`) |
| `text_colour` | the colour of the words ([how a colour is given](packs.md#how-a-colour-is-given)). A palette entry fades from black to `text_shade` (three numbers, 0 to 63 each) and back, whatever colour the palette has there; `[red, green, blue]` or a name of `colours.json` is itself the colour the words fade to, and `text_shade` may then be left out. In 256 colours, where the pictures of the ending leave it no entry of its own the words are in the nearest colour there is, and come and go without fading |
| `fonts`, `text_font`, `title_font` | the fonts the words are in (`fonts/<fonts>.json`), and which of them, from 0, the words and the closing title take |
| `stars` | `centre`, where the middle of the stars is drawn; `field`, the size they wrap in (16 to 512 each way: they are kept in 64ths of a unit in 16 bits); `spread` (1 to 8, default 1), how many times as far from the middle each is drawn, for a space larger than the field |
| `scene` | where the corner of the scenes' pictures goes (`scenes/2d/ending.json`'s `picture` may be a palette picture or [in full colour](#an-ending-in-full-colour)) |
| `page` | the page of the outcome: the top left of its first line (`at`), and the `width` its lines are broken to fit |
| `narration` | the same for the words set over the scene (a game whose page has none ignores it) |
| `closing_title`, `closing_line` | the top left of the closing words, where a game has them |
| `page_heading` | optional: the top left of the page's heading, which is the outcome's closing title in the title's font; without it, or for a page with no title, there is no heading |
| `page_panel` | optional: a ground under the page for its words to be read on. `rect` (x, y, width, height) is filled with `colour` ([how a colour is given](packs.md#how-a-colour-is-given)), and a frame `edge` units wide (0 to 16, default 0: none) is drawn inside it in the words' colour, so it fades in and out with them. With `foot` (0 to 4096) it ends that many units under the page's last line, where that is above the bottom of `rect`, so a short page has a short ground. It is there only while the page is |
| `planet` | the planet's part of the ending's picture (`cut`: x, y, width, height; it must lie in the picture, which is `pictures/ending.png`: a palette picture on [the game's palette](packs.md#the-games-palette), or one [in full colour](#an-ending-in-full-colour)), its `x`, and its top as it comes in (`start`), where it stops (`stop`, above `start`) and where it is gone (`gone`, above `stop`) |
| `glow` | the first and last palette entries that start black as the planet comes in, for its glow to grow from (a planet in full colour has [a glow of its own](#an-ending-in-full-colour)) |
| `fades` | the colour fades (1 to 64): while one runs, the last entry of its `colours` goes from `from` to `to` in 64 steps, and the entries between its first and last are a gradient |
| `outcomes` | the outcomes the game can end in, 1 to 16 (see below); each runs the fades of its first pass together, then its second, by their place in `fades` (at most 16 a pass) |

### An ending in full colour

The pictures of the ending may be RGB or RGBA PNGs: the planet's (`pictures/ending.png`) and those of the scenes it
plays (the `picture` of `scenes/2d/ending.json` and of each scene an outcome names). Each may be of either kind, whatever
the others are. What is clear in one is what its alpha says, and what is partly clear lets the stars through. Nothing
is added to the record, whose colour numbers are still entries of a palette (a `text_colour` or a `page_panel` may be given another way, [how a colour is given](packs.md#how-a-colour-is-given)): that of `pictures/ending.png` where it is
a palette picture, else [the game's palette](packs.md#the-games-palette), which the pack's
[`colours.json`](packs.md#the-colours-file-coloursjson) can give.

- **The planet's glow.** A planet in full colour has no colour numbers for `glow` and `fades` to change. Its lights are
  a picture of their own, `pictures/ending_glow.png`: an RGB or RGBA PNG as large as `pictures/ending.png`, clear but for
  what changes. The `cut` of the planet, or of the outcome, is taken from the same place of both. The planet comes in
  without it, and it is laid over the planet more and more for as long as the outcome's fades run, until it is all there.
  A glow with nothing clear turns the planet into another picture altogether. The colours of the fades (`from`, `to`,
  `colours`) are then not used, only how many there are: each fade of a pass makes the pass longer. An outcome whose
  glow is to look different has a `cut` of its own. Without the file the planet stays as it is drawn. The glow may also
  lie over a palette planet, whose colours change under it.
- **The words** fade in and out over what is behind them, and so does the ground of the page (`page_panel`). In an
  ending of palette pictures alone their colour comes from black instead, and the ground is there at once.
- **On a display of 256 colours** each pixel in full colour is shown in the nearest colour of the palette in use, and the
  words fade from black.

Full colour here needs `format = 11`, and is seen as it is unless the game says `truecolour = false` under `[display]` (one with a
[room's backdrop](rooms.md#a-backdrop-in-full-colour) or a [sprite](sprites.md#a-sprite-in-full-colour) in full colour
shows it so without); `check` says what is missing.

### The outcomes

An outcome is two lists of fades (the original games' three are written so), or an object:

    {"name": "stranded", "passes": [[0], [1]],
     "paragraphs": ["The ship is lost.", "You are home, and it is over."], "prompt": "Press a key",
     "scene": "stranded", "cut": [0, 200, 238, 198]}

`passes` is needed. `name` (a plain name, unique) is what a game's rules or a talk ask the outcome by: the rules'
`ending_outcome` carries `name` (an outcome with no name is asked for by its number, `variant`, kept within the list),
and a talk that ends the game says `{"follow_up": "ending", "follow_args": {"outcome": "stranded"}}` to name one. A
name the record does not declare is refused when it is asked for, and the ending is not shown. `paragraphs` (1 to 32,
of at most 1000 bytes) is the page of its words, and `prompt` the line that asks for a key; an outcome without them has
the page the game's rules make for it: in the original games, their sentence plan. A pack has no words for that plan,
so in a pack an outcome with no `paragraphs` has no page unless the rules of a module of the program write one (see
below; a Lua script cannot, as it has no override for the outcome). **An outcome may give only its picture:** with
`scene` or `cut` and no `paragraphs`, the ending shows no words page at all. The scene plays, then the planet (or the
outcome's `cut`) rises and its colours change, as for any outcome; a key leaves it once the colours are held (as
for an outcome with words), and then the game goes back to its title. An outcome with neither `paragraphs` nor
`scene` or `cut` is a problem: `starspeed --walk` and `--ending` say `the outcome 'x' of layouts/ending.json has no
'paragraphs' and no picture`, and what to give. (This holds for a game with no sentence plan of its own, which is a
pack's; the original games and a module that writes its page are not changed.) `scene` is the
animation it plays instead of the ending's own; without it the ending's own plays. `cut` (x, y, width, height) is its own part of the
ending's picture, which rises in the planet's place and along the planet's path; without it the planet's `cut` does. An outcome number past the list is kept within it, so its cut and its fades come
from the same outcome.
It must lie in the picture, or the ending is not offered. The original games declare `foothold`, `safe_haven` and
`supremacy`.

A game with `own_rules` must declare each outcome as an object with a `name`: it may not inherit the original games'
three, which are numbered.

Every key is needed but `shape`, `stars.spread`, `page_heading` and `page_panel`. A key the record does not have, a value of another kind or out
of range, a planet that does not rise, or an outcome that names a fade not in the list stops the launcher, which names
the file and the place in it.

The ending needs no pointer: a key moves it on (from its page on, over a scene that has words under it once they are
set, and over a [flip-book](packs.md) without words, which would never end by itself, at any time). Its times
(how long the scene's steps, the fades and the hold take) are not part of the record.

A pack's catalogue of screens offers the ending only when the pack gives its record (`layouts/ending.json`), its
picture (`pictures/ending.png`, which the planet is cut from, with `pictures/ending_glow.png` if it has one) and its scene (`scenes/2d/ending.json`, a
[flip-book](packs.md), which goes round until a key ends it). The words of the page are the outcomes' `paragraphs`, or what the rules of a module of the
program write, see below.

### A page written by the game's rules

The rules' `ending_outcome` (`hooks/ending_rules.h`) may carry the page itself: `paragraphs` (the page, one entry to a
paragraph), `prompt` (the line that asks for a key), `narration` (the words set over the scene), and `closing_title`
and `closing_line` (set over the planet once the colours have changed, with a key waited for). The outcome's `name` still
chooses the record's outcome, which gives the fades and the scene. A game whose rules write the page may keep the words
in the `ending` list of `content/screen_words.json` ([schema](../schemas/screen_words.schema.json): at most 256 words
of at most 1000 bytes, read by place by the rules), and fill the page from them with the numbers and names the run
has made. An outcome with no `paragraphs` has the page its record declares, or else, in the original games, their
sentence plan. A pack has no words for that plan: its outcome has no ending unless the rules of a module of the
program write its page.
