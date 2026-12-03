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
- **Size limit:** under 2,000 triangles; the largest (the hornet, which the player sees closest) has 1,672, and the
  next (the hammer) 804.

## Colours

`tools/ships_colours.json` holds the twenty base colours, one flat material each (no metal, full roughness), named
by its key (`orrow_iron`, `sesh_sail`, ...). Each is an entry of the shared palette (`tools/palette.json`, entries 1
to 224), named in the file's `entries`: `python3 tools/colours.py` sets every colour to the nearest entry (in Oklab)
among the ramps its fleet may use, and `python3 tools/colours.py --check` (which `check_models.py` runs) fails if one
is not the entry it names. The models were rebuilt with these colours; the shapes, `content/ships.json` and the
boxes did not change.

The colour written as a material's base colour is the display value (the hex value over 255), with no conversion
to linear light, because the game's flat painter uses the base colour as it stands. A viewer that follows the
glTF rule (base colours are linear) shows them lighter than meant.

Which fleet is which, at a glance: the Orrow are dark iron with ember orange and are square; the Sesh are teal
with a pale green sail and are thin and tall; the Vellid are pale lilac, flat and wide; everything the tug
launches is worn white with hazard yellow.

## The models

| File | What | Size across x up x along (m) | Boxes |
|---|---|---|---|
| `hammer.glb` | Orrow capital ship: a shaft with a broad head across the bow, three bells astern | 31.5 x 18.2 x 78.9 | head, shaft, stern |
| `spark.glb` | Orrow escort: an iron wedge with a small bar across the nose | 10.8 x 5.4 x 13.9 | body, bar, fins |
| `skiff.glb` | Sesh raider: slim hull, tall raked sail, two floats | 11.9 x 13.7 x 17.7 | hull, sail, float_left, float_right |
| `kite.glb` | Vellid watcher: two pale wings with eye spots, long tail | 29.6 x 5.9 x 35.6 | body, wing_left, wing_right, tail |
| `gnat.glb` | the homing craft: a dart with a red seeker | 1.2 x 1.2 x 3.3 | body |
| `hornet.glb` | the flown craft: one seat under a bubble, cheek intakes, a banded engine behind a narrow waist, two pairs of wings, skids | 6.5 x 2.0 x 6.2 | body, wings |
| `maul.glb` | the ram: a blunt head, four boosters | 2.8 x 2.8 x 5.1 | head, body |
| `hail_buoy.glb` | the hail buoy: ball, hazard ring, dish, three masts | 2.5 x 2.3 x 2.3 | body |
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
