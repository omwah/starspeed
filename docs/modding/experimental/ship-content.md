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
| `decal_gap` | how far in front of another face of the model, in the file's own units (before `scale`), a face may lie and be drawn as lying on it: a window, a plate or a lamp set a little out from a hull (0 to 1; default 0, none). The gap only picks the faces: a face that faces the same way as another of another material, has every corner in front of that face's plane by more than nothing and no more than the gap, and covers some of it (by more than an edge) as seen along its normal lies over it. Such a face is raised one layer above the highest face it lies over (at most two layers; the faces of a lamp taken as one, `"each": "lamp"` below, are raised together): it is tested nearer in the depth by 2^-23 for each layer (the depth runs from 1 at the nearest the game draws toward 0 far off, with nothing too far to be drawn, kept in a float, so it tells faces apart to a few thousandths of a unit even 30,000 units off; the raise makes sure of a face that lies closer to another than that, as one laid on it in the file's own rounding may). Nothing is moved, and the raise does not depend on the gap: it is about 6e-8 times the square of the distance from the eye in units, a hundredth of a unit at 400 units, 54 at 30,000, 216 at 60,000 (the farthest a body of a star system's scenery is drawn at) and 483 at 90,000, so a surface nearer than that in front of a raised face may show behind it. A face turned away from the eye is not raised, so a lamp on the far side of a thin body does not show through its near side. A GPU whose depth has 16 bits (one without a 32-bit depth) raises nothing, and says so once. Make the gap a little more than the largest such gap of the model and less than the gaps that need no help (a gap is in the file's units: a model in metres at a scale of 24 with windows 2 mm out wants about 0.004) |
| `ball` | the picture a smooth world is painted from, a `.png` of the folder. The mesh is then drawn as a smooth ball whose radius is that of its farthest point from its middle, its own triangles and colours not used: the colour of each pixel is looked up in the picture, so the edges between colours are smooth curves however large it is shown, and it costs by the pixels it covers, not by triangles. The picture is the six sides of a cube one under another, in the order +x, -x, +y, -y, +z, -z of the glTF file's axes, each as a cube map has it, its width a power of two from 16 to 2048 and its height six times that. It is an RGB or RGBA PNG (or a grey one), each pixel the colour the world has there full in the sun: the light takes it evenly down to the night side (`ball_night` below), so a world has no bands, and an unlit view shows the colours as they are. How clear a pixel is does not count: a ball is solid. A pack with one says `format = 11`, or `starspeed-pack check` reports it: a starspeed from before draws the mesh in its place. Or [it has a palette](#a-balls-picture-with-a-palette). A display of 256 colours shows the ball in the nearest colours of the palette in use, which the game finds by itself |
| `ball_night` | with a `ball` in full colour: how much of the picture's colours the side turned from the light shows, in per cent, from 0 (black) to 100 (no darker than in the sun). Left out it is 35, as for any mesh. A world with a dark night wants about 8; a sun, whose rim is a little darker than its middle, about 60. It needs `format = 11` too |
| `smooth` | `true` for a world that is a mesh of its own colours: the light moves evenly over it, along the colour runs of its materials (below) and from face to face, where otherwise each face shows one step of its run. Not for a hull, whose edges it would blur a little. A material with no colour run is lit as it is without this (false if absent; a pack that gives it must say `format = 10`, or `starspeed-pack check` reports it) |
| `levels` | coarser forms of the mesh, for when it is small on the picture: `[{"file": "hull_mid.glb", "under": 120}, {"file": "hull_far.glb", "under": 40}]`, at most 8, each `under` less than the one before. While the radius of the sphere about the mesh is under `under` pixels of the picture, that file is drawn in its place; the finer form comes back only once the radius is 15% over that, so that a mesh at the limit does not change from picture to picture. The radius is worked out from the distance and the camera's focal length, at the picture's own size. Each file takes the mesh's `scale`, `decal_gap`, `closed` and `smooth` and the set's `lamp_glow`; give it the same lamps, or their glows will jump. Hit boxes, brackets and docking are always the mesh's own |
| `clips` | further `.glb` files of the folder whose clips the mesh plays as its own, for characters with the same skeleton: `["crew_moves.glb"]`. See [clips that several models share](scenes-3d.md#clips-that-several-models-share) (`format = 13`) |
| `expressions` | looks of the model's [face](scenes-3d.md#faces), each made of its shapes in whole per cent: `{"happy": {"smile": 100, "brows_up": 40}}` (`format = 13`) |
| `mouth` | what the model [speaks with](scenes-3d.md#faces): shapes in `open`, `wide` and `round`, or a part in `jaw` with its `turn`; `level`, how far it opens in per cent. Left out: found by the names of its shapes and parts (`format = 13`) |
| `actions` | the clips a [room](rooms.md#what-a-model-plays) plays by other names: `{"walk": "Stroll", "hammer": {"clip": "Work", "speed": 100, "loop": true, "blend": 12}}` (`format = 13`) |
| `closed` | `true` where the surface closes on itself everywhere and every face's corners run anticlockwise as seen from outside, as glTF has a front face: the faces turned away from the eye are not drawn, which saves about half the work of the mesh (default `false`). Leave it out for an open or thin model, such as a flat panel of one face, which would not be seen from behind. While the eye may be inside the mesh's box (or nearer than the game draws), every face is drawn |

### What is read of a model

Of each material the game takes the base colour, the base colour's picture, the emissive colour (the material is then a
lamp) and the colour run of its `extras`. A picture is a PNG or a JPEG inside the `.glb`; `starspeed-pack check` names
each that is in a file of its own, of another kind (WebP, KTX) or damaged, and the game says so once and draws the part
in its base colour. Without a graphics card no picture is painted: each face has the colour its stretch of the picture
comes to.

A material of alpha mode `MASK` (a cutout: a net, a grille, leaves) is there only where its picture's alpha times the
base colour's is at least its `alphaCutoff`, and its shadow has the same holes. Without a graphics card a face is there
or not as a whole. Alpha mode `BLEND` is not done: such a part is drawn in one pass with the rest and may hide what is
behind it, which the check warns about. Make a window [glass](lighting.md) instead.

The named parts (nodes), the skins and the clips (animations) of the file are read too: [3D scenes](scenes-3d.md#models-that-move)
play the clips and move the parts, and everywhere else the model stands as its file leaves it. The check says what a
model holds that the game does nothing with (face shapes, cameras, lights). Of a model that is `closed` and whose parts
move apart, each part must be closed by itself, or the hole it leaves shows.

### What a model does in flight: `moves`

A model whose `.glb` file has clips (animations) or named parts can move in flight: a dish that turns all the time, a
hatch that opens as the ship comes near, guns that kick back. `moves` of its mesh lists what it does. It needs
`format = 13` in `game.toml`, and works for the player's ship, the ships met, craft and missiles, and the bodies of a
star system (a station).

```json
{"name": "depot", "file": "depot.glb", "scale": 1, "radius": 200,
 "moves": [{"part": "dish", "spin": [30, 0, 0]},
           {"clip": "Idle", "speed": 50},
           {"part": "hatch", "turn": [0, 95, 0], "ticks": 105, "ease": "in_out", "while": "near_port"},
           {"part": "gun", "slide": [0, -2.5, 0], "ticks": 7, "on": "fire"},
           {"id": "beacon", "clip": "Blink", "loop": true, "blend": 20, "while": "script"}]}
```

Each movement has either a `clip` or a `part`:

- `clip`: the name of a clip of the file, or of one of the [`clips` it shares](scenes-3d.md#clips-that-several-models-share).
  `loop` has it come round again; `speed` is a per cent of its own, below 0 backwards.
- `part` with `turn`, `slide` or both: the part goes from where it rests to that far off in `ticks`, and comes back the
  same way. `turn` is a heading, a pitch and a roll in whole degrees, `slide` is units to the right, ahead and up.
  `ease` is `linear`, `in`, `out` or `in_out`.
- `part` with `spin`: it keeps turning, so many degrees a second of heading, pitch and roll.

And it says when:

- Neither `on` nor `while`: always, from the model's first moment. A clip then loops, unless `loop` is false.
- `while`: for as long as something lasts. A clip that does not loop plays to its end and stays there, and plays back to
  its start when it is over; a part goes and comes back. If it ends or begins half-way, the movement turns round where it
  is. A clip that loops comes in and goes again in `blend` ticks. A part that spins stops where it is.
- `on`: each time something happens. A clip plays once and is over (`blend` eases it in and out); a part goes and comes
  straight back. With `hold`, the movement is kept up for that many ticks from when it was begun, and another such event
  in that time keeps it up for longer. A clip that loops and a part that spins need a `hold`.

| `while` | It lasts as long as |
| --- | --- |
| `thrust` | its drive burns, as the drive's [particles](lighting.md#particles-in-flight) go by |
| `near_port` | the ship is near enough to a [docking port](ports.md) to be guided in, or docked; for the ship and for the body the port is on |
| `docked` | the ship is docked; for both, as above |
| `damaged` | its hull has taken more than `above` per cent of damage (50 unless given). The player's ship has damage where the pack gives it a hull |
| `recalling` | a craft is on its way back (the player's ship) |
| `fight` | a fight is on |
| `script` | a script says so (see below) |

`on` takes each of these too, for the moment it begins, and:

| `on` | It happens as |
| --- | --- |
| `fire` | it fires a shot |
| `launch` | the ship launches a craft, a missile, a probe or the pod |
| `recalled` | a craft is back in its bay (the player's ship) |
| `hit` | a blow strikes it, on the shield or the hull |
| `undocked` | the ship leaves the port; for both |
| `arrive` | the ship has come out of the drive |

Times are in ticks, 70 to the second. The movements of a model are laid over each other in the order of the list: each
clip moves only the parts it has something for, and where two move one part the later clip wins, while the turns and
slides of a part are added to what the clips make of it. So one clip may fold the gear while another turns a dish.

- **It is for the eye alone.** Hit boxes, docking, the radar's mark and every rule know the model as its file leaves it,
  so a fight goes the same with the movements and without them, and so does a recording. Keep what a ship can run into
  where it rests.
- A mesh whose parts reach far out of it as they move may be left out at the edge of the picture: the picture goes by
  the mesh's `radius`.
- **Nothing of it is saved.** When a cockpit opens, or a game is loaded, each model stands as if what lasts had lasted for
  long: the hatch of a station the ship is docked at is open.
- A lamp or an emitter with a [`node`](lighting.md#a-lamp-or-an-emitter-on-a-part) goes with its part.
- The [marks](scenes-3d.md#marks-in-a-clip) of a clip work here too. Their sounds are heard from what the pilot flies and
  from the port that holds the ship, and a script hears of all of them (`flight_mark`).
  A clip that plays back (a `while` that is over) comes to them from the other side too: where that matters, ask what is
  so, as `starspeed.docked_port()`.
- **What it costs**: only the parts that move are worked out anew for each picture, so give a model that moves
  [`levels`](#models-as-meshes-modelssetjson) whose far forms have few points, and leave small movements out of those: a
  part a coarser form does not have is not moved in it.
- A clip or a part the model does not have is an error of `starspeed-pack check`. In the game the model does the rest.

#### From a script

| Function | What it does |
| --- | --- |
| `starspeed.flight.animate(body, clip, how)` | plays a clip over all else the model does. `how` may have `loop`, `speed`, `start` (ticks into the clip) and `blend`. `clip = false` ends what scripts play, in `{blend = ticks}` |
| `starspeed.flight.turn_part(body, part, how)` | turns a part: `{to = {heading, pitch, roll}, ticks = 70, ease = "in_out"}`, or `{dps = {45, 0, 0}}` to keep it turning |
| `starspeed.flight.slide_part(body, part, how)` | slides a part: `{to = {right, ahead, up}, ticks = 70, ease = "out"}` |
| `starspeed.flight.move(body, id, on)` | begins the movement of `moves` with that `id`, or ends it (`on = false`). It must have `"while": "script"` or `"on": "script"` |

`body` is `"ship"`, the id of a body of the system (`"sys.second"` is the station), or a number: the `index` the events
`craft_launched` and `enemy_destroyed` give. Each answers true (and `animate` the ticks the clip lasts, where it ends), or
false and why, where no cockpit is open or it has no such body. A clip, a part or an id the model does not have is an
error that names those it has.

```lua
local ss = starspeed
ss.on("cockpit_opened", function() ss.flight.move("sys.second", "beacon", ss.vars.get("lit") == 1) end)
ss.on("flight_mark", function(e)
  if e.body == "ship" and e.mark == "open" then ss.sound("effect.clunk") end
end)
```

What a script has a model do is not saved: say it again on `cockpit_opened`. In a practice fight the movements of `moves`
go on, and no script is told of marks.

### A ball's picture with a palette

A ball's picture may be a palette picture instead. Its palette is then runs of eight tones, one run after another, a
ground to a run (at most 32), from the ground's night to full in the sun; a pixel's ground is its index divided by 8.
The light moves evenly from tone to tone, by how far the ball faces it there, and an unlit view shows the brightest. So
each ground can turn to another hue in the dark, which a picture in full colour cannot say. A picture in full colour
must not be saved with a palette to make its file smaller: its colours would be taken for such tones.

In full colour a picture takes four times the memory: 1024 x 6144 takes about 34 MB with its smaller copies, and
2048 x 12288 about 134 MB. Take the larger only for a world that fills the screen.

Beside the meshes the list may name moments of the clips its models play, with sounds: see
[marks in a clip](scenes-3d.md#marks-in-a-clip).

It may also say how the glows of its models' lamps (their emissive materials) are drawn, for all of
them:

```json
{"meshes": [...], "lamp_glow": {"strength": 60, "reach": 70, "most": 12, "each": "lamp"}}
```

| Key of `lamp_glow` | Meaning |
|---|---|
| `strength` | how strongly a glow lays the lamp's colour over what is about it, in per cent of the full glow (0 to 100, default 100; 0 draws no glows) |
| `reach` | how far a glow reaches, in per cent of its full size (10 to 400, default 100; the full glow reaches out to 2.25 times the lamp's size from its middle) |
| `most` | the most pixels a glow reaches past the lamp's own size (0 to 1000, default 0: no limit), so that a lamp near the eye does not spread over what is about it |
| `each` | `"triangle"` (the default): a glow at the middle of each triangle of a lamp whose middle is in sight, so a lamp made of many triangles glows many times over, and a lamp seen from the side glows toward the side of it that faces the eye; `"lamp"`: one glow to each lamp (the triangles of the material that meet at their corners), at the middle of the box about it and as large as it is, where the lamp is in sight: where the pixel at one of four points on its own faces (the point of them nearest the middle of its area, and three spread over it) shows its colour, so that a ring, an arc or an L, whose box's middle is off the lamp, glows too |

Left out (and each key left out), the glows are drawn as they always were. The Long Ebb's lists give each `"lamp"`,
60 per cent, 70 per cent and 12 pixels: a lit window glows a little about itself and a near lamp does not cover what is
beside it. Its lamps are on the ark (with her sails spread too), the three stations, the worlds Anvil, Lectern, Slag
and Shepherd, and the tug; no other ship or craft has one.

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
| `picture`, `bracket_picture` | the plain names of the cockpit's picture and of the picture the target's bracket is cut from (`pictures/<name>.png`), each [in full colour](#a-cockpit-in-full-colour) or a palette picture |
| `full_colour` | the plain name of the cockpit in full colour, for a pack that keeps [a palette picture beside it](#beside-a-palette-picture) |
| `stars` | `colours`: five palette entries, by how bright a star is; `speeds`: 25 numbers, how hard the ship's speed (in tens) pushes the stars out; `vga_ramp`: a star's colour is its brightness over the grey ramp instead |
| `radar` | `range`: how far the radar sees at its three levels, nearest first (each further than the last); `box_width` and `box_height`: seven numbers each, the size of the box round the chosen mark by kind of thing; `mark_bodies`, 0 or 1 (0 if left out): 1 marks the bodies of a system on the radar of a wide fight too, each world, sun and body of the sky as a dot of two by two points in its own colour with no line below it (a body past the radar's range is put at the rim of the field, in its direction, in the same colour), and a second body (the ark) with the blip of a ship, in its `radar_colour` if it has one, while it is within the radar's range (past it a dot at the rim like the others, in the bright colour) |
| `blink` | the colours the blinking lights step through, each three numbers from 0 to 63 (red, green, blue): `pulse` (4), `amber` (16) and `blue` (16) |
| `lights` | the rectangles of the cockpit's picture that light up: `{"x", "y", "width", "height"}`, at most 128, in the order the ship's systems are lit |
| `gauge_bars` | the width of each gauge's bar, at most 64 numbers |
| `system_names` | the ship's systems as the cockpit names them: at most 64 texts of at most 32 printable ASCII characters |
| `glow_shades` | at most six palette entries the red glow takes its shades from |
| `scenery` | the bodies of a system the ship is at, its world, its sun and a second body, as meshes placed in the fight's own space or its sky: see [The far-off bodies of a system](#the-far-off-bodies-of-a-system-scenery) below |

A key that is not named, a value of the wrong kind or out of range, or a list of the wrong length stops the launcher,
which names the file and the place in it (save the keys of the flat discs in `scenery`, which are passed over: see
below). The file does not check that the picture exists.

### A cockpit in full colour

`picture` and `bracket_picture` may each be an RGB or RGBA picture, with no palette picture beside it. So may the
pictures the [cockpit's layout](layouts-cockpit.md) names: a dial's, a craft's `panel` and `frame`, and the glows'. So
may the `picture` of a 3D scene's own cockpit. A pack that has one says `format = 12`.

Each picture that is as large as the screen is drawn over the layout's whole space, whatever its own size: make it the
size of the space, or a whole number of times that for a sharper one. What is cut from it (the slider, the fuel gauge
and a craft's pieces) is cut at the layout's units all the same. A dial's sheet and a glow are drawn a pixel to a unit.

The game draws the instruments over the picture, in the colours the layout names:

- a lamp and a missile's cross are painted whole, as large as their places, so the picture needs no cells in the colour of
  an unlit light (a cockpit that shows no missiles says `"crosses": {"shown": false}`);
- the gun's meter is painted in the picture as it is when full: the rows it has not charged are covered with the colour
  of an unlit light;
- a dial's frames, the slider and the pieces of the gauges are laid as they are, soft edges and all;
- the radar, the message line and the hull's bar lie on the picture itself: paint a dark ground where they stand;
- the bar of a ship's system that no longer works is shaded;
- a light that glows or blinks is a [glow](layouts-cockpit.md#glows), a small picture of its own.

The numbers of the layout and of this file are entries of [the game's palette](packs.md#the-games-palette). A display of
256 colours shows the pictures in the nearest of its colours.

#### Beside a palette picture

A pack that has a palette picture of the cockpit may keep it and name the full-colour one beside it:
`"picture": "cockpit", "full_colour": "cockpit_full"`. The game then puts the cockpit together on the palette picture,
and shows the full-colour one wherever nothing has changed on it. A lamp that is lit, a needle or a bar is drawn in the
palette's colours, and so is what the palette picture has in the entries of the glow and of the blinking lamps. Both
must be the same picture (`starspeed-pack picture` with `--palette` makes the palette one from the other). Where the
full-colour picture is clear, the palette one is seen through it.

### The far-off bodies of a system: `scenery`

`scenery` gives each system the ship comes to its bodies: a world, its sun, and a second, smaller body (an ark or a
station), each a mesh of a set of models (`models/<set>.json`, as for ships) placed in the fight's own space or its
sky and drawn by the engine like any other mesh, over the stars and in front of or behind the ships as they stand.
A system that is not named has none, and a pack without `scenery` shows none. Every part is optional, but the bodies
are placed only with `directions`, `world`, `models` and `bodies`.

```json
"scenery": {
  "directions": [[300, 1000, -40], [-250, 1000, 30]],
  "world": {"body_radius": 5000, "sun_side": [-1, 0]},
  "sun": {"body_radius": 1700, "offset_degrees": 25, "offsets": {"anvil": 21}, "turn_seconds": 900},
  "models": {"set": "bodies", "places": {"lectern": {"model": "lectern", "still": "lectern_tail", "sun": "lectern_sun",
             "axis": [202, 909, 364], "light": [-979, 0, 206], "turn_seconds": 240, "turned": 0}}},
  "second": {"place_distance": 50000, "places": {"harbour": {"model": "ark", "body_radius": 17000,
             "place": [-56000, -5000, -1200], "axis": [100, 960, 260], "light": [-865, 0, 503], "turned": 12124}}},
  "bodies": {"world_distance": 25000, "sun_distance": 1000000, "world_mass": 12000000, "sun_mass": 2000000000},
  "sky": {"places": {"harbour": {"world": {"radius": 153000000, "mass": 175567500000000, "mass_shift": 6,
                                          "radar_colour": 39},
                                 "sun": {"radius": 15300000000, "mass": 193119049072266, "mass_shift": 19,
                                         "radar_colour": 75}}}}
}
```

| Key | Meaning |
|---|---|
| `directions` | one to sixteen directions `[x, y, z]` in the world's axes (x across, y ahead of a ship at heading 0, z up; whole numbers from -32768 to 32767, not all zero, only the direction counts). A system takes one by its name, the same one every time; its world lies that way from where the ship comes in, and the star compass points that way at a system chosen on the chart |
| `world` | `body_radius`: the world's radius in world units where it stands in the fight's space (1 to 16777216; needed for `bodies`); `sun_side`: `[right, up]`, the side of the world its sun stands on, as a ship that is level and faces the world sees it (whole numbers from -32768 to 32767, not both zero, only the direction counts; `[-1, 0]`, to the left, if left out) |
| `sun` | the system's sun: `body_radius` (needed: its radius in world units as it would stand at the world's distance, 1 to 16777216), `offset_degrees` (needed: how far from the world it stands in the sky, 1 to 89 whole degrees, towards `sun_side`), `offsets` (a system's own number of degrees by its name in lower case) and `turn_seconds` (how long its model takes to turn once, 0 to 86400). The sun's direction is worked out once for each system in whole numbers from a table of sines, so that every machine gets the same. Without `sun` a system has no sun |
| `models` | `set` (a set of models) and `places`: by a system's name in lower case, `model` (the world's mesh, which turns; needed), `still` (a second mesh in the same place that does not turn, such as a ring or a tail), `sun` (the sun's mesh), `axis` (the way the model's +y points as a ship that is level and faces the world sees it, x to its right, y up, z towards it; whole numbers from -32768 to 32767, not all zero, `[0, 1, 0]` if left out), `light` (the way from the world to its sun in the same axes, or `"eye"`, the default, to be lit from the ship), `turn_seconds` (one turn, 0 to 86400, 0 or left out for none; counted in the fight's frames, so the same on every run), `turned` (how far it is turned when it begins, 65536 to a turn), `world_mass` and `sun_mass` (whole mass units from 0 to 2147483647: what this system's world and sun weigh for the fight's gravity in place of the shared ones of `bodies`; left out, the shared one; 0, a body that pulls nothing), and `world_radar_colour` and `sun_radar_colour` (0 to 255: the colour of the world's and the sun's dots on the radar where they are bodies of the fight's space; left out, the radar's own; a body of `sky` takes the sky's `radar_colour`). A mesh's radius in its set's list is the body's radius in model units: the body is drawn at the size `bodies` or `sky` gives it |
| `second` | a second, smaller body of a system, before its world (needs `models`): `places`, by a system's name in lower case, each with its `model` (a mesh of the `models` set) and `body_radius` (in world units, 1 to 16777216), both needed; `place` (needed: `[right, above, towards]` from the world's middle in the axes of a ship that is level and faces the world from where it arrives, whole numbers from -16777216 to 16777216; `towards` is under the place distance, as the body is not behind the arriving ship, and under 0 where it lies beyond the world's place); `axis`, `light`, `turn_seconds` and `turned` as `models` has them; `body_mass` (what it weighs for gravity, mass units, 0 to 2147483647, 0 or left out: it pulls nothing); `radar_colour` (its blip on the radar, 0 to 255, left out: a ship's); `hull`, `hull_unit` and `dock` or `ports` (its own hit boxes and the places it can be docked at, below and in [docking ports](ports.md)). `place_distance` (1 to 16777216, optional) is the distance of the world the places are measured at: each place is scaled by `bodies.world_distance` over it, so that a place can be given as it looks from a world further off; left out, the places are in whole world units as they are. Only the fight's own space places it: it is a body of scenery after the world, so the fight's `scenery_bodies` must allow it too, its radius is `body_radius` as it is (not scaled), and without a `hull` it is a solid keep-out sphere of that radius like the world's. The file is refused if `world_distance` plus the sum of the place's three parts scaled so passes 6,291,456 units (1.5 * 2^30 fine units, the reach of the fight's space) |
| `bodies` | `{"world_distance": 25000, "sun_distance": 1000000, "world_mass": 12000000, "sun_mass": 2000000000}` (the distances needed, whole units, 1 to 4000000, the sun's at least the world's; `world_mass` and `sun_mass` optional, whole mass units from 0 to 2147483647, what the world and the sun weigh for the fight's gravity, `gravity_constant` of `rules/fight_world.json` (see [fight-world.md](fight-world.md)): 0 or left out, the body pulls nothing): puts the bodies in the fight's own space (needs `models`, `directions` and the world's `body_radius`, of at most 8388607), when the pack's `rules/fight_world.json` allows as many with `scenery_bodies` (else none is placed): the world stands `world_distance` units from where the ship comes in, in its direction, of `body_radius`; the sun `sun_distance` units away in its direction, of the radius that looks as large as its `body_radius` does at the world's distance. They are solid keep-out spheres (see [fight-world.md](fight-world.md)), the ship can fly towards them and round them, and a `still` mesh is a body that is not solid |
| `sky` | `{"places": {...}}`: by a system's name in lower case, its `world` and its `sun` (either or both) at their true size as bodies of the fight's sky instead of its space (needs `bodies`, which says how large each looks; `rules/fight_world.json` must allow as many with `sky_bodies`, else none is placed, all or none): `radius` is the body's true size in whole units (1 to 2^40), and it stands as far off, in the direction `bodies` gives it, as makes it look as large as it does there (the world's `radius` times `world_distance` over the world's `body_radius`; the sun's the same over its apparent radius at `sun_distance`; the file is refused if that is past 2^40 units), so a world as large as the Earth (153,000,000 units at 24 units to the metre) stands 765,000,000 units off and looks as large as the one 25,000 units off of radius 5,000. A body of the sky is not solid: a ship flies through the place it is drawn at, and sees it by its direction and angular size from the eye (the sky's parallax is that of the true distance). It is drawn behind the ships. `mass` (0 to 2^48, 0 or left out: it pulls nothing) times 2^`mass_shift` (0 to 24) is what it weighs for the fight's gravity, from its true place: for the pull at the arrival to stay what the bodies of the fight's space gave, the mass is that mass times the square of the ratio of the true distance to the other. `radar_colour` (0 to 255) is the colour of its dot on the radar, the radar's own if left out. With a sky the `still` mesh of a world is a sky body too (it pulls nothing and is no dot) |

A second body may have another model as the game goes on:
[stand-ins](#what-stands-in-for-a-picture-or-a-model-as-the-game-goes-on-contentstand_insjson).

The bodies are meshes only: a presentation that draws no meshes shows none (they are still in the fight's space, with
their gravity), and a system whose bodies cannot all be placed (a fight that is not wide, rules that allow too few, a
cockpit while the drive runs) shows none. A body is in its place from the first frame of the arrival; it does not
grow in or fade.

#### Migrating from the flat discs

The bodies were once also drawn as flat discs cut from pictures (`pictures/<folder>/<system>.png`), and some keys
were only for those discs. The discs are gone, and some keys that stayed were renamed. The old keys below are no
longer read: a file that still has them is not refused for them, they are passed over without a word, and this table
is the only notice of the change. **Set the new keys by hand**: an old key is never read as its new one.

| Old key | Now |
|---|---|
| `scenery.folder`, `radius`, `dx`, `dy` | gone (the world's disc picture and its fixed place in the view) |
| `scenery.fade`, `distances.arrival`, `distances.departure` | gone (the disc's fade and its growing in and shrinking out) |
| `scenery.distances.body_radius` | `scenery.world.body_radius` (which already stood in for it) |
| `scenery.distances.resting` | `scenery.second.place_distance` (the unit of a second body's `place`; left out, the places are in whole units) |
| `scenery.world.folder`, `scenery.sun.folder`, `scenery.second.folder`, `second.places.*.picture` | gone (the folders and names of the disc pictures) |
| `scenery.world.light` (`[x, y]`, y down, on the world's picture) | `scenery.world.sun_side` (`[right, up]`, y up, as a level ship that faces the world sees it: give the old `y` with its sign turned) |
| a world's or sun's radar colour left out (the colour most of its picture had) | the radar's own colour: give `sky.places.*.{world,sun}.radar_colour`, or `models.places.*.world_radar_colour` and `sun_radar_colour` |

So an old file does not always load as it did:

- an old `distances.resting` is not taken as `second.place_distance`: without the new key a second body's `place` is
  in whole units, not scaled by `world_distance` over `resting`, so the body stands somewhere else;
- an old `world.light` is not taken as `sun_side`: without the new key the sun stands on the default side, `[-1, 0]`
  (to the left);
- an old `distances.body_radius` is not taken as `world.body_radius`: without the new key `bodies` is refused, as it
  needs the world's radius;
- a second body whose `towards` (the third part of its `place`) was under `resting` but is at or over the bodies'
  `world_distance` is refused until `place_distance` is given.

A system's bodies are drawn only as meshes now: a pack whose systems had a picture and no `models` shows no body
until it gives them meshes (`models`) and a place (`bodies`, and `sky` for their true size).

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

## What stands in for a picture or a model as the game goes on: `content/stand_ins.json`

```json
{
  "models": {"ark": {"var": "mod.my-game.ark_look", "of": ["ark", "ark_mended"]}},
  "pictures": {"systems/harbour": {"var": "mod.my-game.ark_look", "of": ["systems/harbour", "systems/harbour_mended"]}},
  "terrains": {"bridge": {"var": "mod.my-game.ark_look", "of": ["bridge", "bridge_lit"]}}
}
```

Each name on the left is shown as the name at the place its variable `var` holds in the list `of`, from 0 (a variable
never set holds 0). Where the value is under 0 or past the list's end, or no game is being played, the name itself is
shown. The variable is any of the game's: a script sets its own with `starspeed.vars.set`, and it is saved with the
game.

| Key | What it stands in for | When it is looked up |
|---|---|---|
| `models` | the `model` of a [second body](#the-far-off-bodies-of-a-system-scenery), by its name in the scenery's set; its place, radius, boxes and dock stay as they are, so a stand-in is made to the same scale (the same `radius` in the set's list) | as a cockpit or a 3D scene at the system is made |
| `pictures` | the picture of a system (its page's, and a plain talk's) and the `backdrop` of a [room](rooms.md), by its name under `pictures/` without `.png`; a room's stand-in is a picture of the same size and colours | as the page, the talk or the room is made |
| `terrains` | the `terrain` of a [conversation](layouts-talk.md#the-scene-a-pack-gives), by the scene's name; not its `ship_terrain`. A stand-in is a terrain scene of the same size | as the talk is made |

What is on display does not change until it is made again. Every key is optional; a list has 1 to 256 names. A key the
file does not know, a value of another kind or an empty list stops the launcher, which names the file and the place in
it; `starspeed-pack check` tells of a stand-in that is not there. Schema:
[`stand_ins.schema.json`](../schemas/stand_ins.schema.json).

## The angle tables

A pack's game has the arithmetic of angles the fights, the flight and the models use worked out in code, the same on
every platform; it gives no file for them.

## content/ship_stats.json

The book of the species' ships (the same text form the original games' ship tables use) is
given as the text of `content/ship_stats.json`; a bad one stops the launcher, naming the file.

## scenes/2d/<name>.json: a flip-book scene

A scene of frames shown in turn, with the picture that holds them in `scenes/2d/`; see
`schemas/flipbook_scene.schema.json`. A conversation or the ending shows it as it shows an
original's scene. The picture may be in full colour (an RGB or RGBA PNG), and its alpha then says what is clear, soft
edges and all; a speaker's needs `format = 12`, that of [the ending](layouts-ending.md#an-ending-in-full-colour)
`format = 11`. In a palette picture colour 0 is clear. A speaker's frames in full colour may be drawn over a terrain of
either kind, and bring no colours for the talk's words. `loop` names the frames in order and
`ticks_a_frame` how long each stays.
