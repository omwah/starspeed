# A world and its sun: two bodies in the cockpit's window

The tug arrives at a place people live at or come to, not at a star. So the cockpit's window is to show two bodies
in every system: the system's **world**, large and lit (a moon, a world, a comet, and at Harbour the ark, which is
all Harbour has), and the system's **sun**, small and far off on the side the world's light comes from.

**The game draws both discs now** (`content/cockpit.json` has the `world` and `sun` entries below, and the code of
"What the code has to change" is written: the sun's direction is `screens::sun_direction`, in whole numbers from a
table of the sines of the whole degrees, with the long double rule as the test's reference: its largest error over the
tests' sweep is 0.03 of a pixel at the window's 832; `tests/unit/scenery_view_test.cpp`, suite `scenery_pair`). This
file is the contract: the pack's data, the rule for the sun's direction, the sizes, the order, the fade, and what it
costs. Where the code goes beyond it: `sun.folder`, `sun.body_radius` and `sun.offset_degrees` are needed when `sun`
is given; the window is 3/4 as high as the engine's pixels are wide, so a sun above or below the world is 3/4 of
`focal / 2 * tan(offset)` away on the screen; and where the pack has no `directions` the sun's radius is the world's
fixed radius in the ratio of the two body radii. At the end are the choices that were made where the pack's story says nothing, for the owner to
change.

## What there is

| What | Files | Made by | Notes |
|---|---|---|---|
| The worlds' discs | `pictures/bodies/<place>.png` (334 x 334), `pictures/bodies/bodies.cuts.json` | `tools/bodies.py` | the world alone, lit from exactly the left; the game draws these today. `tools/pictures.md` |
| The suns' discs | `pictures/suns/<place>.png` (114 x 114), `pictures/suns/suns.cuts.json` | `tools/suns.py` | limb-darkened, with a solid corona; drawn by the game. `tools/pictures.md` |
| The worlds' models | `models/ark.glb`, `margin`, `lectern`, `anvil`, `slag`, `shepherd` with `shepherd_tail`, `lowwater` | `tools/bodies3d.py` (the ark's shape: `tools/ark.py`) | no sun in any of them; drawn by the game when `scenery.models` is on (it is off). `tools/bodies3d.md` |
| The suns' models | `models/<place>_sun.glb` (seven, 320 triangles each) | `tools/bodies3d.py` | a ball in the sun's ramp, no corona; drawn by the game when `scenery.models` is on (it is off) |
| The keys below, written out | `tools/scenery_next.json` | `tools/bodies3d.py` | to be copied into `content/cockpit.json`; `check_models.py` holds it to what the script writes |
| The preview | `python3 tools/preview_pair.py . <a picture>` | | the seven arrivals as this contract places them, and the ark's model through a turn; not shipped |

## The pack's data

`content/cockpit.json`, `scenery`, keeps every key it has (`folder`, `radius`, `dx`, `dy`, `directions`, `distances`,
`fade`) and gains two objects, both optional. A pack without them is drawn as today.

```json
"scenery": {
 "folder": "bodies", "radius": 84, "dx": 250, "dy": -30,
 "directions": [[300, 1000, -40], [-250, 1000, 30], [120, 1000, 100], [-60, 1000, -80],
                [380, 1000, 60], [-340, 1000, -30], [0, 1000, 20], [200, 1000, -100]],
 "distances": {"body_radius": 5000, "resting": 50000, "arrival": 400000, "departure": 400000},
 "fade": true,
 "world": {"folder": "bodies", "body_radius": 5000, "light": [-1, 0]},
 "sun": {"folder": "suns", "body_radius": 1700, "offset_degrees": 25, "offsets": {"anvil": 21}, "turn_seconds": 900}
}
```

| Key | Meaning |
|---|---|
| `world` | the system's main body. Left out: the keys `scenery` has today stand for it |
| `world.folder` | where its picture is: `pictures/<folder>/<the system's name in lower case>.png`. Left out: `scenery.folder` |
| `world.body_radius` | its radius in world units, 1 to 16777216. Left out: `distances.body_radius` |
| `world.light` | `[x, y]`: the way from the world to its sun **on the world's picture**, x to the right and y down, whole numbers from -32768 to 32767, not both zero; only the direction counts. `[-1, 0]` is "the lit limb is the left one", which is what all seven pictures are (`pictures/bodies/bodies.cuts.json` says the same). Left out: `[-1, 0]` |
| `sun` | the system's sun. Left out: no sun is drawn |
| `sun.folder` | where its picture is, found as the world's is. A system with no such picture has no sun |
| `sun.body_radius` | its radius in world units, 1 to 16777216, at the **same distance** as the world |
| `sun.offset_degrees` | how far the sun stands from the world in the sky, whole degrees from 1 to 89 |
| `sun.offsets` | optional: a system's own number of degrees, by its name in lower case |
| `sun.turn_seconds` | for the sun's model only (below): how long one turn takes, 0 to 86400; 0 or left out: it does not turn |

A key that is not named, a value of the wrong kind or out of range stops the launcher, naming the file and the place
in it, as the other keys of `scenery` do. Neither object checks that a picture exists.

### The directions

**The world's** is what the game has today: one of `directions` by the FNV-1a sum of the system's name in lower
case (`campaign::scenery_direction`), in the world's axes (x across, y ahead of a ship at heading 0, z up). The star
compass goes on pointing at it. Call it `d`, made of length 1.

**The sun's** is worked out from it once, where the world's is chosen (`campaign_screens.cpp`, where `a.scenery` is
set), and is then fixed in the world as `d` is:

    up    = (0, 0, 1)
    right = d x up, made of length 1          ((1, 0, 0) if d is straight up or down)
    above = right x d
    side  = light.x * right - light.y * above, made of length 1     (light is world.light, made of length 1)
    s     = cos(offset) * d + sin(offset) * side

`right` and `above` are the ship's right and up when it is level and faces the world, so `side` is the way the
picture's light comes from, carried into the sky, and the sun stands `offset` degrees from the world on its lit side.
With `[-1, 0]` this is `s = cos(offset) * d - sin(offset) * right`: the sun is to the left of the world and level
with it. `s` is then scaled so that its largest part is 30000 and rounded to whole numbers, which is what
`draw_scenery` projects for the world today. The sine and cosine must be the same on every machine: take them from
the game's own angle table (the one `matrix_from_angles` uses, a turn being 65536) or from a table of the 89 whole
degrees, not from the C library.

Both are projected through the ship's attitude as the stars are, each for itself: one may be in the window when the
other is not, and each is dropped whole while it is behind the ship. As the ship turns the two slide across the view
together. When the ship rolls, the sun goes round the world on the picture, but a disc is never turned, so the
world's lit limb then points away from where the sun is drawn; that is one of the things a flat disc cannot show,
and a model lit from `s` does (see "Models").

Where `scenery` has no `directions` (a pack that places its one disc by `dx` and `dy`), the sun's middle is the
world's moved by `focal / 2 * tan(offset)` pixels along `world.light`.

### The sizes

Both radii are worked out as the one is today: `body_radius * focal / distance`, never under 2 pixels or more than
half the window's shorter side, with the **same** distance for both (it falls from `arrival` to `resting` as the ship
comes in and rises to `departure` over the rush). With the pack's numbers and the cockpit's focal length of 832:

| | `body_radius` | Radius at rest | Radius on arrival | Picture |
|---|---|---|---|---|
| World | 5000 | 83 | 10 | 334 x 334: at rest the disc takes every second pixel |
| Sun | 1700 | 28 | 3 | 114 x 114: the same |

The sun's disc is a third of the world's (the range asked for was three to six times smaller). Its picture's circle
holds the corona too; the sun itself is 0.30 to 0.60 of it, 8 to 17 pixels in radius at rest, which is five to ten
times smaller than the world. A `body_radius` that gives another radius at rest still draws, by the nearest pixel,
but 28 is the one the picture was made for.

### The offset

The window is 90 degrees across and 56 high (416 pixels to a unit of slope across, 312 down), so two bodies up to
some 40 degrees apart can be seen together. The offset is **25 degrees**: 184 to 205 pixels between the middles,
which leaves 73 to 94 pixels of sky between the world's limb and the tips of the sun's corona.

It is the low end of the 25 to 40 asked for, because of where `directions` puts the worlds: a ship that has just
arrived, level at heading 0, sees them from 141 pixels left of the middle (Anvil) to 158 right (Lowwater), and the sun
is always to the left. At 30 degrees Anvil's sun is outside the window, and at 25 its corona is cut by the window's
edge, so Anvil has 21 (`offsets`). Where the two fall in the window (832 x 330, its top left corner 0, 0) for that
ship:

| System | Direction | World | Sun | Degrees |
|---|---|---|---|---|
| Harbour | 0 | 539, 176 | 355, 174 | 25 |
| Margin | 3 | 391, 188 | 190, 189 | 25 |
| Lectern | 0 | 539, 176 | 355, 174 | 25 |
| Anvil | 5 | 274, 173 | 69, 174 | 21 |
| Slag | 2 | 464, 133 | 278, 135 | 25 |
| Shepherd | 2 | 464, 133 | 278, 135 | 25 |
| Lowwater | 4 | 573, 146 | 385, 149 | 25 |

A larger offset for all would need the worlds further right: that is `directions`, which the compass shares. If it
is changed so that no world lies left of the middle, 30 degrees fits every system without `offsets`.

### The order and the fade

In `combat_screen::draw_scenery`, after the stars and before the ships, as now:

1. the sun's disc (`cockpit_compositor::disc` with the sun's picture, radius and middle);
2. the world's disc, over it.

So where the two overlap (they do not at these offsets, at any distance: both shrink together) the world hides the
sun. Both take the **same** `fade` value the one disc takes today, so they open together over the arrival and close
together over the rush, by the same 4 x 4 mask; with `fade` false neither fades. The suns' coronas are solid shapes
for this (`tools/pictures.md`). The craft's and the turret's views call `draw_scenery` with their own window and get
both bodies by the same rule.

### Models

`tools/bodies3d.md` has the contract for drawing a body as a model; `tools/scenery_next.json` has its keys with the
pair's added:

```json
"models": {
 "set": "bodies",
 "places": {
  "harbour": {"model": "ark", "sun": "harbour_sun", "axis": [100, 960, 260], "light": [-865, 0, 503],
              "turn_seconds": 0, "turned": 12124},
  "shepherd": {"model": "shepherd", "still": "shepherd_tail", "sun": "shepherd_sun", "axis": [160, 902, 401],
               "light": [-935, 0, 353], "turn_seconds": 120}
 }
}
```

| Key | Meaning |
|---|---|
| `sun` | the name of the sun's mesh in the set. It is drawn where the sun's disc would be, in a pass of its own as the world's model is, sized by `sun.body_radius`, lit from the ship (it is bright in its middle and darker to its limb), its +y the world's up, turning once in `sun.turn_seconds`. Left out, or a mesh the set has not: the sun's disc |
| `turned` | how far the world's model is turned about its +y already when the turn begins, a whole turn being 65536. Left out: 0. (The ark lies still, a little bow-on.) |
| `light` | as before: the way from the world to its sun as a level ship that faces the world sees it. For these seven it is the picture's own light, from the left (x under 0, y 0), so a model is lit as its disc is |

The models' `light` is data and not `s`, on purpose. Seen from the ship, a body 25 degrees from its sun is a thin
crescent (a twentieth of it lit); the pictures show a world more than half lit, because it reads better, and the
models match them. A game that wants the true light gives the model `side * sin(offset) - towards_the_ship *
cos(offset)` instead.

## What the code has to change

Nothing in a painter or a shader. With the stage of `tools/bodies3d.md` not done, only the discs:

| Where | Change |
|---|---|
| `games/common/supply/cockpit_content.h`, `scenery_look` | the world's `light`; for the sun: `folder`, `body_radius`, `offset_degrees`, the `offsets` by name, `turn_seconds`, and whether there is one |
| `games/common/supply/cockpit_content_json.cpp`, `read_scenery_world` and the list of `scenery`'s keys | read `world` and `sun` as above |
| `docs/modding/schemas/cockpit_content.schema.json`, `docs/modding/experimental/ship-content.md` | the keys, and that a system may show two discs |
| `games/common/screens/screens.h`, `combat_screen::assets` | beside `scenery` and `scenery_view`: `scenery_sun` (a picture), its `body_radius` and its direction |
| `games/common/campaign/campaign_screens.cpp`, where `a.scenery` is set | load `pictures/<sun.folder>/<name>.png`, take the offset for the name, work out `s` |
| `games/common/screens/combat_screen.cpp`, `draw_scenery` | work the distance and the fade out once; then for the sun and for the world: the radius, the middle, the disc |
| `content/cockpit.json` | the two objects above |

Tests to write:

- `scenery_pair.the_sun_stands_its_offset_to_the_left_of_the_world`: for each of the pack's directions, a level
  ship that faces the world has the sun's middle `focal / 2 * tan(offset)` pixels to its left, to within a pixel,
  and level with it; `[1, 0]` puts it to the right and `[0, -1]` above.
- `scenery_pair.the_pair_turns_with_the_stars`: after a turn and a roll of the ship the two middles are where the
  two directions project, and each is dropped while it is behind the ship, whatever the other does.
- `scenery_pair.the_sun_is_drawn_first`: with an offset small enough to overlap, the world's pixels are on top.
- `scenery_pair.both_open_by_the_same_fade`: at each of the sixteen fades the drawn pixels of both are the ones the
  mask allows.
- `scenery_pair.the_radii_keep_their_ratio`: at rest, on arrival and through the rush the two radii are
  `body_radius * focal / distance` for one distance.
- `scenery_pair.the_suns_direction_is_the_same_on_every_run`: the whole numbers of `s` for each system, written in
  the test.
- `scenery_pair.a_pack_without_a_sun_is_drawn_as_before`: pixel for pixel.
- `cockpit_content.reads_the_scenery_pair` and `...refuses_a_bad_scenery_pair` (each wrong key, kind and range).
- `long_ebb.every_system_has_a_world_and_a_sun_picture`: each system's two pictures are in the two folders.
- The original games' pinned fights and golden pictures do not change (they have no `scenery`). The Long Ebb's
  pinned fights change only in their pictures, where a sun is in the window, and are recorded again then.

## What it costs

- **Files:** seven more pictures of 114 x 114 (13 KB each in memory, 2 to 3 KB on disc) and two small lists.
- **Reading:** one more picture read as a fight begins.
- **A frame:** one more disc. At rest it is 57 x 57: 3,249 pixels looked at against the world's 27,889, so an eighth
  more than today; on arrival both are a few pixels.
- **Models, if they are drawn:** a second pass for the sun (320 triangles, at most 11 colours, a disc of 57 pixels),
  over the world's pass; the fifteen files are 1.27 MB and 13,733 triangles together, read with the set.

## The choices made here

Where the pack's words and pictures say nothing, something was chosen. Each can be changed in the script named.

**The ark** (`tools/ark.py`; the story says only that she is an ark, human, named *Patient Hand*, crippled, with a
spine that needs a keel weld, a tug bay and a bridge; Harbour's page and the ending show a hull with a wound
amidships, a ring, a furled sail and a drive):

1. Her shape is the ending's and the system page's ark, part for part (hull drum, bands, bow with ball and spike,
   great ring on four spokes, mast and furled sail, wide stern band, four drive bells), so the three pictures are
   one ship.
2. Crippled is shown three ways: the wound amidships is open over half the hull's girth at its widest, on her right
   and upper side, with her inside dark, five bare frames, four stringers and four plates bent outward; all four
   drive bells are cold and sooted (the ending lights three); and most windows are dark (ten lit of some 150).
3. What is still lit: those windows, five of the twelve lamps of the ring's rim, and four lamps on a tug dock.
4. The tug dock is new: a cradle under the hull forward of the wound, open to her right, with two arms. The
   Warden's "you made it up from the tug bay" is the only word for it; no picture shows one.
5. Her badge (an open hand) is not on the hull: it would be two pixels.
6. In the picture she is seen from off her right bow, stern to the sun, bow low, turned 67 degrees from bow-on, and
   she lies still (`turn_seconds` 0). A slow turn would show the model off; a wreck that lies still seemed truer.
7. No size is given anywhere. The model is 1.83 units long; taking a unit as a kilometre makes her 1.83 km, her hull
   260 m across and her ring 680 m.

**The suns' colours** (`SUNS` in `tools/suns.py`). The pack fixes two: Harbour's is gold and Shepherd's green. Slag's
is dull red as it was. The others follow the system page's skies (`tools/systems.py`):

| Place | Colour | Why |
|---|---|---|
| Harbour | gold (`glow`, upper) | "her gold sun" |
| Margin | pale, nearly white (`vellid`, upper), small | the page's sun is the Vellid's pale lilac; small and far for a place at the Shoal's edge |
| Lectern | lilac going to rose (`dust`, upper) | the page's sun is the same pale lilac as Margin's; `dust` keeps it lilac and tells the two apart |
| Anvil | forge orange (`orrow`, upper) | the page's sun |
| Slag | dull red (`glow`, lower), the largest | as it was |
| Shepherd | green (`sesh`, upper) | "the green sun" |
| Lowwater | cold blue-white (`ice`, upper), small, with a ring standing off it | the page's sun, "going into" the Ebb |

**The pair:**

- The sun's disc is a third of the world's (28 against 83); the sun itself a fifth to a tenth.
- 25 degrees between them, 21 at Anvil; always to the left and level.
- Every world's picture is lit from exactly the left. How much of it is in daylight is each picture's own
  (`LIGHTS` in `tools/bodies.py`): of a ball's width, from 60 % at Margin and Lectern to 76 % at Anvil.
- A sun's model turns once in 900 seconds; the worlds' turns are as they were.

**The worlds:**

- Slag's world, now alone and large, is iron-red and grey plates with slag in every seam, pits, and a small cap of
  old ice at its upper left pole, on the lit side so that it shows.
- Shepherd's comet is at the left of its picture with its tails straight off to the right, a little larger than it
  was, since nothing else is in the picture.
- Lowwater is lit from the left (it was lit from the right); Margin, Lectern and Anvil keep their looks with the
  light moved to level. Anvil's hollow is on its night limb, so the forge is what shows there.

**Harbour's page** (`pictures/systems/harbour.png`) shows the same: the ark alone, built from `ark.py`, with her
gold sun small and far off and no world behind her.

## Not verified

- The game now draws both discs (`long_ebb_cockpit.the_window_shows_each_systems_world_and_its_sun_on_arrival` flies
  the seven arrivals and finds the world and the sun within 8 pixels of the table's places for a level ship at
  heading 0; `EBB_COCKPIT_SHOTS` writes the pictures). The preview's composer and the game agree on the places; the
  game's discs are drawn by the cockpit's compositor, every second pixel at rest, and have the cockpit's crosshair
  over them.
- The integer form of the sun's direction is written and held to the rule in floating point by a test.
- The models are read and drawn by the game when `scenery.models` is set (`tools/bodies3d.md`, "Not verified").
- The pictures and models were built on one machine only.

## Bodies in the fight's own space (stage 3)

With `scenery_bodies` above 0 in `rules/fight_world.json` (The Long Ebb: 4) and `scenery.bodies` in
`content/cockpit.json`, the world and the sun are real bodies of the wide fight, placed when the fight begins:

| Number | Where | Value | Why |
| --- | --- | --- | --- |
| `scenery_bodies` | `rules/fight_world.json` | 4 | world, sun, and room for a ring and a still |
| `bodies.world_distance` | `scenery` | 25,000 units | at the half-focal mesh projection a body of radius 5,000 looks as the disc did (83 px at focal 832) |
| `bodies.sun_distance` | `scenery` | 1,000,000 units | far enough to be out of reach for good; its radius is 68,000 (the same look as 1,700 at 25,000) |
| world radius | `world.body_radius` | 5,000 units | the keep-out sphere; the tug rests on the surface |

The directions are the table's (`directions`, by system), so a body is where its disc was and the ark keeps the
pose the models' contract gives. The world is lit from the pack's fixed `light` (its day side stays as the tug flies
round it) and the sun is lit from the eye. The discs and the first stage's meshes are not drawn for a system whose
bodies are in space; a pack without `bodies` (or whose rules allow no scenery) draws the discs and meshes as before.
To switch it off: remove `scenery.bodies` from `cockpit.json`, or set `scenery_bodies` to 0.

What the ark will need when she is made solid and dockable (not done): collision boxes in `content/ships.json` and
a body of her own kind in place of the sphere (the sphere would keep the tug 5,000 units from her middle, far from
her hull), a dock point and a way to take the tug in, and her ring's turn as part of the body (here `turn_seconds`
0 and a fixed `turned`). The keep-out is a sphere only; a station would want its boxes.

Not verified for this stage: the GPU painter on a body (the far clip is handled by drawing a body that is too far
nearer and smaller to the same picture), the same integer results on other compilers (the body's facing is worked
out in doubles and then made orthonormal in integers), and a vertical difference of up to a third of a body's offset
from the middle from the disc (a mesh is not squashed to the original's three quarters).
