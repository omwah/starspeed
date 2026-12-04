# The wide world's tables

`games/common/combat/wide/wide_tables.inc` holds the tables of the wide world's whole-number maths
(`wide_math.h`): the sine of a quarter turn, the angles of the arctangent steps and the curvature
constant of the sine's interpolation. It is written by a script, not by hand:

    python3 tools/wide_tables.py            # writes the file
    python3 tools/wide_tables.py --check    # exits 1 if the file differs from what the script writes

The script uses Python's `decimal` module at 90 digits (no machine floating point) so that it gives
the same numbers on every machine. Run it with `--check` after touching the script or the file;
the tests of `wide_math` compare the maths with the true values, and a hand edit to the table is
found by them and by `--check`. To change a table, change the script, run it and commit both.
