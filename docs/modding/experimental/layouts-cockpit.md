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

## What is checked

A key the record does not know, a value of the wrong kind, and a number out of its range are refused, naming the file
and the place in it. So is a record with a place outside its space: every rectangle, the slider's and the fuel gauge's
pieces and columns, the missile's instruments and pieces, and the crosses. The crosses are drawn four units to a
missile, five to a row, in two rows four units high and six apart, so `crosses` must be at least 20 units wide and 10
high. The
stars' field is at most 511 units each way (the stars keep their places in 64ths of a unit in 16 bits); in a larger
window they stream about its middle.

## What stays as it is

- The radar's rings and marks are the original's at their size: a field larger than 100 x 75 has them in its middle.
- The sight, the bracket and the beams keep their shapes; the sight is at the window's middle.
- The doors' picture is split and slid apart as the original's is (at its columns 154 and 166).
- Steering by the mouse counts the movement across the space as the original counts it across 320 units, so a turn
  takes the same sweep of the hand in any space.

The pages drawn in the cockpit's window (the menus, Pause, Settings, the file dialog, the status page, the chart) keep
the original cockpit's places for now.
