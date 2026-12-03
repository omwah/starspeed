# Models: how they are made and what they follow

Nine models in `models/*.glb` and their collision boxes in `content/ships.json`, all written by `tools/ships.py`.

## Rebuild

From `games/long_ebb/` (Blender 5.3; give Blender the script's full path if it runs in a sandbox):

    blender --background --factory-startup --python tools/ships.py            # all nine and ships.json
    blender --background --factory-startup --python tools/ships.py -- hammer  # one (ships.json is updated)
    python3 tools/check_models.py      # validator, triangle counts, bounds against the boxes, colours
    python3 tools/models_ledger.py     # writes ledger/models.toml
    python3 tools/check_ledger.py models
    python3 tools/preview.py OUT_DIR   # contact sheets: <name>.png (three views and two close), sheet.png, lineup.png

`ships.py` needs only Blender's own Python. `check_models.py` needs trimesh, numpy and `gltf_validator`;
`preview.py` needs numpy and Pillow; `check_ledger.py`, `models_ledger.py` and `glb_read.py` are standard library.

The files rebuild byte for byte. Blender's exporter does not always write a primitive's triangles in the same
order, so `ships.py` writes each exported file again with its points and triangles sorted and its data laid out
afresh (`settle`), and it always builds all nine in the same order, keeping only those asked for.

## Conventions (the same for all nine)

- **Scale:** 1 unit is 1 metre. The player's tug is 12 across, 9 high and 22 long (it has no model; its size and
  one box are in `ships.json` under `tug`).
- **Axes:** glTF's own: +Y up, +Z forward (the nose), so +X is the ship's left. Nothing is scaled or turned by a
  node: the points in the file are the final ones.
- **Origin:** the centre of mass, taken as the centre of volume of the model's solid pieces (each piece counted
  whole, overlaps included), and held on the centre line.
- **Shading:** flat. Every face has its own normals; no pictures, no texture coordinates.
- **Size limit:** under 2,000 triangles; the largest (the hammer, the one capital ship) has 1,884, and the next (the
  hornet, which the player sees closest) 1,672.

## Colours

`tools/ships_colours.json` holds the twenty-five base colours, one flat material each (no metal, full roughness), named
by its key (`orrow_iron`, `sesh_sail`, ...). Each is an entry of the shared palette (`tools/palette.json`, entries 1
to 224), named in the file's `entries`: `python3 tools/colours.py` sets every colour to the nearest entry (in Oklab)
among the ramps its fleet may use, and `python3 tools/colours.py --check` (which `check_models.py` runs) fails if one
is not the entry it names. A colour is added there only when a fleet needs one that it has not got: the Orrow have
`orrow_slag` (what ran and set) and `orrow_soot` (gun barrels and seams), the Sesh `sesh_kelp`, and the Vellid
`vellid_frame` (spars) and `vellid_lamp` (lanterns).

The colour written as a material's base colour is the display value (the hex value over 255), with no conversion
to linear light, because the game's flat painter uses the base colour as it stands. A viewer that follows the
glTF rule (base colours are linear) shows them lighter than meant.

Which fleet is which, at a glance: the Orrow are dark iron with ember orange and runs of red slag, eight-sided
forgings with stacks and open bells; the Sesh are teal with pale green sails spread in a V, gold battens and dark
kelp, thin and tall; the Vellid are pale lilac folded paper on dark spars with salmon lanterns, wide and creased;
everything the tug launches is worn white with hazard yellow.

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

## `content/ships.json`

For each model: `model` (its file), `triangles`, `size`, `radius` (the farthest point from the origin), `bounds`
and `boxes`. A box is a name and two opposite corners, `min` and `max`, in metres in the model's own frame. Each
box is the bounds of the pieces that make up that part of the ship, so every point of the model is inside at
least one of its boxes, and the boxes of one model may overlap. The game turns these into whatever units and
layout its fight code wants.

## Choices made where nothing was laid down

- The sizes above, and the tug's size.
- The buoy's file is `hail_buoy.glb` (an underscore, no space).
- Left and right in box names are the ship's own, looking forward.
- The bolt is the Orrow hammer's heavy shot, so it has ember colours of its own (`bolt_core`, `bolt_edge`).
- `tools/check_ledger.py` checks any area's ledger, or all of them: a ledger may list `directories` whose every
  file must be listed in it.
