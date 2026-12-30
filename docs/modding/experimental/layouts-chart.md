# The star chart's layout

*Experimental.* A [pack](packs.md) may lay out the star chart, and its information page (the page on a system's
star and planets), in `layouts/chart.json`. The file says where the chart puts each thing it shows, in which
colours, and by how much its keys and the pointer turn the view. Every key may be left out: it then keeps the value
of Lightspeed and Hyperspeed's own chart, so `{}` is their chart exactly. The schema is
[chart_layout.schema.json](../schemas/chart_layout.schema.json).

Places are whole units of the chart's space, counted from its top left; the space is `"space": [across, down]`
(16 to 4096 each, 320 by 200 unless the file says otherwise) with `"shape": "tall"` or `"square"`. How many pixels
make a unit is the display's business, so a layout for 1280 by 720 is drawn the same at any window size. Colours
are palette entries (0 to 255), `[red, green, blue]` or names of `colours.json` ([how a colour is given](packs.md#how-a-colour-is-given)); the runs of 32
shades under the view are entries alone. The words the chart shows are the game's own; only where they go is the layout's.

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
| `marks` | the colours of the `course` to the chosen system, the `track` (the way come), the boxes round the `ship`, the `start` of the journey and the `chosen` system, an optional `adrift` colour (a cross drawn at the ship while it is at no system, out of fuel part-way or adrift; default none), and a box's `box_half` width |
| `below` | the piece the chosen system's star and planets are drawn in (see below) |
| `stars` | the colours a star is shaded with, by its kind: `from` and `to` (three numbers 0 to 255 each), and a `middle` for two runs of 16 shades instead of one of 32 |
| `information` | the information page (see below) |
| `plain` | the chart of a game with no cockpit (see below) |
| `steps` | `key_turn` (65536 to a turn) and `key_zoom`, what a key turns or moves the view by each time round the chart's loop; `pointer_turn`, what the pointer's movement turns it by, in steering units (the pointer's movement scaled to a space 320 units wide, whatever the layout's space); `body_motion`, how far the pointer must move sideways to step to the next body on the information page, in the same steering units; `spin`, how far the view turns by itself each time round the loop (300 in the original games, 0 for a view that keeps still) |
| `eye` | where the eye starts (see below) |
| `map` | the chart drawn as a map (see below) |
| `mode` | which chart draws: `"plain"`, `"map"`, `"space"` or `"cockpit"` (see below); left out, the first the game allows |

**Which chart draws.** There are four charts: the *list* (the systems listed, placed by `plain`), the *map* (a picture
of the game, placed by `map`), the *star map in three dimensions* (over the same picture, turning slowly) and the
*cockpit's chart* (drawn in the cockpit's window, placed by `cockpit`, `view` and the rest). `"mode": "plain"`, `"map"`,
`"space"` or `"cockpit"` says which one draws, whatever else the game has. The modes `map` and `space`
need a `map` in the layout (the file is refused without one); `cockpit` needs a cockpit and four words in `chart.labels`
(below). A mode that cannot draw is not refused: the list draws, and the error output says why once (for `map` and `space` with a
picture that is not there, `the chart has no picture pictures/<name>.png`). `starspeed-pack check` says so too, and also
when the mode is left out and the chart that draws is not the one the layout suggests.

With no `mode` the game takes the first of these it can draw:

1. the **map**, if the layout has `map` and its picture `pictures/<picture>.png` is there;
2. the **cockpit's chart**, if the game has a cockpit (`content/cockpit.json` gives a `picture`) *and* `chart.labels` of
   `content/screen_words.json` has four or more words (the first four are the two fuel lines, the word for a system not
   yet charted and the word for the wait for the data; the fifth is the distance);
3. the **list**.

So a layout that gives `plain` for a game with a cockpit and five labels, with no `map`, draws the cockpit's chart and
never the list; `plain` does nothing. Give `"mode": "plain"` for the list, or fewer than four labels in a game that has
no use for the cockpit's chart. A map also draws the list's `title` and `help` words and its journey lines, so there
`plain` is used. The keys differ with the chart, so a recording made on one fails on another: the list is answered by the menu's keys
(Up and Down choose, Left and Right turn a page, Return travels, Escape leaves); in the cockpit's chart Up and Down
do not choose (they steer the view; the chart's next and previous keys choose); a map chooses with those keys and,
where its `key_turn` is 0, with Right and Down, Left and Up.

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

**The star map in three dimensions** (`"mode": "space"`, pack format 10) shows the cluster as it lies in space, over
the picture `map` names. It stands on its plane, x across and y down as seen from straight above, with each system as
high as its `z`; the nearer a system is to the eye, the larger and brighter it is. It turns once in 40 seconds.

    "mode": "space",
    "view": {"x": 0, "y": 0, "width": 640, "height": 360},
    "centre": {"x": 320, "y": 180},
    "map": {"picture": "chart_table", "names": {"dy": -28, "colour": 229, "chosen_colour": 232},
            "dots": {"colour": 224, "radius": 4}, "pointer": {"colour": 224, "reach": 60, "size": 8}}

- It is drawn in `view`, its middle at `centre`, and finds its own distance, so that every system is in the view
  however the map is turned. It keeps well away from the edges, unless the look file gives `turn.room`: then it is as
  large as the view lets it be at each tilt, and as large all the way round. `eye`, `steps` and the map's `dim` are not read, and `starspeed-pack check` says so.
- `map.dots`, `map.names` and `map.pointer` are as on the flat map. The systems are always drawn as dots and the
  pointer always roams; the keys give their colours and sizes. [`content/star_map.json`](#how-the-star-map-looks)
  gives the systems shapes, pictures and colours of their own. A name that would lie over another goes to
  another place by its system (the other side of it, beside it, a line or more farther) and back when there is room to
  spare; it is left out only where no place is free. The chosen system's is always there, and then those with a warning come first. A warning's words are never left
  out: they go to another place by the system, without its name where there is no room for both. The course, the way come and the boxes have the colours of `marks`.
- The page round it is the flat map's: the title and help words, the fuel lines, the chosen system's name and
  distance in `bar`, and the dial.
- What the rules put on it wins over how it looks: a mark's words stand under the system's name, its ring is a box about
  the system however large that is drawn, a `dim` system is drawn dark and dull in place of its colour, and the tide
  covers the lower part of the view, the grid and the lines between systems included. The course, the way come, the
  boxes and the names are drawn over it, and the systems show through it, a little under half as strongly, and a `dim` one, which is dark already, more.
- In the view's top right corner is a sign that stops and starts the turning: two bars while the map turns, an
  arrowhead while it stands. Keep the corner free (26 units of a view 640 wide).
- Its keys are its own, [listed with the others](../../controls.md#the-star-map-in-three-dimensions): the arrows
  choose and the letters turn the map, so S does not set out here.
- A cluster whose systems all have nearly the same `z` looks like a plate. Give them heights over a range about as
  large as half the cluster's width for a map with some depth. A journey's length, and so its fuel, counts the height.

### How the star map looks

`content/star_map.json` says how the star map in three dimensions looks. Every key may be left out, and `{}` is the
usual look: shaded balls in automatic colours. A pack without the file has plain dots, in the colour `map.dots` gives.
The file changes the drawing only: not where a ship may go, nor how far it is. The schema is
[star_map.schema.json](../schemas/star_map.schema.json).

    {"dots": {"shape": "ball", "size": 10, "colours": "sun"},
     "lines": {"colour": [70, 90, 120], "width": 1,
               "list": [{"from": "harbour", "to": "margin"},
                        {"from": "anvil", "to": "slag", "colour": [160, 90, 60], "dashed": true}]},
     "course": {"colour": [250, 210, 90], "width": 2},
     "grid": {"colour": [40, 50, 60], "uprights": true},
     "names": {"colour": [180, 190, 200], "chosen_colour": [250, 210, 90]},
     "turn": {"seconds": 40, "yaw": 25, "tilt": 30, "height_drawn": 100},
     "systems": {"harbour": {"colour": [255, 214, 150], "size": 14},
                 "slag": {"picture": "suns/slag", "frame": "round"}}}

| Key | What it says |
|---|---|
| `dots` | how all the systems are drawn: `shape`, `size`, `colours`, `depth` (1 to 4: how strongly near and far ones differ in size and brightness; 1 is as they would be seen), and `picture`, `frame` and `frame_colour` for one picture for all |
| `systems` | the same for single systems, and a `colour`. What a system does not give is that of `dots` |
| `lines` | lines between systems (see below); without the key there are none |
| `course` | the `colour` and `width` of the line to the chosen system, in place of `marks.course` |
| `grid` | a level grid in `colour`, at the height of the lowest system or, with `"level": "middle"`, through the middle of the map; with `uprights` (true unless given) a thin line goes from each system to it. `shape` is `squares` (without the key), `disc` (three rings with spokes) or `ring` (one ring with marks round it); the last two are fainter at the back. Without the key, or with `"show": false`, there is none |
| `dust` | small lights far behind the systems, as distant stars, that turn with the map: about `count` in sight at a time (0 to 1000, 150 unless given) in `colour`. None is ever nearer than a system, and everything else is drawn over them. Without the key there are none |
| `names` | the `colour` of the names and the `chosen_colour`, in place of those of `map.names` |
| `turn` | the `seconds` of a full turn (5 to 3600), how the map is seen as it opens (`yaw` and `tilt`, in degrees), and how large the heights are drawn (`height_drawn`, in per cent). With other than 100 the lengths seen are not those a ship travels. `room` (`sides`, `above` and `below`, in the chart's units) makes the map fill the view but for that much at its edges, which the names and the marks need. At least a quarter of the view must be left each way, with `centre` in it |

- **Names.** A system is named as other files find it: by its [`id`](packs.md#a-systems-id-and-systems-taken-out), or by
  its name where it has none. Large and small letters count the same. A system that gets another name as the game goes
  on keeps the look of the one its cluster's file gives it, unless the look file has the new name too.
- **Sizes.** `size` is how wide a dot is and `width` how wide a line is, in the chart's units (`space` of
  `layouts/chart.json`), for what is in the middle of the map. Nearer systems are drawn larger. Without `size` a dot is
  twice `map.dots.radius` wide. The largest `size` is 128, and a dot near the eye grows to half the height of the view
  at the most.
- **Shapes** are `dot` (flat and round), `ball` (shaded, like a small sun), `ring`, `square`, `star` (four points) and
  `picture`.
- **Pictures.** `"picture": "suns/slag"` shows `pictures/suns/slag.png`, which always faces the player. It may have full
  colour and clear parts; 128 by 128 is large enough. `"frame": "round"` cuts it to a circle, `"square"` shows it whole,
  and `frame_colour` draws a line round it. A system drawn as a picture does not use its `colour`. A picture that is not there is told of on the error output, and a ball is
  drawn.
- **Automatic colours.** A system without a `colour` has the first of these: its sun's colour (in
  [`content/cockpit.json`](ship-content.md), the sun's `radar_colour` in `scenery.sky`, or `sun_radar_colour` in
  `scenery.models`); the colour of whoever holds it (`symbols` of
  `content/world_names.json`, or one picked for that species); one picked by its name, always the same. With
  `"colours": "holder"` the holder comes before the sun.
- **Lines.** `list` gives them one by one, each with its own `colour`, `width` and `dashed` if it wants them.
  `"which": "near"` draws one between every two systems that are one leg of a journey apart, and those of `list` too;
  `"which": "none"` draws none. In a cluster of many systems `near` can be hundreds of lines. A line to a system that the
  game being played does not have is left out.
- **Colours** are red, green and blue, 0 to 255. A game shown in [true colour](packs.md) draws them as they are; another
  draws the nearest of the 256 colours of the chart's picture. Words are always drawn in the nearest one.
  `starspeed-pack check` names a colour that has none near it.

`starspeed-pack check` also reports a system the pack does not have, a line given twice, a picture that is missing, a
colour that a picture leaves unused, more than 400 lines drawn by `near`, a file that no chart uses, a `room` that leaves too little for the map, and a cluster whose systems all have the same height.

**The plain chart** (the list: drawn by `"mode": "plain"`, or, with no mode, when the game has no map that can be drawn and either no cockpit or fewer than four `chart.labels`) has a `title` and a `help`
line (`x`, `y` and `words`; a refusal takes the help line's place), and the systems listed from `list` (`x`, `y`) down to
above its `bottom`, `step` apart (0: the font's line height), the chosen one after `chosen_mark` and the others after
`other_mark`. It is drawn in the toolkit's colours.

The plain chart can tell the journey to the chosen system, so that a player sees what it costs
before going: `fuel_required` (the fuel the journey needs), `fuel_onboard` (the fuel aboard) and
`distance` (how far the chosen system is), each `{"x": 400, "y": 76}`, the top left of its line. A
line is told only where the layout places it, so a layout without them tells nothing, as before.
The words before each number are the game's own, the first, second and fifth of `chart.labels` in
`content/screen_words.json` (a game that leaves them out has `FUEL TO CROSS: `, `FUEL ABOARD: `
and `DISTANCE: `). The fuel needed is the number the journey itself asks for (the drive's rules,
the whole of a journey's legs where journeys must be paid), the same as the fuel line of a chart
drawn as a map. When the ship has less fuel than that the line of the fuel needed is drawn in
`warning_colour` (left out, the toolkit's warning colour, a clear red); the lines
are drawn afresh every frame, so they follow the chosen system as the list scrolls. While the ship
is at the chosen system no line is drawn.

    "plain": {"fuel_required": {"x": 400, "y": 76}, "fuel_onboard": {"x": 400, "y": 98},
              "distance": {"x": 400, "y": 120}, "warning_colour": 249}

**The eye.** The view starts turned by `yaw` and `pitch` (65536 to a turn; 0 and 0 in the original games, which look
along the cluster's y axis with z up the screen; a `pitch` of 49152 looks at the cluster from straight above, x across
and y down), with the eye `zoom` back (a negative depth; left out, twice the cluster's farthest coordinate and 50 more,
as in the original games). What the eye sees is magnified `lens` times (1 to 1024; 1 in the original games): the view is
made for a screen 320 units wide, so a larger space takes a larger lens, and a far eye with a large lens shows the
cluster nearly flat. `at` (`[x, y, z]`) is the point of the cluster the view turns about, shown at `centre`; the
original games' is `[0, 0, 0]`. A system is `128 * lens / depth` units across from `centre` for each unit of the
cluster, and three quarters of that down.

**The map.** With `map` the chart is not drawn in the cockpit (whether or not the game has one) but on a picture of the
game: `picture` names `pictures/<name>.png`, a PNG in full colour (with `format = 12`), drawn from `x`, `y` (0, 0 unless given) to the page's right and bottom edges, or a palette picture on [the game's palette](packs.md#the-games-palette), drawn with its top left at `x`, `y`
over `clear_colour`. `full_colour` beside it may name [the same picture in full colour](packs.md#the-games-palette), which is drawn over it and as large as it; the chart's colours are still the palette picture's. Over it the chart draws the view's marks (the course, the way come and the
three boxes, but not the systems as points unless `dots` says so: otherwise the picture shows them), the chosen system's name or a refusal centred in
`bar`, the two fuel lines, and the `plain` chart's `title` and `help` words at their places, in `title_colour` and
`help_colour` (the toolkit's colours where these are left out). With `names` each system's name is written by its place
in the view: centred `dx` units across from it and `dy` down (either may be negative), in `colour`, the chosen system's
in `chosen_colour`. The words are set in the game's body font. A picture that shows the systems is made for a view that
keeps still: `"steps": {"key_turn": 0, "key_zoom": 0, "pointer_turn": 0, "spin": 0}`. On a map whose `key_turn` is 0
the turning keys choose the next system (right, down) or the one before (left, up), as the next and previous keys do.
With `"pointer": {"colour": 224, "reach": 80, "size": 14}` (all three optional) the pointer roams the whole map: it is
drawn as a cross `size` units each way, and the system nearest it within `reach` units of its place in the view is
boxed. When the pointer moves onto a system that system is chosen at once, with no click: the chosen system's name
and how far it is from the ship (the word before the distance is the fifth of the chart's `labels` in the words file,
`Distance: ` if left out) are written in `bar`, and the fuel lines show what its journey takes. There is no tip beside
the pointer. A click on the chosen system goes (as Enter does); a click away from every system does nothing; and a
pointer over no system leaves the choice as it was. The keys work as before (a click on a system after a key chose
another chooses the system under the pointer and does not go), and the mouse no longer steers the view. Without
`pointer` the map chooses by keys only, and the bar shows the name alone.
A picture that is only a background, with no stars on it, takes `"dots": {"colour": 224, "radius": 3}` (both optional;
the radius is 1 to 64): the chart then draws each system as a filled dot that size at its place in the view, in
`colour` (the toolkit's text colour if left out), under the marks and the names. Without `dots` no system is drawn
and the picture must show them.
With `"tide": {"colour": 200, "spacing": 8}` a game's rules may raise a tide over the map (see
[the world events](game-flow.md#refusing-a-journey-warning-at-a-system-marking-the-chart)): the view is covered from its
lower edge by lines `spacing` units apart in `colour`, as high as the percent the rules give (0 draws nothing). With
`"picture": "<name>"` in `tide` (`pictures/<name>.png`, on [the game's palette](packs.md#the-games-palette)) the lower part of that picture is drawn in
place of the lines, its bottom edge on the view's; this is where a game's own picture of the tide goes. The same rules
may put marks by the systems: words under a system's name, a box round its place and another colour for its name.
A mark's name colour is used for every system but the chosen one (which keeps `chosen_colour`) unless the mark is
`dim`: a dim system is a whole dimmed place, so its name keeps its mark's colour even when it is the chosen one (the box
round the chosen system stays), and, where the map has `"dim": {"picture": "<name>", "reach": 64}`, the square of
`pictures/<name>.png` (the map's picture with its stars drawn dim, the same size and place as `picture`) from `reach`
units left, right, above and below the system's place is drawn over the map's own, under the tide, the marks and the
names. A map with a `full_colour` gives its dimmed picture one too: `"dim": {"picture": "dim", "full_colour": "dim_full"}`.
Without `dim` in the map the system's name alone is dimmed; without a mark that says `dim` nothing differs.
With `"dial"` a map has a dial over its picture whose needle reads the game's clock (`day` of the
[chart overlay](game-flow.md#refusing-a-journey-warning-at-a-system-marking-the-chart); 0 for a game with no clock):
`{"x": 1556, "y": 744, "sheet": "chart_dial", "frame": [160, 160], "frames": 41, "columns": 8, "source": "ebb_days",
"full": 40}`. `sheet` is a picture (`pictures/<name>.png`, on [the game's palette](packs.md#the-games-palette)) of `frames` needle frames, each `frame`
(width, height) pixels, `columns` to a row (all in one row if left out), colour 0 clear. The frame shown is the one a
[cockpit gauge](layouts-cockpit.md) of the same `source` and `full` shows: the day held between 0 and `full`, then the
nearest of the `frames` frames (frame 0 at day 0, the last at `full`). It is laid over the picture with its top left at
`x`, `y` (in the chart's units, from its top left), under the tide and the marks. `source` is `ebb_days`, the only
reading a chart's dial has. All keys but `columns` are needed, and the frame must lie within the chart's space. Without
`dial`, or if the sheet is not there (told once on the error output), the map shows no needle; the face the needle reads
over is part of the map's picture.
The map has no information page. A game whose picture is not there is told so once on its error output and is shown
the chart as it would be without `map`.

    {"space": [1920, 1080], "shape": "square",
     "view": {"x": 64, "y": 104, "width": 1432, "height": 836}, "centre": {"x": 716, "y": 436},
     "eye": {"pitch": 49152, "zoom": -4000, "lens": 200, "at": [157, 102, 20]},
     "steps": {"key_turn": 0, "key_zoom": 0, "pointer_turn": 0, "spin": 0},
     "map": {"picture": "chart_table", "names": {"dy": -76, "colour": 205, "chosen_colour": 224}}}

The file is checked as the game starts: a key that is not known, a value of the wrong kind or out of range, or a place
outside the chart's space (an area must lie wholly inside it, and `centre` inside the view) stops the launcher, which
names the file and the place in it. The places a file leaves out keep the original's, which are laid out for a space
320 units wide: a file that makes the space smaller restates those that would lie outside it (the bar's words, the
view, the piece below it...): `{"space": [200, 150]}` alone is refused, naming `fuel_onboard`.

What a layout cannot change: the chart's cockpit picture is the size of the cockpit layout's space (320 by 200 units in the original games; a game that gives `layouts/cockpit.json` with another space has a picture of that size, drawn whole at `cockpit`), the words and their
font are the game's, and the time the chart takes (the wait for the data, the blink of the chosen body, the slow spin)
is the chart's own.
