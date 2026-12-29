# The ships' speed

How fast The Long Ebb's tug flies, how long it takes to reach and to stop at each base, what a
faster fight (every ship faster by one setting) moves, and what to change with it. **The game ships
with the setting off, at 100.** It was shipped on, at 1150, for a day (the farthest base is about 30
seconds from rest at it), and put back to 100 by the owner's decision of 2026-12-11: the fights were
never rebalanced for the fast regime and are far too fast at 1150. The setting and the code behind
it stay, and the fast regime stays available as an option (set `ship_speed_percent` to 1150 in
`rules/fight_world.json`, and see "Turning it on" below): it is for a later design with two speeds,
one for the fights and one for the long flights between bases. Every time below but the runs at the
bases' hulls (marked) is measured by flying the tug of the game's own fight in the wide world
(`tests/long_ebb_speed_test.cpp`), frame by frame, not worked out by a formula.

## The numbers as shipped (100)

A frame is a fifteenth of a second: the clock is 70 ticks a second, one tick in seven is missed and
four ticks make a frame (`17.5` in older notes is the clock without the missed tick). A speed unit
is 32 fine units a frame, an eighth of a unit a frame: **1.875 units a second, 0.078 m/s** at 24
units to the metre.

- The file's top speed is 125 percent of the tug's power (`player_speed_percent`; 72 with two cell
  stacks): 90 speed units, 169 units a second, 7.0 m/s. But `pace_percent` of
  `rules/fight_world.json` is 200 and takes the top speed, the thrust and the catch-up to twice
  that, so **the tug as played tops at 180: 337.5 units a second, 14.1 m/s**. (The earlier note of
  197 units a second is 90 at 17.5 frames a second, and the 157 of `stations.md` is the older top of
  72 at the same rate: both are a pace of 100 and the unskipped clock.)
- The thrust is 128 fine units a frame (`thrust_accel` 64, paced): 4 speed units a frame, 112.5
  units a second every second, 4.7 m/s^2. From rest to the top: 48 frames, 3.2 s, 507 units.
- The retro catch-up (`throttle_catch_up` 32, paced to 64) is half the thrust. With the throttle cut
  the tug stops from the top in 90 frames, 6.0 s, 1,024 units. Turned about and burning at the whole
  thrust it stops in 64 frames, 4.3 s (the turn at `player_turn_rate` 8192 a second takes 60 of
  them), 758 units.
- The bases are where the tug arrives from, in units (`content/cockpit.json`): the Ark 38,021 to her
  middle, Lectern 92,000, Anvil 82,337, Shepherd 84,000. The dock marks are at 36,812 (Ark, beside her airlock), 68,620
  (Lectern), 67,999 (Anvil) and 65,466 (Shepherd): the farthest thing the tug flies to is Lectern's
  dock. (The second bodies' `place_distance` of 50,000 is the unit their places are given in, not a distance
  flown; the world stands 25,000 off.)

So as shipped (100) the farthest base takes **four and a half minutes to pass (274 s to the middle of
Lectern)**, its dock 205 s to pass, Anvil's 203 s, Shepherd's 196 s and the Ark two minutes.
At the fast setting (1150) they are 25.5 s, 19.4 s, 19.3 s, 18.6 s and 11.5 s: see the tables below.

## The switch

`ship_speed_percent` of `rules/fight_world.json` (100 as shipped: off). The fast setting is `ship_speed_percent` 1150
(on). It is read as each fight is made, before the pace and to the same copies of the numbers, and takes every ship's top
speed and the engines that bring it there and back to that percent:

| Scaled by it | Not scaled by it |
|---|---|
| The tug: `player_speed_percent` (the top speed, so the speed slider and the references to power follow), `thrust_accel` (the thrust; `thrust_power_ref` and `hold_power_ref` are read at the top speed's percent, so the thrust keeps its share of the power and the torque is as it was) and `throttle_catch_up` (the retro braking, half the thrust) | bolts and shots (`gun_speed`, `bolt_speed`, the `speed` of the fleets' weapons), the probe (`probe_speed`), turn rates and the attitude hold, the maneuvering thrusters and their tops (`thruster_*`, `craft_thruster_*`), the drift decays and `thrust_cancel` |
| Every enemy ship's `top_speed` and `accel` in `rules/fleet_ships.json` (the hammer 120 and 1, the spark 225 and 4, the skiff 575 and 14, the kite none), read through `fight.ship_speed`, and the two speeds of a ship's own that the script compares with (a spark's follow speed 40 and its closing speed 60) | sights, ranges, the leash, `come_home_distance`, `flee_distance`, the fleets' places and gaps (all distances), `recall_close_speed` (the gentle end of a recall), the push a craft is put out of its bay with (`eject_speed`) |
| Each launched craft in `rules/fight_shape.json`: `speed`, `top_speed` and `accel` of the maul, the gnat and the hornet (a top speed past 32,767 is cut there, as the tug's is, and the acceleration with it) | masses, ram damage (`damage_ref_speed`, `damage_floor_speed`, `damage_cap`), the radar's ranges, the throttle's key step, the dock's terms, the drive's and the arrival's motions |
| The speeds the recall and the Wingman fly at: `recall_speed`, `wingman_speed`, `wingman_tug_speed`, and the step the Wingman changes the craft's speed by (its acceleration); a craft's speed gauge reads its speed at the same percent | the turn rates of the craft (`turn_rate`, `turn_gain`), the Wingman's turn, error and reach |

So each ship takes the same time to its top speed and to stop from it (the tug 3.2 s and 6 s; the
hammer, spark and skiff their own 8 s, 3.7 s and 2.7 s to the top), over as many times the distance.
There is no cruise mode and no limit: the pilot brakes to dock. At 100 nothing changes (a test
compares every number of the fight's copies with the pack's, byte for byte). `player_speed_percent`
alone raises the tug's top speed and leaves the thrust and the braking, which the next section shows
is not enough; it cannot go above 1000 in the file either.

At the fast setting, **1150**, the tug tops at 2,069 speed units: 3,879 units a second, 161.6 m/s (about eleven times
the played speed), with a thrust of 1,472 and a catch-up of 736 fine units a frame (5.5 g). The
tug's numbers are exactly those the tug's own switch gave before it was made one for every ship (the
tables below did not move).

## Measured

Times are in seconds at 15 frames a second. "Pass" is the time at full throttle from rest until the
tug has gone as far as the middle of the base, or as its dock mark (flying straight, never braking).
"Arrive" is the time to come to rest as near the mark as whole frames of full throttle allow without
passing it (the throttle cut as late as it can be, or the tug turned about for the burn); it stops
short of the mark by at most 17 units at 100 (as shipped) and 234 at the fast setting (1150; a pilot
trims that with the throttle).

| | Middle | Dock mark | Pass the middle, at 100 | Pass the middle, fast setting (1150) | Pass the mark, at 100 | Pass the mark, fast setting | Arrive (cut), at 100 | Arrive (cut), fast setting | Arrive (turned about), fast setting |
|---|---|---|---|---|---|---|---|---|---|
| Ark | 38,021 | 36,812 | 114.4 | 11.5 | 110.8 | 11.2 | 113.7 | 14.1 | 13.2 |
| Lectern | 92,000 | 68,620 | 274.3 | 25.5 | 205.1 | 19.4 | 207.9 | 22.3 | 21.4 |
| Anvil | 82,337 | 67,999 | 245.7 | 22.9 | 203.2 | 19.3 | 206.1 | 22.1 | 21.2 |
| Shepherd | 84,000 | 65,466 | 250.6 | 23.4 | 195.7 | 18.6 | 198.6 | 21.5 | 20.6 |

| | As shipped (100) | Fast setting (1150) | Top speed alone (`player_speed_percent` 1437, setting 100) |
|---|---|---|---|
| Top speed, speed units (units a second, m/s) | 180 (337.5, 14.1) | 2,069 (3,879, 161.6) | 2,069 (3,879, 161.6) |
| Thrust, catch-up (fine units a frame) | 128, 64 | 1,472, 736 | 128, 64 |
| Rest to top speed | 3.2 s, 507 units | 3.2 s, 5,829 units | 34.7 s, 66,819 units |
| Stop from the top, throttle cut | 6.0 s, 1,024 units | 6.0 s, 11,762 units | 69.0 s, 133,903 units |
| Stop from the top, turned about and burning | 4.3 s, 758 units | 4.3 s, 8,674 units | 35.7 s, 70,826 units |
| Farthest pass (Lectern's mark) | 205.1 s | 19.4 s | 35.1 s |
| Farthest arrival (Lectern's mark) | 207.9 s | 22.3 s | 60.5 s (49.7 turned about) |

**Acceptance: at the fast setting (1150) the farthest base is passed in 25.5 s (the middle of Lectern,
92,000 off: 15 percent under 30 s), and no dock takes longer than that middle (the farthest is Lectern's, 19.4 s).**
(Until the three stations were made anew and brought nearer, the farthest dock was Anvil's, 115,374 off, at 31.5 s.)
**As shipped the docks of the three stations are no more than twice as far as the ark's, and take no more than twice as
long to come to rest at:** Lectern's 1.86 times as far, Anvil's 1.85 and Shepherd's 1.78; 1.83, 1.81 and 1.75 times as
long (207.9 s, 206.1 s and 198.6 s against 113.7).
Arriving at rest costs about three seconds more (22.3 s at Lectern's dock, 22.1 at Anvil's, 21.5 at
Shepherd's, 14.1 at the Ark's): the thrust and the braking grow with the speed, so the tug is as
quick to stop as it was.

**With today's thrust no top speed brings the farthest base in 30 s.** At 128 fine units a frame a
tug that never stopped speeding up would still need 606 frames, 40 s (worked out: the square root of
twice the distance over the thrust) to cover 92,000 units from rest. Measured with a top of 2,069
and today's thrust, the tug takes 34.7 s to reach its top and passes Lectern's middle in 41.2 s; it then
stops in 69 s over 133,903 units, more than the whole way (turned about: 35.7 s, 70,826 units). That
is why the switch takes the thrust and the catch-up with the top speed, for every ship.

### Options for the thrust and the brake (not applied)

Each is the top speed of 1150 (2,069) with the thrust and the catch-up as the rows say, in the test
only. Times to pass and to arrive are at Lectern's dock, the farthest, and at the Ark.

| Setting | Thrust, catch-up | To the top | Stop from the top (cut) | Lectern: pass, arrive (cut), arrive (turned) | Ark: arrive (cut) |
|---|---|---|---|---|---|
| Top speed alone | 128, 64 | 34.7 s | 69.0 s, 133,903 | 35.1, 60.5, 49.7 | 44.5 |
| Top speed alone, retro thrusters (`reverse_fraction` 1000, assist off: brakes with no turn at the whole thrust) | 128, 64 | 34.7 s | 34.5 s, 67,016 (retro; cut: 69.0 s, 133,903) | 35.1, 49.5 (retro; cut 60.5) | 36.3 (retro; cut 44.5) |
| Thrust x2, catch-up as strong as the thrust | 256, 256 | 17.5 s | 17.3 s, 33,573 | 26.5, 35.1, 35.2 | 25.7 |
| Thrust x4, catch-up as strong as the thrust | 512, 512 | 8.8 s | 8.7 s, 16,851 | 22.2, 26.5, 26.6 | 18.3 |
| Thrust x8, catch-up as strong as the thrust | 1,024, 1,024 | 4.5 s | 4.3 s, 8,491 | 20.1, 22.1, 22.5 | 13.9 |
| Thrust x16, catch-up as strong as the thrust | 2,048, 2,048 | 2.3 s | 2.2 s, 4,311 | 19.0, 20.0, 21.3 | 11.8 |
| The switch at 1150 (thrust x11.5, catch-up half of it) | 1,472, 736 | 3.2 s | 6.0 s, 11,762 | 19.4, 22.3, 21.4 | 14.1 |
| The switch at 1150 and catch-up as strong as the thrust | 1,472, 1,472 | 3.2 s | 3.0 s, 5,946 | 19.4, 20.8, 21.4 | 12.6 |
| The switch at 1150, thrust x2 and catch-up as strong | 2,944, 2,944 | 1.7 s | 1.5 s, 3,039 | 18.7, 19.3, 19.9 | 11.1 |

Reading it: to arrive at rest at the farthest dock in 25 to 35 s with the top speed alone the thrust
must be two to four times today's (rows 3 and 4: 35.1 and 26.5 s) with the catch-up raised to
match. `throttle_catch_up` is held to the thrust, so a retro force above the thrust is not possible
with the numbers as they are: a separate retro brake force would need an engine change (worked out,
not measured: a force twice the thrust would stop the tug from the top at 1150 in 22.5 frames, 1.5
s). `reverse_fraction` (retro thrusters with the assist off) and the turn about both brake at the
whole thrust. The turn about costs four seconds of turning, so it beats the throttle cut only while
the catch-up is less than the thrust (it is half of it as shipped and at the fast setting) and loses to it once
they are equal (thrust x2 and up above); `reverse_fraction` needs the assist off, whose throttle is
a thrust setting and whose tug coasts. An automatic brake assist (the tug slows by itself near a
base) is what the owner has excluded; it would need the engine too.

## What moves with the speed, today and at 1150 (proposals are not applied)

Speed units are the files' (paced, the numbers as played); the tug's top is 180 as shipped (100)
and 2,069 at the fast setting (1150). At 1150 every ship's top speed and engines are 11.5 times as much, so the enemy-to-tug and
craft-to-tug ratios are as today; the shots, the turns and the distances are as they are.

| What | Today | At 1150 | Proposed |
|---|---|---|---|
| Ram damage (`rules/fight_world.json`: `damage_ref` 80, `damage_ref_speed` 330, `damage_floor_speed` 220, `damage_cap` 120, `damage_ref_mass` 441, none of them paced or scaled; `contact.cpp`: `ram_damage`) | `80 * (closing / 330)^2 * (m1 * m2 / (m1 + m2)) / 441`, nothing below a closing speed of 220, at most 120. The tug (mass 512) at its top into a still ship: closing 180, below the floor: **no damage**. Head-on with a hammer (top 240, mass 3200): closing 420: 120 (the cap). Skiff (mass 40) head-on: 109 | the cost still grows with the square of the closing speed and every ship is fast now, so a ram that touches at all is at the cap: the tug at its top (2,069) into a still hammer (3,145 uncapped), skiff (264) or spark (170), and the ships' own passes (a hammer at 2,760 past the tug) cost **120**, the cap, to any ship rammed; a station's hull costs nothing (see below) | Data only: raise `damage_floor_speed` and `damage_ref_speed` by the setting (a floor of 2,530 and a reference of 3,795, 11.5 times): a ram then costs what it did at 100. A lower `damage_cap` (120 is about an eighth of the tug's 512 hull at `damage_per_hull` 2), 60 say, makes a ram a blow and not a loss of an eighth |
| Hammer dodgeability (top 240, thrust accel 2, turn rate 0x0800, mass 3200, radius 1,812) | tug sideways by the thrust: 2,324 units (the two radii) in 96 frames, 6.4 s; a hammer starts about 18,000 units off and closes with a tug at its top at 52 units a frame (the hammer's 30 and the tug's 22.5): 343 frames, 22.9 s to meet it | the hammer is 11.5 times faster too and closes from 18,000 units (a distance: not scaled) at 604 units a frame, in 30 frames, 2 s; its turn is as it was, so it cannot follow a tug that crosses it; the tug's sideways clearance of 2,324 units takes 28 frames, 1.9 s | The fleets' starting distances (7,000 to 20,000 units) want to go up with the setting, or the fights are over in seconds |
| Enemy top speeds (speed units; ratio to the tug at 100; the same at 1150) | kite 0; hammer 240 (1.33; 0.12); spark 450 (2.5; 0.22); skiff 1,150 (6.4; 0.56) | kite 0; hammer 2,760; spark 5,175; skiff 13,225; with the tug at 2,069 the ratios to it are as they are at 100 (1.33, 2.5 and 6.4) and the accelerations are 22, 92 and 322 | none: the proportions are kept |
| The tug's drones (speed on launch; top) | maul 500 (250 paced); gnat 510 launch, 1,800 top, accel 80; hornet 300; recall speed 400 (`recall_speed` 200 paced); the Wingman's own speed 200 and the speed it holds the tug at, 180 (`wingman_tug_speed` 90 paced) | maul 5,750; gnat 5,865 launch, 20,700 top, accel 920; hornet 3,450; recall speed 4,600; the Wingman's own speed 2,300 and the speed it holds the tug at, 2,070, its step 184 a frame; a craft's speed gauge reads at the same percent | none: the drones keep their proportion to the tug (a gnat at 20,700 is ten times the tug's top, as 1,800 was ten times 180). `recall_close_speed` (8 paced to 16) stays: the last approach into the bay is as gentle as it was, over the longer approach |
| Bolts (`bolt_speed` 1000, gun 800, paced to 2,000 and 1,600 speed units: 250 and 200 units a frame; `bolt_range` 6000 paced to 12,000 units; a bolt takes its shooter's velocity) | the tug at its top is 22.5 units a frame: a bolt crosses 3,600 units in 14.4 frames while the tug moves 324 | the ships are faster than the bolt and the bolt is not: the tug moves 3,724 units in those 14.4 frames, so a bolt aimed at its place (the fleets lead none of its velocity: `TARGET_LEAD` 0 in `scripts/fights.lua`) misses a tug or a ship that crosses; a bolt fired from behind never catches a tug at its top (2,000 against 2,069), and a skiff at 13,225 outruns its own bolts and the tug's | Make the fleets lead (`TARGET_LEAD` a share of the tug's velocity, 100 for a true lead), and raise `bolt_speed` and `gun_speed` over the ships' tops if the fights are to be fought with shots (not done: the owner asked for ships only) |
| Gnat guidance (turn rate 32768, `turn_gain` 15, top 1,800, accel 80) | reaches any ship it is sent at (`long_ebb_gnat_test`) | top 20,700 and accel 920 with the same turn: it reaches a ship in the same time over eleven times the distance, and overshoots one it passes at that speed by more | check by flying it (the gnat test is measured at 100 only) |
| Dock (`content/cockpit.json` `dock`: tolerance 40 units, approach 120, speed 2 speed units, lined 2048, hold 15 frames) | the tug is inside the tolerance sphere (80 across) for 3.6 frames at its top: it must brake to dock; it stops from the top in 1,024 units | 0.3 of a frame at the top; the stop from the top is 11,762 units, 6 s: the pilot starts braking about 12,000 units out, a tenth of the trip, and the throttle's step is 20 speed units a key press, so the last approach is flown at a speed of 20 or less, or with the stop key | Leave the dock's terms: they ask for rest. Scale the throttle's key step with the tug (`flight::throttle::key_step`, 10 paced to 20 now: 104 presses from rest to the top at 1150; the full-throttle and stop keys, `+` and Shift with `-`, are one press each) |
| Hull of a base (the tug aimed at each base's middle at full throttle in the cockpit's own fight, 3,000 frames; **measured once by hand, not by the test**: put the tug at the place it arrives at with its nose at the base's middle, keep the scenery, hold full throttle for 3,000 frames in the wide world and read the nearest distance to the middle and the damage taken) | the tug reaches the Ark's hull and is held out of it (nearest approach 2,597 to her middle, against the hull she had then: not measured again since she was rebuilt); the other three are not reached in 3,000 frames | held out the same way (2,623 to the Ark's middle with the hull she had then, and 2,617 with the one she has now, which `long_ebb_cockpit.flown_at_the_ark_from_the_arrival_the_tug_reaches_her_and_rests_on_her` flies; 4,656, 11,395 and 1,255 to the three stations'); **no damage and no passing through** in any of the four runs | none needed (a station's hull pushes the tug out and does not ram it) |
| Radar (`radar.h` tables 3,800, 6,400, 16,384; paced to 7,600, 12,800, 32,768; the default level is the second; bases are marked at the rim) | the tug crosses the default range in 569 frames, 38 s; the widest in 97 s | 49.5 frames, 3.3 s; 8.4 s for the widest | A fourth, wider level (131,072 units, 34 s across at the top) or a radar `reach` x4, so that a fleet is seen before it is on the tug |
| Fight arena, leash and the fleets' places (the space is +-4,194,304 units; `come_home_distance` 17,001 paced to 34,002 units for craft; `flee_distance` 20,000; fleets start 14,000 to 20,000 units off) | the edge is 12,428 s away at the top; a maul at its 500 (937 units a second) is past the 34,002 leash after 36 s at full speed | the edge is 1,081 s (18 minutes) away for the tug; a maul at 5,750 (10,781 units a second) is past the leash in 3.2 s, and the recall brings it back over that distance at 4,600 | scale `come_home_distance` and the fleets' places with the setting if the drones are to roam as far as they did, in time |
| The drive's rush and the journey | not tied to the tug's speed: the arrival comes in at `coming_in_speed` 190 over 40 frames, and a journey's legs and meetings are timed by their own rules | the same | none |
| Sound | the engines' start, hum and stop cues are on or off by whether the speed is 0, not by how fast | the same | a rising pitch with speed if wanted |
| Pictures | the speed slider is the share of the top (the slider's `full` stays in power); the flight path marker hides under a speed of 16 | the same share; the marker's 16 is a hundredth of the new top | look at the stars (`content/cockpit.json` `stars`) and the slider at 1150 by playing: not checked here |

## The tests and the setting (2026-12-11)

The game was shipped at 1150 for a day and put back to 100. Nothing was loosened, disabled or
deleted either way. At 1150 in the rules file 71 tests failed (and the ledger's hash of the file);
they were dealt with then, and dealt with again for the way back.

**Tests of the tug's numbers and motion (30): the numbers are as shipped, at 100.** A new tug's top
speed is 72 of power at 125 percent, 90; its thrust 64; the catch-up 32; two cells 45; four cells and
the fourth bell 207; three cells 90 and with the bell 103; at a pace of 200 the top is 180 and a
skiff's 1,150. They stand in `long_ebb_thrust`, `long_ebb_surplus`, `long_ebb_practice`,
`long_ebb_cockpit`, `long_ebb_pace`, `long_ebb_flight_path`, `long_ebb_items`, `long_ebb_sockets`,
`long_ebb_wingman_tug` and `long_ebb_speed` as they did before the setting was ever put on, and are
asked of the pack's own rules.

**Tests of the balance of the fights (41, and the three golden pins): they fly as shipped, at 100,
and guard the shipped regime.** They ask how long a fight lasts, when the first hit comes, how many
rams, whether the fights of a whole game are won, and the golden pins hash three fights, each
second by second. While the game was at 1150 each of them set `ship_speed_percent` to 100 for
itself; the setting is back in the rules file, so they no longer do, and they pass as they were.

**Tests of the fast regime itself: they put 1150 on themselves** (`at_the_fast_ship_speed` and
`fast_ship_speed` in `tests/long_ebb_run.h`, `ship_speed_percent` through `change_fight_world`) and
go on testing it, so that the option stays good:

- `long_ebb_speed.with_the_fast_setting_the_farthest_base_is_reached_in_under_30_seconds`, the
  fast setting's other table (`..._a_stronger_brake_or_more_thrust_comes_to_rest_sooner`) and the
  tests of the percent's own rules, which already set their numbers (the percent takes the ships'
  speeds, a craft cut at the fastest speed, every class of ship, a fleet ship cut)
- `long_ebb_speed`: the kites', the hammers' and the skiffs' fights started, won and lost at the
  fast setting (3), and the pilot's win of the kites' fight at it
- `long_ebb_fights.the_sesh_run_ends_the_fight_at_the_fast_setting`
- `long_ebb_cockpit.flown_in_at_full_speed_from_far_off_the_tug_docks_at_the_ark` and `..._at_a_station`
  (Shepherd's; 24,000 units out at the fast setting, braking with `dock_hand`, see "Docking at speed")
- `long_ebb_speed.the_shipped_setting_is_100_and_the_speed_reports_fast_setting_is_1150`: the rules
  file says 100, the report says 100 for the setting as shipped and 1150 for the fast setting.

**A bug the first run found, fixed earlier.** A ship faster than its own bolt has no place that the
bolt meets, and `bolt_place` in `scripts/fights.lua` iterated its guess outward three times: for a
skiff at 13,225 against a bolt of 2,000 the place left the world (the engine refuses a place past
4,194,303 units), which switched the whole Long Ebb script off for the rest of the fight. The place
is now brought back along its own way to 1,000,000 units from the ship, which no fight at 100
reaches.

**The test that aborted the whole program.** `long_ebb_fights.the_sesh_run_when_the_first_skiff_is_
destroyed` read the fight's `sim()` after the fleet had run out of the fight: at the fast setting the
rest of the fleet is retreating at once (phase 3, four ticks after the first skiff is gone) and is
out of the fight within the 400 ticks it waits; the fight ends and its screen is destroyed with it.
At 100 the fleet is still retreating after 400 ticks and the test reads a screen that is there; the
fast setting's test (`the_sesh_run_ends_the_fight_at_the_fast_setting`) keeps a watch on the screen.

### Turning it on

Set `ship_speed_percent` to 1150 in `rules/fight_world.json` (no ledger lists a rules file). The tests that guard the shipped regime then
fail (the 30 of the tug's numbers, the balance tests and the golden pins, which are those of 100):
that is the list of what a two-speed design has to rebalance. The tests of the fast regime above
put 1150 on themselves and pass either way.

### Docking at speed

At the fast setting the dock's terms (40 units, a speed of 2, 15 frames, lined within 2048) are not
changed and can be met, but not by a single cut of the throttle: a frame of the tug at its top is
258 units and the tug stops from the top in 11,762 units, so a hand that shuts the throttle once, as
late as it safely can, comes to rest some 270 units short of the ark's mark and 205 short of
Shepherd's. A flight with a hand (`dock_hand` in `tests/long_ebb_cockpit_test.cpp`) aims that stop
400 units short, then presses the throttle key's one step (20 speed units, 1 percent of the top: 2.5
units a frame) to creep to the mark and shuts it there. The ark and Shepherd, whose docks are flown
into nose first, are docked at this way from 24,000 units out (the flight reaches 66,208 fine units a
frame before it brakes): in 434 frames at the ark (25 seconds) and 521 at Shepherd (30 seconds), at
rest within 4 units of the mark. A pilot does the same by hand. The docking work that loosens the
dock's terms (a larger tolerance, a speed that scales with the setting) would make the creep
unnecessary.

Anvil's and Lectern's docks are in the back wall of a bay in the station's side, and the tug lies
along that wall: it is not flown in at speed. It flies along the side as far as the hatch, 5,000 units
off the mark, and goes in sideways by its thruster, which the setting does not change
(`flown_along_its_side_and_in_sideways_the_tug_docks_at_anvils_back_wall` and
`flown_along_the_outer_ring_and_in_sideways_the_tug_docks_at_lectern`, both at the setting as
shipped): the thruster is held for 1,174 frames, 67 seconds, at each.

### Found by the work

- The speed meter and the throttle's tick read the tug's speed in the engines' power by cutting a
  whole number: at 1150 a new tug at its top, 1,034, read 71 of 72 (the top speed is the power at
  1,437 percent cut to a whole number, and the power read back from it cut again fell short). They
  now read to the nearest, so that full throttle reads full (the best tug's 166 is the column's top).
  This stays: it is right at any setting (at 100 the pace's 125 percent has the same cut), and the
  three golden pictures of `long_ebb_pins` had one picture each take the new reading (their objects'
  hashes did not move).
- A Wingman that had the tug and was turning it when the player took the tug back left the turn it
  had asked for in the ship, which went on turning the way the Wingman had been (the player's own
  steering is not in `want_yaw`). At the old speed the tug had always finished its turn; at the fast
  setting it nearly always has not. `wingman_leave_tug` now clears the turn whatever the view. This
  stays too.
- At the fast setting the sun is 3.5 to 4 minutes from the world at full throttle (it is out of
  reach for 39 minutes of frames at the shipped speed).
- The throttle's key step is 20 speed units a press whatever the setting, a hundredth of the fast
  top (a ninth of the shipped one): the pointer moves less than one place of the meter's 72 for a
  press and `-` is nearly useless as a speed control (104 presses from rest to full), as the table
  above said; the stop and the full-throttle keys still work.
- The pilot of the pacing tests does not bring the hammers' or the skiffs' fight to an end in three
  minutes at the fast setting (115 shots and no kill against the hammers; no shot at all, and none
  of the skiffs', in three minutes against the skiffs, which come within 258 units of the tug and
  pass): they are the fights to rebalance for it, and the reason the game ships at 100. The kites'
  fight is won as before.

## How to regenerate

The tables above are printed by the test. From a build with the large files:

    EBB_SPEED_REPORT=1 build/<dir>/tests/starspeed_unit_tests --gtest_filter='long_ebb_speed.*'

(The game's files are found by the build; `STARSPEED_REQUIRE_DATA` and the data variables are the
ones the other tests need.) The test asserts every number, so a change that moves one fails it and
says what the new figures are: copy them into the constants at the top of the test and the tables
here.
