# The star compass: its pictures and how to show them

> **What the console's dials are now.** The tug's cockpit no longer has a compass dial. The three dials of its
> layout (`layouts/cockpit.json`, written by `tools/layouts.py`) are all gauges:
>
> - **The Ebb clock** (the big dial at `compass` in `tools/places.py`, `[112, 386]`, with its plate under it): a
>   gauge of source `ebb_days` and `full` 40. Its needle sweeps from the first of the 64 needle frames (day 0, straight
>   up) round to the last (day 40; `needle = (day * 63 * 2 + 40) / 80`, so day 20 is frame 32, straight down). Its
>   plate says `DAY n/40` (the plate's `format` is `DAY {}/{full}`, in the layout) and its lamp (`pip`) is lit while a
>   system is within the ten days before it drowns. It works while an item `star_compass` (named **Ebb clock** in the
>   game's words; the id is kept so that saves and every reference stay valid) is fitted and working in the tug's
>   eyes' bay, and is the empty seat (`socket`) with a dark plate when none is. The red zone over the last quarter of
>   the days is painted on its face (see below).
> - **The thrusters' dial** (`gauge_speed` in `tools/places.py`, `[104, 482]`, 36 x 36): a gauge of source `thrusters`
>   and `full` 1000. Its needle rises with the use of the maneuvering thrusters (surge, sway, heave and roll together:
>   one axis at its whole force is 500, all four 1000), following their ease-in, and eases back to rest after the
>   keys are let go; it reads 0 while a craft is flown. The speed is still shown by the slider.
> - **The working parts' dial** (`gauge_integrity`), as it was.
>
> **The faces.** `tools/compass.py` draws them, at the cuts the layout already names:
>
> - the clock's face (`face`, `[0, 256]` of `compass_sheet.png`, 64 x 64): a tick for each of the forty days where
>   the needle stands on that day (frame `(day * 126 + 40) / 80`, a 64th of a turn to a frame), longer every fifth
>   day and longest every tenth, with the numbers 0, 10, 20, 30 and 40 (five pixels high, drawn pixel by pixel; 0
>   and 40 stand either side of the top, where the first and the last day's ticks are a frame apart). The red zone is
>   the face's: a red band inside the rim over days 30 to 40 and the glass darkened to red under it. The needle is
>   pale gold in every one of its 64 frames, so it reads the same on the red as on the dark glass. The lamp (`pip`,
>   `[192, 256]`) is lit while the Ebb is near. A tick for the next drowning day is not drawn: it moves, and a
>   face is one picture. The cuts' record names `days` (40) and `red_from` (30);
> - the thrusters' face (`face_thrusters`, `[0, 108]` of `gauge_sheet.png`, 36 x 36): a thick white tick low on the
>   left where the needle rests, a band in four parts (green, bright green, amber, deep amber: a part to each
>   quarter of the reading, so one axis at its whole force is the two green ones) with a tick between each two,
>   and under the hub four arrowheads round a middle, one for each way the tug is pushed;
> - neither face is stirred (`FACE_DITHER` 0): flat colours and clean edges at the cockpit's size and at twice it.
>
> The compass kind of dial (the sections below) is still in the engine for other games and is no longer in this
> game's layout; of its pictures the sheet keeps the dark face, the stowed needle and the bead, which nothing in
> this game shows.

The tug's cockpit had a star compass: a dial whose needle points at the system chosen on the chart, so that
the pilot can turn the ship to face it before the drive. This page is what the pictures are and what a program needs
to show them. The pictures are made by `tools/compass.py` (see [pictures.md](pictures.md)); the engine draws them
through a `compass` dial of the layout record (see `docs/modding/experimental/layouts-cockpit.md`, "Dials"), which
the cockpit's layout (`layouts/cockpit.json`) has, with the two gauges beside it.

## Why a dial is a kind of its own

The cockpit's layout (`layouts/cockpit.json`) places the view, the radar, the target's display, the hull bar, the
message, the gun's meter, the missiles' crosses, the speed's and the tank's pieces (cut from the cockpit's own
picture and slid), the lights (rectangles painted in one of four colours) and the bars (rectangles filled from one
end). None of these turns a needle or shows one of several pictures by a number, so the compass is a kind of
instrument of its own, the dial. It is a small one: every part of the compass is a frame cut from one sheet and laid at one fixed place,
and which frame is a whole number worked out from the ship's attitude. Nothing is turned or scaled as it is drawn.

## The files

(The two gauges' files, `pictures/gauge_sheet.png` and `pictures/gauge.cuts.json`, are described under "The empty
seat and the gauges" below.)

- `pictures/compass_sheet.png`: 1024 x 320, 8 bits to a pixel on the shared palette, entry 0 clear. Its pixels are
  units of the 960 x 540 cockpit.
- `pictures/compass.cuts.json`: every frame by name as `[x, y, width, height]` (`cuts`), with `frame` (`[64, 64]`),
  `needles` (64), `days` and `red_from` (the clock's days and the day its red zone begins), `elevations` (9), `level` (4),
  the plate's `size` and `well`, and `entries` (every palette entry the sheet names).

The sheet is a grid of 64 x 64 cells, 16 to a row:

| Cut | Cell (column, row) | What it is |
|---|---|---|
| `needle_0` to `needle_63` | `k % 16`, `k / 16` (rows 0 to 3) | the needle (pale gold in every frame) and its hub, `k` 64ths of a turn clockwise from straight up; clear round it |
| `face` | 0, 4 | the Ebb clock's face: brass bezel, dark glass, a tick for every day, the numbers, the red zone of the last ten days, the lamp's seat (dark); clear outside the disc |
| `face_dim` | 1, 4 | the compass's dial with no destination: everything dark, the bead's slot, and a peg for the needle to lie against |
| `needle_stowed` | 2, 4 | the needle grey, lying down and to the left against the peg |
| `pip` | 3, 4 | the lamp at the top lit (bright green); clear but for the lamp |
| `elevation_0` to `elevation_8` | `4 + e`, 4 | the bead in the slot down the right of the bezel: 0 lowest, 4 level, 8 highest; clear but for the bead |
| `strip` | at `[832, 256]`, 88 x 22 | a brass plate with a plain black well `[4, 2, 80, 18]` for words |
| `strip_dim` | at `[832, 280]`, 88 x 22 | the same plate, dark |
| `socket` | 15, 4 (at `[960, 256]`) | the dial's seat with no compass in it: a dark bezel round an empty housing; clear outside the disc |

Every 64 x 64 frame is laid with its corner at the same place, so the dial's middle is 32 across and 32 down from
that corner. A needle keeps inside the glass (25.5 units from the middle), so it never covers the bezel, the lamp or
the bead.

## What the instrument is told

| Input | Kind | Meaning |
|---|---|---|
| `chosen` | yes or no | a destination is chosen on the chart (a game may also ask that a star compass is fitted and works) |
| `bearing` | 0 to 65535, a whole turn being 65536 | how far round the destination is from the ship's nose, measured in the ship's own level plane, to the right: 0 dead ahead, 16384 on the right beam, 32768 dead astern, 49152 on the left beam |
| `elevation` | -16384 to 16384, the same units | how far the destination is above (positive) or below that plane |
| `in_sight` | yes or no | the destination is in the sight: the ship faces it closely enough to start the drive |

With the direction to the destination in the ship's own axes (`x` to its right, `y` ahead, `z` up, as the layout's
`eye` has them), `bearing` is the angle of `(x, y)` from the `y` axis towards `x`, and `elevation` the angle of `z`
over the length of `(x, y)`. The sums should be whole-number ones, the same on every platform.

`in_sight` is the program's to decide. If it is "within 512 units (2.8 degrees) both ways", the lamp is lit exactly
when the needle is `needle_0` and the bead is `elevation_4`.

## Which frames, and in what order

    needle    = ((bearing + 512) >> 10) & 63
    place     = 4 + clamp((elevation + 512) >> 10, -4, 4)        (the shift rounds down, also below zero)

A needle frame is 1024 units (5.625 degrees) wide and `needle_0` covers 512 either side of dead ahead. A place of
the bead is 1024 units too: place 4 is level within 512, and the end places (0 and 8) stand for 3584 units
(19.7 degrees) or more, which is about where the view's upper and lower edge are (its half height is 21.6 degrees).

Laid in this order at the dial's place, entry 0 skipped:

1. `chosen`: `face`, then `elevation_<place>`, then `needle_<needle>`, then `pip` if `in_sight`.
2. not `chosen`: `face_dim`, then `needle_stowed`. Nothing else.

The plate is laid at a place of its own: `strip` when `chosen`, `strip_dim` when not, and the words in its well
(the well's corner is 4 across and 2 down from the plate's; the body font's first size, whose line is 16.5 units,
fits it). The well holds 80 units: the longest system name is 68.5 and `NO COURSE` is 78. Entry 14 is the colour of
the cockpit's message; entry 8 is the palette's dim text.

## How it reads

- **Ahead**: the needle stands straight up between the two green posts and the green lamp over it is lit.
- **To one side**: the needle (pale gold) leans that way. Turn towards the needle's point until it comes upright.
- **Astern**: from more than a quarter turn off (`needle_17` to `needle_47`) the needle is red and points down into
  the red arc. Either way round is as good when it points straight down.
- **Above or below**: the bead down the right side is green at the notch when the destination is level with the
  nose, yellow above or below it (pull up when the bead is high), and red at the ends of its slot.
- **No destination**: the dial is dark and the grey needle lies against its peg.

## Colours

(What follows in this section and the next two is the compass as it was drawn, kept for the engine's compass
dial; the sheet's `face` is now the clock's and its needles are one colour.)

The sheet names only steady entries of the palette (listed in `entries`): none of the two cycled runs (176 to 191),
none of 225 to 239 (which the cockpit's layout gives to the blinking lights, the glow and the sky) and none of the
toolkit's. The needle is of the `glow` ramp ahead and the `stop` ramp astern, the lamp and the level bead of `go`,
the bead off level is entry 224, the glass of `steel` and `ice`, the bezel and the plate of `glow`; the black line
round the needle and the well are entry 1.

## The record in the layout

The first of the layout's `dials` is now a gauge (the Ebb clock), as `tools/layouts.py` writes it from the cuts and
from `tools/places.py`:

```json
{
  "kind": "gauge", "at": [112, 386], "picture": "compass_sheet", "frame": [64, 64],
  "needles": {"count": 64, "columns": 16, "cut": [0, 0]},
  "face": [0, 256], "pip": [192, 256], "source": "ebb_days", "full": 40,
  "item": "star_compass",
  "plate": {"at": [100, 452], "cut": [832, 256], "cut_dim": [832, 280], "size": [88, 22], "text": [4, 2],
            "colour": 14, "dim_colour": 8, "format": "DAY {}/{full}"},
  "socket": [960, 256]
}
```

The record of the compass dial that the layout had before (the engine still reads it):

```json
{
  "kind": "compass", "at": [112, 386], "picture": "compass_sheet", "frame": [64, 64],
  "needles": {"count": 64, "columns": 16, "cut": [0, 0]},
  "face": [0, 256], "face_dim": [64, 256], "stowed": [128, 256], "pip": [192, 256],
  "elevations": {"count": 9, "cut": [256, 256], "step": 1024},
  "item": "star_compass",
  "plate": {"at": [100, 452], "cut": [832, 256], "cut_dim": [832, 280], "size": [88, 22], "text": [4, 2],
            "colour": 14, "dim_colour": 8, "idle": "NO COURSE"},
  "socket": [960, 256]
}
```

`cut` is where the first frame of a run is in the sheet, the others following to the right (the needles 16 to a
row). Like the lights and the bars, the compass is laid on the cockpit's picture, under the pages drawn over it.

The dial lies in a round seat of the painted panel left of the target's screen, 64 across at `[112, 386]`, with
the plate's well under it at `[100, 452]` and the two gauges' seats under that (`tools/cockpit_art.py` sinks them
where `tools/places.py` says, and `pictures.py` makes them plain black). `compass.py --sheet` shows the dials laid
there, with a place chosen and with no compass fitted.

## Checks

`tools/check_ledger_pictures.py --compass` (the test `long_ebb.compass_pictures`) reads the sheet and the cuts: the
size, the palette, the entries, that each needle frame points where its number says and keeps inside the glass, that
no needle frame is red, that the clock's face is red inside its rim at the days of the red zone and at no others,
that the bead climbs with its number and is level at place 4, that the
plate's well is plain black, and that the empty seat is a whole disc with no lamp or gate in it.
`tools/compass.py . --check` says whether the four files (the compass's two and the gauges' two) are what the script
writes.

## What the engine does with them (the compass dial)

The dial is the layout's `compass` kind; `tools/layouts.py` writes it into `layouts/cockpit.json` from the cuts
above. Each frame the engine works out three states and lays, in this order:

1. The ship has no star compass fitted and working (the `item`, `star_compass`): the empty seat only (below). No
   needle, bead, lamp or words.
2. A compass works and no system is chosen on the chart (or the chosen one is where the ship is): `face_dim`, then
   `needle_stowed`; the plate dim, with the words `NO COURSE`.
3. A compass works and a system is chosen: `face`, then the bead, then the needle, then (when the nose is on it)
   the `pip`; the plate lit, with the system's name.

The direction is that of the system's far-off body (the same FNV-1a of its lower-case name that `draw_scenery` and the
chart use), turned into the ship's frame by the camera of the fight:

- `needle = ((bearing + 512) >> 10) & 63`, `bearing` in 65536ths of a turn, 0 dead ahead, positive to the right;
- `place = 4 + clamp((elevation + 512) >> 10, -4, 4)`, `elevation` in 65536ths of a turn above the level plane;
- the lamp is lit when both `bearing` and `elevation` are within 512 of the nose;
- the draw order is face, bead, needle, pip, then the plate.

A compass in a flat original fight reads nothing: only the wide world has the whole-number camera the sums need.

### The empty seat and the gauges

- **The empty seat**, `socket`: a 64 x 64 frame at `[960, 256]` of `compass_sheet.png` (the cell after the plate's
  two), listed in `compass.cuts.json`: the bezel left dark on the dash and, inside it, the housing with its instrument
  taken out (its wall, four lugs with empty threads, the plug and two leads cut short). No glass, no ticks, no peg,
  no lamp. `tools/layouts.py` writes its cut into the layout as `socket` (`SOCKET_ART_EXISTS`), and the engine lays it
  alone when no star compass is fitted and working.
- **The plate under an empty seat** is `strip_dim` with no words: the engine has no other cut for it, and the dark
  plate with an empty well reads as a label with nothing to say. No blank plate is drawn.
- **The two gauge dials**, `pictures/gauge_sheet.png` (288 x 144, the shared palette, entry 0 clear, pixels units of
  the 960 x 540 cockpit) with `pictures/gauge.cuts.json`, drawn by `tools/compass.py` in the compass's style (the same
  brass bezel, dark glass, pale ticks and pale gold needle with a black line round it):
  - 24 needle frames of 36 x 36 at cell `(k % 8, k / 8)` for k = 0..23 (rows 0 to 2, from `[0, 0]`), the needle
    sweeping 270 degrees from the lowest left (k = 0, a reading of nothing) over the top to the lowest right (k = 23,
    the full reading); a needle keeps inside the glass (13.4 units from the middle);
  - the faces in row 3: `face_thrusters` at `[0, 108]`, with the rest tick, the band from green to amber and the
    four arrowheads under the hub, and `face_integrity` at `[36, 108]`, with a red zone over the first fifth (few parts left working),
    a green one over the last fifth and a bolted plate under the hub. Both dials turn the one run of needles;
  - the thrusters' dial reads the use of the maneuvering thrusters against 1000, the integrity dial the number of
    working fitted parts against 28, the number of sockets of the tug; the needle frame is
    `(reading * 46 + full) / (2 * full)`.
  The two dials sit at `gauge_speed` and `gauge_integrity` in `tools/places.py` (36 x 36 each), in round seats of the
  dials' panel. `tools/check_ledger_pictures.py --compass` reads the gauges' sheet too: every needle is at its cell,
  points where its number says and keeps inside the glass, and each face is a whole disc, clear round it.
