# 3D arithmetic (`games/common/space3d`)

The flight view, targeting and every space object rely on a small library of table-driven
arithmetic. It is reproduced exactly, because positions and angles feed back into the game every tick.

- **Angles** are 16-bit fractions of a turn; sines and cosines are Q15 (32767 is 1.0).
- **`trig`** holds the tables the game ships in its executable (read through the manifest entries
  `math.tables` and `math.octants`) and offers `sin`, `cos`, `scaled_sin`/`scaled_cos` (a value times a
  sine or cosine, with the original's rounding), `atan2`, `length2`/`length3` (approximate lengths from a
  ratio table) and `scale_lookup`.

## Models and the object renderer

`formats/original/model.h` decodes a model catalog (`*3D.ZDT`, once unpacked): per object a list of
details chosen by viewing distance; per detail the radius, the moving parts (angle slot, axis, pivot),
the faces (normal, plane constant, optional-surface conditions, part switches), the vertices each face
needs, an optional BSP tree for drawing order, the vertices, the edges and one drawing list per face
(filled polygons, line sets, point sets, conditions that skip the next command).

What every painter of a 3D view shares is in `space3d/view.h`: the picture it draws on, the window the view is clipped
to and the rotations built from three angles (below). The renderer itself (`games/dos16/space3d/object_renderer.h`) is the
original games' and is built into their presentation's library (`starspeed_game_dos16_present`).

`space3d::object_renderer` draws an object the way the original does, step by step: cull by radius and
distance, build each part's matrices and the camera and light in part space, decide which faces are
visible and how brightly lit (BSP-ordered when the model has a tree), transform and project the needed
vertices, build and clip the edges (16-bit and 32-bit clippers, near-plane cut), fill polygons through
left and right span tables and draw lines. The steps are the original's so that the picture is too, pixel for pixel, apart from
the differences listed below.

The renderer is given an object's orientation as a matrix. The game builds it from three angles and
then turns it round (transposes it), where the camera's is used as it is built; `object_orientation`
is the object's, from the negated heading, the pitch and the roll. (Ships in a fight and the opening
scene's bodies both go through it.)

Differences from the original:

- Point sets are plotted at their true position. The original plots them through a row table it reads
  from the wrong place, so they land at an unrelated address and cannot be reproduced.
- Outlined polygons belong to the original's CGA, EGA and Tandy modes only (see below), and are not drawn.
- Models whose vertices are indices into a table the game provides are not drawn; no shipped model is one.
- Only the VGA colour model is implemented (shaded ramps of 32 colours): the program uses only the VGA
  pictures and modes, not the original's CGA, EGA or Tandy ones.

## The ship viewer and colours

The first menu's "View Ships" opens `ship_view_screen`, the original's parade: each ship comes closer out of the
distance, turning, with the stars streaming past. Any key or button brings the next, and Escape leaves. Which ships
a species has, how close each comes and the slant they are seen at come from the program file through the manifest
(`viewer.ships`).

The menu asks for a cluster first, and the parade goes through the player's ships and then those of the species
living in that cluster (the original's viewer shows the first cluster's only; see
[differences](../differences.md)). For the species the original's lists leave out (Hyperspeed's own), the program has
its own choice of each species' models, each as far off as its own size, drawn in the colours a fight uses.

In the 256-colour mode a model's colour numbers are palette numbers as they are (the game's own
tables that remap them are for its CGA and EGA modes, and are not used). A face's colour is shaded
from its 32-colour ramp by how it faces the light. The ship screens take over all 256 palette entries,
so their text is drawn in the palette's nearest colours to the toolkit's, and the toolkit's palette
comes back on exit.

The enemy species' own colours are the top 64 palette entries (192 to 255): each species has a palette
file of just those, loaded over the player's for a fight.
