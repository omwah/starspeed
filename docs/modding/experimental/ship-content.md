# The tables a fight is made from (experimental)

A pack gives the tables its fights are made from in JSON files under `content/`. What a pack leaves out, its fights lack:
a game's catalogue withholds the screens that need it.

## Collision boxes: `content/hit_boxes.json`

The boxes shots are tested against, as lists. Schema: [`hit_boxes.schema.json`](../schemas/hit_boxes.schema.json).

```json
{"player": [[{"from": [-6, -11, -4], "size": [12, 22, 9]}], []],
 "species": [[[{"from": [-15, -50, -7], "size": [30, 80, 18]}]]]}
```

| Key | Meaning |
|---|---|
| `player` | for each model of the player's own file, in order from 0, a list of its boxes (at most 128 models, 64 boxes each) |
| `species` | for each enemy species, in the order of the species' numbers from 0, its file's models with their boxes (at most 64 species) |
| a box's `mass` | optional, 0 to 65535: what the box weighs against the others of its model (the wide world's centre of mass and radii of gyration, with the pack's `part_mass`; see "Part masses" in the fight-world notes). Left out or 0: not given; a model none of whose boxes gives one has its boxes weigh their volumes, as every model does without `part_mass` |
| a box's `from`, `size` | the corner of the box with the smallest numbers, and how long the box is along each axis: whole numbers from -32768 to 32767 (`size` from 0), in the model's own units and axes, as the original models are laid out |
| a box's `turn` | optional, `[yaw, pitch, roll]` in 16-bit angle units (65536 to the turn, each -32768 to 32767): the box is turned about its own middle (yaw about the model's up, then pitch, then roll about the box's own nose), `from` and `size` being the box before the turn. Only the wide world reads it (the flat world's boxes stay square to the model); there the contact, the contact patch, the sweep of a shot and the inertia all use the turned box in whole numbers (a quarter turn comes out exactly as the box with its axes swapped). Left out or `[0, 0, 0]`: the box is square to the model, as before |

A model a list does not reach, and a species it does not reach, have no boxes. Both keys may be left out. A key that is
not named, a value of the wrong kind or out of range, or more models, boxes or species than are given above stops the
launcher, which names the file and the place in it. The original games' boxes are a block in their program file, which
their own content reads as before.

## Models as meshes: `models/<set>.json`

A pack gives the models of a set as glTF files (`.glb`, with their data inside) beside a list. The sets the screens ask
for are `ships` (the player's craft and the fights' craft), `title` (the opening's), and `fleet.<name>` for a species'
own. Schema: [`meshes.schema.json`](../schemas/meshes.schema.json).

```json
{"meshes": [{"name": "hammer", "file": "hammer.glb", "scale": 1.0, "radius": 50},
            {"name": "spark",  "file": "spark.glb",  "radius": 12}]}
```

| Key | Meaning |
|---|---|
| `name` | what the mesh is called; each name once in a list |
| `file` | the plain name of a `.glb` file in `models/` |
| `scale` | what each point of the model is multiplied by to be in the game's units (default 1; above 0, at most 1000) |
| `radius` | the model's size in the game's units, from 1 to 32767 (the ship viewer sizes a model by it) |

A model's number in the game is its place in the list (at most 128). The game's models face as the original models do:
a unit of the model is a unit of the game, x across, y up and z towards the viewer when it is not turned.

**What stands in for the original's catalogue.** The screens ask for a set's `model_set` and draw an object of it by
its number. For a pack's set that is a stand-in catalogue: an object for each mesh with one level of detail that has
the mesh's radius and draws nothing itself. The presentation's mesh source finds the mesh by the catalogue's name and
the object's number, and the painters draw it where they would draw the original model (a mesh is drawn if the source
has one, whether or not the object also names an original shape). What reads the catalogue, and so what a mesh needs
to stand in for:

- the painters: the object's place in the catalogue, which a mesh answers by its number;
- the ship viewer: the number of objects, whether one has a level of detail, and the first level's radius;
- the target's picture and the fight's objects: the object's number and the catalogue's name;
- nothing else of a fight reads the catalogue: an object's radius in a fight is the species' own number, and the
  boxes shots are tested against are the [boxes](#collision-boxes-contenthit_boxesjson) above; the original renderer's
  levels of detail and its plain version are the original models' own and a mesh has neither.

**The player's own ship.** A fight gives the player's ship the model numbered 1 of the `ships` set. It is not drawn
from its own cockpit, but the view from a craft the ship has launched draws the meshes of the fight as the cockpit
does (on the layer over the picture, under the sight), the ship among them, where the ship is; so the second mesh of
`ships` is the player's ship as its craft see it. A shot or a craft touches the ship where the boxes listed for that
number are.

**What the fight draws from `ships`, by number.** The program makes the fight's objects with numbers
of its own, so a `ships` list that flies and fights keeps this order (a list of fewer meshes leaves
the higher numbers undrawn):

| Number | What it is |
|---|---|
| 0 | a craft the ship launches that does no damage (a fighter, a kamikaze), and the escape pod |
| 1 | the player's ship (the view from a launched craft draws it) |
| 2 | a launched craft that does damage (a missile) |
| 3 | a bolt fired by `fight.fire_bolt` (an enemy's light bolt) |
| 4 | the bolt of the ship's own gun |
| 5 | the spark of a glancing blow |
| 6 to 12 | the explosions, from small to large (a ship's blast steps up through them as it burns) |
| 13 | the probe (the buoy) |
| 0x11 (17) | the heavy cannon barrels' bolt, only where the rule `turned_cannon_bolts` is on |

A species' ships are numbered from `0x100` in the script: the first mesh of its `fleet.<name>` list
is `0x100`. The example pack `packs/examples/small-flight` builds a set in this order with
`tools/models.py`.

A set that is listed is read as the game starts for `ships` and `title` (a bad list stops the launcher naming the
file); its files are read when the set is asked for, and a file that is missing or is not a glTF model is refused,
naming it.

## The cockpit's pictures and tables: `content/cockpit.json`

The names of the cockpit's pictures and the tables its instruments work from. Every key may be left out; what is left
out is empty, and the screens that need it are withheld (the cockpit needs `picture`, the models of `ships` and its
[layout record](layouts-cockpit.md)). Schema: [`cockpit_content.schema.json`](../schemas/cockpit_content.schema.json).

| Key | Meaning |
|---|---|
| `picture`, `bracket_picture` | the plain names of the cockpit's picture and of the picture the target's bracket is cut from (`pictures/<name>.png`) |
| `stars` | `colours`: five palette entries, by how bright a star is; `speeds`: 25 numbers, how hard the ship's speed (in tens) pushes the stars out; `vga_ramp`: a star's colour is its brightness over the grey ramp instead |
| `radar` | `range`: how far the radar sees at its three levels, nearest first (each further than the last); `box_width` and `box_height`: seven numbers each, the size of the box round the chosen mark by kind of thing; `mark_bodies`, 0 or 1 (0 if left out): 1 marks the bodies of a system on the radar of a wide fight too, each world, sun and body of the sky as a dot of two by two points in its own colour with no line below it (a body past the radar's range is put at the rim of the field, in its direction, in the same colour), and a second body (the ark) with the blip of a ship, in its `radar_colour` if it has one, while it is within the radar's range (past it a dot at the rim like the others, in the bright colour) |
| `blink` | the colours the blinking lights step through, each three numbers from 0 to 63 (red, green, blue): `pulse` (4), `amber` (16) and `blue` (16) |
| `lights` | the rectangles of the cockpit's picture that light up: `{"x", "y", "width", "height"}`, at most 128, in the order the ship's systems are lit |
| `gauge_bars` | the width of each gauge's bar, at most 64 numbers |
| `system_names` | the ship's systems as the cockpit names them: at most 64 texts of at most 32 printable ASCII characters |
| `glow_shades` | at most six palette entries the red glow takes its shades from |
| `scenery` | a far-off body in the view of a system the ship is at: `{"folder": "systems", "radius": 84, "dx": 250, "dy": -30}`. The picture `pictures/<folder>/<the system's name in lower case>.png` (indexed, its colour 0 clear) is drawn as a disc of `radius` pixels (4 to 512, 64 if left out), its middle `dx` across and `dy` down from the middle of the view, after the stars and before the ships. As the ship comes out of the drive the disc grows from a speck to its size, and is not there while the drive runs. A system with no such picture has none. Three optional keys change that, each on its own (left out, the disc is as just said): `directions`, one to sixteen directions `[x, y, z]` in the world's axes (x across, y ahead of a ship at heading 0, z up; whole numbers from -32768 to 32767, not all zero, only the direction counts): a system takes one by its name (the same one every time) and the disc is then projected through the ship's attitude as the stars are, so it slides across the view as the ship turns, and is not drawn while the body is behind the ship (`dx` and `dy` are then not used); `distances`, `{"body_radius": 5000, "resting": 50000, "arrival": 400000, "departure": 400000}` (all four whole numbers from 1 to 16777216, in world units, `arrival` and `departure` at least `resting`): the disc's radius is `body_radius` times the view's focal length over the distance, never under 2 pixels or more than half the window's shorter side, with the distance falling from `arrival` to `resting` as the ship comes out of the drive and rising from `resting` to `departure` over the drive's rush, which is then drawn (`radius` is not used); `fade`, true or false: the disc opens over the arrival and closes over the rush as a fixed ordered dither (the pictures are indexed, so there is no true see-through), the same at every run. Two more optional keys give the system a second body: `world`, `{"folder": "bodies", "body_radius": 5000, "light": [-1, 0]}` (its picture's folder, which stands in for `folder`; its radius in world units, which stands in for the distances' `body_radius`; and the way from the world to its sun on the world's picture, x to the right and y down, whole numbers from -32768 to 32767, not both zero, only the direction counts, `[-1, 0]` if left out), and `sun`, `{"folder": "suns", "body_radius": 1700, "offset_degrees": 25, "offsets": {"anvil": 21}, "turn_seconds": 900}` (the folder of its pictures, found as the world's is, `pictures/<folder>/<the system's name in lower case>.png`, a system without one has no sun; its radius in world units, 1 to 16777216, worked out at the same distance as the world's; how far from the world it stands in the sky in whole degrees, 1 to 89, with `offsets` giving a system's own by its name in lower case; and `turn_seconds`, 0 to 86400, for a model of the sun that is not drawn yet). `folder`, `body_radius` and `offset_degrees` of `sun` are needed. The sun's direction is the world's moved `offset_degrees` towards `light` as the ship sees it when it is level and faces the world (with `[-1, 0]`, to the left and level), worked out once for each system in whole numbers from a table of sines, so that every machine gets the same; where `directions` is not given the sun's middle is the world's moved `focal / 2 * tan(offset)` pixels along `light`. The sun is drawn first and the world over it, at the same distance, by the same fade, in the cockpit's window and in the view of a craft that is flown; each is dropped whole while it is behind the ship, and the star compass goes on pointing at the world's direction. A pack with no `sun` is drawn as before. A sprite disc is flat: it shows no lighting that moves with the sun, no rotation, no rings or moons and no change of shape as it nears, and a disc whose middle is behind the ship is dropped whole rather than slipping off the edge in part A last optional key, `models`, draws the bodies as meshes instead of discs, where the presentation draws meshes and the system has `directions` and `distances`: `{"set": "bodies", "places": {"lectern": {"model": "lectern", "still": "lectern_tail", "sun": "lectern_sun", "axis": [202, 909, 364], "light": [-979, 0, 206], "turn_seconds": 240, "turned": 0}}}`. `set` names a set of models (`models/<set>.json`, as for ships) and `places` gives a system by its name in lower case its `model` (the world's mesh, which turns; the only key needed), `still` (a second mesh in the same place that does not turn), `sun` (the sun's mesh, drawn where the sun's disc would be and sized by the sun's `body_radius`), `axis` (the way the model's +y points as a ship that is level and faces the world sees it, x to its right, y up, z towards it; whole numbers from -32768 to 32767, not all zero, `[0, 1, 0]` if left out), `light` (the way from the world to its sun in the same axes, or `"eye"`, the default, to be lit from the ship), `turn_seconds` (how long one turn takes, 0 to 86400, 0 or left out for none; counted in the fight's frames, so the same on every run, and the sun's own is `sun.turn_seconds`) and `turned` (how far it is turned when it begins, 65536 to a turn), and `world_mass` and `sun_mass` (whole mass units from 0 to 2147483647: what this system's world and sun weigh for the fight's gravity in place of the shared ones of `bodies`; left out, the shared one; 0, a body that pulls nothing), and `world_radar_colour` and `sun_radar_colour` (0 to 255: the colour of the world's and the sun's dots on the radar where they are bodies of the fight's space; a body of `sky` takes the sky's `radar_colour`). A mesh's radius in its set's list is the radius of the body's picture circle in model units, and the body is drawn that size and at that place, round, over the stars and under the ships, with the same fade and the same clipping as the disc; axis and light are fixed in the world, so as the ship turns or rolls the body turns in the view with the stars and its lit side stays towards its sun. A system that is not named, whose mesh the set has not, or a body too small to be drawn by a mesh at its distance, keeps its disc. The model is lit by one light and shaded flat, with no colour that steps with the light and nothing that glows: it is not a copy of the disc's picture. `second`, `{"folder": "bodies", "places": {"harbour": {"picture": "harbour_ark", "model": "ark", "body_radius": 1000, "place": [2600, -1600, 30000], "axis": [100, 960, 260], "light": [-865, 0, 503], "turn_seconds": 0, "turned": 12124}}}`, gives a system a second, smaller body before its world (needs `models` and `distances`): by a system's name in lower case its `model` (a mesh of the `models` set) and `body_radius` (in world units, 1 to 16777216; needed), `place` (needed: `[right, above, towards]` from the world's middle, whole numbers from -16777216 to 16777216, in the axes of a level ship that faces the world from where it arrives, in the units of `distances`; `towards` is over 0 and under `resting`, as it lies between the world and the ship), a `picture` for its disc, and `axis`, `light`, `turn_seconds` and `turned` as `models` has them. Only the fight's own space places it (the discs and the first stage's meshes draw the world and the sun alone): it is a body of scenery after the world, so `scenery_bodies` must allow it too, its middle is the world's moved by `place` scaled by `world_distance` over `resting` (a mesh is seen by half a disc's focal length, so the world stands half as far as its disc's distance, and what lies between it and the ship does too) and its radius is `body_radius` as it is (not scaled), and it is a solid keep-out sphere of that radius like the world's. The file is refused if `world_distance` plus the sum of the place's three parts scaled so passes 6,291,456 units (1.5 * 2^30 fine units, the reach of the fight's space). Without the key a system has its world and sun only. `sky`, `{"places": {"harbour": {"world": {"radius": 153000000, "mass": 175567500000000, "mass_shift": 6, "radar_colour": 12}, "sun": {"radius": 15300000000, "mass": 193119049072266, "mass_shift": 19}}}}`, gives a system's world and sun (a place gives either or both) at their true size as bodies of the fight's sky instead (needs `bodies`, which says how large each looks; `rules/fight_world.json` must allow as many with `sky_bodies`, else the bodies are as without it, all or none): `radius` is the body's true size in whole units (1 to 2^40), and it stands as far off, in the direction `bodies` gives it, as makes it look as large as it does there (the world's `radius` times `world_distance` over the distances' `body_radius`; the sun's the same over its apparent radius at `sun_distance`; the file is refused if that is past 2^40 units), so a world as large as the Earth (153,000,000 units at 24 units to the metre) stands 765,000,000 units off and looks as large as the one 25,000 units off of radius 5,000 did. A body of the sky is no body of the fight's space and not solid: a ship flies through the place it is drawn at, and sees it only by direction and angular size (from where the eye is: the fight's space is a few million units across and the sky's parallax is that of the true distance, a ship that flies a million units toward a world 765 million off sees it larger by the share it is nearer). It is drawn behind the ships as a mesh of the `models` set where the presentation draws meshes. `mass` (0 to 2^48, 0 or left out: it pulls nothing) times 2^`mass_shift` (0 to 24) is what it weighs for the fight's gravity, worked out from its true place: for the pull at the arrival to stay what the flat bodies gave, the mass is the flat mass times the square of the ratio of the true distance to the flat one (`world_mass` 12,000,000 at 25,000 units off becomes 1.12 * 10^16 at 765,000,000). `radar_colour` (0 to 255) is the colour of its dot on the radar, the colour most of its picture has if left out. With a sky the `still` mesh of a world is a sky body too (it pulls nothing and is no dot). `bodies`, `{"world_distance": 25000, "sun_distance": 1000000, "world_mass": 12000000, "sun_mass": 2000000000}` (the distances needed, whole units, 1 to 4000000, the sun's at least the world's; `world_mass` and `sun_mass` are optional, whole mass units from 0 to 2147483647, what the world and the sun weigh for the fight's gravity, `gravity_constant` of `rules/fight_world.json` (see `fight-world.md`): 0 or left out, the body pulls nothing; a place of `second` gives its body's own as `body_mass`, the same; needs `models`, `directions` and `distances`, a world `body_radius` of at most 8388607), puts the bodies in the fight's own space instead, when the pack's `rules/fight_world.json` allows as many with `scenery_bodies` (else the discs are as they were): the world stands `world_distance` units from where the ship comes in, in its direction, the sun `sun_distance` units away in its direction, of the radius that looks as large as its `body_radius` does at the world's distance. They are solid keep-out spheres (see `fight-world.md`), the ship can fly towards them and round them, and a `still` mesh is a third body that is not solid |

A key that is not named, a value of the wrong kind or out of range, or a list of the wrong length stops the launcher,
which names the file and the place in it. The file does not check that the picture exists.

## The ships the ship viewer shows: `content/viewer.json`

The viewer (the `ship_view` screen) turns each ship in turn, coming up out of the distance with the stars streaming
past, with its name and a line about it under it. Holding the left mouse button and dragging turns the ship by
hand (across the page is half a turn of yaw about the ship's own vertical axis; up and down tips it about the screen's
horizontal axis, after the turn, so dragging up lifts the end nearest the eye from any heading; whole numbers only); its own turn waits while the
button is down and goes on from the angle it was left at when it is let go. The mouse's wheel zooms the ship, from half to
three times its usual size (in sixteenths, a notch being two of them), and the next ship comes at the usual size. This is
so for every viewer and needs no key. Without this file the viewer is withheld. Schema:
[`viewer.schema.json`](../schemas/viewer.schema.json).

```json
{"pitch": 2400,
 "ships": [[{"model": 1, "name": "Tug", "about": "Your salvage tug."}],
           [{"model": 0, "name": "Kite", "about": "A courier.", "distance": 800}],
           []]}
```

| Key | Meaning |
|---|---|
| `pitch` | how far the eye looks down on the ships, a whole turn being 65536 (default 0) |
| `space`, `shape` | the space the page is laid out in, as a menu page's is (`[960, 540]`, `"square"`), with each ship's name and line under its picture; left out, the page is the original's, the picture alone, and the names are not shown |
| `loop` | `true`: after the last ship the first comes again, and only Escape leaves the viewer; `false` (the default): the viewer ends by itself after the last, as the original's does |
| `hand` | `true`: holding the left mouse button turns the ship by hand (across the page is half a turn; the ship's own turn waits and goes on when it is let go) and the wheel zooms it; `false` (the default): neither, as the original's viewer |
| `ships` | a list for each place: the first the player's own craft (models of the `ships` set), then one for each species from the second in the order of their numbers (models of the species' own `fleet.<name>` set; an empty list for one with nothing to show). At most 64 places of 64 ships |
| a ship's `model` | its number in its set, 0 to 127 |
| `name`, `about` | what it is called (at most 40 letters) and a line about it (at most 200), plain printable letters; the line is wrapped under the name |
| `distance` | how far off it comes to, in the game's units (1 to 16383); left out, the model's own radius |

The viewer needs the cockpit's picture and the ship models and colours, as the cockpit does, and the species' fleets
(their models and colours) for the places after the first. Only the species that have a fleet are shown.

## What a new game's ship carries: `content/starting_goods.json`

```json
{"keel_weld": 2, "ballast_ice": 5}
```

Each key is the id of a fitted or carried item of the game's [list of items](items.md), each value a whole number from 0
to 100000; an item left out is none. The tank's contents are not goods. An id that is not on the list, the tank's item,
or a value of the wrong kind or out of range stops the launcher, which names the file and the place in it. A game that
gives no list of items has the original games' ids (`component_0` and so on). Schema:
[`starting_goods.schema.json`](../schemas/starting_goods.schema.json).

## The angle tables

A pack's game has the arithmetic of angles the fights, the flight and the models use worked out in code, the same on
every platform; it gives no file for them.

## content/ship_stats.json

The book of the species' ships (the same text form the original games' ship tables use) is
given as the text of `content/ship_stats.json`; a bad one stops the launcher, naming the file.

## scenes/<name>.json: a flip-book scene

A scene of frames shown in turn, with the palette picture that holds them in `scenes/`; see
`schemas/flipbook_scene.schema.json`. A conversation or the ending shows it as it shows an
original's scene. The picture's colour 0 is clear; `loop` names the frames in order and
`ticks_a_frame` how long each stays.
