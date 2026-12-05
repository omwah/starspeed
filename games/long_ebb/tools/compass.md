# The star compass: its pictures and how to show them

The tug's cockpit is to have a star compass: a dial whose needle points at the system chosen on the chart, so that
the pilot can turn the ship to face it before the drive. This page is what the pictures are and what a program needs
to show them. The pictures are made (`tools/compass.py`, see [pictures.md](pictures.md)); the engine draws them through a `compass` dial of the layout record (see `docs/modding/experimental/layouts-cockpit.md`, "Dials"), which the redesigned console's layout (`tools/cockpit_next.json`) has and the live layout does not yet.

## What the cockpit can draw today

The cockpit's layout (`layouts/cockpit.json`) places the view, the radar, the target's display, the hull bar, the
message, the gun's meter, the missiles' crosses, the throttle's and the tank's pieces (cut from the cockpit's own
picture and slid), the lights (rectangles painted in one of four colours) and the bars (rectangles filled from one
end). None of these turns a needle or shows one of several pictures by a number, so the compass needs a new kind of
instrument. It is a small one: every part of the compass is a frame cut from one sheet and laid at one fixed place,
and which frame is a whole number worked out from the ship's attitude. Nothing is turned or scaled as it is drawn.

## The files

(The two gauges' files, `pictures/gauge_sheet.png` and `pictures/gauge.cuts.json`, are described under "The empty
seat and the gauges" below.)

- `pictures/compass_sheet.png`: 1024 x 320, 8 bits to a pixel on the shared palette, entry 0 clear. Its pixels are
  units of the 960 x 540 cockpit.
- `pictures/compass.cuts.json`: every frame by name as `[x, y, width, height]` (`cuts`), with `frame` (`[64, 64]`),
  `needles` (64), `astern` (the first and last needle frame in the warning colour), `elevations` (9), `level` (4),
  the plate's `size` and `well`, and `entries` (every palette entry the sheet names).

The sheet is a grid of 64 x 64 cells, 16 to a row:

| Cut | Cell (column, row) | What it is |
|---|---|---|
| `needle_0` to `needle_63` | `k % 16`, `k / 16` (rows 0 to 3) | the needle and its hub, `k` 64ths of a turn clockwise from straight up; clear round it |
| `face` | 0, 4 | the dial lit: brass bezel, dark glass, ticks, the green gate at the top, the red arc of the half astern, the lamp's seat (dark), the bead's slot (empty); clear outside the disc |
| `face_dim` | 1, 4 | the dial with no destination: everything dark, and a peg for the needle to lie against |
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

The sheet names only steady entries of the palette (listed in `entries`): none of the two cycled runs (176 to 191),
none of 225 to 239 (which the cockpit's layout gives to the blinking lights, the glow and the sky) and none of the
toolkit's. The needle is of the `glow` ramp ahead and the `stop` ramp astern, the lamp and the level bead of `go`,
the bead off level is entry 224, the glass of `steel` and `ice`, the bezel and the plate of `glow`; the black line
round the needle and the well are entry 1.

## A record for the layout (a proposal)

The cockpit's layout has no key for this yet. One that says all a program needs:

```json
"compass": {
  "picture": "compass_sheet",
  "at": [789, 382],
  "frame": [64, 64],
  "needles": {"count": 64, "columns": 16, "cut": [0, 0]},
  "face": [0, 256], "face_dim": [64, 256], "stowed": [128, 256], "pip": [192, 256],
  "elevations": {"count": 9, "cut": [256, 256], "step": 1024},
  "strip": {"at": [777, 448], "cut": [832, 256], "cut_dim": [832, 280], "size": [88, 22],
            "text": [4, 2], "colour": 14, "dim_colour": 8}
}
```

`cut` is where the first frame of a run is in the sheet, the others following to the right (the needles 16 to a
row). The frames and the two sums above are what is fixed; the keys' names are free. Like the lights and the bars,
the compass belongs on the cockpit's picture, under the pages drawn over it.

The places in the example are where the dial and the plate fit the cockpit's picture as it is: the dial between
the stick and the lance's meter, over three lamps and switches that are scenery, the plate under it over the striped
tape. The picture has no seat sunk for them; `compass.py --sheet` shows the two laid there. A seat would be made in
`tools/cockpit_art.py` and listed in `tools/places.py`.

## Checks

`tools/check_ledger_pictures.py --compass` (the test `long_ebb.compass_pictures`) reads the sheet and the cuts: the
size, the palette, the entries, that each needle frame points where its number says and keeps inside the glass, that
the frames astern and no others are red, that the bead climbs with its number and is level at place 4, that the
plate's well is plain black, and that the empty seat is a whole disc with no lamp or gate in it.
`tools/compass.py . --check` says whether the four files (the compass's two and the gauges' two) are what the script
writes.

## What the engine does with them (the compass dial)

The dial is the layout's `compass` kind; `tools/layouts.py` writes it into `tools/cockpit_next.json` from the cuts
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
  - the faces in row 3: `face_speed` at `[0, 108]`, with a red zone over the last tenth of the sweep and two chevrons
    under the hub, and `face_integrity` at `[36, 108]`, with a red zone over the first fifth (few parts left working),
    a green one over the last fifth and a bolted plate under the hub. Both dials turn the one run of needles;
  - the speed dial reads the tug's speed against 80 (20 a working cell, four cells), the integrity dial the number of
    working fitted parts against 28, the number of sockets of the tug; the needle frame is
    `(reading * 46 + full) / (2 * full)`.
  The two dials sit at `gauge_speed` and `gauge_integrity` in `tools/places.py` (36 x 36 each), in round seats of the
  dials' panel. `tools/check_ledger_pictures.py --compass` reads the gauges' sheet too: every needle is at its cell,
  points where its number says and keeps inside the glass, and each face is a whole disc, clear round it.
