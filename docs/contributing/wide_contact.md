# The wide world's contacts

`games/common/combat/wide/contact.h` is the library that says how two bodies of the wide world touch.
It is whole numbers only (the floating-point lint of `tools/lint.sh` covers it), so every compiler and
machine comes out with the same numbers. It has no state and no random numbers.

What it holds:

- `shape_of` turns a model's hit boxes (the flat world's int16 boxes, in whole units) into boxes in
  fine units (1/256 of a unit), with a bounding radius, the thinnest side and a radius of gyration.
- `sat` and `touch` test two oriented boxes (or two shapes) on all fifteen separating axes and give the
  depth, the normal (Q30, from `b` toward `a`) and a point on the contact.
- `segment` is the slab test of a shot's path, thickened by a radius, against a shape; `substeps` says
  into how many parts to cut a frame so that nothing passes through a thin box.
- `resolve` works out a bump: the push apart (split by mass), the impulse along the normal
  `(1 + e) * mu * v_n`, Coulomb friction along the slide, and a spin kick from the impulse's moment. It
  is symmetric in the two bodies, and momentum is kept to within the two masses on each axis.
- `ram_damage` gives the points of a ram: `damage_ref * (speed / damage_ref_speed)^2 * (mu /
  damage_ref_mass)`, nothing below a floor speed, at most a cap.

Every number of a bump (restitution, friction, spin scale, spin cap, scrape speed, the damage numbers)
is in `contact_numbers`, so that a pack can set them. A spin cap of 0 gives no spin.

The ranges each function works within are in the header; inside them nothing overflows 64 bits.

## The tests

`tests/unit/wide_contact_test.cpp` checks:

- `sat` against a brute-force version (a separate reckoning in long numbers from the boxes' corners) on
  10,000 random pairs, and that a corner well inside a box means a hit.
- `segment` hits every box of every model in The Long Ebb's `content/hit_boxes.json` from 64
  directions at three step lengths, and misses when it is kept a radius and a little more off a face.
- Momentum, energy, the limits of restitution 0 and 1000, the push, and the symmetry of a bump.
- The worked examples of a head-on ram and a glancing one, and a golden hash of 1000 scripted bumps.

If a change moves the golden hash on purpose, run the test, copy the hash it prints into the test and
say in the commit why the numbers moved. If the hash differs between compilers, the change is not
whole-number safe: find the operation whose result depends on the compiler.
