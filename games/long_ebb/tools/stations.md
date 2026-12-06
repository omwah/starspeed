# The three stations

Three space stations, one a people, each larger than the ark and each with a bay the tug can dock in. They are
made as the ark is (`tools/ark.py`, `tools/bodies3d.md`, `tools/bodies_pair.md`): a shape in code, a model of the
set `bodies`, hit boxes that follow the shape, a dock, lamps. **The game does not place them yet.** Their data is
in `content/stations.json`, which nothing reads; this note is for whoever places them in the fight's space.

| | Lectern | Anvil | Shepherd |
|---|---|---|---|
| People | Vellid | Orrow | Sesh |
| What | the great lantern, an archive | the forge | the riding station, on the comet |
| Model | `models/lectern_station.glb` | `models/anvil_station.glb` | `models/shepherd_station.glb` |
| `body_radius` (the model's unit) | 93,750 | 125,000 | 60,000 |
| Size across, high, along the spine | 110,625 x 110,625 x 180,000 | 134,844 x 141,264 x 240,000 | 109,522 x 107,520 x 109,560 |
| Longest, in tug lengths (1,040) and at 24 units a metre | 173; 7.5 km | 231; 10 km | 105; 4.6 km |
| Triangles, colours | 1,750, 13 | 1,564, 12 | 740, 18 |
| Hit boxes | 61 | 55 | 63 |
| Share of its surface in a box | 0.993 | 0.987 | 0.941 |
| Lamps | 30 | 44 | 26 |
| Dock mark (x, y, z) | 33,958, -17,336, -28 | 40,518, 87,496, -28 | 10,822, -600, -28 |

The ark is 31,050 units long (thirty tugs), so the stations are 3.5 to 7.7 times her length. The sizes are this
script's choice within what was asked (larger than the ark, a few to ten kilometres): the forge is the largest,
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

`tools/stations.py` has the shapes and needs numpy only; nothing in it is random. The same builder serves the
model, the ship viewer's mesh and Anvil's page of the system view (`tools/systems.py`, `forge_station`), so the
three show the same forge.

## What each looks like

Each is a thing of space: a spine with rings, spokes, panels, tanks and lines about it. None stands on ground,
none is a building, and nothing of any of them is laid out as a face (no pair of lit openings over a third, and
what repeats round a spine repeats in threes, fours, sixes or sevens all the way round).

- **Lectern, the great lantern.** The story's "one great lantern close by" ("three bulbs"), as a station: a mast
  with three bulbs of paper on it, one on another, ribbed and capped, which are sunlit paper by day and lit from
  inside by night. The first bulb has one lit belt, the second two, the third three: clause one, clause two,
  clause three. Round the middle bulb is the necklace, a hoop on four spokes with twelve archive cells on it, each
  a small lantern with a lit band. A lamp on a pole at the top (the kite's "lantern on a pole at the bow"), a cap
  and four creased vanes of paper at the foot (the kite's creased wings).
- **Anvil, the forge.** An eight-sided hooped shaft (the hammer's is hooped and eight-sided). Amidships the
  crucible, with a belt of heat right round it. Round the crucible the great ring on three spokes, forge lamps on
  its rim (some out), and at each spoke's end a hearth: a short drum whose mouth is open aft and lit from the fire
  inside. Aft, six radiator panels with the heat showing along their roots, three stacks, and the furnace's open
  bell with the fire in it. Forward, four ore tanks about the shaft and the forged head across the bow, its sides
  hot and cold by turns. `stations.py` gives the six places smoke leaves it (`vents`), which the page draws.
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
left. The origin is on the spine. Under 2,000 triangles each. Paper and tent cloth are runs whose night colour is
a lamp's: lit paper by day, a lantern by night. The forge's wide faces of fire (the crucible's belt, the hearths' and
the bell's mouths, the radiators' roots) are of one colour and do not glow, since the game's glow about so wide a face
would hide the station; its small lamps glow.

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
| `size` | how large it is in the fight's units: across (the body's x), high (z) and along its spine (y). Not a key of a second body |
| `light` | the way to the place's sun as a ship that faces the world sees it, the world's own |
| `turn_seconds` | 0: it lies still, as the ark does (its boxes do not turn) |
| `body_mass` | its pull on a ship: a guess (below) |
| `hull_unit` | 16: **the numbers of `hull` are in units of sixteen of the fight's units.** Not a key of a second body |
| `hull` | its hit boxes, in the form the ark's have (`from`, `size`, and `turn` where a box is rolled), in the body's frame |
| `bay` | the tug bay: low and high of x, of y and of z, in the body's frame and the fight's units. Not a key of a second body |
| `dock` | where the tug docks, with the ark's keys and terms, in the fight's units |
| `lamps` | each lamp's middle and size, `[x, y, z, size]`, in the body's frame and the fight's units. Not a key of a second body |

The body's frame is the ark's: x to the station's right, y along its spine, z up (the model's -x, z and y).

Not given, because they are the placing's to choose: `place` (where it lies from its world), `axis` and `turned`
(how it is turned), and `picture` (a second body's disc; none was made).

### Why `hull_unit`

A hit box's numbers are held in 16 bits (`from` -32,768 to 32,767, `size` to 32,767), and the ark, 31,050 long,
just fits. A station is up to 240,000 units long, so its boxes are written in units of sixteen: the largest number
is then 12,344 and the list reads through the game's own reader of boxes as it stands (a test does so). **The
game has no key for this yet.** To use the boxes, the reading of a second body needs a scale for its `hull` (each
box's corner and size times 16 before, or as, the shape is made), or wider box numbers. Everything but `hull` is
in the fight's own units. The bay's walls, the cradle and the boom are on whole multiples of sixteen, so nothing
of the bay is lost to the rounding; the other boxes are rounded to the nearest sixteen (under a thousandth of a
station's length).

### The boxes

Every solid part is made by a call that adds its box with it (`stations.py`: `ring`, `spoke`, `slat`, `prism`,
`squares`, `hbox`, `cradle`), so the boxes follow the shape. A box is square to the station or rolled about the
spine's way; no other turn is used, as with the ark. A hoop is a box for each of its straight pieces; a round
thing on the spine is two squares, one turned an eighth, or four slabs through the spine for an eight-sided one.
Left out: the battens of the Sesh's sails (the sail's box holds them), the grapnels' hooks, the lamps. A tent's
box holds its lower two thirds. `check_models.py` asks that at least 0.9 of each one's surface is in a box, that
no box is in the bay or in the way into it, and that every number is in the 16-bit range.

### The dock

Each station has a cradle on a boom straight out to its right, with the tug bay in its outer face, open outward:
2,000 deep, 912 wide (along the spine) and 800 high (the ark's is 2,000 x 900 x 800; the tug is 1,040 x 430 x 373
and lies in it nose inward). Two arms at the mouth, a lamp at each one's root and tip, four lamps at the mouth's
corners, two on the back wall and a beacon over the mouth. The mark and the terms are worked out as the ark's are
(`ark.py`, `dock()`): the tug's middle where its boxes are as far from the back wall as from the mouth and from
the floor as from the roof, turned a quarter to the left of the station's own attitude, with the ark's
`tolerance`, `approach`, `speed`, `lined` and `hold`. The tug comes in from the station's right, along the boom's
line, between the arms. The way in is clear of every box for 24,000 units out from the mouth (a test and
`check_models.py` hold it):

| | Where the boom is | What is nearest the way in |
|---|---|---|
| Lectern | between the first bulb and the second | the necklace's cells, 16,600 units forward of the cradle |
| Anvil | between the ore tanks and the head | the head, 5,900 units forward of the cradle |
| Shepherd | between the first hoop and the second | the two hoops, 6,400 and 6,600 units from the cradle along the spine |

### The mass

`body_mass` is a guess and was not tried in a fight: the ark's 5,650,000 times the cube of how much longer the
station is than the ark, halved for one that is mostly spars, paper or cloth. Anvil's comes out over the key's
range and is set to its top, 2,147,483,647. Whoever places a station should set its pull by how the tug flies
near it (`tools/combat_feel.md`), as the ark's was.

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
- `long_ebb_cockpit.the_packs_nineteen_bodies_load_through_the_games_glTF_reader_within_budget`: the three files
  with the set's others.
- `long_ebb_extras.the_viewer_shows_the_ten_ships_the_ark_and_the_three_stations...`: each in the ship viewer.

## Not done

- Nothing places a station: no `scenery.second` entry, no radar mark, no pull, no docking at one. The game has one
  second body a place, and Harbour's is the ark.
- `hull_unit` is not read by the game (above).
- No disc picture was made for any of them, and no page of the system view but Anvil's shows its station.
- The stations were looked at in the ship viewer and in `preview_stations.py`'s pictures, not in a fight.
