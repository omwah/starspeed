# How the fights feel: what was found and what was done

The owner's playtest said that the combat view bent a ship out of shape as the view turned to the side ("a fishbowl"),
that ships were bumped from much too far off and then stopped dead, and that the ships felt like toy models in front of
the face and not like far-off things in space. This note records the causes and the numbers that answer them.

The units: 24 to the metre. Positions are 16-bit (the field is some 32000 units, 1360 m, each way). A ship moving at speed
`s` goes `s / 8` units a frame; a frame is four ticks and there are 17.5 frames a second, so `s` is about `2.19 s` units
a second or `0.091 s` metres a second.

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
Speeds and ranges are now two and a half times what they were (angles and turn rates stay), the tug's gun carries 800 a
second for six ticks, enemy bolts fly 1000 a second for 6000 units, and the fleets start four to five times as far: the
hammer at 14000, the sparks at 11000, the skiffs at 7000, the kites at 5400 to 6300. Ships rush in faster than their own
speed from beyond 6000 units, so that a fight still runs 20 to 50 seconds. The numbers are in `scripts/fights.lua`,
`rules/fight.json` and `rules/fight_shape.json`; the pacing table is in `fights.md`.

## A launched craft and the tug

Straight launches were read and flown (the feel test): the ram leaves from the starboard keel's nose, the homing craft from
the port keel's, the flown craft from under the hull, each a little outside the boxes; the craft keeps the tug's heading and so
moves along the tug's own axis, never into it, whatever the tug's heading, pitch, roll and speed. A ram is not hurt by its own
ship at all: a shot never touches a ship of its own side. A craft of the tug's own kind that is checked against the tug (the
hornet) did meet it when the tug turned or pitched across its path in the first frames; `launch_grace_frames` (60 for this
game, 0 elsewhere) lets a craft pass through its own ship for that long. What blows a ram up, ahead, is the ship it is
flying at, which with a fleet dead ahead 3300 units off was a few seconds of flight; with the fleets far off it is the long
run it should be. Launch speeds are now 250 (maul), 255 (gnat) and 150 (hornet), up from 90, 110 and 60.

## The wide world

The game's fights are now flown in the wide world (`rules/fight_world.json`, `"world": "wide"`; see
docs/modding/experimental/fight-world.md). The bump above is the original world's and no longer applies to this game:

- Places are 32-bit, so nothing wraps however far a ship goes, and the table holds 64 objects
  (`rules/fight_shape.json`).
- Hulls are solid: the tug and the ships (ship against ship too, `ship_ship` 1) are bumped apart by their boxes with an
  impulse (`restitution` 300, `friction` 100) that weighs each by its mass. `scripts/fights.lua` gives the masses: the tug
  512 (`player_mass`), a kite 900, a spark 1100, a skiff 1700, a hammer 3200.
- A bump changes only a ship's drift and gives it a small spin (`spin_scale` 250, at most `spin_cap` 160, about 15 degrees
  a second). The drift is true inertia (`drift_decay` 0): a thrown tug drifts until the player thrusts, and thrust takes
  it away at `thrust_cancel` 800, about 40 metres a second each second. A ship that cannot thrust at all (its top speed
  is 0: a kite, whose script holds it still, or the tug once its power cells are gone and its engines give nothing)
  could never cancel its drift that way and would drift off for ever after a ram; its drift dies away by
  `unpowered_drift_decay` 100 (about 5 metres a second each second) instead: a 5.7 m/s throw stops in 1.3 seconds, a
  28 m/s one in under six. A tug with engines keeps its true inertia.
- A ram costs `damage_ref` 80 (two parts) at a closing speed of 740 (67 metres a second) between the tug and a hammer,
  with the square of the speed and in proportion to the two masses' reduced mass, at most 120, nothing below 220 (20 m/s);
  one costly ram a pair in `bump_rest_frames` 30. (`rules/fight.json` has a `bump_rest_frames` of its own, the original
  world's, which a wide fight does not read; it is 30 too, so that the two files agree.)

What the feel test measures: the hammer coasting into the still tug head on at 67 m/s throws the tug back at 75 m/s, 20
m/s away from the hammer, which is slowed by 12; a glance at 20 degrees keeps 83 percent of the tug's way along its path;
rams cost 0, 23 and 79 at 18, 36 and 67 m/s by the hammer, 58 at 67 by a kite; a tug flown into the hammer at full
throttle meets it and every bump sends the two apart, and no frame leaves two hulls more than 5 units inside each other; a
bolt across the tug's nose or stern, 480 units from its middle, hits it.

The ram that happens in play is not the coasting charge at 67 m/s. The hammer rushes in from far off faster than its own
speed, but near the tug (within 6000 units) it flies at its top speed, 280 (25 m/s), and holds it, thrusting, until it
meets the tug: against a still tug the two close at 280 (25.5 m/s) and the ram costs 11 points; against a tug at its top
speed of 60 flying at it, at 340 (31 m/s) for 17. Both are well under one part (40), so in play a ram is a shove and a
fright, not a wound (`the_hammer_rams_at_its_top_speed_in_play_and_costs_a_few_points`). A tug that holds still is
often not touched at all: the hammer passes close by over or under it. If rams are to matter at that speed,
`damage_ref_speed` would have to come down to about 330: the two rams would then cost about 58 and 85 points (one and a
half and two parts). It is left at 740 (the in-play costs above are with 740); changing it is the owner's call.
