# The cockpit's layout

*Experimental.* A pack may lay out the cockpit and its views in `layouts/cockpit.json`: the space the cockpit is drawn
in, the 3D view's window, the instruments on the panels, the radar, the target's display, the bar the lines go in, the
missile's panel and the plain view of a fight without a cockpit picture. The original games' cockpit is the record's
default: every key a file leaves out keeps the original's value. The keys, their kinds and their defaults are in the
[schema](../schemas/cockpit_layout.schema.json).

Places and sizes are in units of the cockpit's space (`space`, default `[320, 200]`), whatever the size of the window
the game is shown in. Colours are palette entries, so the cockpit's glow, blinking lights and fades work on them as
in the original games.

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

The cockpit's picture, the missile's panel and the bay's doors are pictures of the space's size: a picture of another
size is not drawn (a cockpit picture of another size gives the plain view instead). The panel's instruments are cut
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

A bar that reads anything shows at least one unit; one that reads its full count or more is whole. The lights and the
bars are drawn on the cockpit's picture, so they show on the pages drawn over it too (the bars' fuel reading is the
full tank there).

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

## What stays as it is

- `stars` (30 in the original games, at most 64) is how many stars the view has; `star_spread` (1 in the original games, at most 8) is how many times as far from the middle each is drawn, which fills a window wider than the field; `streak` (`{"sublight": 100, "light": 100}` in the original games) is how much of each star's push, in per cent, is drawn as a line: `sublight` at the ship's own speed, `light` in the spindrive between systems. While the drive spins up the share rises from the first to the second with the ship's speed, and falls with it as the ship comes out, so that at `{"sublight": 0, "light": 100}` the stars are points in a system and streak only at light speed; `radar_ranges` (three whole numbers,
  each further than the last; left out, the cockpit's own data gives them) is how far the radar sees at its three levels;
  `blink_entries` (`flash`, `pulse`, `amber`, `blue`; 13, 16, 17 and 18 in the original games) names the four palette
  entries that blink, which must differ; `missiles_per_row` (5 in the original games, at most 16) is how many missiles
  stand in a row of the crosses, which must then be four units wide for each. The two rows hold twice that many; more
  missiles than they hold light nothing beside them.
- The radar's rings and marks are the original's at their size: a field larger than 100 x 75 has them in its middle.
- The sight, the bracket and the beams keep their shapes; the sight is at the window's middle.
- The doors' picture is split and slid apart as the original's is (at its columns 154 and 166).
- Steering by the mouse counts the movement across the space as the original counts it across 320 units, so a turn
  takes the same sweep of the hand in any space.

The pages drawn in the cockpit's window (the menus, Pause, Settings, the file dialog, the status page, the chart) keep
the original cockpit's places for now.
