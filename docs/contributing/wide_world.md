# The wide world: bodies, motion, bumps and shots

`games/common/combat/wide/wide_world.{h,cpp}` is the second world a fight can be flown in. The original
games' fights keep to `combat::world` (16-bit places, a ship that moves only along its nose, a dead
stop or a throw back when it runs into something). The wide world is for a game that gives its own
rules: places that cannot wrap, an attitude that can point anywhere, velocities that carry on, and
bodies that are solid. Nothing of the original games' world was changed to make it: the wide world is
new code, and a pack opts in to it with `rules/fight_world.json` (see `docs/modding/experimental/fight-world.md`).

It is whole numbers only, like the rest of `games/common/combat/wide` (the floating-point lint of
`tools/lint.sh` covers it), so a fight comes out the same on every compiler and machine.

## What a body is

`body.h` has the record: what the flat world's `object` holds, with 32-bit numbers, a place in fine
units (1/256 of a unit), an attitude (a Q30 matrix and the three angles kept with it), a `drift`
velocity, a `spin`, a `mass` and the pack-visible `accel`, `want_speed`, `bank_gain` and `bank_limit`.
Angles written into `want_yaw`, `want_pitch`, `turn_rate` and `bank_*` are 16-bit units of a turn, as
the species' scripts count them, and `heading16()` and its kin give the 16-bit angles back.

## Inertia (true inertia: the thrust counters the drift)

A body's velocity is its nose times its speed plus its `drift`:

- A bump changes only the drift (and the spin). The nose and the speed are the engines' business.
- While a body **thrusts** (its `speed` is not 0, or it is asked for one with `want_speed`) its drift
  is cancelled by `thrust_cancel` fine units a frame, straight toward 0, so that its velocity comes
  round to its nose times its speed. 800 is about 40 metres a second each second at 24 units to the
  metre and 17.5 frames a second: a ram that throws the tug back at 75 metres a second is cancelled in
  about two seconds if the throttle is open.
- While it does **not** thrust, its drift stays. It shrinks only by `drift_decay` fine units a frame,
  and 0 (the default) means it never does: a struck ship that is left alone drifts for ever.
- A body that **cannot** thrust (its `top_speed` is 0: a ship meant to hold still, or a craft whose
  engines are gone) takes `unpowered_drift_decay` instead when that is more. 0 (the default) leaves
  it like any other; a pack that sets it keeps a rammed station-keeper or an engineless tug from
  drifting away for ever without taking the inertia from a ship that can thrust.

So the tug that is rammed and then closes the throttle keeps going the way it was thrown until the
player thrusts. The numbers are `fight_world::thrust_cancel`, `fight_world::drift_decay` and
`fight_world::unpowered_drift_decay` (`fight_world.h`). `thrust_cancel` is a rate in fine units a frame each frame: 3500 would be nearly
175 metres a second each second at the units above, which cancels a ram's throw in under half a second
and is not the thruster the model means.
The tests are `a_struck_ship_drifts_on_until_it_thrusts` and
`thrust_cancels_the_drift_toward_the_nose_and_the_pack_can_make_it_decay` and
`a_body_that_cannot_thrust_loses_its_drift_by_the_unpowered_decay`.

## The frame

1. `approach_step`, `advance_beat` (as the original's frame begins).
2. `move_all`:
   1. the plan of every body: what the AI asked it to turn (`want_yaw`, `want_pitch`, spent at
      `turn_rate / frame_ticks` as the original does), what the flown craft's controls ask
      (`set_turning`), its bank, its spin;
   2. the number of parts: for every pair of bodies that may touch and are near, the sum of their
      travel (nose, drift, and the arc their farthest point turns through) over half of the thinner
      shape's thinnest side, rounded up, at most `substeps_most`; the largest of them. The pairs
      that are near are kept: the contacts only test those (and any pair with a body that a bump has
      moved). A pair that needs more than `substeps_most` is also tested at `pair_steps_most / parts`
      evenly spaced times inside each part, bodies put where their motion and turn would have them;
      the first time they overlap they are put back there and bumped, and the rest of the part's
      motion is lost to them (so no pair passes through another at a travel of up to
      `pair_steps_most` half thinnest sides, some 50,000 units a frame for the thinnest box of The
      Long Ebb; past that a pair can still pass through);
   3. each part moves every body by an equal share (the shares add up to the frame's motion exactly:
      the sum of the parts is cut by whole numbers, not each part) and turns it by an equal share of
      its turn, then runs the contacts. A turning body's path is made of one straight step for each
      part (along the nose it had at the start of the part), so it depends a little on the number
      of parts; its attitude and the total of its travel at the end of the frame do not;
   4. damage that rams did to ships (they may be destroyed); thrust against the drift; spin dying
      away; the angles of the attitude; the parts of ships following their ship; bodies beyond the
      world's edge (+-2^30 fine units) are gone, the player's ship is held at it.
3. `think_all`: shots against what they may hit, the ships' own thinking (`enemy_ai`), the pods,
   explosions counting down, then speeds chase `want_speed` where `accel` is above 0.
4. `end_frame`.

The flat world's order differs on purpose in two places: a turn the AI asks for is made in the next
frame's `move_all` (not at the end of its own thinking), and a ship's bank is worked out in
`move_all` with the turn it goes with.

## Contacts

Ships (categories 5 and 6) and the player's craft (3) are solid: their hit boxes (`contact::shape_of`),
turned with them. Pairs that bump:

- the player's side against everything else (a craft that has just left the ship passes through it for
  `launch_grace_frames`, as in the original);
- ships against ships, when `ship_ship` is 1 (and they take damage from it);
- never shots (see below), pods and probes, parts, explosions or bodies being destroyed.

After every part, in index order, every pair that overlaps is bumped (`contact::resolve`): the two are
pushed apart by the mass ratio (always, every time, so that nothing is left inside another), the
velocities change by an impulse with restitution `restitution` and Coulomb friction `friction`, and the
spin changes by the moment of the impulse (held to `spin_cap`). Up to four passes are made while a pair
is still overlapping after being pushed. A pair that has bumped sounds once in
`bump_rest_frames`, and what it costs is paid once in that time too, by the first ram that costs
anything (a touch at a crawl costs nothing and leaves the cost of the window for a hard ram that
follows, which then costs and is heard): damage is `contact::ram_damage` of the closing speed and the two masses; the
player's ship takes it through its shields (`hit_player`), the others on their hulls, and the player's
panels are broken as for the original's ram (`rammed`). Masses: `player_mass` for the player's ship,
the body's `mass` otherwise, or its hull if that is 0.

The events a bump makes for what is flown: `bumped` and a sound once per rest window (and once more for a ram that costs after earlier bumps of the window that did not), and `impact` for
every closing or scraping bump: bits 0 to 7 are the strength (0 to 255: the closing speed against twice
`damage_ref_speed`), bit 8 says the two slid along each other, bit 9 that it cost something, bit 10 that the bump was announced
(the same bumps that make `bumped` and the sound: the screen shakes the picture only for those). The blows
are also kept in `wide_world::impacts` (with where they came from in the struck body's own axes), and
each body remembers its last bump (`impact_of`), with the scrape flag.

Debris (`spawn_debris`): a bump that costs, or is heavy, and is announced (the first of its pair's
window) queues a spray: the contact point, the two bodies' velocities and a count of 1 to `debris_most`
by strength. After the frame's bumps (so that the table does not grow among them) each piece is made as a
spark (state 0x8001, model `debris_model`, no speed, drift = the velocity of body `a` or `b` in turn plus a
spread). The generator is drawn per piece in this order: spread x, y, z, life (`below(11)`, life is
`debris_life - 5 + that`, at least 1), then the three angles. Pieces go only into free places, and only
while more than 8 places are free before the piece (so 8 or more stay free). `debris_most` 0 queues
nothing and draws nothing. A piece's timer is its life plus one, as the frame that makes it counts one
off, so that it is drawn for its whole life. The sparks have no top speed, so `unpowered_drift_decay`
slows them to a stop: intended, it keeps them from flying off for ever.

## Shots

A shot is not solid. In `think_all` its path of the frame, taken as seen from what it may hit (where it
started relative to the target's start, set at the target's place now), is tested against the target's
boxes as a segment thickened by the shot's radius (`contact::segment`). However fast the shot goes it
cannot pass through a thin hull. When it meets something the original's rules follow with exact
numbers: the damage, a missile bursting, a glancing bolt that becomes a spark, armour, the view going
back to the ship when the flown missile hits. The broad phase is the shape's bounding sphere; the
flat world's smaller radius for the player's ship is not used (a bolt at the tug's nose or stern hits).

## The rules that are the original's

The approach, the demand clock, surrender, salvage, the beat, the weapons and their limits (four
unguided, the launch places), explosions, parts riding on ships and the removal of a ship (score, the
end of the fight) are the flat world's rules written again over bodies. The random numbers are taken in
the same order, and the tests of `tests/unit/wide_world_test.cpp` that mirror `combat_test.cpp` check
the same expectations on the wide world.

A species flies the wide world through `enemy_species::flies_wide`, `spawn_wide`, `think_wide` and
`before_remove_wide`. The original games' species do not: asking one for wide rules throws a
`std::logic_error`.

## The tests

`tests/unit/wide_world_test.cpp`:

- **no pass-through**: every model of every fleet of The Long Ebb against the tug and the flown craft,
  from every 30 degrees of yaw and three of pitch, at three offsets and four speeds (650 to 6500 speed
  units, ten times the fastest ship today): after every frame no pair of boxes overlaps by more than 5
  units, and a contact was reported for every run whose path crosses. A companion test cuts the frame
  into one part and expects the same runs to fail, so that the test is known to be able to fail.
- **momentum**: a melee of twenty ships for 2,000 frames; the sum of mass times drift changes in a
  frame by at most the number of bumps times the largest masses' sum.
- **no teleport and no deep overlap**: no body moves more than four times the fastest drift plus
  2,048 fine units in a frame, no pair overlaps by more than 5 units.
- **determinism**: the same melee twice has the same hash every frame; a golden hash at frame 2,000.
  If a change moves it on purpose, copy the printed value into the test and say why in the commit. If
  it differs between compilers, the change is not whole-number safe.
- **the table**: full, `allocate` gives -1 and nothing is overwritten.
- **the rules**: approach, treaty and refusals, demand, surrender, salvage, launch limits, pods and
  probes, explosions, the main gun's alarm, the flown missile's hit, a wide species for 1,000 frames.
- **shots**: fast bolts hit the tug at its nose, stern and from above, and one beside it goes by.
