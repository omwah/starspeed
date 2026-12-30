# The cockpit's layout

*Experimental.* A pack may lay out the cockpit and its views in `layouts/cockpit.json`: the space the cockpit is drawn
in, the 3D view's window, the instruments on the panels, the radar, the target's display, the bar the lines go in, the
missile's panel and the plain view of a fight without a cockpit picture. The original games' cockpit is the record's
default: every key a file leaves out keeps the original's value. The keys, their kinds and their defaults are in the
[schema](../schemas/cockpit_layout.schema.json).

Places and sizes are in units of the cockpit's space (`space`, default `[320, 200]`), whatever the size of the window
the game is shown in. A colour is a palette entry, `[red, green, blue]` or a name of the pack's
[`colours.json`](packs.md#how-a-colour-is-given); the last two need `format = 12` here. The cockpit's glow and blinking
lights change the colours of their entries, so give one of those by its number.

```json
{
  "space": [1280, 720],
  "window": {"x": 128, "y": 4, "w": 1024, "h": 420},
  "star_field": [511, 420],
  "radar": {"x": 700, "y": 500, "w": 100, "h": 75},
  "display": {"x": 200, "y": 500, "w": 100, "h": 75},
  "hull_bar": {"y": 480, "middle": 640, "clear_from": 300, "clear_to": 980},
  "message": {"clear": {"x": 300, "y": 440, "w": 680, "h": 7}, "text": [300, 441]}
}
```

## What the cockpit is drawn from

The cockpit's picture and the missile's panel may be [in full colour](ship-content.md#a-cockpit-in-full-colour) or
palette pictures. A palette picture, and the picture of the bay's doors, is of the space's size: one of another size is
not drawn (a cockpit picture of another size gives the plain view instead). The panel's instruments are cut
from places of the cockpit picture (`slider.cut`, `fuel.cut_x`), and those of the missile's panel from places of its
picture (`missile.hull`, `missile.speed`, `missile.charge`).

## The ship's lights and bars

The cockpit shows how the ship stands as it is flown. Two optional keys say how; the original games' cockpit has
neither.

The panels' **lights**, one for each socket of the ship (or as many as the ship's `roles.lights` name, see
[ship content](ship-content.md)), are placed by `lights` of `content/cockpit.json`. A light holds nothing, is fitted
but does not work, works, or has been hit, and takes the colour of that state. By default a light is painted by
changing the pixels of its place that have the colour of an unlit light, so the cockpit's picture has to be made with
such cells. The `lights` key of the layout changes that: with `"fill": true` the whole place is painted, wherever the
picture has it, and `"colours"` names the four palette entries.

```json
"lights": {"fill": true, "colours": [1, 164, 213, 220]}
```

The **bars** (`bars`, at most 24) fill from one end by a reading of the ship. A bar has its `area`, the way it
`grows` (`right` or `up`), its `source`, the reading at which it is `full`, its `colour` over a `back` colour and an
optional `frame` of one unit:

| `source` | Reads |
|---|---|
| `gauge` | the working share of the ship's gauge `index` (a bay's, as the ship's roles say) |
| `power`, `shield_front`, `shield_back`, `drive` | what the ship's parts give, by the game's own rules |
| `plating` | the ship's own plating |
| `fuel` | the tank (`full` is 500 when left out) |
| `item` | how many of the spares are of the item named by `item` (its id): a kind of craft, plating |
| `speed`, `integrity` | the ship's speed now; how many of the ship's fitted parts work |
| `ebb_days` | the day of the run, as the game's rules give it (a game with a clock; 0 where there is none) |
| `hull` | how sound the ship's hull is, 0 to 100 ([a ship with a hull](packs.md#the-ship); 0 for one with none) |
| `thrusters` | how much the maneuvering thrusters are used, in thousandths: 1000 is the whole force on all four axes at once (surge, sway, heave and roll), so one axis alone is 500; it rises with the thrusters' ease-in; while a craft is flown it reads that craft's own thrusters (the `craft_thruster_*` forces) the same way |
| `variable` | the game's variable named by `variable`, 0 to 1,000,000: a story's, or one a script sets |

A `shield_front` or `shield_back` bar may also give `over`, a `full` and a `colour`: what the ship turns aside over and
above that shield (the [ship's `above_count`](packs.md#the-ship), a percent of all hits) is laid over the bar from the
same end in that colour, the whole bar at `full`. A ship with nothing over its shield draws the bar as without `over`.

A script, or a conversation, sets a bar of source `variable` by setting its variable: `{"area": {"x": 40, "y": 600, "w":
80, "h": 6}, "source": "variable", "variable": "story.heat", "full": 100, "colour": 12, "back": 0}` is half full after
`starspeed.vars.set_any("story.heat", 50)`. The variable is kept with the saved game, and so is what the bar shows. One
that holds a text, or nothing, reads 0.

A bar that reads anything shows at least one unit; one that reads its full count or more is whole. The lights and the
bars are drawn on the cockpit's picture, so they show on the pages drawn over it too (the bars' fuel reading is the
full tank there).

## The gun's meter and the speed slider

Two optional numbers make these two instruments fit a ship whose numbers are not the original games'. Left out, each
works as the original games' does.

- `meter.full` (0 to 32767 frames; `"meter": {"x": 884, "y": 380, "w": 24, "h": 120, "full": 60}`). The original
  games' meter darkens a row for each 32 frames of the gun's wait, and so is meant for a wait of hundreds of frames; a
  gun that waits a few dozen would darken a row or two. With `full` the meter is drained from the top in proportion:
  every row is dark at the wait of `full` frames, or at the delay of the shot itself where the game tells it (the
  gun's delay changes with its parts), and any wait darkens at least a row. The dark rows are all of the colour of an
  unlit light (`lights.colours[0]`), and the rows still lit show the picture, with the pixels of that colour turned to
  the colour of a light that works (`lights.colours[2]`), so a picture may draw its meter as segments of the unlit colour.
- `slider.full` (0 to 32767; `"slider": {..., "full": 80}`). The speed at which the slider's piece stands at the top
  of its column. Left out (0) it is 64, where the original games' best engines take it; a ship that can go faster, or
  never as fast, says its own, so that its fastest speed fills the column.

`slider.true_speed` is for a ship that can go another way than it points, in a fight of the wide world:

```json
"slider": {..., "full": 166, "true_speed": {"colour": 16, "edge": 1, "overhang": 3}}
```

The piece then stands at the size of the ship's whole velocity, and a mark across the column shows how much of it is
along the nose: two rows of `colour` between two rows of `edge`, reaching `overhang` units (default 3) past each side.
Flying straight the mark is at the piece's top; in a turn it falls under it; going sideways or backward it is at the
column's rest. Above the column's top (`full`) the piece and the mark stop there. Without the key the piece stands at
the speed along the nose, as the original games'. Nothing else that reads the speed (the bars and dials of source
`speed`, the engines' sound, a meeting that is flown) is changed by it.

`slider.throttle_tick` shows the throttle's setting beside the column:

```json
"slider": {..., "throttle_tick": {"colour": 213, "edge": 1, "length": 10, "gap": 4}}
```

A triangle of `colour` with a rim of `edge`, `length` units long and high (even; default 10), points right at the
column, its point `gap` units (default 4) left of the column's side. It is on the slider's own scale and moves only when
the throttle does: with the flight assist on, the speed along the nose comes to it, and is then level with it. It stops
at the column's top and rest as the piece does.

- With the flight assist off the throttle sets the engines' thrust, not a speed: the pointer is hollow. Its place is
  that setting on the same scale (the top speed's place is full thrust), and the speed does not stop there.
- In a meeting that is flown the ship goes toward the throttle as a speed, so the pointer is solid.
- There is none while another station is flown (the ship's engines are not worked), in the drive, coming out of it or
  out of the bay, or in a passage by a world: the throttle is then not the pilot's setting for the engines.

It does not need `true_speed`, and only shows the throttle.

## What the picture must hold for these instruments

The slider and the message bar are always drawn. The gun's meter, the missile crosses and the fuel
gauge are drawn unless the layout leaves them out, each with `"shown": false` in its own object:

```json
"meter": {"shown": false}, "crosses": {"shown": false}, "fuel": {"shown": false}
```

One that is left out is not drawn at all: its place keeps what the cockpit's picture has there (paint
the panel there as you like), and nothing else changes (a gun, missiles and a tank still work as the
game's rules say; the bars and dials that read the fuel still read it). Its place is not judged either:
the rest of its object may be left out or lie outside the space. Left out of the record, or
`true`, each is drawn as in the original games. Each of these instruments is made of the cockpit's
picture, so the picture must be drawn for those that are shown:

- the slider and the fuel gauge are pieces cut from the picture at `slider.cut` and at `fuel.cut_x`
  (down: the slider's `cut`), each `w` by `h`, colour 0 clear. Cut them from where the picture holds
  the drawing of a pointer, and from somewhere the live view covers (under the window), so the piece
  does not show where it is cut. A piece cut from black is a black block;
- the meter is a block of the picture: draw it as segments of the unlit light's colour
  (`lights.colours[0]`), which the game lights as the gun charges (see above); a recess round each
  of these is drawn in the picture too;
- the message bar is cleared to black (colour 0) over `message.clear` and the line is written in
  `message.colour`: draw a dark strip there, or put it inside the window's opening, where the picture is
  black and the frame is not covered (a pack's strip should be as wide as its longest line needs, no more);
- the radar draws its rings and marks in entries 2, 9, 10, 13 and 15 of the palette, unless `radar.colours` of
  [`content/cockpit.json`](ship-content.md) gives it others: `{"rings": [60, 90, 120], "friend": "leaf", "ship": 15}`
  (also `near` and `far`, the lines under the marks, and `missile`). A pack that gives none and has a painted palette
  picture keeps those five entries for the radar, or the picture's colours there make it a smudge
  (`packs/examples/small-flight/tools/palette.py` does.)

## Larger screens

The radar and the target's display are 100 x 75 units in the original games. Two optional keys let a pack give them
more room.

- `radar.field` (`"radar": {"x": 560, "y": 398, "w": 200, "h": 120, "field": [100, 75]}`): the size the radar is drawn
  at, each way from 1 to 4096 (the default is the rectangle's own size, which draws it as it is). The radar's rings and
  marks are drawn at that size and put on the rectangle scaled: each mark of the drawing is the block of pixels it
  covers (the blocks tile the rectangle, so a mark is a block two units across in a field twice as wide), and a line
  runs between the middles of the blocks of its two ends. The range, the rings' shapes and the marks stay the
  drawing's. The missile's panel always has the drawing's own size (`missile.radar` is where its drawing starts, so
  that place and the drawing's size must lie inside the space).
- `display.focal` (`"display": {"x": 200, "y": 398, "w": 200, "h": 120, "focal": 410}`): how far the display's picture
  plane is from its eye, 64 to 4096, in the display's units (default 256). The target is drawn from the same slant;
  a longer focal draws it larger, so a display 1.6 times the size wants 1.6 times 256.

## Glows

`glows` are small pictures laid over the cockpit that brighten and fade, for a lamp, a strip or a button that glows. They
work over a cockpit of either kind.

```json
"glows": [
  {"picture": "glow_strip", "at": [24, 300], "light": "run", "step": 0},
  {"picture": "glow_strip", "at": [24, 312], "light": "run", "step": 1},
  {"picture": "lamp_halo", "at": [600, 410], "size": [24, 24], "light": "pulse"}
]
```

- `picture` is an RGB or RGBA picture of the pack: paint the light as it is at its brightest, on a clear ground. How
  solid a pixel is says how much of it covers the cockpit.
- `at` is where its top left corner goes, and `size` how large it is drawn (left out: a pixel to a unit). Both lie inside
  the space.
- `light` is what it follows: `run` (left out, this) is the red glow that runs along five lamps, and `step`, 0 to 4, which of the
  five it is; `flash`, `pulse`, `amber` and `blue` are the four blinking lights.

There may be any number of them. A pack with `glows` says `format = 12`.

## Dials

`dials` (at most 4) are instruments that show one reading with a needle, drawn from frames of a picture of the pack.
Every dial has a `picture` (the plain name of one of the pack's pictures, in full colour or a palette picture), a `frame` size (default 64 x 64), its
`at` (where the first frame's top left corner is laid), the `needles` (`count` of them, `columns` to a row, from
`cut`, in the order of their numbers) and its `face` (where the lit dial is cut from). A dial's frames are laid one
over another, so what lets the one below show is colour 0 of a palette picture, and clear in one with alpha.

- A `gauge` (`"kind": "gauge"`) lays its face and the needle frame its reading gives: `source` is what it reads
  (as a bar's: gauge, power, shield_front, shield_back, drive, plating, fuel, hull, and also `speed`, the ship's speed
  now, and `integrity`, how many of the ship's fitted parts work, or `variable`, with the variable's name in `variable`; not item) and `full` the reading at which the needle
  is at its last frame. The frame is `(reading * (count - 1) * 2 + full) / (2 * full)` with the reading kept from 0 to
  `full`. A gauge may also have an `item` (the id of an item that must be fitted and working: while it is not, the gauge
  lays its `socket`, the empty seat, and its plate dark with no words, as a compass does), a `pip` (a lamp lit over
  the needle: a gauge of source `ebb_days` has it lit while the game warns of the Ebb) and a `plate` (as the compass's,
  below) whose words are its `format`: this text with `{}` put for the reading (kept from 0 to `full`) and `{full}` for
  `full`, such as `"DAY {}/{full}"` (up to 31 characters). The plate of a gauge is lit while it works. A gauge reading
  `thrusters` shows what the ship's thrusters are asked for; its needle rises at once and eases back after the key is
  let go. A gauge with none of these keys is drawn as before.
- A `plate` (`"kind": "plate"`) has no dial: it writes a reading in words on a plate, which is always lit. It takes
  `picture`, `source`, `full` and `plate`, and nothing else of a dial. A gauge's or a plate's `plate` may have
  `warn_at` and `warn_colour` (given together): at that reading or under, the words are written in `warn_colour`.
  Any `plate` may leave out `cut` and `cut_dim` (together): then nothing is laid, for a window painted in the
  cockpit's own picture, and only the words are drawn in it. With `"centred": true` the words stand in the middle
  of the plate's width whatever their length (the first number of `text` is then not used; the second is still how
  far down the plate the line starts). Left out, the words start at `text`, as before.
- A `compass` (`"kind": "compass"`) points at the system chosen on the chart, in a game that has bodies of its own
  to show (the direction its world lies in, see `scenery`). It needs `face_dim`, `stowed` and `pip`. What
  it lays depends on three states:
  - Its `item` (the id of an item of the game; left out, always) is not fitted and working in the ship: its `socket`
    (an empty seat; the dim face where there is none) and nothing else.
  - The item works and no place is chosen (or the chosen one is the system the ship is at): `face_dim`, then
    `stowed`, the needle at rest.
  - A place is chosen: the `face`, the bead (`elevations`: an odd `count` of frames from `cut` along the sheet,
    one for each `step` angle units, the middle one level), the needle, and the `pip` (the lamp) when the place is
    in the sight.

  The place's direction in the world is the one its far-off body is drawn in, turned into the ship's own axes by
  the camera the view uses. The `bearing` is the angle round from the nose, in 65536ths of a turn, positive to the
  right; the `elevation` the angle above the nose's level plane. The needle is frame `((bearing + step / 2) / step)
  mod count`, with `step = 65536 / count` (1024 for 64 needles); the bead is place `count / 2 + clamp(floor((elevation
  + step / 2) / step), -count / 2, count / 2)`. The place is in the sight when both lie within 512.
  An optional `plate` lays a plate (`at`, `size`, its two frames `cut` and `cut_dim`) under the compass: lit, with the
  place's name, when a place is chosen; dim, with `idle` (or nothing), when the part works and none is; dim and
  empty when it does not work. `text` is where the words start inside the plate, `colour` and `dim_colour` the
  colours of the lit and the dim words.

A dial's `item` must be an item of the game (a pack with a ship is checked against its items). A cockpit with no
`dials` is drawn as before.

## What a craft is flown from

The craft the ship sends out, and the turret, are flown from the `missile` record's view and panel: a wide view across the
top (`view_h` rows) and the panel's instruments under it, the same for every kind of craft. A game whose craft are
different kinds of thing (a fighter with a canopy and a radar, a kamikaze craft with nothing but two readings) can give
each kind its own, with `crafts` (at most 8):

```json
"crafts": [
  {"craft": 2, "panel": "fighter_panel", "frame": "fighter_frame",
   "missile": {"radar": [352, 338], "radar_size": [256, 192], "piece": [48, 150]}},
  {"craft": 0, "panel": "shell_panel", "frame": "shell_frame",
   "missile": {"show": {"radar": false, "charge": false, "bars": false, "name": false}}}
]
```

- `craft` is the kind of craft: the number of its entry in the fight's `launch_types` (from 0), each kind once. A kind
  the layout leaves out, and the turret, are flown from the plain `missile` as before.
- `missile` has the keys of the layout's own `missile` (the keys it leaves out are the layout's, not the original
  games'), and two more: `radar_size` is the size the radar's drawing is put on the panel at, as `radar.field` does for
  the cockpit's (the marks are blocks of pixels; both sides or none), and `show` says what the panel shows, each of
  `radar`, `hull`, `speed`, `charge` (the three pieces of the instruments at the right), `bars` (the ship's systems'
  bars gone dark) and `name` (the name of the system last hit) true or false (true when left out). A piece that is
  not shown is not laid, so the room cleared for the instruments stays clear (put what the panel shows there in the
  picture). The blasters' charge is shown only for a craft that has blasters.
- A piece is laid with its top `piece_rise` rows above `piece_base` at a full reading and at `piece_base` at none, and
  nothing of it is put below `gauges_max_y`: 32 rows in the original games, whose pieces are 38 high. For a piece
  that stands on the floor of its well at every reading and reaches the well's top at a full one, make the piece as
  high as the well, `gauges_max_y` the well's last row, `piece_base` the few rows above it that show at no reading,
  and `piece_rise` the rest of the well's rows (a piece only as high as its rise leaves the rows under `piece_base`
  empty at a full reading). `speed_full` is the speed at which the speed's piece is whole, and no speed takes it
  higher; left out, the piece is whole at 200 and a faster craft's rises past it, as in the original games.
- `panel` is the plain name of a picture of the game, the size of the space, that the craft is flown from and its pieces
  are cut from, in full colour or a palette picture (left out: the missile's panel). `frame` is the plain name of one laid over the view, over the ships and
  their meshes and under the sight and the radar: colour 0, or a clear pixel in full colour, lets the view show, so it can hold a canopy's struts or an
  armoured shell's plates. A palette picture of another size is not used; a name the game has no picture of is none.
- Everything else of the flown craft's view (the sky, the dust, the sight, the beams, the white-out of a hit) is the
  layout's.

## What is checked

A key the record does not know, a value of the wrong kind, and a number out of its range are refused, naming the file
and the place in it. So is a record with a place outside its space: every rectangle, the slider's and the fuel gauge's
pieces and columns, the missile's instruments and pieces, and the crosses, and the bars (a bar with a frame is at least
3 units each way). The crosses are drawn four units to a missile, five to a row, in two rows four units high and six
apart, so `crosses` must be at least 20 units wide and 10 high. The stars' field is at most 511 units each way (the
stars keep their places in 64ths of a unit in 16 bits); in a larger window they stream about its middle, or, with
`star_spread`, are drawn that many times as far from it. A bar must give its `colour` and `back`. When a pack is read, a
bar of source `item` must name an item of the game's own list (or of its ship, where the pack gives one), or the pack is
refused, naming the file and the bar.

`focal` (256 in the original games, 64 to 4096) is how far the view's picture plane is from the eye, in the window's
units, and so sets the field of view: the window's half-width over half of `focal` is the tangent of half of it. The
original games' window is 256 across, which shows 90 degrees. A window several times as wide, left at 256, shows
well over 140 degrees through a flat picture, and whatever is near the edge is stretched out sideways like a fisheye;
give it a longer `focal` (832 for a window 832 across keeps the 90 degrees). The meshes' painter and the target's
bracket read it; a craft's view, which fills the whole space, takes it made longer in proportion to its width.

`field_of_view_setting` (true or false, false in the original games) lets the player choose the field of view in the
Settings' Display page ("Field of view", 60 to 120 degrees across the window in steps of 5, 90 until chosen; the choice
is kept in the settings file as `video.field_of_view`). The picture plane is then `window width / tan(half the field)`
from the eye, in the cockpit's view, the craft's views (in proportion to their width), the star field and dust, the
far-off bodies and the target's bracket. It is only a view setting: the fight, the hit boxes and the radar do not read
it. `focal` stays what the game's own view is, the setting's default.

`square_models` (true or false, false in the original games) says the layout's pixels are square, as far as the models
are concerned. The original games' pixels are taller than wide, and the renderer draws every model with its up axis
three quarters as long to make up for it, so that on a picture of square pixels a ball is an oval three quarters as
high as it is wide. With `square_models` the ships' meshes, the original models and the shield boxes are drawn
as they are: a ball is round. It covers the cockpit's view, the craft's views and the target's display. What is
placed in those views by the same camera goes by the same heights, so that it stays on its ship: hit flashes, the
bursts of destroyed ships, beams and rays, the target's bracket or mark, the star field and its streaks, the dust and
the places of the far-off bodies. Nothing of the fight depends on it.

## The docking readout

In a fight of the wide world, the readout that guides the pilot into a [docking port](ports.md#the-readout) is put up
over the ship's own view (from the pilot's eye or a window; not the turret's or a craft's) while the ship is within a
port's `guide`. Without `dock_readout` nothing is shown.

```json
"dock_readout": {"x": 480, "y": 266, "line": 16, "colour": 14, "lit": 212, "shadow": 0}
```

| Key | Meaning | Default |
|---|---|---|
| `x` | the column the rows are centred on | needed |
| `y` | the first row's top; three rows and the row of lamps follow | needed |
| `line` | from one row's top to the next | 12 |
| `colour` | the palette entry of the rows, the unlit lamps and their words | 15 |
| `lit` | the palette entry of a lit lamp and its word | 10 |
| `shadow` | a palette entry drawn a unit down and right of everything | none |

The text is set in the small font of the message line. A lit lamp is a filled square and an unlit one an empty one.

## The hoist

`hoist` gives the pilot a way to leave the helm and go about in the ship, as by a hoist: a place of the cockpit's picture (`area`)
and the [room](rooms.md) it goes to, with the entry it is entered by (`entry`; left out, the room's first). The picture
has its own drawing there; with the pointer on it, it is framed and named (`hoist` `name` of `content/fight_words.json`).

```json
"hoist": {"area": {"x": 18, "y": 236, "w": 20, "h": 48}, "room": "tug_cockpit", "entry": "seat"}
```

The action `flight.hoist` (Y) goes to the room, and so does a click on the place. The pointer is free for that while a
docking port holds the ship, and while `flight.point` (the middle mouse button) is held. On a gamepad the button of
`flight.board` does it where there is no port to board, and with the button of `flight.stick_roll` held anywhere.

The room opens over the cockpit, which waits under it as it is, docked or adrift, and is there again as the room is left
(`r.leave`). It is refused, and the console says why, with a fleet near or in a practice fight, in the drive, with a craft
or a probe out, and in a call: the words are `hoist` of `content/fight_words.json`. A cockpit without `hoist` has no such
way, and the Settings do not list its two actions.

| Key | Meaning | Default |
|---|---|---|
| `area` | the place in the cockpit's picture, `{"x", "y", "w", "h"}`, inside the layout's space | needed |
| `room` | the [room](rooms.md) it goes to: 1 to 24 lower case letters, digits and `_`, starting with a letter | needed |
| `entry` | the entry the room is entered by, named as a room is | the room's first |

## A mark on the target

The original games put the bracket cut from `bracket_picture` on the chosen target. A layout may have a mark of its own
instead, in a fight of the wide world:

```json
"target_mark": {"colour": 221, "least": 16, "most": 26, "stroke": 5, "padding": 5, "arrow": 16}
```

- Four corners, two units thick, are put about the middle of what is seen of the target: the middle of the box round
  its mesh as the view draws it, which for a hull that reaches further one way than the other is not the model's own
  middle. A target that has no mesh has them about its own middle, as large as its radius shows.
- Each side of the corners is `padding` (default 5) outside what is seen, but never nearer the mark's middle than
  `least` (default 16), which frames a far ship, nor further from it than `most` (default 26, and never under
  `least`): the corners of a near ship stay that size over the middle of its hull. All are in the space's units.
- Each arm of a corner reaches `stroke` units back from it (default 5, at most two thirds of the distance from the
  middle), so that the sides are open.
- The sight is drawn over the mark. With the defaults a mark about the view's middle is wholly outside the sight's box,
  so that both are read on one ship.
- A target whose middle (of what is seen) is not in the view has a filled arrow `arrow` long (default 14) at the view's edge, on the side
  it is on: for one behind, the way to turn to it; for one dead astern, to the right. Out of a window both are as the
  target lies in that window's view.
- The radar's box round the target is in `colour` too, drawn over the other marks, and a target past the radar's range
  is kept at its rim.
- The target is the one the target's display shows and a guided missile follows. The sight's box, which says that what
  is ahead is within `hull_sight_range`, is as it was.
- The bracket's picture is then not drawn. The craft's views have no mark, but their radar has the box in its colour.
- With `"turret": true` (default false) the view from the ship's blaster turret has the mark and the arrow as well, from
  the turret's own aim. A game may also have the lines the ship says put up there (`message.turret`, where a line starts
  before it is centred; default none).

## The flight path marker

A layout may show where the ship is really going, in a fight of the wide world:

```json
"flight_path": {"colour": 239, "rgb": [64, 144, 255], "radius": 8, "wing": 7, "fin": 5,
                "arrow": 8, "inset": 20, "least_speed": 4}
```

- A ring of `radius` with two wings and a fin, in lines of one unit as the sight's, is put at the point of the view the
  ship's whole velocity heads for, to the nearest unit. Flying straight that is the view's middle, on the sight.
- It is drawn first of what is over the view: the target's mark and the sight are over it wherever they cross.
- Where that point is out of the view, or behind, two open chevrons are put `inset` inside the view's edge, pointing
  the way to it; for a velocity within a few degrees of dead astern, at the foot of the view.
- A ship slower than `least_speed` has none (a fight with a [pace](fight-world.md#the-pace-of-a-fight) takes it at the
  pace).
- Out of a window it is as that window sees it. The turret's view and the craft's views have none.
- `rgb`, where given, is put in the palette entry `colour` while the cockpit is shown, as the sky's colours are.
- It only shows the fight: nothing of the fight reads it.

## A sky and dust

Two optional keys replace the stars' field with something nearer to what a ship in space sees. A layout without them
draws the field as the original games do.

```json
"sky":  {"stars": 1536, "seed": 7, "bright": 4, "band": 10, "stretch": 45,
         "colours": [234, 235, 236, 237, 238], "rgb": [[40,44,60], [80,86,110], [130,138,160], [190,196,215], [250,250,255]]},
"dust": {"count": 192, "box": 512, "near": 40, "trail": 50, "drive_speed": 400}
```

- `sky`: `stars` (0 to 4096; 0 is no sky) are fixed directions on a sphere round the ship, an even lattice moved a little
  by chance, projected through the camera the ships, the bracket and the beams use. They turn with whatever is far off,
  by the same number of pixels, show no movement when the ship goes forward, fill the whole view (and the craft's view)
  at any heading, and are the same after a full turn. `seed` (0 to 65535) is the sky's own, never the fight's.
  `bright` (0 to 20 per cent) are drawn as a plus in the brightest colour; the rest are points, most of them dim, each
  brightness about half as many as the one below. `band` (0 to 100) is how many more, per cent of `stars`, lie within 15 degrees of a great
  circle, which tells the pilot which way is which. `stretch` (0 to 100 per cent, default 40): in the spindrive each
  star is drawn as a line from that share, times `streak`'s, of the way to the view's middle out to where it is, so the
  sky is still and streaks only as `streak` rises with the drive. Give `streak.sublight` as 0 with a sky.
  `streak_from_motion` (true or false, default false; wide fights only): the streaks run away from the point the body
  really heads for, which is its nose, its drift, gravity and recoil together, instead of from the view's middle, so a
  body that drifts sideways in the drive streaks sideways. Still, or going backward, the middle is used. The dust
  already goes by the body's real movement in all three axes.
- `dust`: `count` (0 to 512) specks lie in a cube of half-side `box` (a power of two from 64 to 4096, world units)
  round the eye, still in the world: as the ship goes they stream out of the point it flies toward, the nearer faster,
  and they stand still when it does. They go by too in a fleet's pass-by and on the way in from the drive, where the ship's speed is shown
  though it does not move. A speck nearer than `near` (8 to 1024, less than `box`) is not drawn; one that
  leaves the cube comes in at the other side. `trail` (0 to 100 per cent) draws that share of a frame's movement as a
  line, never more than 24 pixels. `drive_speed` (100 to 2000 per cent, default 100) is how much faster the dust goes
  in the spindrive, in step with `streak`. The craft's view has dust too, so that it reads as flying. A few dozen
  specks in view read as dust; too many read as snow.
- `eye` (`{"x": 0, "y": 0, "z": 0}`, each from -8192 to 8192, in the ship's own units) puts the pilot's eye that far from
  the ship's centre, `x` to its right, `y` ahead, `z` up, turned with the ship. Left out, the eye is at the centre, as in
  the original games. The view (the ships, the beams, the sky and the dust), the bracket, the radar's marks, the target
  the sight is on, and the main gun's bolt (which starts `gun_ahead` ahead of the eye along the sight line) all go from
  the eye, so nothing looks displaced. What touches what is still tested on the ships' own boxes, unchanged: a ship's
  nose box reaches the eye's place, and a hull that touches it is at the window. Put the eye in the cockpit's own box.
- `colours` (1 to 8 palette entries, dim to bright for the sky, far to near for the dust; the dust takes the sky's when
  left out; a sky with stars, or dust with no sky's to take, that has none is refused, as the star tables' colours are
  the original games' entries) and `rgb` (a colour for each, put in those entries while the cockpit picture is up).
  Use entries the cockpit's pictures and the ships do not use, and not the ones `blink_entries` and `glow_first` animate,
  or the stars will flash.
- The fight's random numbers are not touched: the stars' field is still stepped, only not drawn.

## The windows of the ship

`windows` (at most 8) are places the pilot's eye can be moved to, each with the way it looks, and `indicators` (at most 16)
are lamps of the cockpit's picture that show which one is in use. Neither is in the original games' cockpit, and a layout
without `windows` has no window key.

```json
"windows": [{"x": 0, "y": 515, "z": 123, "yaw": 0, "pitch": 0},
            {"x": -100, "y": 456, "z": 132, "yaw": 49846, "pitch": 0}],
"indicators": [{"area": {"x": 429, "y": 404, "w": 6, "h": 6}, "off": 4, "on": 87, "source": "view_window", "index": 0}]
```

- A window has the place of the eye (`x` to the ship's right, `y` ahead, `z` up from its centre, each -8192 to 8192, as `eye`) and
  the way it looks from the ship's nose: `yaw` round to the right (0 to 65535, 65536 to the turn: 16384 looks right, 32768 astern)
  and `pitch` above the level (-16384 to 16384).
- A game gives a key to the action `flight.window_next` (The Long Ebb: V). The first press looks out of the first window, each
  press after it of the next, and the press after the last goes back to the first. Until the first press the view is from `eye`.
  The choice is the screen's: it is no part of the fight and is not saved. The console says which window the view has
  gone to, in the line `window_views` of `fight_words.json` gives for it (nothing if the game has none), for a second and
  a half; the name is not put over a warning, and the line that was up is there again when it has gone.
- The view can be named by a small label at its top left, so that the views are told apart at a glance: `FORE`, `STARBOARD`,
  `AFT` or `PORT` for a window, by the way it looks (its `yaw` to the nearest quarter of the turn: a window at 15690 is
  `STARBOARD`, one at 49846 `PORT`; the view from `eye`, before the first press, looks ahead), `TURRET` in the blaster turret's
  view and nothing in a launched craft's. The word of the forward view is drawn in a dimmer colour. The words are the game's
  (`view_fore`, `view_starboard`, `view_aft`, `view_port` and `view_turret` of `fight_words.json`; the English ones above if it
  gives none, and an empty word draws no label for that view). It is drawn over the view, as the message line is, in a fight of
  the wide world only, and only in a game with the rule `view_label` (see `docs/modding/README.md`; on for a pack on the common
  module) whose ship has windows or a turret, where the player has the Settings' *View label* on (the default). Its place and
  look are the layout's `view_label`, every key optional:

  ```json
  "view_label": {"x": 72, "y": 18, "colour": 14, "dim_colour": 8, "font": 0, "fore_fade_seconds": 10}
  ```

  `x` and `y` are where the word starts (default: 4 and 3 units inside the top left corner of `window`; in the turret's view,
  which has no window, as far from its own corner as the window's is from its own, so that a label put clear of the frame
  stays clear of it). `colour` is the palette entry of the word (default: the message line's colour) and `dim_colour` that of
  the forward view's (default: the palette's entry nearest to the same colour at 55 per cent that is darker than it, leaving out
  the glow's and the blinking lights' entries). `font` 0 is the small font of the message line, 1 the game's own. A place must be
  inside the space; keep it inside the window's opening, clear of the picture's frame. The forward view's word fades out
  for good after `fore_fade_seconds` in that view (default 10; 0: it never fades; 0 to 3600), counted in the screen's own
  frames of that view (15 a second, so 150 by default), and is shown again, dim, each time the view is switched back to
  the forward one (a press of the window key, or a return from the turret or a craft). It fades over its last second in up
  to three steps, each the palette's nearest entry to 55 per cent of the one before, as the default dim colour is (the
  glow's and the blinking lights' entries left out); where the palette has no entry darker than the dim colour, or the
  time is a second or less, it is just gone at the end. The words of the other views (STARBOARD, AFT, PORT, TURRET) never
  fade. It only changes what is drawn: the fight, its hashes and its recordings are the same.
- Only what is drawn follows the window, in the view of the ship (not in the blaster turret's or a craft's): the ships, the
  sky and the dust, the far-off bodies, the beams and the target's bracket (which is not drawn for a target behind the window)
  or the target's mark (`target_mark`, which has an arrow there).
  The fight's sights, the guns, what is in the sight, the radar, the compass, the cues and the controls keep the ship's own eye and
  nose, so a ship that is flown straight goes straight whichever window is looked out of, and the sight is at the middle of the
  view whichever way it looks.
- An indicator is a rectangle painted over the picture in the palette entry `on` while the window numbered `index` (counted from 0
  and one of the layout's own) is in use and in `off` otherwise (`source` is `view_window`, the only one yet). It is drawn
  with the bars and dials, over the picture's own lamp or whatever is there.

## What stays as it is

- `stars` (30 in the original games, at most 64) is how many stars the view has; `star_spread` (1 in the original games, at most 8) is how many times as far from the middle each is drawn, which fills a window wider than the field; `streak` (`{"sublight": 100, "light": 100}` in the original games) is how much of each star's push, in per cent, is drawn as a line: `sublight` at the ship's own speed, `light` in the spindrive between systems. While the drive spins up the share rises from the first to the second with the ship's speed, and falls with it as the ship comes out, so that at `{"sublight": 0, "light": 100}` the stars are points in a system and streak only at light speed; `radar_ranges` (three whole numbers,
  each further than the last; left out, the cockpit's own data gives them) is how far the radar sees at its three levels;
  `blink_entries` (`flash`, `pulse`, `amber`, `blue`; 13, 16, 17 and 18 in the original games) names the four palette
  entries that blink, which must differ; `missiles_per_row` (5 in the original games, at most 16) is how many missiles
  stand in a row of the crosses, which must then be four units wide for each. The two rows hold twice that many; more
  missiles than they hold light nothing beside them.
- The radar's rings and marks are the original's at their size: a field larger than that size has them in its middle,
  or scaled to it (`radar.field`, above).
- The sight, the bracket and the beams keep their shapes; the sight is at the window's middle.
- The doors' picture is split and slid apart as the original's is (at its columns 154 and 166).
- Steering by the mouse counts the movement across the space as the original counts it across 320 units, so a turn
  takes the same sweep of the hand in any space.

The pages drawn in the cockpit's window (the menus, Pause, Settings, the file dialog, the status page, the chart) keep
the original cockpit's places for now.
