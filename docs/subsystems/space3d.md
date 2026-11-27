# 3D arithmetic (`games/common/space3d`)

The flight view, targeting and every space object rely on a small library of table-driven
arithmetic. It is reproduced exactly, because positions and angles feed back into the game every tick.

- **Angles** are 16-bit fractions of a turn; sines and cosines are Q15 (32767 is 1.0).
- **`trig`** holds the tables the game ships in its executable (read through the manifest entries
  `math.tables` and `math.octants`) and offers `sin`, `cos`, `scaled_sin`/`scaled_cos` (a value times a
  sine or cosine, with the original's rounding), `atan2`, `length2`/`length3` (approximate lengths from a
  ratio table) and `scale_lookup`.

Every angle and 200,000 random vectors have been compared with the original routines.

## Models and the object renderer

`formats/original/model.h` decodes a model catalog (`*3D.ZDT`, once unpacked): per object a list of
details chosen by viewing distance; per detail the radius, the moving parts (angle slot, axis, pivot),
the faces (normal, plane constant, optional-surface conditions, part switches), the vertices each face
needs, an optional BSP tree for drawing order, the vertices, the edges and one drawing list per face
(filled polygons, line sets, point sets, conditions that skip the next command).

`space3d::object_renderer` draws an object the way the original does, step by step: cull by radius and
distance, build each part's matrices and the camera and light in part space, decide which faces are
visible and how brightly lit (BSP-ordered when the model has a tree), transform and project the needed
vertices, build and clip the edges (16-bit and 32-bit clippers, near-plane cut), fill polygons through
left and right span tables and draw lines. A comparison drew 6,000 random scenes of every object in
every catalog on the original and compared all 64,000 pixels of each: no pixel differs.

The renderer is given an object's orientation as a matrix. The game builds it from three angles and
then turns it round (transposes it), where the camera's is used as it is built; `object_orientation`
is the object's, from the negated heading, the pitch and the roll. (Ships in a fight and the opening
scene's bodies both go through it; the opening scene's frames are checked against the original's.)

Deviations and gaps:

- Point sets are plotted at their true position. The original plots them through a row table it reads
  from the wrong place, so they land at an unrelated address and cannot be reproduced.
- Outlined polygons belong to the original's CGA, EGA and Tandy modes only (see below), and are not drawn.
- Models whose vertices are indices into a table the game provides are not drawn; no shipped model is one.
- Only the VGA colour model is implemented (shaded ramps of 32 colours): the port uses only the VGA
  pictures and modes, not the original's CGA, EGA or Tandy ones.

## The ship viewer and colours

The title menu's (a line of the game) (and the VIEW SHIP entry of the system page the tests use) opens
`ship_view_screen`, the original's parade: race after race, the player's people first, each ship comes closer out of
the distance, turning, with the stars streaming past. Any key or button brings the next, Escape leaves, and after the
seventh race it ends by itself; held down as it opens, the roll button of a stick (`flight.stick_roll`) shows all
eighteen. Which ships, how close each comes and the slant they are seen at come from the program file through the
manifest (`viewer.ships`).
Shown for a cluster (the program's own first menu), it goes through the player's ships and then those of the races
living there. For the races the original's lists leave out (Hyperspeed's own), the program has its own choice of
each race's models, each as far off as its own size, drawn in the colours a fight uses.

In the 256-colour mode a model's colour numbers are palette numbers as they are (the game's own
tables that remap them are for its CGA and EGA modes, and are not used). A face's colour is shaded
from its 32-colour ramp by how it faces the light. The ship screens take over all 256 palette entries,
so their text is drawn in the palette's nearest colours to the toolkit's, and the toolkit's palette
comes back on exit.

The enemy race's own colours are the top 64 palette entries (192 to 255): each race has a palette
file of just those, loaded over the player's for a fight.
