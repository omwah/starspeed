# The system view's layout

*Experimental.* The system view is the page a system opens on when there is no cockpit to show it from: the
system's name, a frame with its owner, status, position and deposits, what mining said, and a menu (talk, trade,
mine, fly, view the ship, leave). A pack lays it out with `layouts/system_view.json`; without that file the page
is laid out as in the original games. The [schema](../schemas/system_view_layout.schema.json) lists every key.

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
| `deposits` | the first deposit at `x`, `y`; then `columns` to a row (1 to 11), `across` units apart, the rows `down` apart | 26, 72, 2, 140, 9 |
| `nothing` | the word for no deposits | 26, 72 |
| `message` | what mining said | 20, 132 |
| `menu` | the first line's words at `x`, `y`; each line `width` across, its bar two units left of the words and one up; the lines `step` apart (0: the font's line height) | 30, 150, 120, 0 |
| `colours` | palette entries for `background`, `text`, `dim`, `highlight` (the name, the message and the menu's bar), `highlight_text` (the chosen line) and `frame`; one left out is the toolkit's own | the toolkit's |

The page has no places for the pointer: its menu is moved through with the keys. Its words are the game's own and
are not part of the layout.
