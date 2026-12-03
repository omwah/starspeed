# Models: how they are made and what they follow

Ten models in `models/*.glb` and their collision boxes in `content/ships.json`, all written by `tools/ships.py`.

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
- **Size limit:** under 2,000 triangles; the largest (the hammer, the one capital ship) has 1,884, the tug 1,882 and the
  hornet (which the player sees closest) 1,672.

## Colours

`tools/ships_colours.json` holds the thirty-three base colours, one flat material each (no metal, full roughness), named
by its key (`orrow_iron`, `sesh_sail`, ...). Each is an entry of the shared palette (`tools/palette.json`, entries 1
to 224), named in the file's `entries`: `python3 tools/colours.py` sets every colour to the nearest entry (in Oklab)
among the ramps its fleet may use, and `python3 tools/colours.py --check` (which `check_models.py` runs) fails if one
is not the entry it names. A colour is added there only when a fleet needs one that it has not got: the Orrow have
`orrow_slag` (what ran and set) and `orrow_soot` (gun barrels and seams), the Sesh `sesh_kelp`, and the Vellid
`vellid_frame` (spars) and `vellid_lamp` (lanterns), and the tug its rust paint and what the engine room's panel
shows (`tug_paint`, `tug_rust`, `tug_steel`, `tug_cabin`, `tug_burn`, `tug_tank`, `tug_core`, `tug_go`).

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
| `skiff.glb` | Sesh raider: a canoe with an upswept prow, a harpoon and a lump of comet ice, two battened sails in a V, two banded floats on arched struts with webs, streamers of kelp | 12.3 x 12.7 x 20.6 | hull, sail, float_left, float_right |
| `kite.glb` | Vellid courier: a banded moth body, creased fore wings with lamp eyes, drooped hind wings, a sail on its back, a lantern on a bow pole, one under each wing tip and three on the tail | 29.1 x 12.2 x 36.1 | body, wing_left, wing_right, tail |
| `gnat.glb` | the homing craft: a dart with a red seeker and a probe, a dark motor with an open nozzle, four fins with hazard tips, four vanes | 1.3 x 1.3 x 3.5 | body |
| `hornet.glb` | the flown craft: one seat under a bubble, cheek intakes, a banded engine behind a narrow waist, two pairs of wings, skids | 6.5 x 2.0 x 6.2 | body, wings |
| `maul.glb` | the ram: a blunt head, four boosters | 2.8 x 2.8 x 5.1 | head, body |
| `hail_buoy.glb` | the hail buoy: a ball in a hazard ring on struts, an open dish with a lamp on its feed, a beacon, a pack with a handle, three masts | 2.5 x 2.4 x 2.5 | body |
| `bolt.glb` | a heavy shot: a bright splinter with three blades | 1.8 x 1.5 x 5.0 | body |
| `tug.glb` | the player's salvage tug: a hull of two decks over two keels with a launch tunnel between them, the engine room's five bays along its back, four bell mounts astern (three bells), a glazed cabin at the bow, the gnats' magazine, the maul's bay and the hornet's cradle | 17.9 x 15.5 x 43.3 | hull, keel_left, keel_right, stern, cabin |

## The tug

The tug is seen only from a craft it has launched (the fight draws the second of the player's side's meshes where the
tug is). It is the ship the engine room's panel (`pictures/room_back.png`, built by `tools/machines.py`) shows from
above, turned inside out: the panel has the stern at its left and the port side at its top, 936 units from the after
frame to the forward one, and the hull is 38 m between the same two (a unit is 0.0406 m), so every bay stands on the
tug's back where its sockets are on the panel. `preview.py` writes `tug_panel.png`, the one over the other.

| Bay (`rules/ship.json`) | Sockets | On the panel | On the hull |
|---|---|---|---|
| `drive` | 8 | the coil ring aft round the reactor's hub | a dark eight-sided drum 12 m across on the after deck with a hazard band round its foot, the hub alight in its middle, and eight caps in a ring: coils (yellow) and bells (steel) by turns; astern, four bell mounts in a row |
| `power` | 4 | the cell bank, a column across the room forward of the drive | a dark bank across the deck forward of the drum with four cells in a row from port to starboard |
| `lance` | 6 | the bench along the top wall towards the bow | a grey bench along the port shoulder, three emitters (red) and two lenses (pale blue) in it, its barrel run out past the bow, and the hazard line the panel paints beside it |
| `screens` | 6 | the six-sided frame amidships about its projector | a six-sided steel plate amidships, a little to starboard, the projector (pale blue) in its middle and six caps round it |
| `eyes` | 4 | the mount forward of the screens | a yellow cross forward with a dome at each end and a lamp in its middle |

Each socket shows as a cap; a socket the game starts with empty (two of the drive's, one of the lance's, two of the
screens', one cell) shows as a hazard blanking plate, and the fourth bell mount (the starboard outer) is blanked and
crossed out. Also from the panel: the three tanks of ballast ice slung along the starboard shoulder (the panel's lower
wall), the two accumulators by the drum to port, and the fans in the after corners. The spares' rack on the room's
forward wall is under the cabin.

The launch bays, one for each kind of craft (the store holds six craft: four gnats, the hornet and the maul):

| Craft | Bay | Where |
|---|---|---|
| hornet (6.5 across, 2.0 high, 6.2 long) | the cradle: two rails under the roof of the tunnel between the keels, an arm that holds the craft by its back, a launch rail running forward to a hazard stop at the tunnel's mouth, hazard lips along the keels and a lamp at each corner. The tunnel is 9 m wide and 4.7 m high and open below and ahead, so the craft has 1.25 m each side, 1.1 m above and 1.6 m below | under the hull on the centre line, amidships |
| gnat (1.3 across, 3.5 long) | the magazine: a white block of six tubes 1.4 m apart, four with a red seeker showing and the lower two empty (the store's six craft could all be gnats) | the nose of the port keel |
| maul (2.8 across, 5.1 long) | a short heavy tube 3.2 m across inside, its hatch shut, between two hazard jaws | the nose of the starboard keel |

The pod's round hatch is in the starboard side forward; the crew's lock (2.1 m high, under a hazard lintel) is opposite
it in the port side. Hatches are shut; only the cradle is open. The model has no craft in it (`preview.py` seats the
hornet's own model in the cradle for `tug_cradle.png`).

**Where craft leave from.** The fight puts a launched craft straight below the tug's centre of mass (the model's
origin), with the tug's heading: the hornet and the maul 100 units down (`launch_drop` and four ticks of
`launch_drop_per_tick` in `rules/fight.json`; 4.17 m at 24 units to a metre), a gnat 50 units down (`homing_drop`,
2.08 m). `ships.py` builds the cradle about the first of these (`LAUNCH_DROP`), so the hornet appears seated in its
cradle and flies out of the tunnel's mouth; if those rules change, change `LAUNCH_DROP` and `HOMING_DROP` to match
and rebuild. The fight has one place for all three kinds, so a gnat appears under the tunnel's roof above the cradle
and the maul in the cradle, not at their bays on the keels. `content/ships.json` gives these places for the tug as
`marks` (metres, the model's frame): `cradle` (0, -4.16, 0), `homing_drop` (0, -2.08, 0), `gnat_magazine`,
`maul_bay` and `pod_hatch`.

**Its size**, from what has to fit:

| Part | Metres |
|---|---|
| the hornet with room round it: the tunnel | 9 wide (6.5 and 1.25 each side), 4.7 high |
| a keel each side of the tunnel: a passage 2 m wide and the machinery beside it; a gnat tube is 1.4, the maul's 3.2 | 4 wide each, so 17 across the hull |
| two decks of 3 m over the tunnel | 6 high, so 10.7 from the keels' feet to the deck |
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

## Choices made where nothing was laid down

- The sizes above.
- The buoy's file is `hail_buoy.glb` (an underscore, no space).
- Left and right in box names are the ship's own, looking forward.
- The bolt is the Orrow hammer's heavy shot, so it has ember colours of its own (`bolt_core`, `bolt_edge`).
- `tools/check_ledger.py` checks any area's ledger, or all of them: a ledger may list `directories` whose every
  file must be listed in it.
