# How the fights feel: what was found and what was done

The speeds, accelerations and distances below are those of a pace of 100, as the game's files are written. The game's
fights fly at `pace_percent` 200 (`rules/fight_world.json`): twice as fast over twice the distances, in the same times
(the README, "Tuning the tug"). What a ram costs is by the speeds as they are flown, which are not paced back.

The owner's playtest said that the combat view bent a ship out of shape as the view turned to the side ("a fishbowl"),
that ships were bumped from much too far off and then stopped dead, and that the ships felt like toy models in front of
the face and not like far-off things in space. This note records the causes and the numbers that answer them.

The units: 24 to the metre. Positions were 16-bit (the field was some 32000 units, 1360 m, each way; the game's fights are now flown in the wide
world, below). A ship moving at speed
`s` goes `s / 8` units a frame; a frame is four of the ticks the fight's clock counts and there are 15 frames a second, so `s` is `1.875 s` units
a second or about `0.078 s` metres a second. (The metres and degrees a second of the bumps and rams below were worked out
for 17.5 frames a second, which leaves out that the clock misses one tick in seven: each is six sevenths of the number
given, and each of their times in seconds is seven sixths of it. The table of the ships' own flight is right.)

## The fishbowl (the view)

The cockpit's window is 832 units across and the picture plane was 256 from the eye, as in the original games, where the
window is 256 across. The original's projection puts a point at `256 x / (2 z)` from the middle (the depth is doubled, for
pixels taller than wide), so the field of view is `2 atan(half the window / 128)`: 90 degrees for the original's window of
256 and 146 degrees for ours of 832. A flat picture of 146 degrees stretches whatever is out near the edge to several times
its width: the fishbowl. Nothing in the mesh painter turns an angle into a place; it is a plain perspective, only far too
wide. The craft's view fills the whole 960 units and showed 152 degrees.

The fix is `focal` in the cockpit's layout (docs/modding/experimental/layouts-cockpit.md): the picture plane's distance, 256
by default (the original games' picture is untouched, byte for byte), 832 for this game's window, which shows the original's
90 degrees. The mesh painter, the target bracket and a launched craft's view (whose window is wider, so its focal is made
longer in proportion) read it. A ship 40 degrees off the axis at 2500 units is seen in `pictures` of the feel test as
a true perspective of the same ship, not the thin sliver it was.

The player may choose the field of view in the Settings (60 to 120 degrees across, 90 by default, `field_of_view_setting`
in the layout): it moves only the picture plane (focal = window width / tan(half the field), 832 at 90, 1441 at 60, 480
at 120). The fight does not read it; a test holds the world's state to the same at 60, 90 and 120.

## The bump

Three things made a ship bump far off and stop dead:

- The tug was tested against ships as one sphere of 512 round its middle (`player_radius`), though its hull is 430 across
  and 218 high (its keels and cabin add little) and 972 long. Past a ship's wing or head the sphere met it 300 units, 12
  metres, before the hulls did. Now `player_box_bumps` tests the tug's own five boxes (`content/hit_boxes.json`) as chains
  of spheres inside them.
- The hammer's contact was a scripted blow: at a gap of 250 (a middle-to-middle distance of 2570, when its head was still
  1450 units, 60 metres, short of the tug) it fired a bolt that hit the tug. Now the hulls' boxes decide, and the hammer
  draws off after a contact (`fight.bumped`).
- Running into a large hull (hull over `halt_hull`, 90) set the tug's speed to nothing and cost a fixed 64 whatever the
  speed. With `bump_full_speed` it costs `halt_damage` in proportion to how fast the two came together (both ships' motion,
  the other's too), the tug keeps `bump_keep_percent` of its speed, is thrown away from what it hit (`bump_rebound`, over
  `bounce_ticks` of a frame's ticks) and no further bump counts for `bump_rest_frames`.

The original games' fights stop the ship dead against a large hull (`halt_hull`) and bounce what is flown against a small
one straight back; with none of the new numbers given they do exactly that still.

## Scale (why the ships were toys)

The ships' models are true to size (a hammer is 121 m long with the fleet's one and a half times; a spark 23 m; a skiff 25
m) but the fleets started 2000 to 3300 units, 80 to 140 m, away, closed at 6 to 21 metres a second, and fought with guns
that carried 1200 units, 50 m. A hammer filled a tenth of the view at the start and the whole of it at its closest.
Speeds and ranges were made two and a half times what they were (angles and turn rates stay), the tug's gun carries 800 a
second for six ticks and enemy bolts fly 1000 a second for 6000 units. The fleets start six to nine thousand units off:
the hammer at 9000, the sparks at 9700, the first two skiffs at 8500 and the third skiff at 9800 (9300 off to the left and 3000 behind), the kites at 5400 to 6300 (they hold
station). A ship comes in at its own speed (see "How the enemies fly"); nothing is rushed, because the wide world has no
16-bit wrap to cross. The numbers are in `rules/fleet_ships.json`, `rules/fight.json` and `rules/fight_shape.json`; the
pacing table is in `fights.md`.

## A launched craft and the tug

Straight launches were read and flown (the feel test): the ram and the flown craft leave from under the hull (the ram 102 units
under the centre, the flown craft 100), the homing craft from the port keel's nose, each a little outside the boxes; the craft keeps the tug's heading and so
moves along the tug's own axis, never into it, whatever the tug's heading, pitch, roll and speed. A ram is not hurt by its own
ship at all: a shot never touches a ship of its own side. A craft of the tug's own kind that is checked against the tug (the
hornet) did meet it when the tug turned or pitched across its path in the first frames; `launch_grace_frames` (60 for this
game, 0 elsewhere) lets a craft pass through its own ship for that long. What blows a ram up, ahead, is the ship it is
flying at, which with a fleet dead ahead 3300 units off was a few seconds of flight; with the fleets far off it is the long
run it should be. The ram is pushed out of its bay first: for 20 frames (`eject_frames`) its drive is off and its steering locked and it
goes on with the tug's way plus 80 speed units (`eject_speed`, about 10 units a frame) straight down in the tug's frame;
then the drive lights and it accelerates forward under the throttle, worked from the tug, from a standstill. The push's drift is taken back over the next 15 frames (`eject_release_frames`, in equal steps), so that after that the ram flies where its nose and crosshairs point, as the hornet does, and not about 18 degrees below them (the angle of 80 against 250); it still leaves downward and then goes forward. It stays clear of the
tug's boxes throughout (a test flies it). Launch speeds are now 250 (maul), 255 (gnat) and 150 (hornet), up from 90, 110 and 60. The gnat's own drive then takes it to 900 (see the README, "Tuning the gnat").

## The wide world

The game's fights are now flown in the wide world (`rules/fight_world.json`, `"world": "wide"`; see
docs/modding/experimental/fight-world.md). The bump above is the original world's and no longer applies to this game:

- Places are 32-bit, so nothing wraps however far a ship goes, and the table holds 64 objects
  (`rules/fight_shape.json`).
- Hulls are solid: the tug and the ships (ship against ship too, `ship_ship` 1) are bumped apart by their boxes with an
  impulse (`restitution` 300, `friction` 100) that weighs each by its mass. `rules/fleet_ships.json` gives the ships' masses: the tug
  512 (`player_mass`), a kite 400, a spark 25, a skiff 40, a hammer 3200. A mass unit is read as a tonne.
- A bump is that of two rigid bodies (`rigid_contacts` 1): the contact point's velocity with the spin, the effective mass
  with the rotational terms, the inertia of each ship's boxes about its centre of mass, and the impulse applied as a change
  of drift and of spin (`spin_scale` is then not read; `rigid_spin_cap` 400, about 38 degrees a second about an axis by that older reckoning, holds the spin of one bump and of a body: `spin_cap` 160 is the cap of a bump that is not rigid). A head-on
  ram through the centres costs, throws and shakes as before; a glance turns the tug. A ship ends a tumble by its own steering
  (the attitude hold, `hold_torque` 40 sixteenths of an angle unit a frame for a ship of mass `hold_mass_ref` 1100 and
  `hold_torque * 1100 / mass` for the others, the mass being the ship's `hold_mass` where its script gives one (the kite
  900, the spark 1100 and the skiff 1700, their weights before they were made light, so that their hold is no stronger
  than it was): tug 64 at three working cells, spark 40, skiff 26, kite 49, hammer 14; the
  tug's torque goes with its power, `hold_power_ref` 80, so with no power cells it has none; Alt-H switches the tug's hold off and on).
  A ram by the hammer at 735 turns the tug by up to 13 degrees a second (up to 39 for a glance off the centre) and the hold ends it in
  1.6 to 3.9 seconds; a ship that is rammed hard takes up to 5.7 seconds (a spark; `EBB_HOLD_REPORT` prints the table).
  A shot off its middle turns a light ship too, a spark or a skiff by about half a degree a second, which its hold stops
  at once. `spin_decay_frames` is 120 (about 7 seconds), kept only for what the
  hold does not work on (a craft, wreckage): the hold, not the decay, ends the tumble of a ship. Before the ships flew by thrust the
  hammer's fight was sensitive to how quickly it stops turning after a ram (a hammer that stops sooner holds off fewer times against a tug that sits still), so a harder hold
  than this one breaks `the_hammer_charges_and_holds_off_whatever_the_seed_of_its_two_minutes` (it replaced a one-seed test whose six-bolt bound held on only 3 of 8 seeds). The drift is true inertia (`drift_decay` 0): a thrown tug drifts until the player thrusts. The tug and the enemy
  ships take a blow's speed away with their own engines (see below); `thrust_cancel` 800 is for a ship that does not fly
  by thrust. A ship that cannot thrust at all (its top speed
  is 0: a kite, whose script holds it still, or the tug once its power cells are gone and its engines give nothing)
  cannot cancel its drift, and nothing else takes it away: after a ram it drifts on for ever at the speed it was thrown
  (`unpowered_drift_decay`, which brought such a ship to a stop in a few seconds, is not set for this game, though the
  key stays for other packs). A tug that has lost its engines can only wait for the fight to end; there is no timeout and
  no automatic brake, by the owner's decision, so a fight against a drifting tug is a matter of physics.
  A spin is not the same from frame to frame for a hull whose inertia differs about its axes (`gyro_terms` 1): a ship or the
  tug that a ram has set spinning about its middle axis tumbles end over end instead of turning as it was, and one spun about
  its longest or its shortest axis turns steadily; the hold and the decay still end the spin. A cube-like ship, or any spin about
  one axis alone, is as it was. The energy and the angular momentum of the spin are kept by the terms themselves.
  A hull that lies on another is touched over the patch they share (`contact_points` 5: the middle and the four corners of
  a face): a ram that leaves two hulls pressed together does not turn them as one point would, and a ram off the centre still
  turns the body. The boxes of the tug and the ships weigh what `content/hit_boxes.json` gives each (`part_mass` 1; the number
  is the volume of the box that no box before it holds, so that the boxes that lie inside the hull's do not count twice), which
  moves the tug's centre of mass and its radii of gyration to the ship's real solid; a ship can lose a part (`lose_part`),
  though no rule of the game takes one off yet.
  The tug flies by thrust (`thrust_accel` 64 fine units a frame; `thrust_power_ref` 72, the power of its three working
  cells; `player_speed_percent` 125, which makes the top speed a quarter more than the power, 90 with three cells: the
  thrust is `64 * min(power, 72) / 72`, so it goes with the cells, and `thrust_cancel` does not act on the tug, nor on
  an enemy ship that flies by thrust). Its velocity is its own: a ram or a turn leaves it where it was and the engines then act on it.
  With the flight assist on (the start of every fight; Alt-B) the throttle is a speed along the nose and the engines push
  the velocity toward it by at most the thrust, in any direction, so a speed change, a stop and the burning off of a ram's
  drift take `distance / thrust` frames. With the assist off the throttle is a share of the thrust along the nose, nothing
  brakes (`reverse_fraction` is 0), the speed is held at the top speed by the engines, and the tug coasts for ever until it
  is turned against its velocity and burned. A tug is built to pull (the owner, 2026-12-06): a high top speed, slow to
  get under way (the thrust was 96 and the top speed the power's 72, 26 frames from rest). Frames at 15 a second
  (three cells measured, the others by the arithmetic):

  | Working cells (top speed) | Thrust (fine units a frame) | Frames from rest to top, assist | Frames to stop from top, assist |
  |---|---|---|---|
  | 1 (30) | 21 | 49 | 46 |
  | 2 (60) | 42 | 49 | 60 |
  | 3 (90, the new tug) | 64 | 48 (3.2 s) | 90 (6 s) |
  | 4 (120) | 64 | 63 | 120 |

  (A stop is at `throttle_catch_up` 32 a frame, or the thrust where that is less.) At the top speed of three cells (11
  units a frame) the thrust bends the velocity at most 0.25 units a frame a frame: a turn of the velocity has a radius of
  at least 506 units (20 m), and takes about 70 frames (4.7 s) for 90 degrees. A ram of a still kite at top speed slows
  the tug to about 40 of 90 and it is back at its top speed about 30 frames
  on, under full throttle in either setting. Other values were tried against
  `the_hammer_charges_and_holds_off_whatever_the_seed_of_its_two_minutes` (it replaced a one-seed test whose six-bolt bound held on only 3 of 8 seeds), which is sensitive to what the tug does after a ram:
  of the values from 24 to 800 with `thrust_power_ref` 80 only 24 and 200 passed at the old top speed (the test is
  chaotic); it holds with 64 and the top speed of 90.
  The tug's bolts carry its velocity (`shots_inherit_velocity` 1), and with the velocity its own this is true in the air:
  a tug sliding sideways at its top speed fires bolts that stray by about 5 degrees from where its nose points (some 360
  units at 4,000 range, more than the radius of a skiff or a spark), and with the assist off the slide lasts for ever.
  This is the physics and is left as it is. A pilot turns the nose into the slide (the sights are on the nose, not on the
  way the tug goes) or switches the assist on, which burns the slide off at the thrust, and fires then.
- A ram costs `damage_ref` 80 (two parts) at a closing speed of 330 (30 metres a second) between the tug and a hammer,
  with the square of the speed and in proportion to the two masses' reduced mass, at most 120 (reached at 404, 37 m/s),
  nothing below 220 (20 m/s);
  by a kite, whose reduced mass with the tug is about half the hammer's, about half as much, and by a skiff or a spark,
  which weigh little, about a twelfth and a twentieth;
  one costly ram a pair in `bump_rest_frames` 30. (`rules/fight.json` has a `bump_rest_frames` of its own, the original
  world's, which a wide fight does not read; it is 30 too, so that the two files agree.)
- Shots carry momentum. A bolt weighs 0.08 of a mass unit (`bolt_mass` 80, thousandths of a unit: 80 kilograms), a
  bolt of the fighter's blasters 0.02 (`blaster_bolt_mass` 20), and a launched craft 12 (`missile_mass` 12000) unless its
  kind says otherwise (`missile_mass` in `rules/fight_shape.json`: the gnat 1, the hornet 4, the maul 12): a bolt that
  strikes gives the body `mu * v` for the reduced mass of the bolt and the body and
  their closing velocity, at the place it struck, so that a hit off the middle also turns the body (the same spin cap holds).
  At the bolts' speed (1000) a bolt of 0.08 gives 0.16 speed units to the tug, 0.2 to a kite, 2 to a skiff, 3.2 to a spark,
  0.025 to a hammer and 20 to a hornet: nothing much to a heavy ship, felt by a light one. Firing gives the shooter the
  equal and opposite recoil
  (`recoil_fraction` 1000: all of it, momentum is kept): the tug takes the same 0.16 units back from each bolt it fires
  and a craft it launches kicks it back too (a maul by 1.9, a gnat by 0.5, a hornet by 1.2) (a pod or a probe is put out, not fired, and gives no kick: the meeting logic reads a kick as an approach) (the assist takes either off at the thrust, 3 units a frame); a kite,
  which cannot thrust, drifts on from every knock like anything else that cannot.
  (`bolt_mass` was 0.7 when the ships weighed many times what they do. With the skiffs and sparks light, bolts of that
  weight set them tumbling under fire, past what their steering turns them.)
  `the_hammer_charges_and_holds_off_whatever_the_seed_of_its_two_minutes` is chaotic: it asks five bolts in all of
  every seed (it asked six until the ships were weighed in tonnes). A hammer's charge lasts 300 frames at most, and it
  comes about only with the tug 3000 off (see `fights.md`). A destroyed ship pushes the ships near it away
  (`blast_impulse` 3000 thousandths of a speed unit times the dead ship's mass at its middle, falling to nothing at
  `blast_radius` 3000 units), each body by the share its size takes (`blast_by_size` 1: the square of its radius against
  the tug's 512, never more than the whole). From a hammer's death, at the middle, that is 19 speed units for the tug
  (1.7 m/s), 3 for a hammer, 24 for a kite, 154 for a skiff, 167 for a spark and 6 for a hornet; at 1000 units two thirds
  of each. Mauls and gnats fly as shots do and are not pushed. It acts at the middle of the nearest box of the ship it
  pushes, so a blast beside a hull turns it.
- A ram costs by the energy its bump takes out of the pair (`damage_by_energy` 1): `damage_ref` 80 is still what the
  reference ram (a reduced mass of 441 at 330) takes out, and a head-on ram through the centres costs what it did by speed
  and reduced mass, to a point; one that turns the ship or strikes slanted takes less out and costs less (a kite at 400 that
  meets the tug 350 units off its line costs 46 where a square one costs 60). The hammer's rams stay in the band
  decided for them: 57 at its top speed (280) on a still tug, and about 100 at 370 on a tug flying at it
  (`long_ebb_feel.in_play_rams_of_the_tug_and_each_ship_cost_what_the_table_says` prints the table with `EBB_FEEL_REPORT`).
- The bodies of a system pull ships and craft by formula (`gravity_constant` 2, thousandths; `gravity_feel` 3 and
  `gravity_between` 0, as the defaults have them: ships and craft feel it, only the sky pulls). The masses are in
  `content/cockpit.json`: the world `world_mass` 12,000,000, the sun `sun_mass` 2,000,000,000 and Harbour's ark
  `body_mass` 5,650,000 (mass units; a tug is 512; she stands 38,000 units off, and pulls there as 400,000 did
  from the 10,115 she first stood at). They were chosen so that a tug at its arrival feels the world as a
  pull of a few fine units a second each second and no more: at Harbour's arrival (the world 25,000 units off) the
  world alone pulls 3.0 fine units a second each second and the world, the ark and the sun together 3.9 (a speed unit
  is 560 fine units a second), so a ship left to coast gains one speed unit in about two and a half minutes. The pull
  rises as the square of the nearness: at the world's surface (5000 units) 25 times what it is at 25,000 units.
  `long_ebb_cockpit.harbours_sky_pulls_the_tug_at_its_arrival_as_the_integer_law_says` runs the frames itself and
  holds the tug's velocity to the integer law from the real places to a hundredth. `gravity_through_thrust` 1 keeps what
  the pulls add out of the reach of thrust cancelling and the flight assist (without it a ship whose engines are at
  work, and the assisted tug, feel almost none of it: 800 fine units a frame are cancelled against a pull of about a
  hundred-thousandth of one); a ship then has to thrust against the pull as it would against any force. The Long Ebb pack leaves it at 0 for now: turned on, 11 tests of the hails, the first journeys, saving and the feud scans (which fly the tug through a sky) no longer hold, as the tug and the patrols then fall toward the worlds, and the pins of the three fights do not move (their fights have no sky).
- The blast of a destroyed ship goes on with the ship's velocity (`explosion_keeps_velocity` 1) instead of stopping
  where it died. `shots_inherit_velocity` is 1: a bolt or a missile moves at the shooter's velocity plus its own, which is what a shot does.
  With it the skiffs' first hit came at 5.2 to 5.4 seconds, under the 5.5 second bound, and the skiffs were
  retuned by their starts alone (see `fights.md`). The enemy bolts of a ship flying along its nose go along
  its nose, so the sights stay true; the tug's own shots deviate when it drifts sideways, as they should, and the gnat's
  drive takes the tug's sideways way off it, and it reaches its mark from a tug thrown sideways at 250 too
  (`long_ebb_gnat` flies it).

What the feel test measures: the hammer coasting into the still tug head on at 67 m/s throws the tug back at 74 m/s, 19
m/s away from the hammer, which is slowed by 12; a glance at 20 degrees keeps 91 percent of the tug's way along its path while the tug turns away (the velocity of its centre
still points into the flank for a while, as a rigid body's does when its corner is struck off-centre; momentum is kept and no
energy is made);
rams cost 0, 50 and 120 (the cap) at 18, 24 and 67 m/s by the hammer; a shallow glance costs nothing and a square ram is heavy; a tug flown into the hammer at full
throttle meets it and every bump sends the two apart, and no frame leaves two hulls more than 5 units inside each other; a
bolt across the tug's nose or stern, 480 units from its middle, hits it.

The hammer's own speed is 280 (25 metres a second). A thrusting hammer that meets the still tug at that speed closes at 280
(25.5 m/s) and the ram costs 58 points; against a tug at its top speed of 90 (three working cells of 24 power each, at 125 percent) flying
at it, at 370 (34 m/s), 101: one and a half and two and a half parts (40
each). The tug's top speed is 30 a working cell (0, 30, 60, 90 and 120); a hammer's ram at the closing speed of each costs 58, 71, 85, 101
and 118 points (the cap is 120). The owner chose this on 2026-12-04: `damage_ref_speed` was 740, at which the same two rams cost
11 and 17, a shove and a fright; at 330 a ram is a wound that matters. The shake of a bump goes with the closing speed over
twice `damage_ref_speed`, so with 330 `shake_most` was brought down from 52 to 26 to keep a hammer's ram at about 1.4
percent of the layout's width (13 pixels of 960; 1.6 percent against a tug flying at it), and `heavy_impulse` is left
(a costly ram is heavy anyway; a glance is below it). The test is `a_hammer_ramming_at_its_top_speed_in_play_costs_a_part_and_a_half_to_two_and_shakes_the_screen`,
which sets the meeting up by hand. In a fight the hammer does not charge into the tug: see below. A tug that holds still, or
one that drifts after a ram, is a target the hammer's passes can now hit, and a ram that comes costs more: see `fights.md`.

(Since then the hammer's top speed is 120, under `damage_floor_speed`: a ram at its own speed costs nothing until the
difficulty is tuned again, and that test is disabled. The numbers of this section are those of a hammer at 280.)

## How the enemies fly

The owner's wish was that the enemies fly like ships and not like darts, and that the tug's true inertia is kept. The
numbers are in `rules/fleet_ships.json` and `scripts/fights.lua`; the feel of them is not verified by anyone playing yet.

- A ship flies by thrust (`thrust_flight`, a field the script sets): its velocity is its own, as the tug's is, and each
  frame its engines move it by at most `accel` toward its nose times `want_speed` (held to the top speed), in whatever
  direction that is. Turning does not turn the velocity, so a ship drifts and overshoots, and changing its way costs it
  time. (Before, the velocity followed the nose, and what drift a bump gave was taken off at `thrust_cancel`, 25 units of
  speed a frame; `thrust_cancel` no longer acts on these ships.) The numbers, with the tug's for comparison:

  | Ship | Top speed | `accel` (a frame) | Rest to top speed | Turn rate |
  |---|---|---|---|---|
  | hammer | 120 | 1 | 120 frames, 8 s | 0x0800, 11 degrees a second |
  | spark | 225 | 4 | 56 frames, 3.8 s | 0x2000, 45 degrees a second |
  | skiff | 575 | 14 | 41 frames, 2.7 s | 0x3000, 67 degrees a second |
  | the tug | 90 | 2 | about 48 frames, 3.2 s | 45 degrees a second |

  (The hammer was 280, 7 and 0x1000; a spark's `accel` was 5.)
- A ship asks for a turn each frame of one or two times what is left to turn (`urge` 1 to 2), and the world takes a
  fifteenth of the ship's `turn_rate` at most in a frame, at 15 frames a second.
- Every ship leans into a turn: `bank_gain` 6 and `bank_limit` 0x2AAA (60 degrees). The gain acts on the turn made in a
  frame, which is small, so the lean is gentle: at most about 26 degrees for a skiff, 4 or 5 for the hammer (the faster turn rates lean them more).
  A larger `bank_gain` leans them more.
- A ship that has a mark behind it (more than 70 degrees round) levels its pitch while it comes round, and does not climb or
  dive after it: turning in its own axes with a yaw and a pitch asked at once sent a skiff up or down in a spiral.
- The hammer charges with its nose where its bolt meets the tug, and fires its heavy bolts from a gap of 4000 (every 30
  frames). With the tug further than 0x1800 off its nose it asks for a quarter of its speed, so that it brakes the way that
  takes it off and turns short. At a gap of 1400, with the tug within 0x2000 of its nose, it takes a line that passes the
  tug at an offset (a radius of the hammer for the first pass of a fight, a radius and a half for the rest) and holds it,
  whatever the tug does: a tug that gets out of the line has dodged it. The pass is over when the tug is behind the line and
  1500 off (750 frames at the most, for a tug that follows it); it then comes about, braking some 900 units further as it
  turns, and charges again. A gap under 500 that it is not lined up for starts a pull-away too, as the end of a ram does.
  (Before, it held off for 135 frames at the most, which ran out before it was far enough, so that it looped close round
  the tug.)
- A spark with no hammer slows so that it can stop at its stand-off of 1500 (`slowing`), and turns away from the tug if it
  comes within 900. In formation it wants the hammer's velocity, and a speed toward the hammer while it is further than
  1400 off it. Its light bolt comes every 40 frames.
- A skiff circles with its nose along the circle, leaning in while it is wide of the gap of 2600. It darts at the tug at
  three quarters of its top speed (at the top speed it could not get out of the tug's way again), fires from a gap of 2400
  (every 6 frames), and breaks away at a gap of 1400 once it has fired (below 900 whatever it has done), turning round to
  one side, and then circles again.
- A spark or a skiff that would run into a ship of a fleet or the tug, at the velocities both have, within the next 12 to 40
  frames, steers away from where the other will be (`steer_clear`). The hammer does not give way.
- Every ship reads `fight.impact(i)`: after a bump (a scrape too) it turns away from what it struck (backing off while it still faces it, then at its top speed) for
  45 frames and then goes back to what it was doing (`every_kind_of_ship_turns_away_from_the_tug_after_a_ram`).

The pacing test checked what these did to a fight before the ships flew by thrust (`long_ebb_pacing`): fights of 19 to 45 seconds, the hammer costing 6 to 10
parts (7.6 on the mean) and the sparks and skiffs no more than it, the first hit not before 5.5 seconds (5.7 measured), no contacts with a
tug that stands still, no ship turning its heading in a frame by more than one and a half times its `turn_rate` over the frame ticks (the most
 measured is 1.31, in a bank), every fleet firing on a tug that sits still for a minute and the hammer holding off a few times in
two minutes (not every frame), and the skiffs'
bank. A tug that is thrown by a ram and does not brake goes on drifting (true inertia): such a fight can run on for minutes,
which is why a ram is kept rare.

## The worlds' and suns' true size (the sky)

The worlds and suns of the seven systems are at their true size and distance, in the fight's sky and not in its space
(decided 2026-12-05, the owner's: a tug is 1,039 units long at 24 units to the metre, 43 m; Harbour's world is about
the Earth's size, 6,371 km, 153,000,000 units across its radius, and the suns a hundred times that, 15 thousand million).
They are drawn by their direction and angular size from where the tug is and are not solid; a tug flies through where
they are drawn, and the ark and the stations remain solid bodies of the space. How each looks at the arrival is as before
(`world.body_radius`, `sun.body_radius` and `bodies` in `content/cockpit.json` say how large: the world a fifth of its distance across its radius,
the sun 0.068), so each stands five radii off and a sun fourteen and seven tenths. The sizes, in the Earth's radius for the
world and for the sun (`scenery.sky` in `content/cockpit.json`; the owner may change any of them):

| System | World | Sun |
| --- | --- | --- |
| Harbour | 1.0 | 100 |
| Margin | 0.3 (a small pale moon) | 60 (small and pale) |
| Lectern | 9.0 (the library-world, a giant) | 90 |
| Anvil | 1.0 | 80 |
| Slag | 0.7 (a scorched world) | 140 (the largest of the seven) |
| Shepherd | 0.02 (the comet, about 3,000,000 units across its radius) | 85 |
| Lowwater | 0.6 (the cracked ice world) | 50 (small and cold) |

The pull at the arrival is kept as it was: the mass of each body is the flat one (world 12,000,000 and sun
2,000,000,000 mass units) times the square of the ratio of its true distance to the flat one, so that mass over the square
of the distance is what it was (up to the mantissa's rounding, 2^-48): at Harbour a coasting tug gains about 3.9 fine units a
second each second as before (the flat and the sky packs' tugs agree to a hundredth,
`long_ebb_cockpit.the_pull_of_the_worlds_and_suns_at_arrival_is_what_the_flat_bodies_gave`). What changed is that the
distance to a body no longer shrinks as the tug flies toward it, for the fight's space is a few million units across and a
world is hundreds of millions off: the pull changes by the share of the true distance the tug has flown (at the farthest
point of the space, about a half of one percent at Harbour). Flying toward the world no longer brings it near: it can be
neither reached nor rested against.

The radar marks them (`radar.mark_bodies` 1): each world and sun is a dot of two by two points in the colour most of its
picture has, at the rim of the field in its direction (they are far past the radar's range), and the ark is a blip like
a ship's while she is within the radar's range (a dot at the rim past it: she stands about 10,000 units off, and the radar
sees 6,400 at its middle level, 16,384 at its farthest).

## Flying toward a world

(Before the sky, 2026-12-05: the world and the sun of a system were real bodies in the fight's space, the world 25,000
units off, solid at 5,000 units from its middle; the paragraph that follows is the flat packs', which the tests still
fly with `bodies::flat`.) Flying at the world with the engines at full throttle, it grew through the window (about 80
pixels across at the arrival, filling the window at 7,000 units) and the tug rested against its surface at 5,000 units from
its middle, with no way through; flying round it kept the day side where it was. The sun was a million units off and could
not be reached. Ships came round it as they come round nothing: a ship was moved off the surface, and the fleets still came
for the tug. In the sky layer the world and the sun are drawn only by direction and angular size (see above).
