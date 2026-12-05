# The wide world's contacts

`games/common/combat/wide/contact.h` is the library that says how two bodies of the wide world touch.
It is whole numbers only (the floating-point lint of `tools/lint.sh` covers it), so every compiler and
machine comes out with the same numbers. It has no state and no random numbers.

What it holds:

- `shape_of` turns a model's hit boxes (the flat world's int16 boxes, in whole units) into boxes in
  fine units (1/256 of a unit), with a bounding radius, the thinnest side, a radius of gyration, the centre of mass and the inertia about each axis.
- `sat` and `touch` test two oriented boxes (or two shapes) on all fifteen separating axes and give the
  depth, the normal (Q30, from `b` toward `a`) and a point on the contact.
- `segment` is the slab test of a shot's path, thickened by a radius, against a shape; `substeps` says
  into how many parts to cut a frame so that nothing passes through a thin box.
- `resolve` works out a bump: the push apart (split by mass), the impulse along the normal
  `(1 + e) * mu * v_n`, Coulomb friction along the slide, and a spin kick from the impulse's moment. It
  is symmetric in the two bodies, and momentum is kept to within the two masses on each axis.
- `ram_damage` gives the points of a ram: `damage_ref * (speed / damage_ref_speed)^2 * (mu /
  damage_ref_mass)`, nothing below a floor speed, at most a cap.

With `contact_numbers::rigid` the bump is that of two rigid bodies (`resolve` in `contact.cpp`; the modder's
description is in `docs/modding/experimental/fight-world.md`). The method, in whole numbers:

- A shape also holds its centre of mass and its squared radii of gyration about its own axes through it
  (`shape::centre_of_mass`, `shape::gyration2`), worked out once in `shape_of` from the boxes as solid, equally
  dense bodies (a box weighs as its volume, cut to a weight below 2^20 for the largest; the box's inertia about its
  middle plus the parallel-axis term; the tensor is taken as diagonal in the body's axes). The old isotropic
  `gyration` stays for the scaled kick.
- The arm from the centre of mass is right only if the body turns about it: with the pack's `spin_about_centre` the
  world moves the origin each part of a frame so that the centre of mass keeps its straight line (see
  `wide_world.md`); without it the body turns about its origin and the centre of mass swings on a circle.
- The contact point's velocity is `v + (spin x arm) / units_per_radian` (the arm from the centre of mass, world axes;
  the spin is turned into the world's and the yaw sign is the flat world's). The closing speed, the scrape and the
  damage use it.
- The turn a body is asked to make in the frame (`motion::asked`, from the frame's plan: the same units and signs as
  the spin) adds `(asked x pivot_arm) / units_per_radian` to the contact point's velocity, the arm running from the
  origin (`spin_about_centre` 0 and 1) or the centre of mass (2; `motion::asked_about_centre`). It is a kinematic
  term: the body has infinite inertia for it, so no impulse takes it away, and the spin that a bump gives is the
  spin's. Below 2^60 as the spin's term is (asked below 2^31, arm below 2^29).
- The normal impulse is `(1 + e) * closing / K` with `K = sum (1 + sum_i c_i^2 / k_i^2) / mass`, `c = arm x
  normal` in the body's axes. It is worked out as `speed_change * 2^24 * ma * mb / (mb * G_a + ma * G_b)` with `G`
  the Q24 gain `2^24 + sum_i c_i^2 * 2^24 / k_i^2`. With no turning (`G = 2^24`) this is `round(speed_change * ma * mb
  / (ma + mb))`, the straight-line impulse to the unit.
- Friction is a second impulse after the normal one, along the sliding direction of the contact points once the
  normal impulse has been applied, held to `friction * normal impulse` and to the impulse that stops the sliding
  (with `K` taken along the sliding direction): it takes energy away and nothing else.
- The change of spin is `units_per_radian * (j_n * c_n - j_s * c_s) / (64 * mass * k_i^2)` on each axis (`c` in
  64ths of a fine unit), applied with no scaling.
- `spin_cap` holds the change of one axis in one bump, and it holds the whole bump: the bump is worked out by `solve`
  (everything from the normal impulse to the changes of spin) for the two bodies as they are; if the largest axis of
  a body's change is over the cap, that body's `radius2` is raised (`raised`: the three squared radii in one
  proportion, `2^40 / scale` times their own; a gain and a change of spin both read the radii, so the bump is that
  of a body of the raised inertia) and `solve` is run again for a scale found by interpolation, and by halving the
  gap now and then, between a scale that turns the body by no more than the cap and one that turns it by more. Both
  bodies are fitted from the same state in a round, so that the answer does not depend on which is `a`, until neither
  is over (a few rounds; at most 24). A body that is left turning by less than the cap (friction can do this: the
  turn is not monotone in the other body's scale then) is let back up, both together, if the cap still holds then.
  The result is an exactly consistent bump of bodies with larger inertias: the contact points part at `e` times
  the closing speed, linear momentum is kept, and so is angular momentum for the raised inertia, but not for the
  shape's. The old spin of a body is counted with the raised inertia too, so a bump that slows a spinning body can
  give back up to half the difference of the inertias times the old spin squared. Only a turn that is still over
  after the 24 rounds is clipped to the cap (not seen in the random bumps of the tests).
- Overflow: velocities are held to 2^24 on each axis and spins to 2^31, arms to 2^28, so that a contact point's speed is
  below 2^31 and the cross product `spin x arm` below 2^60. `c` is below 2^35 (64ths of a unit), `c^2 * 4096` is
  below 2^82 (the products are made in 128 bits by `mul_div`, `spin_change` and `divide_twice`, a portable 128-bit
  type with no compiler extension, so the code builds the same under MSVC). A gain's terms are each held to 2^60
  (`give_of`), so `G` is below 2^62 and `mb * G` below 2^78, worked out in 128 bits; the impulse follows below 2^50
  with the masses to 65535 (the largest seen in a fuzz of the extreme speeds and spins is about 2^49.3: the closing
  speed of two points each at 2^31 or more, times 1 + e, times the reduced mass); the change of spin's numerator is
  below 2^113. The spin a bump leaves a body with is held to 2^31 on each axis before it is used for any
  product (the friction test, and the total spin of the body in the world), so the cross products stay below 2^60. Quotients round to the nearest, halves away from zero, so that swapping the bodies gives the mirror
  result exactly.

Known simplifications of the rigid bump (what it does not model; not to be fixed with Euler's equations here):

- The inertia of a shape is taken as diagonal in the body's axes. The full tensor has products of inertia: the tug's
  are up to 24 percent of its smallest diagonal term, and its principal axes are tilted 1.5 to 4 degrees from the
  body's axes.
- A free spin is constant in the body's axes (no torque-free precession, no Euler's equations): a body that is not
  turning about a principal axis would tumble in life and does not here.
- A blast's push is applied at the body's origin, not at its centre of mass, so it gives no spin through the arm.
- A shot's velocity does not include the shooter's spin crossed with the muzzle's arm (no omega x r).
- Angular momentum is kept only by a bump no cap holds (see above); with a cap it is kept for the raised inertia.

Every number of a bump (restitution, friction, spin scale, spin cap, scrape speed, the damage numbers)
is in `contact_numbers`, so that a pack can set them. A spin cap of 0 gives no spin.

In `wide_world`, `rigid_spin_cap` (when given with `rigid_contacts`) is the `spin_cap` of the contact numbers and of
the total spin a body may have about an axis.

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
