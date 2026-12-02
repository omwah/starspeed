# The star chart's layout

*Experimental.* A [pack](packs.md) may lay out the star chart, and its information page (the page on a system's
star and planets), in `layouts/chart.json`. The file says where the chart puts each thing it shows, in which
colours, and by how much its keys and the pointer turn the view. Every key may be left out: it then keeps the value
of Lightspeed and Hyperspeed's own chart, so `{}` is their chart exactly. The schema is
[chart_layout.schema.json](../schemas/chart_layout.schema.json).

Places are whole units of the chart's space, counted from its top left; the space is `"space": [across, down]`
(16 to 4096 each, 320 by 200 unless the file says otherwise) with `"shape": "tall"` or `"square"`. How many pixels
make a unit is the display's business, so a layout for 1280 by 720 is drawn the same at any window size. Colours
are palette entries (0 to 255). The words the chart shows are the game's own; only where they go is the layout's.

    {"space": [1280, 720], "shape": "square",
     "cockpit": {"x": 480, "y": 260},
     "view": {"x": 512, "y": 261, "width": 256, "height": 106},
     "bar": {"x": 554, "y": 369, "width": 174, "colour": 2}}

| Key | What it places |
|---|---|
| `cockpit` | the top left of the cockpit's picture, which the chart is drawn in |
| `view` | the window the cluster turns in (`x`, `y`, `width`, `height`); the information page covers it too |
| `centre` | the middle of the cluster's view, from the view's top left |
| `bar` | the bar the chosen system's name, a refusal or the wait for the data is centred in: its left, top, width and colour |
| `fuel_required`, `fuel_onboard` | the two fuel lines: `x`, `y` and `colour` |
| `clear_colour` | what the screen is cleared to under the cockpit |
| `marks` | the colours of the `course` to the chosen system, the `track` (the way come), the boxes round the `ship`, the `start` of the journey and the `chosen` system, and a box's `box_half` width |
| `below` | the piece the chosen system's star and planets are drawn in (see below) |
| `stars` | the colours a star is shaded with, by its kind: `from` and `to` (three numbers 0 to 255 each), and a `middle` for two runs of 16 shades instead of one of 32 |
| `information` | the information page (see below) |
| `plain` | the chart of a game with no cockpit (see below) |
| `steps` | `key_turn` (65536 to a turn) and `key_zoom`, what a key turns or moves the view by each time round the chart's loop; `pointer_turn`, what the pointer's movement turns it by, in steering units (the pointer's movement scaled to a space 320 units wide, whatever the layout's space); `body_motion`, how far the pointer must move sideways to step to the next body on the information page, in the same steering units |

**The piece below the view.** `x`, `y`, `width` and `height` are given together. Inside it the row of the star and
its planets is centred on `middle`, at `row_y`. A system whose last planet is the n-th (from 0) has a row that spans
`span + n * span_step`; the star is drawn `star_gap` before the row, with `star_radius`, in the 32 shades from
`star_colours` (the star's colours are put there), and planet k at `planet_offset + k * planet_step` into it. Each
planet is drawn by its temperature class from `planets`, a list of `{"colours", "radius", "upper"}`: the first of its
32 shades, its radius, and a second range of 32 it turns to as the light passes the middle (none if left out); a class
past the list is drawn as `other_planet`. `light` is where the light falls from (65536 to a turn).

**The information page** is drawn over the view in `clear_colour`, its words in `colour` over a shadow in
`shadow_colour` lying `shadow` (`x`, `y`, -16 to 16) from them. `picture` is the top left of the star's or planet's
picture. On the star: `star_kind` (a `label` and a `value`, each `x` and `y`) and `base`; on a planet: `planet_kind`,
`temperature`, `atmosphere` and `deposit`.

**The plain chart** (shown when a game has no cockpit picture, as a pack's has none yet) has a `title` and a `help`
line (`x`, `y` and `words`; a refusal takes the help line's place), and the systems listed from `list` (`x`, `y`) down to
above its `bottom`, `step` apart (0: the font's line height), the chosen one after `chosen_mark` and the others after
`other_mark`. It is drawn in the toolkit's colours.

The file is checked as the game starts: a key that is not known, a value of the wrong kind or out of range, or a place
outside the chart's space (an area must lie wholly inside it, and `centre` inside the view) stops the launcher, which
names the file and the place in it. The places a file leaves out keep the original's, which are laid out for a space
320 units wide: a file that makes the space smaller restates those that would lie outside it (the bar's words, the
view, the piece below it...): `{"space": [200, 150]}` alone is refused, naming `fuel_onboard`.

What a layout cannot change: the chart's cockpit picture is the size of the cockpit layout's space (320 by 200 units in the original games; a game that gives `layouts/cockpit.json` with another space has a picture of that size, drawn whole at `cockpit`), the words and their
font are the game's, and the time the chart takes (the wait for the data, the blink of the chosen body, the slow spin)
is the chart's own.
