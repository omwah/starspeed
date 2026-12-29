# The worlds and the suns as models

The cockpit shows the bodies of a system as models that turn and are lit from the system's sun: nineteen models (a
world and a sun for each system, the ark, which lies at Harbour's world as a second body, and the three stations of
`tools/stations.md`) and the pack's data for them (`scenery.models` of `content/cockpit.json`, written out in
`tools/scenery_next.json`, which is the staged form). The worlds and the suns stand in the fight's sky at their true
size, and the ark and the stations in the fight's own space (`tests/unit/scenery_models_test.cpp` and the
`long_ebb_cockpit` tests of the bodies). A model's faces are drawn in their colour runs (stage 2 below, which both
painters do): each face in palette entries of its own, with a night colour, and lamps that come on by night. Setting
`EBB_COCKPIT_SHOTS` to a folder when running the cockpit tests writes the arrivals of all seven systems
(`space_<place>_rest.png`, `sky_<place>_rest.png`, and `_middle_` for the way in).
A system has two bodies, its world and its sun; how the two are placed, sized and ordered is in
`tools/bodies_pair.md`, with Harbour's second body, the ark.

**The flat discs are gone.** The game once drew each world and sun as a flat disc cut from a picture
(`pictures/bodies`, `pictures/suns`, made by `bodies.py` and `suns.py`), and the first stage of these models was
drawn in a disc's place and size. Both were taken out of the game with the pictures; `bodies.py` and `suns.py`
stay as the libraries the models' looks come from. The sections below that speak of discs, of the first stage
and of its tests are kept as the record of how the models were first fitted to them.

## Rebuild

From `games/long_ebb/` (no Blender):

    python3 tools/bodies3d.py .                    # models/<the nineteen>.glb, models/bodies.json, tools/scenery_next.json, content/stations.json
    python3 tools/bodies3d.py . lectern            # one place's models (and the two lists)
    python3 tools/check_models.py                  # the ships' checks, then the bodies'
    python3 tools/models_ledger.py                 # ledger/models.toml
    python3 tools/check_ledger.py models
    python3 tools/preview_bodies3d.py . OUT_DIR    # bodies3d_sheet.png and bodies3d_turn.png, to look at

`bodies3d.py` needs numpy, and scipy and Pillow through `bodies.py`, whose noise it uses, with `suns.py` (the suns'
looks), `ark_mk2.py` (the ark's shape) and `ark.py` (what her model shares with her pictures); the previews need numpy and Pillow; the check needs what the ships' check
needs. The files come out the same on every run: the noise is a hash of whole numbers with a seed for each place
(`SEEDS`: harbour 211, which nothing uses (the ark has none; Harbour's world is `harbour_world.py`'s, by the seeds
31, 32 and 33 and `bodies.py`'s 101), margin 252, lectern 293, anvil 334, slag 375, shepherd 416, lowwater 457; the suns' are
`suns.py`'s, 503 and 29 more for each place after), the points are rounded to five places before they are written,
and the file is laid out by the script itself. Another machine's sine and cosine could differ in a last bit, which
the rounding hides unless a point lies exactly between two rounded values; that has not been tried on another
machine.

## 1. What the game can draw today

Read from the code; where a thing was not run, it says so under "Not verified" at the end.

**A model far away is drawn as a real mesh, with no change to the painters, if it is placed with care.** The path is
the ships': a set's list `models/<set>.json` names glTF files, the pack's mesh source reads a set the first time a
`model_ref` names it (`pack_meshes::find` in `games/wide/pack/pack_game.cpp`, any set name), and a painter draws a
`draw_object` (a model, a place from the camera in whole units, an orientation) in a `view3d`.

| Thing | What the code does | Where |
|---|---|---|
| File | glTF 2 (`.glb`), triangles only; positions, normals, one texture coordinate set, the material's base colour and base colour picture, its emissive factor (a lamp) and the colour run in its `extras` (`colours`). Vertex colours are not read | `engine/wide/formats/gltf_read.cpp` |
| Size limits | 1,000,000 triangles and 4,000,000 points a file; 128 meshes a set; a list's `scale` at most 1000 and `radius` at most 32767. The pack's own rule is under 2,000 triangles | `gltf_read.cpp`, `games/wide/supply/mesh_content.cpp` |
| Place | `draw_object::x, y, z` are 32 bits and the sums are taken in 64, so a place 400,000 units off is held exactly | `place_mesh` in `games/wide/present/mesh_painter.cpp` |
| Nearest and farthest | A depth is the distance times 32767 (at the usual zoom). Nothing nearer than 65,536 of that (2 units) is drawn. Neither painter has a far limit (the GPU cut everything beyond 2,147,483,648 of it, **65,538 units**, until its depth was made `near / z`) | `near_depth`, the clip matrix in `place_mesh` |
| Depth's grain | Depths are 32-bit floats (`D32_FLOAT` on the GPU, 16 bits if the device has no such format). The grain is about distance squared over 3.6e10 units: 0.03 units at 1,000, 2 at 8,000, 75 at 50,000, 4,800 at 400,000. So a body 5,000 across its radius drawn at 400,000 units has its front and back in the same two depth steps, and its faces are sorted by the order they are drawn in | `fill_triangle`, `engine/platform/sdl_gpu.cpp` |
| Size on the picture | A mesh is projected at **half** the view's focal length: a radius R at distance D is `focal / 2 * R / D` across (the unit test `a_views_focal_length_sets_plain_perspective_at_any_angle_off_axis` holds this). The disc is `body_radius * focal / distance`, so with the pack's numbers (5,000 at 50,000, focal 832) the disc's radius is 83 and a mesh of the same radius at the same distance would be 41.6 | `mesh_placement::on_picture`, `combat_screen::draw_scenery` |
| Shape on the picture | The painter multiplies the view's up axis by 0.75 unless `view3d::wide_pixels` is set: the original games' pixels are taller than wide, and their models are drawn that way to make up for it. On this game's square pixels the ships' meshes were drawn that way too, a ball as an oval three quarters as high as it is wide (measured in the cockpit's view: a ship's box 118 high where its width at a quarter turn about the line of sight was 159, 0.74 and 0.73 for the two fleets tried). The cockpit layout now has `"square_models": true` (`combat_screen` gives it to the view of the cockpit, of a craft and of the target's display as `wide_pixels`), and a ship is as high as it is wide. A layout without the key draws as the original games do. The disc is round | `view_matrix` in `mesh_painter.cpp`, `combat_screen::combat_screen` |
| Culling | None. Both painters draw every triangle, front and back, and the depth test decides. A triangle wholly nearer than 2 units is dropped and one that crosses that depth is cut | `paint_flat`, `SDL_GPU_CULLMODE_NONE` |
| Light | There is a lighting model, one light for a whole pass: `view3d::light` (a direction, not a place; the cockpit leaves it at `{-36, 36, 36}`), turned into each object's own axes by the object's orientation only. A face shows its base colour times `0.35 + 0.65 * max(0, n . l)`, never over 1. The software painter takes one normal for a triangle (flat); the GPU takes the points' normals, so a model with one normal a face is flat there too. With `view3d::shaded` false a face shows its base colour. A material with a colour run shows the run's entry for how far the face is turned to the light instead, as it stands (stage 2) | `place_mesh`, `paint_flat`, `engine/platform/shaders/mesh.vert` |
| Colour | True colour (the meshes go on an RGBA layer over the cockpit's indexed picture, under the sight). A material without a colour run has no second colour for an unlit face: it is drawn at 35 %. One with a run is drawn in the run's colours only, which for these models are palette entries; an emissive one shows its colour and has a glow | `combat_screen::use_mesh_layer` |
| Pictures on a model | The GPU painter draws a base colour picture; the software painter ignores it. The pack's models have none | `paint_flat` |
| The wide world | Places are whole numbers of 1/256 unit in 32 bits, so a body can stand up to 8,388,607 units from the middle: a thing at 50,000 or 400,000 could be a body of the fight. It should not be: it would be bumped, shot and shown on the radar, and the far-off body has no parallax. It is scenery, placed from the eye | `games/wide/combat/body.h` |

So, with the pack's numbers:

- A body of radius 5,000 put at 50,000 units and drawn in the ships' pass is half the disc's width, an oval, and on
  the GPU's edge of sight; at 400,000 the GPU does not draw it at all and the software painter cannot sort it.
- The same body drawn **in a pass of its own**, small and near, is exact: the pass is given `wide_pixels` true (round),
  twice the layout's focal length (so that the half is undone), and the model at `distance * (model's radius /
  body_radius)` units straight ahead. The far-off body has no parallax, so only the ratio of its radius to its distance
  shows, and a model of radius 100 at 1,000 units is the body of radius 5,000 at 50,000. The set's list gives the
  models a radius of 100 for this: at rest the model is 1,000 units off (depth grain 0.03 units), on arrival 8,000 (2
  units, when it is ten pixels across), and at the smallest the disc gets (a radius of 2 pixels) 41,600, inside the
  GPU's 65,538.

That pass needs no change to a painter, to `place_mesh`, to the glTF reader or to a shader. What it cannot do is in
the next list.

### What the game lacks

| # | Gap | File, function | Change |
|---|---|---|---|
| 1 | Scenery is only ever a picture | `games/wide/supply/cockpit_content_json.cpp` `read_scenery_world`; `cockpit_content.h` `scenery_look`; `docs/modding/schemas/cockpit_content.schema.json` | read `scenery.models` (below) |
| 2 | The fight's screen is given a picture, not a model | `games/common/screens/screens.h` `combat_screen::assets`; `games/common/campaign/campaign_screens.cpp` (where `a.scenery` is set) | give the place's model, its still model, axis, light and turn time |
| 3 | Nothing draws a model as scenery | `games/common/screens/combat_screen.cpp` `draw_scenery` | a pass of the painter before the ships' (below) |
| 4 | The ships' pass clears the mesh layer | `combat_screen::draw_objects_into`, `draw_objects_wide_into` (`use_mesh_layer(target, true)`) | not afresh when the scenery's pass has drawn |
| 5 | Nothing turns scenery | `combat_screen` | an angle from the fight's frames |
| 6 | The opening and closing dither is the disc's | `cockpit_compositor::disc` | the same 4 x 4 mask over the model's pixels on the layer |
| 7 | (Done, stage 2.) A face had one colour, times the light: no palette steps, no night colour, no lamp | `gltf_read.cpp` (`extras`), `mesh_painter.h` `mesh_model::part`, `paint_flat`, `gpu_painter::draw`, `engine/render/gpu_surface.h` `gpu_draw`, `engine/platform/shaders/mesh.vert` and `mesh.frag` | colour runs (stage 2 below) |
| 8 | Back faces are drawn | `paint_flat`; the pipeline in `sdl_gpu.cpp` | optional: skip a triangle that faces away, in the scenery's pass |
| 9 | A body casts no shadow (a ring's on its world, a world's on its ring) | none | not asked for: the models do without |
| 10 | Nothing see-through: no corona, coma or soft tail | the layer is drawn opaque | not asked for: the models do without (see "What a model does not show") |

## 2. The models

Nineteen files in `models/`, in the set `bodies` (`models/bodies.json`), all written by `tools/bodies3d.py`
(`harbour_world` and after it the three stations are the last in the list, so that the others keep the numbers they had). No
world's model has a sun in it, and every world is built with its night side (its lamps, its forge) to the ship's
right, as its picture has it:

| File | Place | What | Triangles | Colours |
|---|---|---|---|---|
| `harbour_world.glb` | Harbour | the world the ark lies at (`tools/harbour_world.py`): dry and bare, pale plains and sands with dark uplands over two fifths of it, pale dust along its parallels, and one long dry rift with two arms sunk in it; nothing built, no lamp. Unlike the others it is round (its points are shared and their normals the ball's) and its colours are its own, a run of eight tones for each of its ten grounds. `systems.py` draws the same ground on Harbour's page | 72,000 | 10 |
| `ark.glb` | Harbour, its second body | the ark *Patient Hand*, crippled, her four sails stowed in her ring (below) | 3,136 | 15 |
| `ark_chart.glb`, `ark_weld.glb`, `ark_chart_weld.glb`, `ark_line.glb`, `ark_chart_line.glb`, `ark_weld_line.glb`, `ark_chart_weld_line.glb` | Harbour, in the ark's place as the loans come home (`content/stand_ins.json`) | the same ship with what each loan puts on her (below) | 2,995 to 3,650 | 17 to 21 |
| `ark_unfurled.glb` | beside the set: of the set `ships`, for the last scene | the same ship with all three loans and her four sails spread out of the ring (below) | 4,017 | 32 |
| `margin.glb` | Margin | the pale moon: sixty craters pressed into it (bowls with raised rims, which catch the light), dark seas, and the Vellid copy houses' lanterns: thirteen lit places on the side that begins in the dark, the nearer ones joined in pairs by a dotted lit walk. They are faces of the ground (nothing stands on it): lamps by night, the ground's colour by day | 15,680 | 18 |
| `lectern.glb` | Lectern | the library-world banded in lilac cloud round its axis (its ball is cut along its parallels, 64 rows of 128, so a band is a row of faces), with paler ovals and wisps; the lamps of the stacks ruled along every third row in districts, faces that are lit windows by night; the necklace of twenty-five archive lanterns round its middle and the great lantern (three bulbs one over another, as on a cord) where the twenty-sixth would be, all of which glow | 16,472 | 35 |
| `anvil.glb` | Anvil | the grey moon, cratered, with the great hollow bitten out of its limb as real shape, the forge fire at the hollow's bottom (it glows), fourteen forge lights round its lip (faces of the ground, which glow) and fire in the seams of the crust near it | 15,680 | 35 |
| `slag.glb` | Slag | the ore ground, alone: a scorched world of iron-red and grey plates with twenty-six pits pressed into it, slag in the seams between the plates (one colour however it is lit, so it shows by night, and it glows) and old ice at its pole, in a sheet and broken at its edge | 15,680 | 27 |
| `shepherd.glb` | Shepherd | the comet, a lump with facets and dark dust lying on its ice, in the Sesh riding-ring: three hoops, fourteen lamps round the outer one, which glow | 4,992 | 40 |
| `shepherd_tail.glb` | Shepherd | the two tails, straight away from the green sun (to the ship's right): nine streamers of dust that spread and bend, and a thin straight one of gas. They keep their place while the comet and its hoops turn | 764 | 17 |
| `lowwater.glb` | Lowwater | the world of cracked ice (plates with darker leads between them and finer cracks across them), the broken ring round its middle (two bands with a gap between, each in two rows of pieces, a third of it gone) and five bergs; no lamp | 17,090 | 32 |
| `<place>_sun.glb` (seven) | each | the place's sun: a ball as wide as the sun itself is in its picture (`pictures/suns`, 0.30 to 0.60 of the circle), swelling and sinking a little, grained and spotted, in the sun's one ramp; lit from the ship, so bright in its middle and darker to its limb. The game takes its size from the model and paints it as a smooth ball from `<place>_sun_ball.png` (`sun_picture`: the same grain and spots, worked out for each pixel) | 1,280 each | 4 to 11 |
| `lectern_station.glb`, `anvil_station.glb`, `shepherd_station.glb` | Lectern, Anvil, Shepherd | the three stations, one a people: the Vellid's archive of three rings round a glass dome, the Orrow's forge, the Sesh's stalk of twelve domes (`tools/stations.py`; `tools/stations.md` has what each is, its size, its boxes and its dock). The first and the last have three coarser forms each, `_mid.glb`, `_far.glb` and `_tiny.glb`, which this script builds too | 180,837 (45,364 where the tug arrives), 15,344, 117,444 (33,468 where the tug arrives) | 21, 19, 21 |

### The ark (`ark.glb`, `tools/ark_mk2.py`)

The ark is the one model here that is a ship. She is Harbour's second body: she lies near Harbour's world, far smaller
than it and near the ship, 31,050 units long (`tools/bodies_pair.md` says where; `BODY` in `ark.py` has the numbers). She is made
to be used as a ship later too, so she keeps the ships' axes as well as the bodies' rules:

- **Axes:** +y up, +z forward (the bow), so +x is her left, as the ships have them (`tools/models.md`).
  +y is also what a body turns about, so the cockpit's keys turn her about her own up. Nothing is scaled or turned
  by a node.
- **Origin:** on the hull's axis, at the middle of her length.
- **Length:** 1.8265 units from the flat of her nose (z 0.913) to the mouths of the drive's bells (z -0.913),
  `LENGTH` (`ark.py`'s, which `ark_mk2.py` keeps), which `check_models.py` holds the file to. The hull is 0.247
  across its flanks and 0.208 from its back to its bottom (0.27 with the deckhouses and the keel), the great ring
  0.79 across, the highest and the widest of her: she has no mast, and nothing stands on her back but the
  deckhouses. One unit is the radius of the picture's
  circle, as for every model of the set, so she fits the disc her picture fits (her reach is 0.924). No size in
  metres is given anywhere in the pack; as a ship she would be scaled by her set's list.
- **Budget:** 3,136 triangles and 15 colours. She alone of the set's models that are not worlds has a number of her
  own, under 3,500 triangles (`LIMIT` in `ark_mk2.py`, `ARK_LIMIT` in `bodies3d.py`); every other one keeps the
  ships' 2,000, and all keep the 64 colours. The number is hers because she must read as a ship of many decks that
  carries thousands: 564 windows in rows along the whole hull, a row a deck, each window two triangles (1,128 of
  the 3,136), where the model before had the ten lit ones only. "What it costs" below has what a frame takes.
- **One builder for the model and the pictures:** `ark_mk2.build(1)` is this model; `ark_mk2.build(3)` is the
  same ship with the round things rounder, from which `bodies.py` draws her disc
  (`pictures/bodies/harbour_ark.png`) and `systems.py` builds her for Harbour's page; the ending's ark
  (`ending_art.py`) is the same builder's, mended (`mended=True`) and, where she flies, with her sails spread
  (`sails=True`). A change to `ark_mk2.py` changes them all. `ark.py`, the ship as she was first built, is kept
  for what `ark_mk2.py` takes from it (`K`, `LENGTH`, `BODY`, `MASS`, the materials and the helpers); nothing is
  drawn from its `build()` any more.
- **Each place's face once:** `ark_mk2.py` builds a few thin plates with a face each way (the three bulkheads and
  the stringers in her wound; the sails' glowing bands when spread), and `bodies3d.py` writes the second of
  two faces in one place out of her models (`once_each`): 17 triangles of the furled ship, 89 of the spread one.
  The game's painters draw both sides of every face and keep, of two in one place, the one drawn first, as her
  pictures do (`bodies.py`'s `raster`), so the second was never seen in software; on the GPU the two faces'
  depths differ in their last bits from pixel to pixel and from frame to frame, and the second, the other way
  lit, showed through the first by turns all over the wound as the camera came in. Her pictures are drawn from
  `build(3)` as it is, both faces and all.

| Part | Where (z along the hull, bow +) | Colours |
|---|---|---|
| Hull: eleven flat sides (two flanks, each in two, a shoulder over each, a flat back, a bilge under each, a flat bottom), its plates light on the shoulders and dark below | -0.44 to 0.67 | `steel` |
| Bands, raised (four) | -0.38, -0.07, 0.17, 0.64 | `paint` |
| Deckhouses on her back (three, one with a second tier) and the keel under her | -0.34 to 0.77; the keel -0.34 to 0.61 | `steel` |
| Bow: the hull's section drawn in and down in four steps to the flat of her nose, with the bridge's panes | 0.67 to 0.913 | `steel`, `grey` |
| The wound: plate missing from her right flank, her right shoulder and the right of her back, ragged at its ends; in it her dark inside, six deck floors with their edges to the light and the deck under her back, three bulkheads, five ribs and the stringers that make a grid with them | 0.36 to 0.60 | `grey`, `paint`, `steel` |
| The airlock, flush in her right flank between the second and third bands: an eight-sided dark collar 0.078 across that stands 0.003 out of the plate, the hatch in it with the seams of its four leaves, a lamp along each of the collar's eight sides, and a panel of two lamps before it and abaft it | 0.048, at the height of her axis | `grey`, `steel`, `glow` |
| Great ring (twenty straight pieces of a square section, orange where a spoke meets it) on four spokes (up, down and to each side) at an eight-sided hub, five rim lamps lit; and where each spoke meets it a sail's housing, an orange case 0.135 long set into the ring's inner rim and a little wider than the ring, with a yellow lamp before and abaft, and in the outer rim the two dark slots the sail's arms come out of, a lamp beside each | -0.49 | `steel`, `paint`, `glow`, `grey` |
| The drive: a dark core and round it four nacelles, each with a band, a neck and a cold bell (one above, one below, one to each side) | -0.913 to -0.58 | `steel`, `paint`, `grey` |
| Windows: 564, of which 20 are lit; six rows down each flank, two on each shoulder and two on each bilge, in runs of five; a row along each side of two deckhouses; the bow's wider panes | along the hull | `grey`, `glow` |

**The loans** (`LOANS` in `ark_mk2.py`; `build(1, loans=("chart", "weld"))`). Each brings its own change, so they go on her in
any order. The tide chart: a dome on her forward deckhouse and most of the windows of her bow lit. The keel weld: darker plates over
the wound, with the weld along their edges in a colour that is the same however it is lit (no lamp: a lamp's glow is as large as its
face is long). The wake line: a harness round her bow and the line running out ahead of her in a bend up and to her left, clear of
the tug's way in up her right side, with three pennants. With each loan more of her windows are lit, and with the wake line more of
the ring's lamps. The line reaches 1.50 from her middle, beyond the picture's circle: she is kept at her own scale, so that the
eight files are one ship. Her place, boxes, dock and mass are the ark's for all of them: the dome and the line have no boxes.

**Her sails** are four, and they are stowed in the great ring, one where each spoke meets it (the ring's four
orange places): stowed, a sail does not show, only its housing in the ring's inner rim, with a yellow lamp before
and abaft, and in the outer rim the two slots its two arms come out of, a small lamp beside each.
`ark_mk2.build(1, sails=True)` is the same ship with the four spread, and `bodies3d.py` writes it as
`models/ark_unfurled.glb`, after the owner's picture of her with her sails out: each sail is a flat panel that
stands straight out from the ring, across her axis, 0.58 long and 0.18 wide at the ring to 0.22 at its outer end.
It is held at two places: an arm out of each slot goes to a corner of the panel's end by the ring and on as the
spar along that side of the panel, with a lamp at each spar's end; a bar crosses each end of the panel between the
spars, and eight battens slant across it. Its face is nine bands, each 0.064 long, that glow by the ring and
darken outward (each band one colour however it is lit: `fire` in `colours_of`, so no glow is laid about it), the
same before and behind. With the loans it has 4,017 triangles (504 of them the sails) and 32 colours, under a number of
its own, 4,300 (`SAILS_LOANS_LIMIT` in `ark_mk2.py`).

It does not fit the picture's circle: the spars' lamps stand 1.04 from her axis, and the wake line reaches 1.50 from
her middle. She is not scaled down to fit: she is kept at the ark's
own scale, so that the two files are one ship part for part and one can stand for the other, and
`check_models.py` lets it, and the arks with the wake line, reach beyond 1 (it holds the reach to what the builder
gives). It is not in this set's list: `fight_tables.py` puts it in the list of the set `ships`, for the scene
`leaving_the_shoal`, and it has no hit boxes.

The four bells stand as a cross, so that from her side three show (the upper, the lower, and the two of her sides
as one) and from above three show, as the board of her design draws them; the board's notes and the story give
her four.

A lamp of hers (a lit window, a rim lamp, a lamp of the airlock) is a run of one: it shows its colour however it is lit, and its
material has an `emissiveFactor` of that colour, which makes the game lay a soft glow about it (`lantern` in
`bodies3d.py`; the worlds' lanterns and fires have it too). A dark window is a lit face like the plate round it. What
was chosen for her, and what the story gives, is listed in `tools/bodies_pair.md`.

### Conventions (the same for all nineteen)

- **Scale:** 1 unit is the radius of the picture's circle, the one `body_radius` stands for. No point is further
  than 1 from the origin, as nothing in a picture is outside its circle, so the model takes the room the disc takes.
  The set's list multiplies by 100 and gives each a radius of 100 (why 100 is under "What the game can draw today").
- **Axes:** glTF's: +y is the axis the model turns about. The model is built as the ship sees it at the start of a
  turn, with +z turned to the ship and +x to the ship's right. Nothing is scaled or turned by a node.
- **Origin:** the middle of the body that turns (the world's, the comet's, the ark's hull, the sun's).
- **Shading:** flat in the files (but Harbour's world, which is round). The game lights the worlds evenly from face to
  face (`smooth` in the set's list) and paints Harbour's world and the suns as balls, pixel by pixel. Each triangle has its own three points and its own normal; no pictures, no texture coordinates.
- **Size limit:** a sun, a station and the comet's tails under 2,000 triangles a file, the ships' rule, but Anvil's
  station under 16,000 (`FORGE_LIMIT`: its deck is crowded with works); the ark
  under 3,500 (`ARK_LIMIT`: "The ark" above says why she has a number of her own), and with loans under 3,800; a world under
  20,000 (`WORLD_LIMIT`). A world's ground is drawn by its faces, not by a picture laid on it (the software painter
  draws no picture on a mesh, and a picture times the light would leave the palette), so its ball is cut fine: a
  twenty-sided solid with each face cut 28 x 28 (`FINE`: 15,680 triangles), or for Lectern 64 rows of 128 along its
  parallels (16,128). A face is then some 3 units across where the world rests in the window, 6 pixels at two to a
  unit. The most a world's model has is 17,090 (Lowwater, with its ring), and with its sun's 1,280 a place draws at
  most 18,370. Harbour's world alone is cut finer and has 72,000 (each face 60 x 60): with its sun and the ark Harbour
  draws at most 76,930. A sun's ball is cut 8 x 8 (1,280): its disc is 8 to 17 units in radius.
- **Colours:** at most 64 a file (each is a material and so a draw of its own); the most is 40 (Shepherd's comet).
- **A tone's edge:** each face's tone has a little noise of its own (`speckle`), so that where a ground goes from one
  entry of its ramp to the next the two are scattered among each other.
- **Nothing stands on a world:** a lamp, a lit place or a forge light is a face of the ground itself. What is beside
  a world is in orbit about it or free of it: lanterns, hoops, a ring, bergs, tails.

### Colour runs (the shading that is made here)

Every material is a **colour run**: one or five entries of the shared palette (`tools/palette.json`), all in the
ramps its place may use (`RAMPS` in `bodies3d.py`, the pictures' ramps for the same place; a sun's are its sun's one
ramp, `SUNS` in `suns.py`). The material is named by
them (`e98_102_105_108_110`), its glTF base colour is the **last** entry (the palette's value over 255, as the ships
have theirs), and its `extras` hold the whole run twice over: `ramp`, the entries, and `colours`, the same as
`[red, green, blue]` of 0 to 255, so that a painter needs no palette to use them.

- A material whose `emissiveFactor` is set is a **lamp or a fire that glows** (`lantern` in `bodies3d.py`): a run of
  one, about whose faces the game lays a soft glow. They are the ark's lamps, Lectern's lanterns, the fire at the
  bottom of Anvil's hollow and the lights round its lip, the slag in Slag's seams and the lamps of Shepherd's ring.
  The glow is blended in true colour, so about these the picture is not of palette entries only.
- A run of **five** is a face lit by the place's sun: the first entry is what it shows turned away from the light,
  the other four what it goes through as it turns to face it (in steps; evenly on a `smooth` world). For most faces they are five places up one ramp
  (16 %, 40 %, 62 %, 82 % and all of the face's own tone, `STEPS`) with the night's entry taken from a darker, bluer
  ramp. A **lamp** has a bright first entry: it is a lit window by night, still lit at dusk (the second entry), and
  its ground's colour by day. A sun's face is lit from the ship, and its five run from its limb to its middle.
- A run of **one** shows that colour however it is lit: a lantern, a fire, a tail, slag in a seam, a lamp of the
  ark's.

With `t = n . l` for a face (its normal and the way to the light, both of length 1), a run of five shows entry 0
where `t <= 0`, and otherwise entry `1 + min(3, floor(t * 4))`. That rule is the preview's and the game's (stage 2
of the contract, which both painters follow). A view that is not lit, and a game that reads none of this, shows the
base colour (times `0.35 + 0.65 * max(0, t)` where it is lit): every model is still right, softer, without its lamps
by night and with its fires dimmed on the night side. The preview shows both.

### What a model does not show, that its picture does

A model has no see-through part and casts no shadow, and a face is one colour. So: the suns have no corona and no
rays, and are told apart by colour and size alone; the ark's dark windows are not there; Shepherd has no coma and
its tails are solid streamers; Lowwater's ring casts no shadow on the world, nor the world on the ring; Harbour's
world has no haze of air on its day limb; Anvil's glow is about its forge and its lights only, and its seams of fire
are faces, not lines; Margin's and Lectern's lamps are faces of the ground with no spill of light; the great lantern
of Lectern is on the necklace, not beside the world. What the models give is
what the pictures cannot: the body turns, its lit side is where its sun is, a hollow, a crater and a ring are real
shapes, lamps come on as a place turns into its night, and a mesh is drawn at the window's own pixels (two to a unit
in a window of 1920 x 1080, where the disc is one).

## 3. The previews

`python3 tools/preview_bodies3d.py . OUT_DIR` writes two pictures, which are not shipped:

- `bodies3d_sheet.png`: the seven places in three rows: the two models (167 and 57 pixels across), the world's as
  `tools/scenery_next.json` turns and lights it; the world's model at two pixels to a unit; and the models shaded
  with no colour runs.
- `bodies3d_turn.png`: Lectern and Shepherd at eight points of one turn.

The script draws them itself, in Python with numpy, the way the software painter draws a mesh: flat triangles, a
depth for every pixel, a pixel drawn where its middle is covered, no smoothing, both sides of every triangle, from
ten radii off.

## 4. The contract for the game

### The pack's data

`models/bodies.json` is a set's list as the game reads one today; the number of a model is its place in the list.

New keys in `content/cockpit.json`, `scenery` (they are written out in `tools/scenery_next.json`, to be copied in when
the game reads them; `check_models.py` holds that file to what `bodies3d.py` writes). The file has `world` and `sun`
too, the pair's keys, which `tools/bodies_pair.md` explains:

```json
"models": {
 "set": "bodies",
 "places": {
  "harbour": {"model": "harbour_world", "sun": "harbour_sun", "axis": [140, 950, 280], "light": [-865, 0, 503],
              "turn_seconds": 480},
  "lectern": {"model": "lectern", "sun": "lectern_sun", "axis": [202, 909, 364], "light": [-979, 0, 206],
              "turn_seconds": 240},
  "shepherd": {"model": "shepherd", "still": "shepherd_tail", "sun": "shepherd_sun", "axis": [160, 902, 401],
               "light": [-935, 0, 353], "turn_seconds": 120}
 }
}
```

| Key | Meaning |
|---|---|
| `set` | the set of models (`models/<set>.json`): a plain name |
| `places` | by a system's name in lower case. A system that is not named, or whose model is not in the set, shows no body |
| `model` | the name of a mesh in the set: the body, which turns |
| `still` | optional: a second mesh drawn with it in the same place, which does not turn |
| `sun` | optional: the mesh of the place's sun, drawn in the sun's place in a pass of its own, lit from the ship (`tools/bodies_pair.md`) |
| `axis` | the way the model's +y points, as the ship sees the body when it is level and faces it: `[x, y, z]`, x to the ship's right, y up (the world's up), z towards the ship. Whole numbers from -32768 to 32767, not all zero; only the direction counts. Left out: `[0, 1, 0]` |
| `light` | the way from the body to its sun, in the same axes, or `"eye"`: lit from the ship (a body that is a sun). Left out: `"eye"`. The seven worlds' are from the left with nothing up or down (`world.sun_side` `[-1, 0]`) |
| `turn_seconds` | how long one turn takes, 0 to 86400 whole seconds; 0 or left out: it does not turn |
| `turned` | how far the model is turned about its +y already when the turn begins, a whole turn being 65536. Left out: 0 |

`tools/scenery_next.json` also has `second`, the staged keys of a place's second body (the ark at Harbour: her
model with the same `axis`, `light`, `turn_seconds` and `turned`, her radius and her place from the world's middle,
given for a world `place_distance` off). The game reads them (`scenery.second` of `content/cockpit.json` is these keys) and places the ark as a
solid body of the fight's space; `tools/bodies_pair.md` has their contract.

The axes are the ship's view of the body and not the world's on purpose: a system takes its direction in the world
from `directions` by its name, and data in the world's axes would have to be worked out again whenever that list
changed. The game turns them into the world's once, from the body's direction `d`: towards the ship is `-d`, right is
`d x up` and up is `right x d`, with the world's up `(0, 0, 1)` (and right `(1, 0, 0)` if `d` is straight up or
down). Axis and light are then fixed in the world: as the ship turns or rolls the body turns in the view with the
stars, and its lit side stays towards its sun. `scenery` needs `directions`, `world.body_radius` and `bodies` for
`models` to be placed (without them the model has no place or size), and a system whose bodies cannot be placed shows
none.

**The model's attitude.** Its +y is `axis`. Its +z is the way to the ship made square to the axis (if the axis points
at the ship: the world's up made square to it). Its +x is `y x z`. The model is turned about its +y by the angle
`turned + 65536 * frame / (turn_seconds * frames a second)` of a whole turn of 65536, right-handed: what faces the ship goes
to the ship's right. `still` has the same attitude with the angle 0. (`make_mesh_model` turns a glTF model half a
turn about its up axis into the game's object space, nose along -z; the attitude has to allow for that, and the
first test below is there to catch it.) The frame is the fight's count of frames since the screen began, so a
turn is the same on every run; it goes on while the body is drawn at all, the arrival and the rush included.

### Stage 1: the model in place of the disc (taken out with the discs; kept as the record)

| Where | Change |
|---|---|
| `games/common/supply/cockpit_content.h`, `scenery_look` | add `model_set`, and by place: `model`, `still`, `axis`, `light`, `lit_from_eye`, `turn_seconds` |
| `games/wide/supply/cockpit_content_json.cpp`, `read_scenery_world` | read `models` as above; a key that is not named, a value of the wrong kind or out of range stops the launcher naming the file and the place in it, as the other keys do. It does not check that the set or the mesh exists |
| `docs/modding/schemas/cockpit_content.schema.json`, `docs/modding/experimental/ship-content.md` | the keys; the sentence that reserves `models/system_<n>.glb` goes |
| `games/common/screens/screens.h`, `combat_screen::assets` | beside `scenery`: `scenery_model` and `scenery_still` (a `present::model_ref` each, the set's name and the mesh's number, -1 for none), `scenery_radius_units` (the list's `radius`), and in `scenery_placing`: `axis`, `light`, `lit_from_eye`, `turn_frames` |
| `games/common/campaign/campaign_screens.cpp`, where `a.scenery` is set | look the place up in `models`, find the mesh's number and radius in the set's list (`content_source::meshes`), turn `axis` and `light` into the world's axes from the body's direction, and fill the above. The picture is still loaded |
| `games/common/screens/combat_screen.cpp`, `draw_scenery` | work out the radius in pixels, the middle (`x`, `y`) and the fade as now. Then, if there is a model and the presentation draws meshes (`use_mesh_layer` gave the target a layer), call the new `draw_scenery_model` and do not draw the disc; otherwise the disc as now |
| new `combat_screen::draw_scenery_model(int radius, int x, int y, int fade)` | one pass of `painter_`: a `view3d` with the camera of a level ship at heading 0, `wide_pixels` true, `shaded` true, the cockpit's window with `centre_x`, `centre_y` moved to the body's middle and `focal` twice the layout's; `light` the way to the sun in the camera's axes scaled to a length of 16384 (for `lit_from_eye`: straight at the camera); `use_mesh_layer(target, true)`; `begin`; a `draw_object` for the model and one for the still, both straight ahead at `scenery_radius_units * layout focal / radius` units (whole, at least 3 times the radius in units), their orientation the model's attitude (above) times the ship's camera; `end`. Then the fade: every pixel of the layer inside the body's square whose place in the 4 x 4 mask of `cockpit_compositor::disc` (by its unit, not its pixel) is not under `fade` is made clear. It sets a flag that the layer holds scenery |
| `combat_screen::draw_objects_into`, `draw_objects_wide_into` | `use_mesh_layer(target, !scenery_on_layer)`, and the flag cleared: the ships' pass draws over the body, with a depth buffer of its own, so a ship is never behind it |
| `combat_screen` | a count of the fight's frames for the turn (or the one it has), not run on while the fight is paused |

The body is then round, the disc's size to within a pixel, in the disc's place, behind every ship, over the stars,
clipped to the window as the ships are, and absent where meshes are not drawn (the disc is drawn there).

### Stage 2: colour runs

Done: the reader, both painters and the shaders do this, and the tests named below hold it. One thing is not as
first written here: where the view is not lit a part with a run shows its base colour (the run's last entry), as a
part without one does, and not the run's first.

| Where | Change |
|---|---|
| `engine/wide/formats/gltf_read.h`, `gltf_mesh` | `std::vector<std::array<std::uint8_t, 3>> ramp`: the material's `extras.colours` (1 to 8 rows of three numbers 0 to 255; anything else: empty) |
| `engine/wide/formats/gltf_read.cpp`, `read_model` | read it from the material's `extras` |
| `games/wide/present/mesh_painter.h`, `mesh_model::part`; `make_mesh_model` | carry `ramp` |
| `mesh_painter.cpp`, `paint_flat` | for a part with a ramp of N: `t` is `towards` as it is worked out now (before the ambient part); N = 1, or the view unlit: `ramp[0]`; `t <= 0`: `ramp[0]`; else `ramp[1 + min(N - 2, floor(t * (N - 1)))]`; the colour is written as it stands. A part with no ramp is drawn as now |
| `engine/render/gpu_surface.h`, `gpu_draw`; `gpu_painter::draw`; `engine/platform/shaders/mesh.vert`, `mesh.frag`; `engine/platform/sdl_gpu.cpp` | the run and its length in the draw's uniforms; the vertex shader passes `dot(normal, light)` on unclamped (flat, since a face's points share a normal), the fragment shader picks the entry by the same rule. Shaders are rebuilt (`tools/shaders`) |
| `mesh_painter.cpp`, `shape_of` (what an uploaded model is checked against) | mix the ramp in |

The ships have no `extras` and are drawn as they are.

### Tests to write

- `scenery_model.a_model_faces_the_ship_with_its_z_and_turns_to_the_right`: a mesh of one triangle on +z, coloured;
  at angle 0 it is drawn at the middle, a quarter turn on it is at the right edge, a half turn on it is hidden.
- `scenery_model.is_round_and_as_wide_as_the_disc`: a ball of the list's radius at rest covers the disc's circle to
  within a pixel each way, across and up, at 1 and at 2 pixels to a unit; and at the arrival's distance.
- `scenery_model.lies_where_the_disc_lies`: for several attitudes of the ship, roll included, the middle of the
  drawn pixels is the disc's middle to within a pixel; nothing is drawn when the body is behind the ship.
- `scenery_model.is_lit_from_its_sun_whatever_the_ship_does`: a ball lit from the world's left has its bright half
  on the left with the ship level, and on the top with the ship rolled a quarter turn; `"eye"` gives a middle
  brighter than the limb at any attitude.
- `scenery_model.a_ship_is_drawn_over_it`: a ship's mesh straight before the body, at any distance, hides it.
- `scenery_model.opens_and_closes_by_the_discs_mask`: at each of the sixteen fades the drawn units are the ones the
  mask allows.
- `scenery_model.turns_by_the_fights_frames`: the angle after n frames, and that two runs give the same pixels.
- `scenery_model.falls_back_to_the_disc`: no `models`, a place not named, a set that cannot be read, and a
  presentation that draws no meshes each give the picture's disc, pixel for pixel as now.
- `cockpit_content.reads_the_scenery_models` and `...refuses_a_bad_scenery_model` (each wrong key, kind and range,
  naming the place in the file).
- `long_ebb.every_system_has_a_body_model_in_the_set`: each name in `places` is a system of the game, and each
  `model` and `still` is a mesh of the set with the list's radius.
- Stage 2: `gltf_read.reads_a_materials_colour_run`; `mesh_painter.a_colour_run_steps_with_the_light` (software, each
  step's edge); `mesh_painter.gpu_and_software_agree_on_a_colour_run` (beside the GPU tests there are).
- The original games' pinned fights and golden pictures do not change (they have no scenery models). The Long Ebb's
  pinned fights change only in their pictures when `models` is copied into `content/cockpit.json` (they pin no
  picture now, so no pin moves).

### What it costs

- **Reading:** nineteen files, 9.52 MB together, read with the set the first time a body is drawn (the set is read
  whole: 118,188 triangles, 354,564 points; the three stations are 4,054 of them). One place draws at most 18,370 triangles (Lowwater's world and its
  sun); Harbour, with its second body, 76,416 (its world, its sun and the ark; up to 76,930 with the loans). The cockpit's tests, which draw the
  arrivals in software, take as long as they did with the worlds of under 2,000 triangles (62 seconds for the 54 in
  a release build).
- **Software painter, a frame:** each triangle is turned and lit once, and
  filled. At rest the body covers at most 21,600 units, and both sides of it are drawn: about 45,000 depth tests at
  one pixel to a unit, 175,000 at two (1920 x 1080). The second pass clears a depth buffer of its own, the size of
  the layer (2 million floats at 1920 x 1080); keeping one buffer for both passes and clearing only the body's square
  between them would save that, and gap 8 (dropping the faces turned away) halves the filling.
- **GPU painter, a frame:** a draw for each colour (at most 64 a file; the most a place has is Shepherd's 67: its comet's 40, its tails' 17 and its sun's 10), and one more
  layer drawn and read back, since each pass of the painter is its own layer. If that is too dear, the body can be
  drawn in the ships' pass instead, which needs a scale on `draw_object` and a depth range of the pass's own.
- **The ark in the fight's space, a frame:** she is drawn in the ships' pass, large, and her model went from 1,448
  triangles to 3,153 when her windows were made a window each (3,136 now that a plate built with a face each
  way is written once: below). What a frame's whole picture takes in software
  (1920 x 1080, a release build, the mean of 40; `long_ebb_cockpit.the_ark_is_drawn_in_the_fights_space_and_grows_as_the_tug_nears`
  prints it with `EBB_PROBE_REPORT` set), in milliseconds, with her model before, with it now, and without her:

  | The tug | Before | Now | Without her |
  |---|---|---|---|
  | 38,000 units off her (the arrival) | 15.7 | 16.1 | 13.2 |
  | 30,000 | 15.4 | 16.2 | 11.9 |
  | 24,000 | 17.1 | 18.5 | 11.9 |
  | 19,000 | 19.3 | 22.0 | 11.5 |
  | 15,000 (off her bow, 367,000 pixels of her) | 21.7 | 26.1 | 11.4 |
  | 8,000 off her right side, facing her middle (she fills the window) | 31.1 | 29.0 | 11.7 |

  Far off the windows cost a millisecond or less; off her bow, where her whole length of rows is in view, 4.4 more; and
  where she fills the window what counts is the pixels filled, not the triangles (her hull is slimmer than the drum
  was and she has no mast and sail over her, and it is less than before). The budget of 3,500 is what this was measured for: more rows of
  windows would cost in the view off her bow first.
- **Fight's frame rate:** the angle steps once a frame of the fight; the quickest turn here (Shepherd's, 120
  seconds) moves the rim a quarter of a pixel a frame at rest.

## Not verified

- The models were drawn by the game's software painter in the cockpit tests (all seven arrivals, a ship in front,
  the window's edge, the fade, the turn); the GPU painter was not run on them, and with a GPU the far limit
  (65,538 units: a body is placed at most 41,600 off at 832 of focal and 2 pixels, and given up to its disc beyond
  65,535) was read from `place_mesh` and not run.
- The game's glTF reader (`decode_gltf`) now reads all nineteen files (`long_ebb_cockpit.the_packs_bodies_load_through_the_games_glTF_reader`),
  the pack's content source reads the set whole, and each file is within the list's radius and has normals (the
  budgets of triangles are not held by a test); `check_models.py` (the validator and trimesh) reads them too.
- The files were built on one machine only.
- The turn times, the axes and the lights are first choices, made to match the pictures; they were seen move only
  as pixel counts of a software picture (a turning world's picture differs after thousands of ticks, the ark's does
  not), not looked at in motion.
- The model of a body sits at the disc's circle's middle: Shepherd's comet has its head left of that in the disc's
  picture, so its model's head is some 9 units right of the disc's. Where a world has rings, tails or lamps the
  model's body is 0.8 to 0.95 of the disc's width in the tests (a ball's is the same to a pixel).
- Where two bodies overlap, the world's pass is drawn over the sun's and a fade that clears the world's pixels
  clears the sun's there too (they do not overlap at the pack's offsets).
- Colour runs (stage 2) are drawn by both painters, and a unit test holds the GPU painter to the software one on a
  square at six lights; the bodies themselves were drawn by the software painter only.
- The ark has not been tried as a ship: she has no entry in `content/ships.json`. As a body of scenery she has hit
  boxes of her own and an airlock the tug docks at (`tools/bodies_pair.md`, "Bodies in the fight's own space").
- The ark is placed as Harbour's second body only in the fight's own space. As a disc or a first-stage mesh the game
  draws Harbour's world and sun and no ark (the cockpit test of the turning worlds gives her the world's place there
  to hold that she lies still); Harbour's own place has `harbour_world`, which turns.

## Stage 3: the bodies in the fight's space

The models are placed in the wide fight as bodies of scenery (`tools/bodies_pair.md`, "Bodies in the fight's own
space"): each is a mesh drawn in the ships' own pass at its radius (a draw object carries a size, and a light of its
own), so depth orders it with the ships, and a body beyond the painter's far limit is drawn nearer and smaller to the
same picture, its depth still that of where it truly is. The model's axes map to the body's facing as right = -x, ahead = z, up = y. The first stage's path stays
for packs without `scenery.bodies`.
