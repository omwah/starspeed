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

Units of `contact_numbers`: restitution, friction and spin scale are per mille; `spin_cap` is in units
of 2^32 to the turn a frame (the units of a body's spin, at most 2^31 - 1); `scrape_speed`, the damage
reference speed and the damage floor speed are in fine units a frame (as velocities are); the damage
numbers are points and a mass. `scrape` is set whenever the pair slides faster than `scrape_speed`,
closing or not (a body drawn along a hull while moving off still scrapes it); only a closing pair gets
an impulse.

For the point of a face hit: where one face lies flat on the other it is the middle of the stretch
where the two faces overlap and of the two deepest planes, so it is the same whichever body is `a`; a
corner or an edge keeps its place, held within the other box's face.

To cut a frame into parts, `tip_travel(spin, bound)` gives the arc the far point of a turning body
travels in a frame; add it to the bodies' linear travel for `substeps`. `is_near` is the cheap
bounding-sphere test to run before `touch` (false means the shapes cannot touch).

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
