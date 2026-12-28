# The three stations

Three space stations, one a people, each larger than the ark and each with a bay the tug can dock in. They are
made as the ark is (`tools/ark_mk2.py`, `tools/bodies3d.md`, `tools/bodies_pair.md`): a shape in code, a model of the
set `bodies`, hit boxes that follow the shape, a dock, lamps. **The game places them:** each is the second body of
its people's system (`scenery.second.places.lectern`, `.anvil`, `.shepherd` of `content/cockpit.json`, as Harbour's
is the ark), in the fight's own space, solid, with its boxes, its dock, its pull and a mark on the radar. Their data
is `content/stations.json` (what `tools/bodies3d.py` writes; the cockpit's `second` is the same keys, staged in
`tools/scenery_next.json`).

| | Lectern | Anvil | Shepherd |
|---|---|---|---|
| People | Vellid | Orrow | Sesh |
| What | the great lantern, an archive | the forge | the riding station, on the comet |
| Model | `models/lectern_station.glb` | `models/anvil_station.glb` | `models/shepherd_station.glb` |
| `body_radius` (the model's unit) | 33,500 | 59,000 | 25,000 |
| Size across, high, along the spine | 40,456 x 39,530 x 64,320 | 20,804 x 23,418 x 112,690 | 45,634 x 44,800 x 45,650 |
| Longest, in tug lengths (1,040) and at 24 units a metre | 62; 2.7 km | 108; 4.7 km | 44; 1.9 km |
| Triangles, colours | 1,750, 13 | 15,286, 21 | 740, 18 |
| Hit boxes | 61 | 64 | 63 |
| Share of its surface in a box | 0.993 | 0.933 | 0.941 |
| Lamps | 30 | 53 | 26 |
| Dock mark (x, y, z) | 14,070, -6,200, -28 | 9,062, -14,744, -28 | 6,262, -248, -28 |

The ark is 31,050 units long (thirty tugs), so the stations are 1.5 to 3.6 times her length. They were 3.5 to 7.7 times
until 2026-12-06, when the owner asked for them about 100,000 units from where the tug arrives (they were 240,000
to 280,000 off): each is the earlier station made smaller by the same ratio as its distance, so that it looks as large
in the window as it did (the tug bay, the boom and the arms keep their size, which is the tug's). The sizes are this
script's choice within what was asked (larger than the ark): the forge is the largest (its details are kept small and many, so that it reads so: a lit window is 100 units wide),
since the Orrow's is the heavy industry of the three; the great lantern is tall and slight; the Sesh's station is
the smallest and the lightest, "light and quick", and is mostly hoop and line.

## Rebuild

From `games/long_ebb/` (no Blender):

    python3 tools/stations.py                      # prints each one's size, triangles, boxes, coverage and dock
    python3 tools/bodies3d.py .                    # models/<name>_station.glb with the other bodies, content/stations.json
    python3 tools/fight_tables.py                  # models/ships.json: their meshes for the ship viewer
    python3 tools/check_models.py                  # the bodies' checks, then the stations'
    python3 tools/models_ledger.py                 # ledger/models.toml
    python3 tools/preview_stations.py . OUT_DIR    # pictures to look at (below)

`tools/stations.py` has the shapes and needs numpy only; the works on Anvil's deck are drawn from fixed seeds, so every run is the same (`tools/anvil_station.py` has that station's shape, `tools/forge_textures.py` its two textures). The same builder serves the
model, the ship viewer's mesh and Anvil's page of the system view (`tools/systems.py`, `forge_station`), so the
three show the same forge.

## What each looks like

Each is a thing of space: a spine with rings, spokes, panels and lines about it, or at Anvil one long iron body. None stands on ground,
none is a ship, and nothing of any of them is laid out as a face (no pair of lit openings over a third, and
what repeats round a spine repeats in threes, fours, sixes or sevens all the way round).

- **Lectern, the great lantern.** The story's "one great lantern close by" ("three bulbs"), as a station: a mast
  with three bulbs of paper on it, one on another, ribbed and capped, which are sunlit paper by day and lit from
  inside by night. The first bulb has one lit belt, the second two, the third three: clause one, clause two,
  clause three. Round the middle bulb is the necklace, a hoop on four spokes with twelve archive cells on it, each
  a small lantern with a lit band. A lamp on a pole at the top (the kite's "lantern on a pole at the bow"), a cap
  and four creased vanes of paper at the foot (the kite's creased wings).
- **Anvil, the forge.** An orbital factory on one long iron foundation: a smith's anvil drawn out to a carrier's
  length, flat underneath, with a horn that overhangs a narrow waist and a spread foot at its after end, and a
  heel at the other. The deck is crowded with the works, boxes of many sizes against and on one another, sooted
  and here and there rusted, set down without a plan; pipes, sheds and cargo pods stand between them, and
  the horn's deck is left open for loading. Radiators with rounded corners, their fins hot at the foot, are let into
  both sides (four a side) and stand among the works (six). Two bays are let into each side; the tug's is the
  after one on the right, under the painted sign. It has no mast, no crane, no bridge and no engine.
  `anvil_station.py` gives the places smoke leaves it (`vents`), which the page draws. The textures `forge_iron`
  and `forge_works` lay plates, slots and small lit windows on it where the player has surface detail on; without
  them its plain colours carry the look.
- **Shepherd, the riding station.** The riding-ring's three hoops, set on a mast and each smaller towards the
  comet, three spokes of line to each. Seven tents round the outer hoop, lit from inside by night, a bead of light
  on each peak and lamps round the hoop between them. Two battened sails in a V above the hoops (the skiff's), a
  lamp at the masthead, the wake line's coil at the mast's foot. From the last hoop four tethers go straight down
  to grapnels, each set in a block of the comet's ice: **the tethers' ends are where it holds the comet**, so it
  is to be placed with its -y (the body's frame, below) towards the comet and the four blocks at the comet's
  ground.

Lectern's world model already has a great lantern of three bulbs built beside it and Shepherd's comet has a
riding-ring round it (`tools/bodies3d.md`); those are far-off parts of the worlds' own models and are left as
they were. Whether they stay once the stations stand in the fight's space is for whoever places them.

## The model

As every model of the set `bodies` (`tools/bodies3d.md`): 1 unit is `body_radius` units of the fight, nothing lies
further than 1 from the origin, each material is a run of palette entries of the place's own ramps, a lamp is of
one colour and glows. The axes are the ships' and the ark's: +y up, +z along the spine, so +x is the station's
left. The origin is on the spine. Under 2,000 triangles each, but Anvil's under 16,000 (`FORGE_LIMIT`). Paper and tent cloth are runs whose night colour is
a lamp's: lit paper by day, a lantern by night. The forge's fire (its radiators' fins and heat, its windows) is
of plain colours and does not glow, since the game's glow about so many faces would hide the station; the lamps along
its deck's edge and round its dock glow.

For the ship viewer the same files are meshes 19, 20 and 21 of the player's set (`models/ships.json`,
`tools/fight_tables.py`), at a scale of 1,000 as the ark is (a set's list takes no more), so far smaller than
their own size; the viewer brings each as near as it is large.

## The record (`content/stations.json`)

By the name of its system in lower case, each station has the keys a place's second body has
(`scenery.second.places.<place>`, `tools/bodies_pair.md`) where they are known, and four of its own:

| Key | Meaning |
|---|---|
| `model` | its mesh's name in the set `bodies` |
| `body_radius` | the model's unit in the fight's units, as the ark's 17,000 |
| `place` | `[right, above, towards]` from the world's middle, as a second body's (below: "Where each lies") |
| `axis`, `turned` | how it is turned (below) |
| `size` | how large it is in the fight's units: across (the body's x), high (z) and along its spine (y). Not a key of a second body |
| `light` | the way to the place's sun as a ship that faces the world sees it, the world's own |
| `turn_seconds` | 0: it lies still, as the ark does (its boxes do not turn) |
| `body_mass` | its pull on a ship: a guess (below) |
| `hull_unit` | 16: **the numbers of `hull` are in units of sixteen of the fight's units**; the game reads it (a key of a second body, 1 to 64, 1 if left out, boxes within 262,144 units of the middle) |
| `hull` | its hit boxes, in the form the ark's have (`from`, `size`, and `turn` where a box is rolled), in the body's frame |
| `bay` | the tug bay: low and high of x, of y and of z, in the body's frame and the fight's units. Not a key of a second body |
| `dock` | where the tug docks, with the ark's keys and terms, in the fight's units |
| `lamps` | each lamp's middle and size, `[x, y, z, size]`, in the body's frame and the fight's units. Not a key of a second body |

The body's frame is the ark's: x to the station's right, y along its spine, z up (the model's -x, z and y).

A station is drawn as a model only. The dock's `docked` is what the
console says on docking there ("Docked at the great lantern."); a dock without it says the pack's `docked` word.

### Why `hull_unit`

A hit box's numbers are held in 16 bits (`from` -32,768 to 32,767, `size` to 32,767), and the ark, 31,050 long,
just fits. A station was up to 240,000 units long (112,690 now), so its boxes are written in units of sixteen: the largest number
is then 12,344 and the list reads through the game's own reader of boxes as it stands. The game's `hull_unit` (an
optional key of a second body, 1 to 64, 1 if left out: the ark's boxes are as they were) multiplies each box's
corner and size when the shape is made (`shape_parts::unit` in `games/wide/combat/contact.h`, `scenery_spec::hull_unit`);
the boxes stay 16-bit in memory and the pack is refused if a box reaches more than 262,144 units from the body's
middle. Everything but `hull` is in the fight's own units. The bay's walls, the cradle and the boom are on whole multiples of sixteen, so nothing
of the bay is lost to the rounding; the other boxes are rounded to the nearest sixteen (under a thousandth of a
station's length).

### The boxes

Every solid part is made by a call that adds its box with it (`stations.py`: `ring`, `spoke`, `slat`, `prism`,
`squares`, `hbox`, `cradle`; `solid` in `anvil_station.py`), so the boxes follow the shape. A box is square to the station or rolled about the
spine's way; no other turn is used, as with the ark. A hoop is a box for each of its straight pieces; a round
thing on the spine is two squares, one turned an eighth, or four slabs through the spine for an eight-sided one.
Left out: the battens of the Sesh's sails (the sail's box holds them), the grapnels' hooks, the lamps, and on Anvil's
deck the pipes and the small sheds along the edge. A tent's
box holds its lower two thirds. `check_models.py` asks that at least 0.9 of each one's surface is in a box, that
no box is in the bay or in the way into it, and that every number is in the 16-bit range.

### The dock

Lectern's and Shepherd's stations have a cradle on a boom straight out to the right, with the tug bay in its outer face, open outward:
2,000 deep, 912 wide (along the spine) and 800 high (the tug is 1,040 x 430 x 373
and lies in it nose inward; the ark has no bay, the tug lies alongside her airlock). Two arms at the mouth, a lamp at each one's root and tip, four lamps at the mouth's
corners, two on the back wall and a beacon over the mouth. The mark is worked out in `stations.py`, `dock()`:
the tug's middle where its boxes are as far from the back wall as from the mouth and from
the floor as from the roof, turned a quarter to the left of the station's own attitude, with the ark's
`tolerance`, `approach`, `speed`, `lined` and `hold`. The tug comes in from the station's right, along the boom's
line, between the arms. The way in is clear of every box for 24,000 units out from the mouth (a test and
`check_models.py` hold it):

| | Where the boom is | What is nearest the way in |
|---|---|---|
| Lectern | between the first bulb and the second | the necklace's cells, 16,600 units forward of the cradle |
| Shepherd | between the first hoop and the second | the two hoops, 6,400 and 6,600 units from the cradle along the spine |

**Anvil's dock is flush in a wall** (`Station.alongside`, `berth` in `anvil_station.py`): a round hatch with a painted ring
and four lamps, low in the back wall of the after bay on the right. Nothing stands out of the wall. The bay is 3,984
deep, 8,832 along the spine and 7,072 high. The tug lies along the back wall as it lies at the ark: its nose along the
spine (to the heel), its left side the ark's `DOCK_GAP` (170) off the wall and its underside as far off the floor, the
middle of its crew door at the hatch, turned as the station is. It comes along the station's right side and goes in
sideways by its thruster (`flown_along_its_side_and_in_sideways_the_tug_docks_at_anvils_back_wall`).

### Where each lies

Chosen with pictures of the arrival (`EBB_COCKPIT_SHOTS` and the cockpit tests): the whole station inside the
cockpit's window (which is 45 degrees to each side of the tug's heading and 22 above and below it, the way the
bodies are drawn), clear of the system's world and sun, with its right side, where the boom and the bay are,
turned toward the tug in part. A station's size is its distance times about 0.64 to 0.92 of the ark's ratio (the ark is
31,050 long at 38,021 off), so each stays whole in the window; they are 100,000 units off, but Anvil's 82,000 (below). The tug's top speed is 9
units a frame and 15 frames a second (135 units a second) at a pace of 100, so a flight to the middle is about 12
minutes (it was 26 to 30); the game's pace of 200 makes it about five minutes, and the fast setting
(`ship_speed_percent` 1150, not shipped) 27.5 seconds (`speed_report.md`); the hull's near corner is 55,000 to 80,000
units off.

| | Lectern | Anvil | Shepherd |
|---|---|---|---|
| Middle from where the tug arrives | 100,000 units | 82,337 | 100,000 |
| Direction | 31.4 degrees left, 3.0 up | 32.1 right, 5.9 up | 29.4 right, 1.8 down |
| `place` | -148657, 15566, -82887 | 127085, 19833, -52828 | 76683, -24491, -133084 |
| `axis`, `turned` | -480 -572 665, 16657 | -201 932 301, 20000 | -39 963 267, 3987 |
| Light | the system's own (the world's) | | |

`place` is worked out from the distance and direction by `second_body_at`'s rule backwards (the game halves it,
`world_distance` over the second bodies' `place_distance`); the direction from the tug is the one the stations had before they were brought in
(from 240,000 to 280,000 units off), so the yaw and pitch above are as they were, but for Anvil's. **Anvil's is nearer:** its dock is 68,000 units from the
arrival, 1.85 times as far as the ark's (36,812; it is to be no more than twice), and its nearest part 28,400 (the ark's: 26,000). It is turned 12 degrees
further horn-on than it was at 104,000, so that all of it stays in the window at that distance (from 6.4 to 44 degrees right, 21 up and down) and clear of its world. `axis` is where the model's +y (the station's up) points as a level ship that faces
the world sees it, and `turned` turns the station about it (its spine faces the tug at 0).

### The mass

`body_mass` gives the tug at its arrival the pull the ark gives it there, 0.0020 fine units a frame a frame: the
ark's 5,650,000 times the square of how much farther the station's middle is from the arrival than hers (38,021).
39,080,000 for Lectern and Shepherd and 26,500,000 for Anvil (the mass is as the square of the distance; it was 306,400,000, 264,200,000 and 225,100,000 at 280,000, 260,000 and 240,000). At each station's tug bay (a third of the radius from
the middle) the pull is under what the ark pulls with at her hull (0.010), so a docked tug stays docked
(a test holds both).

## Pictures to look at

`python3 tools/preview_stations.py . OUT_DIR` reads the shipped files and writes, for each station,
`station_<name>_views.png` (the whole station four ways, by day and from its night side),
`station_<name>_boxes.png` (its hit boxes in outline over it) and `station_<name>_dock.png` (its dock from 6,000
units off, six of the tug's lengths, with a box of the tug's size at the mark; and the same with the boxes in
outline). It draws as the game's software painter does. None is shipped.

## Tests

- `long_ebb_cockpit.the_three_stations_are_larger_than_the_ark_and_each_has_boxes_and_a_bay`: the record; each
  one's size; its boxes read by the game's reader of boxes and made a shape by the fight's own code, which a probe
  touches on the spine, on a hoop near the end of one of its straight pieces and on the boom, and does not touch
  inside the hoop or to the station's left of the boom; the tug at the mark touches no box, moved by more than
  its room it is in a wall, and the way out is clear.
- `long_ebb_cockpit.the_packs_bodies_load_through_the_games_glTF_reader`: the three files
  with the set's others.
- `long_ebb_cockpit.the_pack_places_a_station_at_each_peoples_system_and_keys_the_ark_to_harbour`: the pack's
  record is the station's, where each lies, one second body a system and Harbour's ark unchanged;
  `a_stations_boxes_in_units_of_sixteen_hold_its_hull_and_leave_its_bay_open`: the boxes as the game makes them
  and each bay (the clearance of the dock of all three); `flown_at_a_station_the_tug_rests_on_its_hull_and_is_never_in_a_box`;
  `flown_in_from_its_right_the_tug_docks_in_the_bay_of_shepherds_station`: a flight into the bay, told "docked";
  `the_radar_marks_a_station_as_a_dot_at_the_rim_and_as_a_ship_once_in_range`;
  `a_station_pulls_the_tug_at_arrival_as_the_ark_does_and_gently_at_its_bay`. `wide_hull`: the unit of boxes.
- `long_ebb_extras.the_viewer_shows_the_ten_ships_the_ark_and_the_three_stations...`: each in the ship viewer.

## Not done

- No page of the system view but Anvil's shows its station.
- The tug does not meet a station in a fight with ships yet (the arena tests are the ark's); its boxes are held
  the way hers are.
- Nothing is done with a docked tug but the console's words, as at the ark.
