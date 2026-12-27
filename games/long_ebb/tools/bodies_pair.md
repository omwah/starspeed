# A world and its sun: two bodies in the cockpit's window

The tug arrives at a place people live at or come to, not at a star. So the cockpit's window is to show two bodies
in every system: the system's **world**, large and lit (a moon, a world, a comet), and the system's **sun**, small
and far off on the side the world's light comes from. Harbour has a third: the ark lies at Harbour's world, a
**second body**, far smaller than the world and near the ship ("A place with two bodies" below; "Bodies in the
fight's own space" has her size, her place, her boxes and her airlock as the game has them).

**The discs are gone.** The game draws the world and the sun as models now, in the fight's sky at their true size,
and the ark and the stations as bodies of the fight's own space; the flat discs, their pictures (`pictures/bodies`,
`pictures/suns`) and the keys only they read were taken out. The keys that stayed were renamed with them:
`world.light` (on the picture, y down) is `world.sun_side` (`[right, up]` as a level ship that faces the world sees
it, y up: Long Ebb's `[-1, 0]` either way), `distances.body_radius` is `world.body_radius`, `distances.resting` is
`second.place_distance`, and the folders and a second place's `picture` are gone
(`docs/modding/experimental/ship-content.md`, "Migrating from the flat discs", has the whole table). The rule for
the sun's direction, the sizes and the second body's place below are as the game still has them; what this file
says of discs, their fade and their pictures is kept as the record of the contract the models were fitted to.

**The game drew both discs** (`content/cockpit.json` had the `world` and `sun` entries below, and the code of
"What the code has to change" is written: the sun's direction is `screens::sun_direction`, in whole numbers from a
table of the sines of the whole degrees, with the long double rule as the test's reference: its largest error over the
tests' sweep is 0.03 of a pixel at the window's 832; `tests/unit/scenery_keys_test.cpp`, suite `scenery_sun`). This
file is the contract: the pack's data, the rule for the sun's direction, the sizes, the order, the fade, and what it
costs. Where the code goes beyond it: `sun.folder`, `sun.body_radius` and `sun.offset_degrees` are needed when `sun`
is given; the window is 3/4 as high as the engine's pixels are wide, so a sun above or below the world is 3/4 of
`focal / 2 * tan(offset)` away on the screen; and where the pack has no `directions` the sun's radius is the world's
fixed radius in the ratio of the two body radii. At the end are the choices that were made where the pack's story says nothing, for the owner to
change.

## What there is

| What | Files | Made by | Notes |
|---|---|---|---|
| The looks of the worlds, the ark and the suns | `tools/bodies.py`, `tools/suns.py` (libraries; they no longer write pictures) | | the world alone, lit from exactly the left; the sun limb-darkened, with a solid corona. `tools/pictures.md` |
| The worlds' models | `models/harbour_world.glb`, `margin`, `lectern`, `anvil`, `slag`, `shepherd` with `shepherd_tail`, `lowwater` | `tools/bodies3d.py`; Harbour's `tools/harbour_world.py` | no sun in any of them; drawn by the game in the fight's sky. `tools/bodies3d.md` |
| The ark's model | `models/ark.glb` | `tools/bodies3d.py` (her shape: `tools/ark_mk2.py`, which Harbour's page and the ending are drawn from too: `tools/bodies3d.md`) | Harbour's second body; placed by the game in the fight's own space (`scenery.second`) |
| The three stations | `models/<place>_station.glb` (Lectern, Anvil, Shepherd), `content/stations.json` | `tools/bodies3d.py` (their shapes: `tools/stations.py`) | each as a second body would be given, with its hit boxes and its dock; **not placed by the game yet**: `tools/stations.md` |
| The suns' models | `models/<place>_sun.glb` (seven, 1,280 triangles each) | `tools/bodies3d.py` | a ball in the sun's ramp, no corona; drawn by the game in the fight's sky |
| The keys, written out | `tools/scenery_next.json` | `tools/bodies3d.py` | to be copied into `content/cockpit.json`; `check_models.py` holds it to what the script writes |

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
| `world.light` | (historical: now `world.sun_side`, `[right, up]` with y up, as a level ship that faces the world sees it) `[x, y]`: the way from the world to its sun **on the world's picture**, x to the right and y down, whole numbers from -32768 to 32767, not both zero; only the direction counts. `[-1, 0]` is "the lit limb is the left one", which is what all seven pictures are (`pictures/bodies/bodies.cuts.json` says the same). Left out: `[-1, 0]` |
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

At Harbour the ark's disc is at 601, 204 for that ship, with a radius of 41 ("A place with two bodies" below).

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
  "harbour": {"model": "harbour_world", "sun": "harbour_sun", "axis": [140, 950, 280], "light": [-865, 0, 503],
              "turn_seconds": 480},
  "shepherd": {"model": "shepherd", "still": "shepherd_tail", "sun": "shepherd_sun", "axis": [160, 902, 401],
               "light": [-935, 0, 353], "turn_seconds": 120}
 }
}
```

| Key | Meaning |
|---|---|
| `sun` | the name of the sun's mesh in the set. It is drawn where the sun's disc would be, in a pass of its own as the world's model is, sized by `sun.body_radius`, lit from the ship (it is bright in its middle and darker to its limb), its +y the world's up, turning once in `sun.turn_seconds`. Left out, or a mesh the set has not: the sun's disc |
| `turned` | how far the world's model is turned about its +y already when the turn begins, a whole turn being 65536. Left out: 0. (No world has it; the ark, a second body, has: she lies still, her bow to the sun and the world.) |
| `light` | as before: the way from the world to its sun as a level ship that faces the world sees it. For these seven it is the picture's own light, from the left (x under 0, y 0), so a model is lit as its disc is |

The models' `light` is data and not `s`, on purpose. Seen from the ship, a body 25 degrees from its sun is a thin
crescent (a twentieth of it lit); the pictures show a world more than half lit, because it reads better, and the
models match them. A game that wants the true light gives the model `side * sin(offset) - towards_the_ship *
cos(offset)` instead.

## A place with two bodies: Harbour's world and the ark

Harbour has a world of its own, and the ark lies at it. So Harbour's sky has two bodies besides its sun: the
**world**, which is the place's world as every other system has one (large and lit, `pictures/bodies/harbour.png`,
the model `harbour_world`, placed and sized by everything above), and the **ark**, a second body: far smaller, near
the ship, to the left of the sun as the tug arrives.

**Her size and her place were changed on 2026-12-05** (the owner's decision: she was 1,826 units long against the
tug's 1,040, and is to be a true ark, some thirty tugs long). Her `body_radius` is 17,000 and her `place`
`[-56000, -5000, -1200]`. The sections "Where the ark lies" and "As discs" below describe the disc she was first
made as (`body_radius` 1,000, `place` `[2600, -1600, 30000]`): the game never drew that disc, her picture
`pictures/bodies/harbour_ark.png` is still the one made for it, and the numbers there are kept as the record of
that contract only. What the game does is in "Bodies in the fight's own space".

**The game places the second body in the fight's own space, and nowhere else.** `content/cockpit.json` has the
keys as `scenery.second` (`tools/scenery_next.json` is what `bodies3d.py` writes, and a test holds the two alike),
`pictures/bodies/bodies.cuts.json` has the picture's part under `seconds`, and `tools/preview_pair.py` draws the
arrival by the rule below. The discs and the first stage's meshes (the way the game draws a system whose bodies are
not in its space) show Harbour's world and sun and no ark; the section "As discs" below is the contract for the
disc, which the game does not draw. To take her away: remove `scenery.second` from `content/cockpit.json`; Harbour
then has its world and its sun only.

```json
"second": {
 "folder": "bodies",
 "places": {
  "harbour": {"picture": "harbour_ark", "model": "ark", "body_radius": 17000, "place": [-56000, -5000, -1200],
              "axis": [66, 995, -81], "light": [865, 0, 503], "turn_seconds": 0, "turned": 33888,
              "body_mass": 5650000, "hull": [...], "dock": {...}}
 }
}
```

| Key | Meaning |
|---|---|
| `second` | the second bodies. Left out: no place has one |
| `second.folder` | where their pictures are: `pictures/<folder>/<picture>.png` |
| `second.places` | by a system's name in lower case, as `models.places` is. A system that is not named has none |
| `picture` | the name of its disc's picture, lit as `world.light` says (from the left). The picture is twice its own resting disc's width, as a world's is: the ark's is 166 x 166 for a disc that rests at a radius of 41 |
| `model` | the name of its mesh in the set `models.set` names; `axis`, `light`, `turn_seconds` and `turned` are the keys of `models.places` and mean the same (the ark lies still, a little bow-on) |
| `body_radius` | the radius of its picture's circle (and of its model's unit) in world units, 1 to 16777216: the unit `world.body_radius` and `distances` are in |
| `place` | `[right, above, towards]`: where its middle lies from the **world's middle**, in world units, in the axes of a level ship that faces the world from where it arrives: to the ship's right, upward, and towards the ship. Whole numbers from -16777216 to 16777216; `towards` is under `distances.resting` (it is not behind the resting ship), and under 0 where the body lies beyond the place the world is drawn at, as the ark does |

### Where the ark lies

With `d`, `right` and `above` as the sun's direction has them (`d` the way from where the ship arrives to the world,
of length 1; `right = d x up`; `above = right x d`) and the world's middle at `W`, the ark's middle is

    A = W + place.right * right + place.above * above - place.towards * d
      = W + 2600 * right - 1600 * above - 30000 * d

and it is fixed in the world as `W` and the sun's direction are. In the same units as the rest:

| | World | Ark |
|---|---|---|
| `body_radius` | 5,000 | 1,000 (her picture's circle; she is 1,826 long from spike to bells, her ring 680 across) |
| From the world's middle | 0 | 30,155: 30,000 towards the ship, 2,600 to its right, 1,600 below |
| Off the world's ground | | 25,155, five of the world's radii |
| From the ship at rest (`resting` 50,000) | 50,000 | 20,232: 20,000 ahead, 2,600 to the right, 1,600 below, which is 8.7 degrees off the world's middle |
| From the ship on arrival (`arrival` 400,000) | 400,000 | 370,013, which is 0.5 of a degree off the world's middle |

A coder who places the bodies as real things in the fight's space needs only `W`, `A` and the sun's direction: the
world is a ball of 5,000 at `W`, the ark's model (its unit is 1,000) at `A` with its `axis`, `light` and `turned`.

### As discs

The discs have no ship's place, only one `distance` that falls from `arrival` to `resting` and rises to `departure`.
For the second body the ship is taken to be `distance` from the world's middle, back along `d`:

    v      = (distance - place.towards) * d + place.right * right + place.above * above
    way    = v made of length 1                    (projected through the ship's attitude as the world's is)
    radius = body_radius * focal / length of v     (never under 2 pixels, nor over half the window's shorter side)

It is not drawn while `distance` is not over `place.towards`. So its way and its size are its own, and it moves
against the world as the ship comes in, which the one disc never did:

| | `distance` | World's radius | Ark's radius | Ark's middle from the world's, in the window |
|---|---|---|---|---|
| On arrival | 400,000 | 10 | 2 | 2 right, 1 down: a speck before the world's face |
| Half way in | 225,000 | 18 | 4 | 5 right, 2 down |
| At rest | 50,000 | 83 | 41 | 54 right, 24 down: at 601, 204 where the world is at 539, 176 |

At rest her stern half lies before the world's night limb (the world's ball is 63 pixels in radius in its disc) and
her bow beyond it, against the sky; her picture's circle and the world's overlap, and nothing of hers reaches the
sun, 184 pixels to the left.

### The order, the fade and the light

In `draw_scenery`: the sun's disc, the world's disc over it, then the second body's disc over both, and the ships
over all, as now. It takes the same `fade` value as the other two. As models the order is the same, a pass for each
(the ark's after the world's), or one space with depth if the bodies are placed as real things.

Both pictures are lit from exactly the left (`bodies.cuts.json` says so for each), and so is the world's model. The
ark's model lies otherwise than her picture shows her, still, with her bow to the sun and the world, and its light is
from the right, `[865, 0, 503]` ("The ark as a second body", 3 and 4).

### Scale

The discs' units were the scenery's, not the ships'. A ship's model is 24 units to a metre (`tools/models.md`: the
tug is 1,039 units long), so read as the ships are, a world of radius 5,000 would be 208 m and the first ark 76 m.
The bodies have since become things of the ships' own scale: the worlds and suns stand in the fight's sky at their
true size (`scenery.sky`: Harbour's world is 153,000,000 units in radius), and the ark, which the tug flies to and
docks in, is 31,050 units long, 1.3 km, thirty of the tug's lengths. The ratio the first art was made for (the
ark's circle a fifth of the world's radius, her disc half the world's on the screen) is given up with that: she is
a ten-thousandth of her world across, and is large in the window because she is near.

### Tests to write

- `scenery_second.the_ark_stands_before_the_worlds_night_limb_at_rest`: a level ship at heading 0 at Harbour has
  her disc's middle at 601, 204 to within a pixel and its radius 41; `[1, 0]` for `world.light` does not move her
  (her place is data, not the light's).
- `scenery_second.comes_out_from_before_the_world_on_the_way_in`: at `arrival` her middle is within the world's
  disc; at rest it is outside the world's ball; the radii are `body_radius * focal / length of v`.
- `scenery_second.is_drawn_over_the_world_and_under_the_ships`, `...opens_by_the_same_fade`,
  `...turns_with_the_stars` (after a turn and a roll her middle is where `way` projects; she is dropped while
  behind the ship), `...a_place_without_one_is_drawn_as_before` (pixel for pixel).
- `cockpit_content.reads_the_second_bodies` and `...refuses_a_bad_second_body` (each wrong key, kind and range).
- `long_ebb.every_second_body_has_a_picture_and_a_mesh` (the cockpit test of the nineteen models holds the staged
  keys to this already).

## What the code has to change

Nothing in a painter or a shader. With the stage of `tools/bodies3d.md` not done, only the discs:

| Where | Change |
|---|---|
| `games/common/supply/cockpit_content.h`, `scenery_look` | the world's `light`; for the sun: `folder`, `body_radius`, `offset_degrees`, the `offsets` by name, `turn_seconds`, and whether there is one |
| `games/wide/supply/cockpit_content_json.cpp`, `read_scenery_world` and the list of `scenery`'s keys | read `world` and `sun` as above |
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
  pinned fights change only in their pictures, where a sun is in the window (they pin no picture now, so no pin moves).

## What it costs

- **Files:** seven more pictures of 114 x 114 (13 KB each in memory, 2 to 3 KB on disc) and two small lists.
- **Reading:** one more picture read as a fight begins.
- **A frame:** one more disc. At rest it is 57 x 57: 3,249 pixels looked at against the world's 27,889, so an eighth
  more than today; on arrival both are a few pixels.
- **Models, if they are drawn:** a second pass for the sun (1,280 triangles, at most 11 colours, a disc of 57
  pixels), over the world's pass; the nineteen files are 9.52 MB and 118,205 triangles together, read with the set
  (`tools/bodies3d.md` says why a world's ball is cut so fine).
- **The second body, when it is placed:** one more picture of 166 x 166 (3 KB on disc), one more disc (83 x 83 at
  rest: 6,889 pixels looked at), or as a model a third pass of 3,136 triangles, which makes Harbour 20,096.

## The choices made here

Where the pack's words and pictures say nothing, something was chosen. Each can be changed in the script named.

**Harbour's world** (`tools/harbour_world.py`; `harbour` in `tools/bodies.py` is an earlier look of it). The story gives Harbour no world in
so many words. What it says: Harbour's kind is Home; "The ark lies here. Home, while it lasts."; the ark "lies
crippled at Harbour" and "cannot move"; at the end she "lit what was left of her drive and rose out of Harbour";
the Marrow's pod "drifted home to Harbour, and by the time it docked the days were gone"; the Warden says "Good, you
made it up from the airlock"; her sun is gold; and Harbour has no deposits. Read together: one rises out of a well, so
there is a body she lies above; a ship with a great ring and sails does not land, so she lies in orbit and the
harbour is her anchorage; what docks is the pod, at her own airlock; "home" is the ark, not the ground (the peoples
are asked to winter her among their moons and comets, which nobody would ask who had a world to live on); and there
is nothing there to mine. So the world is modest and bare, and everything about its look is chosen here:

1. It is a small dry world of rock and dust: straw-pale plains with dark uplands over two fifths of it, under the gold sun. No other
   place is that colour (lilac at Margin and Lectern, grey and fire at Anvil, iron-red at Slag, ice at Shepherd and
   Lowwater).
2. Nothing is built on it and no lamp burns on its night side: the only lights at Harbour are the ark's. (Every
   people's world has lamps or fire on its night side; Lowwater, which is empty, has none either.)
3. No ice, no sea and no cloud: Harbour has no deposits, and a world one could live on would be a place to winter.
4. One long dry rift with two arms across its day side, a few old shallow basins, and pale dust laid along its
   parallels by the wind. They are there so that the ball is not plain and can be seen to turn; nothing in the
   story names them.
5. On Harbour's page, a thin gold haze of air on its limb (the earlier picture of Harbour's page, a dull banded giant, had a lit
   rim of air; that is the one thing kept from it. The giant itself is not: bands are Lectern's, and a giant is
   not modest).
6. Its ball is 0.76 of the picture's circle and its `body_radius` 5,000, as every world's; its model turns once in
   480 seconds about an axis that leans a little to the ship.

**The ark as a second body** (`BODY` in `tools/ark.py`):

1. She stands 38,000 units from where the tug arrives, 31 degrees to the left of its heading and 5 below it: in
   the window she is to the left of the sun, which is to the left of the world, and covers neither. (She was first
   placed before the world's night limb, a little right of and below the line from the ship to the world; at
   thirty times the length she would cover the world there.) Why that far: nearer she does not fit beside the sun,
   and the owner's limit for the flight is 40,000 units; it is some five minutes at the tug's top speed.
2. Her model's unit is 17,000 units (`body_radius`), which makes her 31,050 long, thirty of the tug's 1,040: the
   owner's decision of 2026-12-05. The story gives her no size, only her look and that her people mean to wait
   out a hundred years in her.
3. She lies still with her bow to the sun and the world, so that the window of her bridge, which looks ahead over her
   bow, has both: the sun to the left of its middle and the world to the right of it (`ARK_LIES` in `bodies.py`, worked
   out so that `turned_to_the_window` of `bridge_room.py` gives nothing to turn). So the tug arrives off her right
   quarter, 41 degrees from her stern: her ring is before the rest of her, and her bow is away from the tug. Her wound
   and her airlock are on her right side, which the tug sees as it arrives and as it flies up her. Her picture keeps
   the attitude it was made in (`ARK_VIEW`).
4. Her `light` is from the right as the tug arrives, the side the sun is drawn on there. It is not the sun's true
   direction, by which the side the tug sees would be nearly dark: the same licence the worlds' pictures take (a
   body 25 degrees from its sun would be a thin crescent). It falls on her right side, with her airlock, and on her
   stern; her bow is in shadow.

**The ark** (`tools/ark_mk2.py`, for her model, her boxes, her dock and her pictures: `tools/bodies3d.md`,
"The ark". The story says only that she is an ark, human, named *Patient Hand*, crippled, with a spine that needs
a keel weld, an airlock the tug's pilot comes up from and a bridge, and that she has sails, which stayed furled if she wintered). The model
follows the owner's board of her second design, which sets her look and not her size or where her windows are,
and the owner's picture of her with her sails out:

1. Her hull is not a drum: eleven flat sides (flanks, shoulders, a flat back, bilges, a flat bottom) with
   deckhouses on her back and a keel under her, four orange bands, and a bow drawn in and down to a flat nose.
   Her parts stand in another order than in her pictures: from the stern, the four bells, the nacelles, the hub
   with the great ring on four spokes, then the hull with the airlock, the wound and the bow.
   She has no mast (the owner's change of 2026-12-11): her sails are four and are stowed in the great ring, one
   where each spoke meets it, at the ring's four orange places. Stowed, a sail does not show: only its orange
   housing in the ring's inner rim, with a lamp before and abaft, and the two slots in the outer rim that its two
   arms come out of, a lamp beside each. The model of her with the
   four spread (`models/ark_unfurled.glb`: four flat panels, each held by two arms, a cross about the ring) is made beside
   this one and the game does not read it yet (`tools/bodies3d.md`, "The ark").
2. She is to look like a ship that carries several thousand people on many decks (the owner's point of
   2026-12-11): 564 windows in rows along the whole hull, a row a deck (six down each flank, two on each shoulder,
   two on each bilge, and the deckhouses' and the bow's), and in the wound six deck floors, the deck under her
   back and three bulkheads behind the bare frames.
3. Crippled is shown three ways: the wound forward of her middle, open over her right flank, her right shoulder
   and the right of her back, ragged at its ends, with her inside dark and five ribs and the stringers bare; all
   four drive bells are cold and sooted (the ending lights three); and most windows are dark (20 lit of the 564).
4. What is still lit: those windows, five of the twelve lamps of the ring's rim, the airlock's twelve lamps, and
   the sixteen lamps of the sails' housings in the ring (two on each housing and one beside each slot).
5. The airlock is where the tug docks: flush in her right flank between the second and third bands, abaft the
   wound, an eight-sided port in a dark collar 1,326 units across with a hatch of four
   leaves 884 across, a lamp along each side of the collar and a panel of two lamps before it and abaft it. The
   tug (1,040 by 430 by 373) lies alongside it. The hall the tug flew into under her first shape is gone. The
   Warden's "You made it up from the airlock" is the story's word for it (the owner's, of 2026-12-11; the
   line said "the tug bay" before).
6. The four bells stand as a cross, one above, one below and one to each side, so that three show from her side
   and three from above, as the board draws them; the board's notes, the story and the ending give her four.
7. Her badge (an open hand) is not on the hull: it would be two pixels.
8. In the picture she is seen from off her right bow, stern to the sun, bow low, turned 67 degrees from bow-on, and
   she lies still (`turn_seconds` 0). A slow turn would show the model off; a wreck that lies still seemed truer.
9. No size is given in the story. The model is 1.83 units long, and a unit of it is 17,000 of the fight's (708 m at
   the ships' 24 units to a metre): she is 1,294 m long, her hull 175 m across its flanks and 147 m from back to
   bottom, her ring 558 m across (the highest of her: 279 m above her axis). A sail spread is a panel 407 m long and 129 to 157 m wide,
   and the four are 1,480 m across from spar's end to spar's end. A window of the model is then 11 m wide
   and 6 m high and a row of them 12 to 13 m above the next: they are lit decks at that size, not panes. The
   hatch of the airlock is 37 m across; the tug is 43 m long.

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

**Harbour's page** (`pictures/systems/harbour.png`) shows the same three: the world large behind the ark's bow and
ring, its day side to the sun and its rift across it, the ark close before it, built from `ark.py`, and her gold sun
small and far off at the upper left. The page is seen from near the ark, where the tug comes in. The world behind
her is not to scale (it is three quarters of the ark's length across on the picture, and ten thousand times her
length in the game: a world to scale would be a wall of ground behind her). The tug is: it is a thirtieth of her
length in the scene, and looks as large as it does because it is nine times nearer the eye than she is.

## Not verified

- The game now draws both discs (the seven arrivals were flown and the world and the sun found within 8 pixels of
  the table's places for a level ship at heading 0; no test holds this now; `EBB_COCKPIT_SHOTS` writes the pictures).
  The preview's composer and the game agree on the places; the
  game's discs are drawn by the cockpit's compositor, every second pixel at rest, and have the cockpit's crosshair
  over them.
- The integer form of the sun's direction is written and held to the rule in floating point by a test.
- The models are read and drawn by the game when `scenery.models` is set (`tools/bodies3d.md`, "Not verified").
- The second body is placed by the game in the fight's own space only: the rule of "As discs" was run only by
  `tools/preview_pair.py`, and the ark is not drawn as a disc or as a first-stage mesh by the game (the cockpit test
  of the turning worlds puts her in the world's place there to hold that she lies still).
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

**The ark** (Harbour's second body) is a body of the fight there, after the world and before the sun where those
two are bodies of the fight (`scenery_bodies` is 4: the world, her, the sun, and room for a still mesh), and the only
one where they stand in the fight's sky (`scenery.sky`, as the pack ships). Her middle is the world's place
(`world_distance` along the system's direction) moved by `second.places.harbour.place` as a level ship that faces
the world from where it arrives sees it, **scaled by `world_distance / distances.resting`** (25,000 / 50,000, a
half). Her radius (17,000) is not scaled.

| | Value | Why |
| --- | --- | --- |
| `body_radius` | 17,000 units | her model's unit: she is 1.8265 of them long, 31,050 units, 29.9 of the tug's 1,040 (1,294 m at 24 units to a metre) |
| `place` | `[-56000, -5000, -1200]` | halved: 28,000 to the left of the world's place, 2,500 below it and 600 beyond it |
| Her middle, from where the tug arrives | 38,021 units: 19,496 to the left, 32,456 ahead, 3,478 below | 31 degrees to the left of the tug's heading and 5 below it |
| In the window on arrival (832 across) | her middle 250 to the left of the window's middle and 45 below it; she is some 190 wide and 245 high | whole in the window, to the left of the sun (61 left of the middle) and of the world (123 right of it), covering neither |
| The flight to her | 38,000 units: 4.7 minutes at the tug's top speed (9 units a frame, 15 frames a second); her bow is 14,000 nearer | the owner's limit is 40,000 |
| `body_mass` | 5,650,000 | her pull on the tug where it arrives is what it was, 0.0020 fine units a frame a frame (she pulled that with 400,000 from 10,115 off) |

Why there: a hull of 31,050 units no nearer than the 40,000 allowed is at least 39 degrees long seen from abeam, and
the window is 90 across with the world and the sun in its middle and right. Left of the sun there are 34 degrees.
With the attitude her picture has she is seen from where the tug arrives 20 degrees from bow-on, which is 17 degrees
across her ring: she fits there whole. Nearer than 38,000 she comes too close to the sun's disc or the window's
edge. A `place` whose third part is under 0 (she lies beyond the place the world is drawn at) is read since this
change; before it the reader asked for one over 0.

Her mass is not a ship's mass by her size (thirty times as long is 4,900 times the volume). It is set by what the
tug feels: the same pull at the arrival as before. Inside her model's radius the pull falls off toward her middle
as the engine has it for every body (at 17,000 units it is 0.010, at her airlock about 0.0015), so the tug is not
drawn onto her hull and a docked tug stays docked.

She is solid: ships, craft and the tug are kept out of her own hit boxes (`hull`), not out of a sphere of her
radius (which would hold a ship 15,000 units off her flank amidships). A body that comes into a box is put out of it
and slides along it; nothing is bumped, damaged or spun. She lies still (`turn_seconds` 0, `turned` 33888), has
a light of her own from the right, is drawn in the ships' pass with depth (a ship in front of her is in front,
one behind her is hidden), and is not a target or struck by shots. With the pack's sky taken out (`bodies::flat`
and `bodies::space` in the tests) the world is a ball of 5,000 units 25,000 off, and she is 28,000 units from it.

**On the radar** she is the blip of a ship where her middle is within the radar's range (3,800, 6,400 or 16,384 units
by its level, more with working eyes) and a dot at the rim in her direction where it is not: at the arrival, 38,000
off, she is a dot at every level. The blip is her middle. A tug at her bow or stern is 15,500 units from it, in
range of the widest level only, and one at her airlock is 2,700 from it. The radar's ranges are the fights' and
were not changed.

**Her boxes** (`hull()` in `tools/ark_mk2.py`, written into `second.places.harbour.hull` by `tools/bodies3d.py`) are in
her own frame, x to her right, y to her bow, z up (the model's -x, z and y), in whole units of the fight: a unit of
the model is `body_radius`, 17,000, and a unit of her own (`K` in `ark.py`) 2,210. So her hull is 4,200 across its
flanks and 3,536 from her back to her bottom, her ring 13,393 across, the highest and the widest of her.
There are 62 (the engine takes 64), and they follow the model's parts:

| Part | Boxes | Where (units) |
| --- | --- | --- |
| Hull, its plain length | 2 square: the flanks, 4,200 across and 1,856 high, and the back and bottom, 2,740 across and 3,536 high; 4 turned, 1,112 by 664, one under each shoulder and over each bilge, its outer face the plate | y -7,514 to 11,316 |
| Bands | 2 each, as the hull's two square ones and 94 and 80 units proud of them | y -6,896, -1,614, 2,497 and 10,564, each 752 long |
| Deckhouses and keel | 5: three houses on her back to z 2,166 (the one on her bow to 2,122), the second tier of the after one to z 2,431, and the keel to z -2,166 | y -5,746 to -2,100, -4,972 to -3,094, 3,580 to 5,746, 11,713 to 13,149; the keel -5,746 to 10,388 |
| Bow | 3 steps of 2 each (the flanks' box and the back's, drawn in and down), and 1 for her nose | y 11,316 to 15,139; the nose to 15,525 |
| Airlock's collar | 1: 1,326 along her and 1,326 high, its face 44 units out of the flank | x to 2,144, y 155 to 1,481, z -663 to 663 |
| Hub | 4 slabs through her axis, 4,654 by 2,326, an eighth of a turn apart | y -9,834 to -6,962 |
| Great ring | 20 straight pieces, the model's own: 2,098 long, 1,060 fore and aft, 786 deep | y -8,928 to -7,868; 5,828 to 6,614 from her axis |
| Spokes | 4 (up, down and to each side), 398 by 486 | from 1,989 to 6,011 from her axis |
| The sails' housings | 4, one where each spoke meets the ring: 2,298 round the ring, 1,326 along her, 640 deep | y -9,061 to -7,735; 5,327 to 5,967 from her axis |
| Drive | 2 crossed, 4,950 by 2,034 (the nacelles and bells above and below, and those to each side), and the core, 2,210 square, turned an eighth | y -15,525 to -9,835; the core -13,812 to -9,834 |

The four turned boxes of the hull do not pass through her axis as a round hull's slabs do: each lies along its
plate with the plate as its outer face, so no corner of it stands out of the hull. The hub's slabs are wider than
the sides they stand for, so that their ends lie inside their neighbours (a ship that comes down where two meet is
put out the way it came).

Left out: the bridge's panes and every lamp. The sails spread have no boxes (that model is not in the game). The
wound is not open: the hull's boxes run
through it. 99.6 per cent of the model's surface lies within 255 units of a box, 98.2 per cent within 100, 95.6
per cent within 50 and 78.7 per cent in one (`coverage()` in `ark_mk2.py`; `check_models.py` asks for nine tenths
within 60).

**The airlock and her docking place** (`AIRLOCK`, `DOCK_GAP`, `airlock_face()` and `dock()` in `tools/ark_mk2.py`;
`second.places.harbour.dock`). The airlock is flush in her right flank, at the height of her axis, 818 units
forward of her middle, between the bands at y -1,238 and 2,873. The tug does not go into her: it lies alongside,
its left side, with the crew door, to the airlock, and the tug's own model has nothing made for it yet (no collar
of its own).

| | Value |
| --- | --- |
| The collar | eight-sided, 1,326 across its flat sides (y 155 to 1,481, z -663 to 663), its face at x 2,144, 44 units out of her flank (2,100) |
| The hatch | eight-sided, 884 across (y 376 to 1,260), in four leaves; a lamp along each side of the collar, and a panel of two lamps before it and abaft it |
| The mark, `at` | `[2529, 496, -16]`: the tug's left side (215 from its middle) 170 units off the collar's face, the middle of its crew door (322 before its middle and 16 above it) at the airlock's middle |
| The tug there, `turn` | `[0, 0, 0]`: its nose to her bow, its up hers, its left side to her |
| Room round it at the mark | 170 units to the collar; nothing else of hers within 3,000 units above, below or astern of it, or to her right, or toward her bow |
| `tolerance` | 40 units, as before (a twenty-sixth of the tug's length) |
| `lined` | 2,048: 11 degrees for its nose and for its up, as before |
| `speed`, `hold` | at most 2, for 15 frames, as before |
| `approach` | 120, as before; within it her boxes do not keep the tug out. It does not matter: the tug at the mark, and anywhere within the tolerance and the 11 degrees (which bring a corner of it 98 units nearer her), touches no box |

The tug comes up her right side from astern, nose to her bow. The level way in along the mark's own line runs
through the side of her drive block and the great ring's spoke to her right, some 9,000 units astern of the mark, so a
pilot comes in from under the spoke and a little farther out, or from her side. Ahead of the mark the way is clear for 24,000 units (`way_is_clear()` in `ark_mk2.py`, which `check_models.py`
holds): past the band before the airlock, the wound, the band at her bow and the bow itself. When it has docked the
console says `docked` of `content/fight_words.json` ("Docked with the ark."). Nothing else happens yet: the tug is
not held or taken in.

The tests (`games/long_ebb/tests/long_ebb_cockpit_test.cpp`):
`the_pack_places_harbours_ark_as_the_cockpit_records_second_body` (her radius, her place and where that puts her),
`the_ark_is_drawn_in_the_fights_space_and_grows_as_the_tug_nears`,
`the_arks_boxes_hold_her_hull_and_leave_her_gaps_open` (places of her model are in a box, the place beside the
airlock and the gaps a sphere would shut are open, the tug at the mark touches no box, has the table's room to the
collar and no more, and is clear all the way out to her right and down her side toward her bow),
`flown_in_from_her_right_the_tug_docks_alongside_at_the_arks_airlock` (the tug, put off her right side 1,000 units
farther out than the mark and 6,000 behind it, flown up her side by the throttle and in from her right by its
thruster, touches nothing, rests beside the airlock and is told it has docked; with the boxes taken out a sphere
of her radius puts it out and it is told nothing),
`flown_in_at_full_speed_from_far_off_the_tug_docks_at_the_ark` (from 24,000 units astern of the mark, on a slight slant from below and outside, at the shipped speed),
`flown_at_the_ark_from_the_arrival_the_tug_reaches_her_and_rests_on_her` (flown at her middle from where it arrives
it comes to rest against her hull, never in a box, with no tunnelling: its pace is 2,303 fine units, 9 units, a
frame), `fights_with_the_ark_in_the_arena_leave_no_ship_inside_her_and_none_stuck`,
`a_ship_in_front_of_the_ark_is_in_front_and_one_behind_her_is_hidden` and
`the_radar_marks_the_ark_the_world_and_the_sun_and_clamps_what_is_far`. With `EBB_COCKPIT_SHOTS` set to a folder
they write the arrival (`ark_arrival.png`), her side from 3,000 units out (`ark_airlock_approach_3000.png`), the tug's
view as it docks (`ark_airlock_docked_from_the_tug.png`) and the tug at the airlock as a launched craft sees it
(`ark_airlock_tug_alongside.png`, and `ark_airlock_tug_alongside_far.png` from farther off). With `EBB_PROBE_REPORT`
set the approach test prints what a frame's picture takes with her in view (`tools/bodies3d.md`, "What it costs").

Still to do when she takes the tug in: a way to hold the tug at the mark, and her ring's turn as part of the body.
Nobody has flown to her or docked by hand.

Not verified for this stage: the GPU painter on a body (the far clip is handled by drawing a body that is too far
nearer and smaller to the same picture), the same integer results on other compilers (the body's facing is worked
out in doubles and then made orthonormal in integers), and a vertical difference of up to a third of a body's offset
from the middle from the disc (a mesh is not squashed to the original's three quarters).
