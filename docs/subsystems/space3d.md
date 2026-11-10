# 3D arithmetic (`games/common/space3d`)

The flight view, targeting and every space object rely on a small library of table-driven
arithmetic. It is reproduced exactly, because positions and angles feed back into the game every tick.

- **Angles** are 16-bit fractions of a turn; sines and cosines are Q15 (32767 is 1.0).
- **`trig`** holds the tables the game ships in its executable (read through the manifest entries
  `math.tables` and `math.octants`) and offers `sin`, `cos`, `scaled_sin`/`scaled_cos` (a value times a
  sine or cosine, with the original's rounding), `atan2`, `length2`/`length3` (approximate lengths from a
  ratio table) and `scale_lookup`.

Every angle and 200,000 random vectors have been compared with the original routines.

Next in this module: 3x3 matrix products, the object transform and the polygon pipeline.
