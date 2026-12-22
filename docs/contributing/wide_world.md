# The wide world: bodies, motion, bumps and shots

`games/wide/combat/wide_world.{h,cpp}` is the second world a fight can be flown in. The original
games' fights keep to `combat::world` (16-bit places, a ship that moves only along its nose, a dead
stop or a throw back when it runs into something). The wide world is for a game that gives its own
rules: places that cannot wrap, an attitude that can point anywhere, velocities that carry on, and
bodies that are solid. Nothing of the original games' world was changed to make it: the wide world is
new code, and a pack opts in to it with `rules/fight_world.json` (see `docs/modding/experimental/fight-world.md`).

It is whole numbers only, like the rest of `games/wide/combat` (the floating-point lint of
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
spin changes by the moment of the impulse (held to `spin_cap`; with `rigid_contacts` the contact point's velocity and the inertia about the centre of mass are used, see `wide_contact.md`). Up to four passes are made while a pair
is still overlapping after being pushed. With `spin_about_centre` (1: the spin, 2: every turn) the origin of a turning body is moved after each part by the change of `rotate(reference, c) - rotate(facing, c)` (`c` the shape's centre of mass, `reference` the attitude the turn that pivots about the origin reaches: the start of the frame for 2), so the centre of mass keeps its straight line; the shift of the frame so far is held in the frame's plan, no body field is added and the hash is unchanged. A pair that has bumped sounds once in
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
off, so that it is drawn for its whole life. The sparks have no top speed, so a pack that sets
`unpowered_drift_decay` slows them to a stop; without it they go on with the velocity they were given until their life ends.

## Shots

With `shots_inherit_velocity` 1 a bolt or missile fired from a ship starts with the shooter's velocity (nose
times speed, plus drift: `velocity_of`) as its `drift`, so in world axes it moves at the shooter's velocity
plus its muzzle velocity, and `keeps_drift` leaves that drift out of the end-of-frame thrust cancelling and
decays for the life of an unguided shot (a bolt has a speed, so it would otherwise count as thrusting and lose it at once). A craft is not exempt: a guided one (`kind` not 0), or one the player launched (`launch_type` 0 or more: flown at its throttle, armed or not, as the Long Ebb's maul is), has an engine, so the thrust cancelling takes the inherited drift away at the usual rate while it thrusts, and its steering then flies it from its own velocity; stopped, it is left with what was not yet taken away, as a hornet or the tug is.
`explosion_keeps_velocity` 1 does the same for the blast of a destroyed body, which starts with the body's
velocity. A spark (a shot that struck and tumbles) is not a shot here. Both are 0 by default and then add
nothing to a fight or its hash. `spin_decay_frames` 0 turns the dying away of spin off. The tests are
`a_shot_from_a_moving_ship_moves_at_the_ships_velocity_plus_the_muzzle`, `a_drifting_ships_bolt_keeps_the_drift_all_its_life`,
`a_blast_keeps_the_victims_velocity` and `a_spin_with_no_decay_keeps_its_rate_and_axis`.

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

A species flies the wide world through its wide rules: `enemy_species::wide()` gives a
`wide_species` (`games/wide/combat/wide_species.h`: `spawn_wide`, `think_wide` and
`before_remove_wide`), and `flies_wide` says whether it flies there. A species of the wide world only
derives from `wide_enemy_species`. The original games' species have the flat world's rules only
(`dos_species` in `world.h`, through `dos_enemy_species`): `wide()` is null, and a wide fight against
one throws a `std::logic_error` (`wide_rules_of`). A Lua species has both, and leaves to the species
underneath what it does not fly itself.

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

### Hardening tests

`tests/unit/wide_fight_limits_test.cpp` throws too much at the wide world and the fight interface:

- **every number of `rules/fight_world.json`** at the least and at the most the schema
  (`docs/modding/schemas/fight_world.schema.json`) documents, alone and all together: the loader takes the
  ends and refuses one past them (naming the key), and a fight of ships that fire, one of ships that ram and
  a packed crowd with a very fast ship is flown with each, twice, with the same hashes and nothing outside
  the world's bounds;
- **a full table all in one place**, **bodies at the edge of the world** (and past it, up to the end of 32
  bits), **ten thousand frames of random orders** from a fixed seed (every call the screen can make, with
  any live body as its subject) flown twice, a **copy taken mid-fight** that runs on to the same hashes,
  and **boxes and masses that are nothing** (boxes with no size, no boxes, a huge box, a hull, radius or
  mass of 0 or 65535).

To run the wide tests under the address and undefined-behaviour sanitizers:

```
cmake -S . -B build/asan -DCMAKE_BUILD_TYPE=RelWithDebInfo \
  -DCMAKE_CXX_FLAGS="-fsanitize=address,undefined -fno-sanitize-recover=undefined -fno-omit-frame-pointer -O1" \
  -DCMAKE_EXE_LINKER_FLAGS="-fsanitize=address,undefined"
cmake --build build/asan --target starspeed_wide_tests starspeed_unit_tests
build/asan/tests/starspeed_wide_tests --gtest_filter='wide_*:fight_world*'
build/asan/tests/starspeed_unit_tests --gtest_filter='wide_*:fight_world*:lua_wide*'
```

(The tests of the wide world alone are in `starspeed_wide_tests`; those that fly it beside the original games' world, or
with the built-in modules, in `starspeed_unit_tests`.)

## Speed

`tests/unit/wide_fight_bench_test.cpp` (off by default; build a release configuration and run
`starspeed_unit_tests --gtest_also_run_disabled_tests --gtest_filter='*bench*'`) flies 2,000 frames of each
scenario in the original games' world ("narrow") and in the wide world and prints the time of a frame. The
older `wide_fight_determinism` test has a 10,000-step measure of the same kind.

Measured on a 12th Gen Intel Core i7-12700K (one thread), gcc 15, release build (`-O2`):

| Scenario | narrow us/frame | wide us/frame | wide frames/s | wide worst frame us | wide / narrow |
|---|---|---|---|---|---|
| 64-object melee (62 ships on a grid, boxes overlap, all chase the player) | 2.23 | 1107 | 903 | 1423 | 496 |
| 3-skiff fight (skiffs circle and fire, 30 places) | 0.20 | 4.16 | 240,381 | 10.9 | 21 |
| hammer fight (two hammers ram, 30 places) | 0.17 | 5.45 | 183,517 | 10.8 | 33 |
| worst: a ship at speed 12,800 turning about every frame in 62 still boxes that overlap | 2.18 | 209 | 4,786 | 4,100 | 96 |

The wide world is far more than three times slower than the flat one because the flat world does not do
what the wide world does: it has no solid bodies (it tests shots only), so a flat frame is a few moves.
The wide frame is dominated by contacts. A profile (sampling the benchmark under a debugger) puts it
in the box test of the pair (`sat`, `touch`, `run_contacts`) and the rotations under it (`mul30`,
`rotate`, `unrotate`), then `resolve`/`bump`; the cost grows with the number of pairs that overlap (each
frame is cut into parts, and a pair that overlaps is tested and pushed apart after each part, up to four
passes). A fight of a few ships costs 4 to 6 microseconds a frame (a frame is 57,000 microseconds at 17.5
frames a second); a 64-body pile-up in one place costs about a millisecond; the pair sweep (below) is the
worst case, an extra 4 milliseconds at most for a frame in the crowd. No change was made for speed.

## Limits

| Thing | Limit | Beyond it |
|---|---|---|
| world | +-2^30 fine units (+-4,194,304 units, about 175 km) on each axis | a body that leaves it is removed as fled; the player's ship is held at the edge. A part riding on a ship at the edge may stand past it by its offset. Places are held to +-1.5 * 2^30 inside a frame, so nothing overflows 32 bits |
| place written by a script (`x_fine`) | the edge, -2^30 to 2^30 - 1 | refused by the script's range check |
| pace | `pace_percent` 50 to 400 (100: none), applied once to a fight's copies of its numbers as it is made (`combat::apply_pace`, `fight_pace.h`, from `campaign::make_combat`); the radar, the throttle's step, a craft's speed gauge, the Wingman's step and `fight.pace` read it | whole numbers rounded down; at 400 the distances a 16-bit read or a script's range check meets (how far a bolt is aimed, the sights) stay under 32767, and the leash and the flight of a fleeing ship are 32-bit compares; the radar marks nothing past 32767 along an axis |
| ship speed | `ship_speed_percent` 1 to 5000 (100: none), applied in the same place (`combat::apply_pace`, before the pace) to `player_speed_percent`, `thrust_accel`, `throttle_catch_up`, `recall_speed`, `wingman_speed`, `wingman_tug_speed`, each launch type's `speed`, `top_speed` and `accel`, the Wingman's speed step (read in `wide_world`), a craft's speed gauge, and `fight.ship_speed` for a Lua species' own ships; not shots, the probe, turns, thrusters, `recall_close_speed` or any distance | whole numbers rounded down; the engines cut a top speed at 32767 speed units (a frame then moves about 4,096 units) and the throttle is a 16-bit number, so the setting cannot take a top speed past that (the references to power are cut there too, so the thrust and the torque keep their share; a craft's or a Lua ship's top speed is cut there with its acceleration taken down by as much); the throttle's step is not scaled, so a key takes many presses to a high top speed (full throttle and stop are one key); a ram costs by the closing speed and the aim of a ship that leads nothing misses a fast crosser, so a game that raises it retunes both |
| speed | 32 bits; a frame moves `speed * move_ticks * 8` fine units. A speed of 32,000 moves 4,000 units a frame | the frame is cut into parts (below) |
| drift | held to 2^24 fine units a frame for a bump | clamped |
| mass | 1 to 65535 (0: the hull, and a hull of 0 is 1) | -- |
| table | 3 to 64 places (`objects`), a shot or a spark takes a place; sparks only while 8 stay free | `allocate()` gives -1; nothing is overwritten |
| boxes | 64 to a model, 128 models, 64 species; a box's corner -32768 to 32767 units and size 0 to 32767 | refused by the loader. A side counts for at least one unit (256 fine units) in the cut of a frame, so a box of no thickness costs no more than a thin one |
| substeps | `substeps_most`, 1 to 256 (default 32) parts a frame; a part moves a pair by at most half the thinner shape's thinnest side | a pair that would need more is swept (below); its travel past that the parts leave to the sweep |
| pair sweep | `pair_steps_most`, 1 to 65536 (default 4096) places in a frame, for each such pair | a pair that would need more can still pass through. The cost of a frame is at most the pairs that need it times this, so a fight that is meant to have very fast ships in a crowd should keep it low |
| attitude hold | `hold_torque` (0 to 1000000 sixteenths of an angle unit a frame), scaled by `hold_mass_ref` and, for the player's ship, `hold_power_ref` | moves each axis of a ship's spin toward its aim by at most that and stops at it; 0 is off |
| thrust | `thrust_accel` (0 to 1000000 fine units a frame), scaled by `thrust_power_ref`; `reverse_fraction` 0 to 1000 per mille; `player_speed_percent` 1 to 1000 (the player's top speed over its power; `as_top_speed` reads the power references at it) | the player's velocity is held whole in its drift for the frame and the engines change it by at most the thrust; 0 is off |
| thrusters | `thruster_sway`, `thruster_heave`, `thruster_surge` 0 to 10000000 (force: mass units times fine units a frame squared), `thruster_roll` 0 to 100000 (the units of `hold_torque`, an angular acceleration), `thruster_top` 0 to 32767 speed units (0: the player's top speed), `thruster_ramp` 0 to 1000 frames (0: the whole force at once), `thruster_settle` 0 to 1000 thousandths (0: the assist takes the burst off by its thrust), and, not thrusters' but the engines', `throttle_catch_up` 0 to 100000 fine units a frame (the most the assist takes off the speed along the nose; 0: the whole thrust) and `throttle_spool` 0 to 1000 frames (0: the whole thrust at once; `spool_level_`, hashed while not 0, scales the thrust in `thrust_player`); stored in `fight_world`, whose `given` mask has a second word `given_more` for the numbers after the 64th | in `thrust_player`, with `player_thrusters` (-1, 0 or 1 for sway, heave, roll and surge, set by the cockpit each frame while the tug is flown): each pushes the velocity along the body's right, up or nose axis (the nose for the surge, ahead or astern; the throttle is not touched) by `thruster_accel_of(force)` (force over `player_mass`, times the power cells' share as the thrust has), never raising the component past the cap and never lowering one past it; with the assist on the axes being pushed are taken out of the assist's gap; roll adds `thruster_roll << 12` (power-scaled) to `spin.y` before the frame's turn, held to the spin cap; 0 is off and nothing is hashed beyond the velocity and spin; with `thruster_ramp` each thruster has an easing level (`thruster_level_`, advanced each frame by `advance_thruster_levels`, back to 0 when its order is let go) and the push is the force times level over ramp (the roll too); with `thruster_settle` and the assist on the speed the thrusters gave is kept as `burst_`, part of the assist's goal, losing that share of itself (rounded up) each frame on the axes not pushed; the levels and the burst are hashed only while not 0 |
| craft thrusters | `craft_thruster_sway`, `_heave`, `_surge`, `_roll` 0 to 100000 (fine units a frame; roll in the units of `thruster_roll`), `craft_thruster_top` 0 to 32767 | the craft flown (`viewpoint` 2 or above, not pushed out of its bay or recalled) takes `craft_thrusters` orders; the push goes to `craft_burst_`, a part of its drift taken out before the thrust cancelling and put back after it (`thrust_craft`), faded by `thruster_settle` on the axes not pushed (all at once with 0); `thruster_use` reads the craft's while it is flown; levels and burst hashed only while not 0 |
| gyroscopic terms | `gyro_terms` 0 or 1 | the spin of a ship or craft with unequal radii of gyration precesses (energy and angular momentum kept); a spin of 2^30 units or more on an axis, a spin about one axis alone and a body with equal radii are left as they are; 0 is off |
| contact points | `contact_points` 0 to 8 (with `rigid_contacts`) | the manifold of up to that many points (the deepest point, then corners of the clipped face, 32 fine units apart at least), at most 128 candidates from all the pairs of boxes; 0 or 1 is the one point |
| part masses | `part_mass` 0 or 1; a box's `mass` 0 to 65535 | boxes weigh their `mass` (volume where none gives one); `lose_part` takes a box off a ship or craft (never the last); a body keeps at most 64 boxes' bits |
| shot momentum | `bolt_mass`, `missile_mass` 0 to 1000000 thousandths of a mass unit; `recoil_fraction` 0 to 1000 per mille; `blast_impulse` 0 to 100000 thousandths of a speed unit with `blast_radius` 0 to 32767 units, and `blast_by_size` 0 or 1 (`wide_impulse.cpp`) | a strike gives the body `mu * v` at the place struck, firing gives the shooter the share `recoil_fraction` of the shot's momentum, a blast pushes ships by distance; a craft launched with `missile_mass` is given that mass (whole units) as its body's, the one mass its recoil, its bumps and its blast use, so momentum is kept through all three; pods and probes are exempt from the recoil and the strike; the spin is held to the spin cap; 0 is off. A kind's `eject_release_frames` (0 to 1000) takes the push of its `eject_speed` back, in equal whole steps over that many frames once `eject_frames` is over, with no reaction on the ship (the launch's recoil already gave the push's momentum). A kind's `model` (0 to 127, `launch_missile`) is the body's model, so its mesh and its boxes (shape cache, mass, recoil, blast, bumps) are that model's; without it a craft that does damage is model 2 and one that does none model 0 |
| damage by energy | `damage_by_energy` 0 or 1 | the ram costs by `(1 - e) * J * closing / 2` against the reference ram's energy (`ram_damage_lost`); 0 is by speed squared and reduced mass |
| gravity | `gravity_constant` 0 to 1000000 thousandths; `gravity_feel` 0 to 7 (1 ships, 2 craft, 4 shots; 3); `gravity_reach` 0 to 8388607 units; `gravity_between` 0 or 1; `gravity_through_thrust` 0 or 1; a scenery body's `mass` 0 to 2^31 - 1 (`wide_gravity.cpp`) | `a = G m 2^40 / (1000 r^2)` in 2^-16 fine units a frame a frame from the places at the start of the frame, summed in table order, added to `drift` with the part below a fine unit kept in `body::drift_frac` (hashed only when not 0, cleared by `allocate` and `to_origin`, taken off with the drift where thrust cancelling or a decay shrinks it or the assist sets it, and by a solid sphere's keep-out; with `gravity_through_thrust` the whole units the pulls added are also summed in `body::fall`, which the cancelling, decays and assist leave alone); inside the source's radius the pull is `m r / R^3`; a pull is held to 2^32 of those units; products in 128 bits (`mul_div`); scenery is never pulled; 0 is off |
| recall | `recall_frames` 0 to 30000 (0 off), `recall_speed` and `recall_close_speed` 1 to 255, `recall_tolerance` 1 to 2000 units, `recall_standoff` 0 to 4000 units; `leash_banner` 0 or 1 | `wide_world::recall` sets `body::recall` (frames left) and `recall_stage`; `recall_step` (after the frame's move, in `think_all`) takes the craft's steering, speed, velocity and spin: stage 0 flies to the place `recall_standoff` below the bay going round the hull (`round_the_hull`), stage 1 lines up with the ship and rises into the bay at the bay's own velocity, solid to nothing of the ship's (`may_touch`); inside `recall_tolerance` and lined up it emits `craft_docked` and is removed, past `recall_frames` it emits `recall_timeout`; the leash (`come_home`) and homing leave a recalled craft alone, and it hashes only while recalled |
| gunner | `gunner_reach` 0 to 32767 (0 off) and the other `gunner_` numbers | `wide_world::gunner_aim` and `gunner_fire`, asked by the screen before each step while the player is out of the turret; targets are the fleet's ships, never missiles or craft; the turret's body is turned for a shot and put back; its own generator; hashed only while at work |
| craft station | `craft_station` 0 to 8000 (0 off) | `keeps_station`/`station_step` in `think_all`, in place of the leash: a fighter of the player's that has been flown (`flown`, set while it has the view) and left flies to its place by the ship and keeps it, with the heading, pitch and roll it had (it is not turned to the ship's); only while `fighter_mind()` (set by the screen before each step from the ship's working fighter mind, `flies_craft`) and the wingman is not flying it; else it is on its own and the leash applies |
| wingman | `wingman_range` 0 to 32767 (0 off) and the other `wingman_` numbers | `wide_world::wingman_fly`, asked by the screen before each step of a fight that has begun; one launched fighter the player does not have the view of; targets as the gunner's; breaks off before it would ram; its own generator; hashed only while at work |
| ship held | `wingman_tug_look` 0 to 600 frames (0 off) and the other `wingman_tug_` numbers | `wide_world::wingman_hold_tug` (`wide_tug.cpp`), asked by the screen before each step of a fight that has begun, after the cockpit's own orders: while the view is a fighter's it sets `player_throttle`, `assist_player`, `player_thrusters` and the ship's `want_yaw`/`want_pitch`; `wingman_leave_tug` clears the turn it asked for and what it left in the thrusters' levels; its own generator; hashed while it has the ship or remembers its place |
| turret | `turret_damage` 0 to 10000 (0 off) | `wide_world::turret_think(i)`, the flat `think_turret` in integers, called only from a script's `fight.turret(i)`: `turret_reaches` (reach `top_speed * 16` + both radii in fine units, the nose from `facing`'s ahead column, cone `turn_rate` as a Q15 cosine, `along * 32768 / far`), a target taken on beats with `(beat & 3) == 0` and kept on beats, odd or even, that a draw matches, a hit on `(draw & 3) == 0` for `turret_damage`, gone at `hull * damage_per_hull` by `explode` and `remove` (the viewed missile burns by `owner \|= 0x80`), `ray` and sound 4; nothing runs, draws or hashes without a call |
| sky | `sky_bodies` 0 to 8 | bodies of the sky (`add_sky`), kept in `sky_` and not in the table: place (whole units, each part to 2^40), radius (1 to 2^40), `mass` (to 2^48) times 2^`mass_shift` (0 to 24), model, attitude and turn; not solid, not hashed beyond place, radius, mass and shift; `sky_from_eye` is the offset to the middle in fine units and its length (64 bits, `length`); gravity: `pull_by_sky` uses `G M 2^40 / (1000 r^2)` in one 128-bit division (`sky_pull_of`: `G m` below 2^68, times 2^(40+shift) below 2^132, held to the cap where 128 bits are passed; `1000 r^2` below 2^108) so that it rounds as the scenery's pull does; 0 is off and the fight is as it was |
| scenery | `scenery_bodies` 0 to 16 | category 8 bodies (`add_scenery`): never move, turn by `spin.z`, solid ones push ships out of their sphere (position projected onto the surface, inward drift removed); 0 is off and the fight is as it was |
| spin | a bump gives at most `spin_cap` (0 to 32767 angle units; `rigid_spin_cap` with `rigid_contacts`) a frame about an axis, and a body's spin is held to it about each axis; `spin_decay_frames` 0 turns the dying away off | clamped |
| turn | `turn_rate` is in 16-bit angle units; the most a body turns in one frame is `turn_rate` over `frame_ticks` (15 in the usual timing, so a `turn_rate` of 0x1000 is 26 degrees a second), and a frame's turn is held to 2^31 - 1 (in 2^32 to the turn) | clamped |
