# Models: how they are made and what they follow

Ten ship models in `models/*.glb` and their collision boxes in `content/ships.json`, all written by `tools/ships.py`.
(The nineteen models of the systems' worlds and suns, the ark and the three stations are at the end, under "The worlds and the suns".)

## Rebuild

From `games/long_ebb/` (Blender 5.3; give Blender the script's full path if it runs in a sandbox):

    blender --background --factory-startup --python tools/ships.py            # all ten and ships.json
    blender --background --factory-startup --python tools/ships.py -- hammer  # one (ships.json is updated)
    python3 tools/check_models.py      # validator, triangle counts, bounds against the boxes, colours
    python3 tools/models_ledger.py     # writes ledger/models.toml
    python3 tools/check_ledger.py models
    python3 tools/preview.py OUT_DIR   # contact sheets: <name>.png (three views and two close), sheet.png, lineup.png,
                                       # tug_cradle.png (the hornet seated), tug_panel.png (the tug over the room's panel)

`ships.py` needs only Blender's own Python. `check_models.py` needs trimesh, numpy and `gltf_validator`;
`preview.py` needs numpy and Pillow; `check_ledger.py`, `models_ledger.py` and `glb_read.py` are standard library.

The files rebuild byte for byte. Blender's exporter does not always write a primitive's triangles in the same
order, so `ships.py` writes each exported file again with its points and triangles sorted and its data laid out
afresh (`settle`), and it always builds all ten in the same order (the tug last), keeping only those asked for.

## Conventions (the same for all ten)

- **Scale:** 1 unit is 1 metre. The player's tug is 17.9 across, 15.5 high and 43.3 long (how that was worked out is
  under "The tug" below).
- **Axes:** glTF's own: +Y up, +Z forward (the nose), so +X is the ship's left. Nothing is scaled or turned by a
  node: the points in the file are the final ones.
- **Origin:** the centre of mass, taken as the centre of volume of the model's solid pieces (each piece counted
  whole, overlaps included), and held on the centre line.
- **Shading:** flat. Every face has its own normals; no pictures, no texture coordinates.
- **No two materials in one plane where seen:** a face laid over a face of another material in the same plane is drawn
  at the same depth, and which shows changes from pixel to pixel as the ship turns. A plate laid on another stands a
  centimetre proud of it (the tug's engine-house ports over the rust patch on its port flank; the cradle's cross bar is
  a centimetre narrower each side than the arms it meets). The test
  `long_ebb_cockpit.no_two_materials_of_the_tug_lie_on_one_another_where_they_are_seen` holds the tug to it.
  The ark's windows and lamps stand 0.4 to 2.6 thousandths of a unit (7 to 44 units of a fight) out of her hull, seen
  from tens of thousands of units in the 3D scenes. The game's depth tells faces apart to a few thousandths of a unit
  there, and her meshes in `models/ships.json` and `models/bodies.json` also give a `decal_gap` of 0.004 (her model's
  units; `DECAL_GAP` in `tools/fight_tables.py` and `tools/bodies3d.py`), which has the game test each face that lies
  so over another a little nearer, one or two layers of 2^-23 of the depth (54 units at 30,000 units from the eye;
  docs: the meshes' list in `ship-content.md`); the test
  `long_ebb_scene3d.the_arks_windows_lie_over_her_hull_and_are_raised_over_it` holds her to it.
- **Lamps' glows:** every list the tools write (`models/ships.json`, `models/fleet.*.json`, `models/bodies.json`)
  gives the same `lamp_glow`, read from `tools/lamp_glow.json`: one glow to each lamp, at 60 per cent of the full
  glow's strength and 70 per cent of its reach, at most 12 pixels past the lamp (the drive's burn takes the same from
  `burn_glow` in `layouts/cinematic.json`). The lamps are on the ark, the stations, the worlds Anvil, Lectern,
  Slag and Shepherd, and the tug (its four round lamps: `LAMPS` in `ships.py`); no other ship has one. To make the lights stronger or softer, change that file, run
  `python3 tools/fight_tables.py`, write `models/bodies.json` again (`python3 tools/bodies3d.py .`, or its `set_list`
  alone) and `python3 tools/models_ledger.py`.
- **Size limit:** under 2,000 triangles; the largest (the hammer, the one capital ship) has 1,884 and the hornet
  (which the player sees closest) 1,672. The tug alone may have up to 3,000 and has 2,996: it carries five bays of
  machinery, three launch bays, a wheelhouse and towing gear on a hull of 43 m, each of them a made thing with
  depth of its own and none of them a flat mark, and at 2,000 either the hull went back to a slab or the bays to
  tokens. `check_models.py` holds both limits.

## Colours

`tools/ships_colours.json` holds the thirty-five base colours, one flat material each (no metal, full roughness), named
by its key (`orrow_iron`, `sesh_sail`, ...). Each is an entry of the shared palette (`tools/palette.json`, entries 1
to 224), named in the file's `entries`: `python3 tools/colours.py` sets every colour to the nearest entry (in Oklab)
among the ramps its fleet may use, and `python3 tools/colours.py --check` (which `check_models.py` runs) fails if one
is not the entry it names. A colour is added there only when a fleet needs one that it has not got: the Orrow have
`orrow_slag` (what ran and set) and `orrow_soot` (gun barrels and seams), the Sesh `sesh_kelp`, and the Vellid
`vellid_frame` (spars) and `vellid_lamp` (lanterns), and the tug its rust paint and what the engine room's panel
shows (`tug_paint`, `tug_rust`, `tug_steel`, `tug_cabin`, `tug_burn`, `tug_tank`, `tug_core`, `tug_lamp_white`, `tug_lamp_red`,
`tug_lamp_green`).

The colour written as a material's base colour is the display value (the hex value over 255), with no conversion
to linear light, because the game's flat painter uses the base colour as it stands. A viewer that follows the
glTF rule (base colours are linear) shows them lighter than meant.

Which fleet is which, at a glance: the Orrow are dark iron with ember orange and runs of red slag, eight-sided
forgings with stacks and open bells; the Sesh are teal with pale green sails spread in a V, gold battens and dark
kelp, thin and tall; the Vellid are pale lilac folded paper on dark spars with salmon lanterns, wide and creased;
everything the tug launches is worn white with hazard yellow, and the tug itself is rust-painted with a teal
cabin, blue steel and pale blue burn, wearing the same hazard yellow, grey and dark as its craft.

Each ship is made to be told from the others at 50 to 100 pixels and from ahead or astern, which is how a fight
shows it: nothing is a single flat sheet seen edge on (the skiff's sails are swung out, the kite's wings are creased
and set nose up), and each has lit parts (faces, throats, lamps, lanterns) at both ends.

## The models

| File | What | Size across x up x along (m) | Boxes |
|---|---|---|---|
| `hammer.glb` | Orrow capital ship: a forged eight-sided head across the bow with hot faces, a great gun, a citadel and two twin guns; a hooped shaft with four slag pots and a keel; a furnace astern with three open bells, two stacks, grilles and skegs | 31.4 x 26.1 x 81.0 | head, shaft, stern |
| `spark.glb` | Orrow escort: a small hammer, an eight-sided hull with a gun bar across the nose, a hooded slit, two stacks, an open bell, riveted skirts and drooped fins with tip pods | 11.7 x 5.8 x 15.5 | body, bar, fins |
| `skiff.glb` | Sesh raider: an open canoe with an upswept prow, a harpoon and a lump of comet ice, no cabin: the field that holds the riders' air is a dome over their place on the deck, across the keel between the harpoon and the ice, shown as its ribs of light (three thin hoops and a ridge, in the sails' pale green, which weigh nothing); two battened sails in a V, two banded floats on arched struts with webs, streamers of kelp | 12.3 x 12.7 x 20.6 | hull, sail, float_left, float_right |
| `kite.glb` | Vellid courier: a banded moth body, creased fore wings with lamp eyes, drooped hind wings, a sail on its back, a lantern on a bow pole, one under each wing tip and three on the tail | 29.1 x 12.2 x 36.1 | body, wing_left, wing_right, tail |
| `gnat.glb` | the homing craft: a dart with a red seeker and a probe, a dark motor with an open nozzle, four fins with hazard tips, four vanes | 1.3 x 1.3 x 3.5 | body |
| `hornet.glb` | the flown drone: ark salvage once built for a pilot and refitted to fly from the tug (the seat under its bubble stays, empty), cheek intakes, a banded engine behind a narrow waist, two pairs of wings, skids | 6.5 x 2.0 x 6.2 | body, wings |
| `maul.glb` | the ram drone: a blunt head, four boosters | 2.8 x 2.8 x 5.1 | head, body |
| `hail_buoy.glb` | the hail buoy: a ball in a hazard ring on struts, an open dish with a lamp on its feed, a beacon, a pack with a handle, three masts | 2.5 x 2.4 x 2.5 | body |
| `bolt.glb` | a heavy shot: a bright splinter with three blades | 1.8 x 1.5 x 5.0 | body |
| `tug.glb` | the player's salvage tug: an engine house aft with the drive's drum on its back and three bells in a heat shield astern; a spine forward of it between two wells, with the power casing and its radiators, the screens' projector and the eyes' mast on its back, the lance slung along its port side and the ice tanks and the winch along its starboard side; a glazed wheelhouse over a fendered bow; two keels with a launch tunnel between them, the gnats' magazine, the maul's bay and the hornet's cradle | 17.9 x 15.5 x 43.3 | hull, keel_left, keel_right, stern, cabin |

## The tug

The tug is seen only from a craft it has launched (the fight draws the second of the player's side's meshes where the
tug is). It is the ship the engine room's panel (`pictures/room_back.png`, built by `tools/machines.py`) shows from
above, turned inside out: the panel has the stern at its left and the port side at its top, 936 units from the after
frame to the forward one, and the hull is 38 m between the same two (a unit is 0.0406 m), so every bay stands on the
tug's back where its sockets are on the panel. `preview.py` writes `tug_panel.png`, the one over the other.

The panel is a diagram and the tug is a machine, so the hull shows what each bay is for and not the panel's
shapes: each bay is a piece of machinery in the place and the order the panel has it, and each socket is an
access plate, a jacket or a housing on it. A socket the game starts with empty (two of the drive's, one of the
lance's, two of the screens', one cell) is a capped flange (on the lance a bare one), and nothing is lit that would
not be: the hub, the projector, the bells' throats, the muzzle, the lamps and the ports.

| Bay (`rules/ship.json`) | Sockets | On the panel | On the hull |
|---|---|---|---|
| `drive` | 8 | the coil ring aft round the reactor's hub | the engine house, the full width, its upper edges cut back and its tail drawn in; on its back a dark eight-sided drum 12 m across with a hazard band round its foot, eight access plates in a ring (coils grey, bells blue steel, by turns) and the hub alight under its cap; astern a heat shield in a flared skirt with four bell mounts in a row, three bells with lit throats and the starboard outer mount capped and barred |
| `power` | 4 | the cell bank, a column across the room forward of the drive | a dark casing across the spine forward of the drum with a plate over each cell from port to starboard, a blue radiator standing out from each end of it, and cable trunks aft to the drum and forward to the screens and the eyes |
| `lance` | 6 | the bench along the top wall towards the bow | a gun slung along the port side of the spine on brackets over the port well: a breech housing, a jacket for each emitter, a pale ring for each lens, the barrel run out over the forecastle past the bow to a muzzle, and on the well's floor the hazard line the panel paints beside it |
| `screens` | 6 | the six-sided frame amidships about its projector | a six-sided steel bed amidships, a little to starboard, the projector (pale blue) in its middle and a housing for each screen round it |
| `eyes` | 4 | the mount forward of the screens | a mast on a bed forward with a dome at its head and a cross-tree: an Ebb clock (a white dome) at each end across, a range eye (a box that looks ahead) at each end along |

Also from the panel: the three tanks of ballast ice strapped in a cradle in the starboard well (the panel's lower
wall), the two accumulators by the drum to port, and the fans in the after corners. Its own, as a tug: a towing
winch on the starboard shoulder of the forecastle with its cable led to two bitts at the bow, a towing hook under
the bells, a fender strake along each side where the hull meets its keel, a belt round the bow and two push knees
on its face. The wheelhouse has a mast with a yard and a lamp, a scanner's dome and two searchlights on its roof.

**Its four lamps** are round glasses of twelve sides set into raised collars (`round_lamp` in `ships.py`): red to
port and green to starboard, each in the middle of the first panel of the flank that turns in to the bow, square to it
(collars 0.8 m across);
a white one on the bow between the push knees (1.16 m), and a white one astern on the heat shield, between the bells and
inside the skirt (0.84 m). Their glasses are materials with an emissive factor, so the game shows them alight however
the light falls and lays a soft glow about them. The light each casts is in `content/model_looks.json`, a third of a
metre off its glass and without a `halo`: move the two together
(`long_ebb_cockpit.the_tugs_lamps_shine_from_just_off_the_glasses_the_model_has_for_them`). A collar runs back to one
point deep in the hull, and so do the thin plates that lie on the hull (`inlay`): what is out of sight costs
the fewest triangles, which is what left room for the lamps.

The launch bays, one for each kind of craft (the store holds six craft: four gnats, the hornet and the maul):

| Craft | Bay | Where |
|---|---|---|
| hornet (6.5 across, 2.0 high, 6.2 long) | the cradle: two rails under the roof of the tunnel between the keels, an arm that holds the craft by its back, a launch rail running forward to a hazard stop at the tunnel's mouth, hazard lips along the keels and a lamp at each corner. The tunnel is 9 m wide and 4.7 m high and open below and ahead, so the craft has 1.25 m each side, 1.1 m above and 1.6 m below | under the hull on the centre line, amidships |
| gnat (1.3 across, 3.5 long) | the magazine: a white block of six tubes 1.4 m apart, four with a red seeker showing and the lower two empty (the store's six craft could all be gnats) | the nose of the port keel |
| maul (2.8 across, 5.1 long) | the hornet's cradle (it leaves from the same tunnel, 2 units lower); the short heavy tube between two hazard jaws on the nose of the starboard keel is only stowage now, its hatch shut | under the hull on the centre line, amidships |

The pod's round hatch is in the starboard side forward; the crew's lock (2.1 m high, under a hazard lintel) is opposite
it in the port side, with a step. Hatches are shut; only the cradle is open. The model has no craft in it (`preview.py` seats the
hornet's own model in the cradle for `tug_cradle.png`).

**Where craft leave from.** Each kind of craft leaves from its own bay, by `launch_at` of its kind in
`rules/fight_shape.json`: a place relative to the tug's centre of mass (the model's origin) in the fight's axes and units
(x across, y ahead, z up, 24 to a metre), turned with the tug's heading. They are the `content/ships.json` marks
(metres, the model's frame) with y and z exchanged: `python3 tools/fight_tables.py --check` fails if they differ.

| Craft | Mark | `launch_at` |
|---|---|---|
| hornet | `cradle` (0, -4.1667, 0): 100 units straight under the centre, as the fight dropped every craft before, so the hornet appears seated in the cradle and flies out of the tunnel's mouth (`ships.py` builds the cradle about it: `LAUNCH_DROP`) | 0, 0, -100 |
| gnat | `gnat_magazine` (6.5, -4.2638, 16.6347): the port keel's nose, the gnat's centre 2.15 m ahead of the keel's tip so the whole 3.5 m of it is clear of the keel | 156, 399, -102 |
| maul | `maul_bay` (0, -4.25, 0): the hornet's tunnel, straight under the centre like the cradle's mark but 102 units down: the maul's boxes reach 34 units above its centre, so at 102 their top just meets the underside of the hull's box (68 under the centre) and none of it lies inside the tug; at the cradle's 100 it did | 0, 0, -102 |

Each mark lies ahead of the bay's tip, not inside the keel: a craft must not start inside a box of the tug
(`long_ebb_fights.each_craft_starts_clear_of_the_tug_at_the_bay_it_leaves_from` checks each craft's own boxes against the
tug's). The hornet at the cradle is 3 units under the hull's box. `homing_drop` (0, -2.0833, 0) is the place of the
fight's old single drop for a homing craft (50 units) and is no longer used. A launched craft keeps the tug's heading
and its view, only its start differs. The maul is pushed down out of its bay before it flies (`eject_speed` 80 and
`eject_frames` 20 of its kind in `rules/fight_shape.json`: about 10 units a frame straight down in the tug's frame, 200
units in all, with its drive off and its steering locked; then it lights and is flown from a speed of 0 up to 250; the push's drift is then taken back over `eject_release_frames`, 15, so it flies along its nose).

**Its centre of mass** is kept where the first model of the tug had it (`TUG_CENTRE` in `ships.py`: 4.09 m below the deck and
22.23 m aft of the bow), because the boxes and the launch
places are measured from it and the fights are tuned on them. A block of ballast inside the spine, unseen, is
placed by `ships.py` to bring the centre there whatever else changes; it stops if the block would no longer lie
inside the hull. The five boxes are likewise the first model's to the fight's unit (a twenty-fourth of a metre).

**Its size**, from what has to fit:

| Part | Metres |
|---|---|
| the hornet with room round it: the tunnel | 9 wide (6.5 and 1.25 each side), 4.7 high |
| a keel each side of the tunnel: a passage 2 m wide and the machinery beside it; a gnat tube is 1.4, the maul's 3.2 | 4 wide each, so 17 across the hull |
| two decks of 3 m over the tunnel (the engine house and the spine; the wells amidships are cut down to 1.7 m and the forecastle's shoulders to 3.9) | 6 high, so 10.7 from the keels' feet to the deck |
| what stands on the deck: the drum, the cabin (2.5), the mast | to 15.5 high in all |
| the bells: three fitted of four mounts, 3.6 across the mouth | 3 long |
| the drive's drum (eight sockets of 1.7 on a ring of 8.6) | 12 of the length |
| the cell bank (four cells of 1.5 by 1.9) | 2.5 |
| the lance's bench (six sockets of 1.5 by 1.7), the screens' frame (9 across) and the eyes' cross (5.6) beside and ahead of each other | 16 |
| the cabin and the bow | 4.5 |
| in all | 43.3 long (the hammer is 81, the kite 36, the skiff 21, the spark 15, the hornet 6.2) |

At 24 units to a metre that is 1,040 units, the length of the ship the fight's rules give the player (`player_radius`
512). The other nine models keep their sizes: beside a tug of this size the hornet, gnat and maul fit their bays, a
spark is a third of its length, a skiff half, a kite's body shorter and far slighter, and the hammer nearly twice as
long and six times its bulk.

## `content/ships.json`

For each model: `model` (its file), `triangles`, `size`, `radius` (the farthest point from the origin), `bounds`
and `boxes`, and for the tug `marks` (the places craft leave from). A box is a name and two opposite corners, `min` and `max`, in metres in the model's own frame. Each
box is the bounds of the pieces that make up that part of the ship, so every point of the model is inside at
least one of its boxes, and the boxes of one model may overlap. The game turns these into whatever units and
layout its fight code wants.

### How closely the boxes hug the models

Ships collide by these boxes, so a box that is mostly air stops a ship in empty space. A part's one box is cut into a
grid by `m.slice(name, nx, ny, nz)` in its model: `nx`, `ny`, `nz` cells across, up and along, each written as a box
`name_0`, `name_1`, ... that is the bounds of the part's triangles cut at the cell's walls (so a slanted wing becomes a
stair of boxes, not one big box), and never under 0.8 m thick (0.55 m for the fleets' small ships). Only the boxes change; the mesh, its origin and its ledger
line do not. `python3 tools/box_coverage.py` prints, for each model that has boxes and as the fights read them
(`content/hit_boxes.json`, whole game units), the share of points sampled over the mesh's triangles that lie inside the boxes and the share of the
boxes' volume that is empty (a 64 x 64 x 64 voxel fill of the mesh); `--check` (the ctest `long_ebb.box_coverage`)
fails under 90 % of points, over 40 % empty (or its `LOOSE` figure), a box side under 20 units or over 64 boxes in a model. Every model has all its points inside (the boxes are the bounds of the triangles, so this holds by construction; it is the air and the thin sides that the check holds). The hammer reaches 40 % empty;
the others hold thin slanted plates (the kite's and the skiff's sails, the hornet's wings, the missile's fins) that
boxes along the axes cannot hug (even forty boxes leave about half the kite's or the hornet's volume empty), so they are
listed in `LOOSE` in the tool with the most air they now have: they may not get looser. A box turned to fit a plate
would do better; the fights have none. The fights reject more than 64 boxes to a model; a model has between 3 and 14.
The tug's five boxes are not cut: its cabin box holds the eye of the view (`eye` of `layouts/cockpit.json`).
The wheelhouse's glass (the material `tug_cabin`) is a box with a sloped bow. Its four upright faces that look nearest ahead,
right, astern and left are the four windows the view can look out of (`windows` of `layouts/cockpit.json`, taken in that order
by V); `layouts.py` reads them from `tug.glb` and puts the eye in the middle of each face, a quarter of a metre inside it, looking
along its outward normal (the side faces are tilted 4 degrees toward the bow, so left is 49846 of 65536 round and right 15690). The two
slanted faces of the bow are glass too and are not windows.

## Choices made where nothing was laid down

- The sizes above.
- The buoy's file is `hail_buoy.glb` (an underscore, no space).
- Left and right in box names are the ship's own, looking forward.
- The bolt is the Orrow hammer's heavy shot, so it has ember colours of its own (`bolt_core`, `bolt_edge`).
- `tools/check_ledger.py` checks any area's ledger, or all of them: a ledger may list `directories` whose every
  file must be listed in it. `check_ledger.py assets` (also part of the default) checks `ASSETS.toml`, the provenance
  ledger: it lists the art and audio files only, as `tools/art_and_audio.toml` defines them (see the README).

## The worlds and the suns

Nineteen more models in `models/`, the set `bodies` (`models/bodies.json`), are the world of each system (moons,
worlds, a comet with its tails), the ark (`ark.glb`), which lies at Harbour's world as a second body of that place, the sun of each (`<place>_sun.glb`), for the
cockpit's window, and three stations, one a people (`<place>_station.glb` for Lectern, Anvil and Shepherd; `tools/stations.py`, `tools/stations.md`), which keep the ships' axes as the ark does and which no place is given yet. `tools/bodies3d.py` writes them without Blender (`python3 tools/bodies3d.py .`), with a seed for
each place, and `check_models.py` and `models_ledger.py` take them in beside the ships. They follow other rules than
the ships (1 unit is the radius of the picture's circle, +y is the axis a body turns about, and every material is a
run of palette entries from its unlit colour to its lit one), and the game does not draw them yet:
`tools/bodies3d.md` has the rules, what the game can draw today and what it would have to do, and
`tools/bodies_pair.md` the pack's data for a world and a sun together. The ark alone keeps the ships' axes (+y up,
+z forward), so that she can be used as a ship or as scenery later; her length, origin and parts are in
`tools/bodies3d.md`. She alone of them has a triangle budget of her own (under 3,500, where a sun, a station and the
comet's tails keep the ships' 2,000 and a world has 20,000): her model is `tools/ark_mk2.py`'s, the ship as she was
rebuilt with rows of windows along the whole hull and an airlock in her flank, and her pictures are drawn
from the same builder (`tools/bodies3d.md`, "The ark"). One file more stands beside the nineteen and is in no set's
list: `ark_unfurled.glb`, the ark with the four sails that are stowed in her ring spread out of it (under 3,800
triangles; it alone reaches beyond the unit circle), which the game does not read yet.
