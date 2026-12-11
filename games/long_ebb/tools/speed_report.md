# The ships' speed

How fast The Long Ebb's tug flies, how long it takes to reach and to stop at each base, what a
faster fight (every ship faster by one setting) would move, and what to change with it. Every time
below but the runs at the bases' hulls (marked) is measured by flying the tug of the shipped
game's own fight in the wide world (`tests/long_ebb_speed_test.cpp`), frame by frame, not worked
out by a formula.

## The numbers as they are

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
  middle, Lectern, Anvil and Shepherd 100,000 each. The dock marks are at 38,562 (Ark), 85,509
  (Lectern), 115,374 (Anvil) and 96,119 (Shepherd): the farthest thing the tug flies to is Anvil's
  dock. (`resting` 50,000 and `arrival` 400,000 of the cockpit's `distances` are how the world's
  picture is drawn, not distances flown; the world stands 25,000 off.)

So as shipped the farthest base takes **five minutes to pass (298 s to the middle of Lectern, Anvil
or Shepherd, 344 s to Anvil's dock) and a little more to stop at**, and the Ark two minutes.

## The switch

`ship_speed_percent` of `rules/fight_world.json` (100 as shipped: off). It is read as each fight is
made, before the pace and to the same copies of the numbers, and takes every ship's top speed and
the engines that bring it there and back to that percent:

| Scaled by it | Not scaled by it |
|---|---|
| The tug: `player_speed_percent` (the top speed, so the speed slider and the references to power follow), `thrust_accel` (the thrust; `thrust_power_ref` and `hold_power_ref` are read at the top speed's percent, so the thrust keeps its share of the power and the torque is as it was) and `throttle_catch_up` (the retro braking, half the thrust) | bolts and shots (`gun_speed`, `bolt_speed`, the script's `BOLT_SPEED`), the probe (`probe_speed`), turn rates and the attitude hold, the maneuvering thrusters and their tops (`thruster_*`, `craft_thruster_*`), the drift decays and `thrust_cancel` |
| Every enemy ship's `top_speed` and `accel` in `scripts/fights.lua` (the hammer 120 and 1, the spark 225 and 4, the skiff 575 and 14, the kite none), read through `fight.ship_speed`, and the two speeds of a ship's own that the script compares with (a spark's follow speed 40 and its closing speed 60) | sights, ranges, the leash, `come_home_distance`, `flee_distance`, the fleets' places and gaps (all distances), `recall_close_speed` (the gentle end of a recall), the push a craft is put out of its bay with (`eject_speed`) |
| Each launched craft in `rules/fight_shape.json`: `speed`, `top_speed` and `accel` of the maul, the gnat and the hornet (a top speed past 32,767 is cut there, as the tug's is, and the acceleration with it) | masses, ram damage (`damage_ref_speed`, `damage_floor_speed`, `damage_cap`), the radar's ranges, the throttle's key step, the dock's terms, the drive's and the arrival's motions |
| The speeds the recall and the Wingman fly at: `recall_speed`, `wingman_speed`, `wingman_tug_speed`, and the step the Wingman changes the craft's speed by (its acceleration); a craft's speed gauge reads its speed at the same percent | the turn rates of the craft (`turn_rate`, `turn_gain`), the Wingman's turn, error and reach |

So each ship takes the same time to its top speed and to stop from it (the tug 3.2 s and 6 s; the
hammer, spark and skiff their own 8 s, 3.7 s and 2.7 s to the top), over as many times the distance.
There is no cruise mode and no limit: the pilot brakes to dock. At 100 nothing changes (a test
compares every number of the fight's copies with the pack's, byte for byte). `player_speed_percent`
alone raises the tug's top speed and leaves the thrust and the braking, which the next section shows
is not enough; it cannot go above 1000 in the file either.

At **1150** the tug tops at 2,069 speed units: 3,879 units a second, 161.6 m/s (about eleven times
the played speed), with a thrust of 1,472 and a catch-up of 736 fine units a frame (5.5 g). The
tug's numbers are exactly those the tug's own switch gave before it was made one for every ship (the
tables below did not move).

## Measured

Times are in seconds at 15 frames a second. "Pass" is the time at full throttle from rest until the
tug has gone as far as the middle of the base, or as its dock mark (flying straight, never braking).
"Arrive" is the time to come to rest as near the mark as whole frames of full throttle allow without
passing it (the throttle cut as late as it can be, or the tug turned about for the burn); it stops
short of the mark by at most 22 units as shipped and 165 at 1150 (a pilot trims that with the
throttle).

| | Middle | Dock mark | Pass the middle, as shipped | Pass the middle, 1150 | Pass the mark, as shipped | Pass the mark, 1150 | Arrive (cut), as shipped | Arrive (cut), 1150 | Arrive (turned about), 1150 |
|---|---|---|---|---|---|---|---|---|---|
| Ark | 38,021 | 38,562 | 114.4 | 11.5 | 116.0 | 11.7 | 118.9 | 14.6 | 13.7 |
| Lectern | 100,000 | 85,509 | 298.0 | 27.5 | 255.1 | 23.8 | 258.0 | 26.7 | 25.7 |
| Anvil | 100,000 | 115,374 | 298.0 | 27.5 | 343.6 | 31.5 | 346.5 | 34.4 | 33.5 |
| Shepherd | 100,000 | 96,119 | 298.0 | 27.5 | 286.5 | 26.5 | 289.4 | 29.4 | 28.5 |

| | As shipped | 1150 | Top speed alone (`player_speed_percent` 1437) |
|---|---|---|---|
| Top speed, speed units (units a second, m/s) | 180 (337.5, 14.1) | 2,069 (3,879, 161.6) | 2,069 (3,879, 161.6) |
| Thrust, catch-up (fine units a frame) | 128, 64 | 1,472, 736 | 128, 64 |
| Rest to top speed | 3.2 s, 507 units | 3.2 s, 5,829 units | 34.7 s, 66,819 units |
| Stop from the top, throttle cut | 6.0 s, 1,024 units | 6.0 s, 11,762 units | 69.0 s, 133,903 units |
| Stop from the top, turned about and burning | 4.3 s, 758 units | 4.3 s, 8,674 units | 35.7 s, 70,826 units |
| Farthest pass (Anvil's mark) | 343.6 s | 31.5 s | 47.2 s |
| Farthest arrival (Anvil's mark) | 346.5 s | 34.4 s | 78.5 s (64.3 turned about) |

**Acceptance: at 1150 the farthest base is passed in 31.5 s (Anvil's dock mark: 5 percent over 30 s)
and 27.5 s (the middle of the three at 100,000: 8 percent under), both within a tenth of 30 s.**
Arriving at rest costs about three seconds more (34.4 s at Anvil's dock, 29.4 at Shepherd's, 26.7 at
Lectern's, 14.6 at the Ark's): the thrust and the braking grow with the speed, so the tug is as
quick to stop as it was. 1100 puts Anvil's dock at 32.8 and 1200 puts the middle at 26.4 (12 percent
under); 1150 is the one that keeps both within a tenth.

**With today's thrust no top speed brings the farthest base in 30 s.** At 128 fine units a frame a
tug that never stopped speeding up would still need 632 frames, 42 s (worked out: the square root of
twice the distance over the thrust) to cover 100,000 units from rest. Measured with a top of 2,069
and today's thrust, the tug takes 34.7 s to reach its top and passes Anvil's dock in 47.2 s; it then
stops in 69 s over 133,903 units, more than the whole way (turned about: 35.7 s, 70,826 units). That
is why the switch takes the thrust and the catch-up with the top speed, for every ship.

### Options for the thrust and the brake (not applied)

Each is the top speed of 1150 (2,069) with the thrust and the catch-up as the rows say, in the test
only. Times to pass and to arrive are at Anvil's dock, the farthest, and at the Ark.

| Setting | Thrust, catch-up | To the top | Stop from the top (cut) | Anvil: pass, arrive (cut), arrive (turned) | Ark: arrive (cut) |
|---|---|---|---|---|---|
| Top speed alone | 128, 64 | 34.7 s | 69.0 s, 133,903 | 47.2, 78.5, 64.3 | 45.5 |
| Top speed alone, retro thrusters (`reverse_fraction` 1000, assist off: brakes with no turn at the whole thrust) | 128, 64 | 34.7 s | 34.5 s, 67,016 (retro; cut: 69.0 s, 133,903) | 47.2, 64.1 (retro; cut 78.5) | 37.2 (retro; cut 45.5) |
| Thrust x2, catch-up as strong as the thrust | 256, 256 | 17.5 s | 17.3 s, 33,573 | 38.6, 47.1, 47.2 | 26.3 |
| Thrust x4, catch-up as strong as the thrust | 512, 512 | 8.8 s | 8.7 s, 16,851 | 34.3, 38.5, 38.7 | 18.7 |
| Thrust x8, catch-up as strong as the thrust | 1,024, 1,024 | 4.5 s | 4.3 s, 8,491 | 32.1, 34.2, 34.5 | 14.4 |
| Thrust x16, catch-up as strong as the thrust | 2,048, 2,048 | 2.3 s | 2.2 s, 4,311 | 31.1, 32.1, 33.3 | 12.3 |
| The switch at 1150 (thrust x11.5, catch-up half of it) | 1,472, 736 | 3.2 s | 6.0 s, 11,762 | 31.5, 34.4, 33.5 | 14.6 |
| The switch at 1150 and catch-up as strong as the thrust | 1,472, 1,472 | 3.2 s | 3.0 s, 5,946 | 31.5, 32.9, 33.5 | 13.1 |
| The switch at 1150, thrust x2 and catch-up as strong | 2,944, 2,944 | 1.7 s | 1.5 s, 3,039 | 30.7, 31.4, 31.9 | 11.6 |

Reading it: to arrive at rest at the farthest dock in 30 to 40 s with the top speed alone the thrust
must be four to eight times today's (rows 4 and 5: 38.5 and 34.2 s) with the catch-up raised to
match. `throttle_catch_up` is held to the thrust, so a retro force above the thrust is not possible
with the numbers as they are: a separate retro brake force would need an engine change (worked out,
not measured: a force twice the thrust would stop the tug from the top at 1150 in 22.5 frames, 1.5
s). `reverse_fraction` (retro thrusters with the assist off) and the turn about both brake at the
whole thrust. The turn about costs four seconds of turning, so it beats the throttle cut only while
the catch-up is less than the thrust (it is half of it as shipped and at 1150) and loses to it once
they are equal (thrust x2 and up above); `reverse_fraction` needs the assist off, whose throttle is
a thrust setting and whose tug coasts. An automatic brake assist (the tug slows by itself near a
base) is what the owner has excluded; it would need the engine too.

## What moves with the speed, today and at 1150 (proposals are not applied)

Speed units are the files' (paced, the numbers as played); the tug's top is 180 as shipped and 2,069
at 1150. At 1150 every ship's top speed and engines are 11.5 times as much, so the enemy-to-tug and
craft-to-tug ratios are as today; the shots, the turns and the distances are as they are.

| What | Today | At 1150 | Proposed |
|---|---|---|---|
| Ram damage (`rules/fight_world.json`: `damage_ref` 80, `damage_ref_speed` 330, `damage_floor_speed` 220, `damage_cap` 120, `damage_ref_mass` 441, none of them paced or scaled; `contact.cpp`: `ram_damage`) | `80 * (closing / 330)^2 * (m1 * m2 / (m1 + m2)) / 441`, nothing below a closing speed of 220, at most 120. The tug (mass 512) at its top into a still ship: closing 180, below the floor: **no damage**. Head-on with a hammer (top 240, mass 3200): closing 420: 120 (the cap). Skiff (mass 40) head-on: 109 | the cost still grows with the square of the closing speed and every ship is fast now, so a ram that touches at all is at the cap: the tug at its top (2,069) into a still hammer (3,145 uncapped), skiff (264) or spark (170), and the ships' own passes (a hammer at 2,760 past the tug) cost **120**, the cap, to any ship rammed; a station's hull costs nothing (see below) | Data only: raise `damage_floor_speed` and `damage_ref_speed` by the setting (a floor of 2,530 and a reference of 3,795, 11.5 times): a ram then costs what it did at 100. A lower `damage_cap` (120 is about an eighth of the tug's 512 hull at `damage_per_hull` 2), 60 say, makes a ram a blow and not a loss of an eighth |
| Hammer dodgeability (top 240, thrust accel 2, turn rate 0x0800, mass 3200, radius 1,812) | tug sideways by the thrust: 2,324 units (the two radii) in 96 frames, 6.4 s; a hammer starts about 18,000 units off and closes with a tug at its top at 52 units a frame (the hammer's 30 and the tug's 22.5): 343 frames, 22.9 s to meet it | the hammer is 11.5 times faster too and closes from 18,000 units (a distance: not scaled) at 604 units a frame, in 30 frames, 2 s; its turn is as it was, so it cannot follow a tug that crosses it; the tug's sideways clearance of 2,324 units takes 28 frames, 1.9 s | The fleets' starting distances (7,000 to 20,000 units) want to go up with the setting, or the fights are over in seconds |
| Enemy top speeds (speed units; ratio to the tug as shipped, at 1150) | kite 0; hammer 240 (1.33; 0.12); spark 450 (2.5; 0.22); skiff 1,150 (6.4; 0.56) | kite 0; hammer 2,760; spark 5,175; skiff 13,225; with the tug at 2,069 the ratios to it are as shipped (1.33, 2.5 and 6.4) and the accelerations are 22, 92 and 322 | none: the proportions are kept |
| The tug's drones (speed on launch; top) | maul 500 (250 paced); gnat 510 launch, 1,800 top, accel 80; hornet 300; recall speed 400 (`recall_speed` 200 paced); the Wingman's own speed 200 and the speed it holds the tug at, 180 (`wingman_tug_speed` 90 paced) | maul 5,750; gnat 5,865 launch, 20,700 top, accel 920; hornet 3,450; recall speed 4,600; the Wingman's own speed 2,300 and the speed it holds the tug at, 2,070, its step 184 a frame; a craft's speed gauge reads at the same percent | none: the drones keep their proportion to the tug (a gnat at 20,700 is ten times the tug's top, as 1,800 was ten times 180). `recall_close_speed` (8 paced to 16) stays: the last approach into the bay is as gentle as it was, over the longer approach |
| Bolts (`bolt_speed` 1000, gun 800, paced to 2,000 and 1,600 speed units: 250 and 200 units a frame; `bolt_range` 6000 paced to 12,000 units; a bolt takes its shooter's velocity) | the tug at its top is 22.5 units a frame: a bolt crosses 3,600 units in 14.4 frames while the tug moves 324 | the ships are faster than the bolt and the bolt is not: the tug moves 3,724 units in those 14.4 frames, so a bolt aimed at its place (the fleets lead none of its velocity: `TARGET_LEAD` 0 in `scripts/fights.lua`) misses a tug or a ship that crosses; a bolt fired from behind never catches a tug at its top (2,000 against 2,069), and a skiff at 13,225 outruns its own bolts and the tug's | Make the fleets lead (`TARGET_LEAD` a share of the tug's velocity, 100 for a true lead), and raise `bolt_speed` and `gun_speed` over the ships' tops if the fights are to be fought with shots (not done: the owner asked for ships only) |
| Gnat guidance (turn rate 32768, `turn_gain` 15, top 1,800, accel 80) | reaches any ship it is sent at (`long_ebb_gnat_test`) | top 20,700 and accel 920 with the same turn: it reaches a ship in the same time over eleven times the distance, and overshoots one it passes at that speed by more | check by flying it (the gnat test is measured at 100 only) |
| Dock (`content/cockpit.json` `dock`: tolerance 40 units, approach 120, speed 2 speed units, lined 2048, hold 15 frames) | the tug is inside the tolerance sphere (80 across) for 3.6 frames at its top: it must brake to dock; it stops from the top in 1,024 units | 0.3 of a frame at the top; the stop from the top is 11,762 units, 6 s: the pilot starts braking about 12,000 units out, a tenth of the trip, and the throttle's step is 20 speed units a key press, so the last approach is flown at a speed of 20 or less, or with the stop key | Leave the dock's terms: they ask for rest. Scale the throttle's key step with the tug (`flight::throttle::key_step`, 10 paced to 20 now: 104 presses from rest to the top at 1150; the full-throttle and stop keys, `+` and Shift with `-`, are one press each) |
| Hull of a base (the tug aimed at each base's middle at full throttle in the cockpit's own fight, 3,000 frames; **measured once by hand, not by the test**: put the tug at the place it arrives at with its nose at the base's middle, keep the scenery, hold full throttle for 3,000 frames in the wide world and read the nearest distance to the middle and the damage taken) | the tug reaches the Ark's hull and is held out of it (nearest approach 2,597 to her middle); the other three are not reached in 3,000 frames | held out the same way (2,623 to the Ark's middle; 4,656, 11,395 and 1,255 to the three stations'); **no damage and no passing through** in any of the four runs | none needed (a station's hull pushes the tug out and does not ram it) |
| Radar (`radar.h` tables 3,800, 6,400, 16,384; paced to 7,600, 12,800, 32,768; the default level is the second; bases are marked at the rim) | the tug crosses the default range in 569 frames, 38 s; the widest in 97 s | 49.5 frames, 3.3 s; 8.4 s for the widest | A fourth, wider level (131,072 units, 34 s across at the top) or a radar `reach` x4, so that a fleet is seen before it is on the tug |
| Fight arena, leash and the fleets' places (the space is +-4,194,304 units; `come_home_distance` 17,001 paced to 34,002 units for craft; `flee_distance` 20,000; fleets start 14,000 to 20,000 units off) | the edge is 12,428 s away at the top; a maul at its 500 (937 units a second) is past the 34,002 leash after 36 s at full speed | the edge is 1,081 s (18 minutes) away for the tug; a maul at 5,750 (10,781 units a second) is past the leash in 3.2 s, and the recall brings it back over that distance at 4,600 | scale `come_home_distance` and the fleets' places with the setting if the drones are to roam as far as they did, in time |
| The drive's rush and the journey | not tied to the tug's speed: the arrival comes in at `coming_in_speed` 190 over 40 frames, and a journey's legs and meetings are timed by their own rules | the same | none |
| Sound | the engines' start, hum and stop cues are on or off by whether the speed is 0, not by how fast | the same | a rising pitch with speed if wanted |
| Pictures | the speed slider is the share of the top (the slider's `full` stays in power); the flight path marker hides under a speed of 16 | the same share; the marker's 16 is a hundredth of the new top | look at the stars (`content/cockpit.json` `stars`) and the slider at 1150 by playing: not checked here |

## What the switch costs the tests

With the setting at 1150 in the rules file (a temporary change in a scratch run, not committed: the
shipped file has 100 and the whole suite passes there) the suite was run. 71 tests fail, and the
two of them that are the setting's own tests (one asks for the file's 100, one measures with a
setting of its own added to 1150) are among them. The rest fall in two kinds. None was changed,
loosened or disabled.

**A bug the run found, and fixed.** A ship faster than its own bolt has no place that the bolt
meets, and `bolt_place` in `scripts/fights.lua` iterated its guess outward three times: for a
skiff at 13,225 against a bolt of 2,000 the place left the world (the engine refuses a place past
4,194,303 units), which switched the whole Long Ebb script off for the rest of the fight (the
fight was then not made, or its ships stood still). The place is now brought back along its own
way to 1,000,000 units from the ship, which no fight at 100 reaches (the 100 setting is byte for
byte as before). Four tests (`long_ebb_gunner.alone_it_wins_no_fight_in_three_minutes`,
`long_ebb_wingman.alone_it_wins_less_than_a_pilot_does`,
`long_ebb_pacing.no_fleets_script_fails_in_the_fights_flown` and
`long_ebb_pacing.a_skiffs_pass_shows_in_its_bank_and_no_ship_banks_past_sixty_degrees`) failed on
that and pass at 1150 since.

**Tests that pin the tug's numbers or its motion (30)**, which now read 1,034 where they pin 90 (a
new tug's top speed at the pace) and so on: `long_ebb_thrust` (4: the file's thrust, catch-up and
speed percent, a ram's recovery, the lost cell), `long_ebb_surplus` (5), `long_ebb_practice` (4),
`long_ebb_cockpit` (7: the top speed per cell and the slider, flying at the world and at the Ark
(the tug passes the limits they set: 66,207 against 12,800 and 25,600), the two dockings, the
window static after a blow and the pieces of a craft's wells), `long_ebb_pace` (3: the pace's
numbers and the speed meter, which reads 6 where it reads 72), `long_ebb_flight_path` (2: the
slider and the throttle's tick), `long_ebb_items` (1), `long_ebb_sockets` (1: the tug at its best
speed strikes a ship and does not pass it),
`long_ebb_wingman_tug.the_player_gets_the_tug_back_as_it_was_set` and the two of the speed test.

**Tests of the fights, the pacing and the balance (41)**: the ships are 11.5 times as fast over
the same distances and the shots and turns are not, so what the tests ask of a fight no longer
holds. `long_ebb_pacing` (8: the first hit comes at 1.5 s, not 5.5; the hammer touches the tug
twice; a ship's turn in a frame is 1.62 of the rate's share, not 1.6; a skiff fleet fires no bolt
in the time; the hammer fires one bolt, not three; the hard fight and the nuisance; a tug without
its lenses cannot win), `long_ebb_timing` (4) and `long_ebb_journeys` (2: the fights of the whole
game are not won), `long_ebb_pins` (3: the golden hashes of the three fleets' fights),
`long_ebb_feel` (5: a ram's drawing off, the bump's closing speed 401 against 300, the drift
cancelled in 4 frames and not 18, a kamikaze missing its target, a craft launched straight),
`long_ebb_gnat` (2: 53 percent of the gnats reach their ship, not 95, at a top of 20,700 against a
turn that is as it was), `long_ebb_wingman` (5) and `long_ebb_wingman_tug` (4: the Wingman's
hornet is not launched or finds no target), `long_ebb_turret` (2: the gnat and the hornet's
blasters), `long_ebb_cockpit` (2: the colours and lights of the ships seen), `long_ebb_dropout`
(2: a fleet seen in the drop out),
`long_ebb_fights.every_ship_and_bolt_flies_with_its_bow_along_its_way` (a hammer's bow is 61
degrees off its way where 60 is the most), and
`long_ebb_fights.the_sesh_run_when_the_first_skiff_is_destroyed`, which aborts the whole test
program: at 1150 the rest of the fleet runs out of the fight within the 400 ticks it waits, the
fight is over and the test then reads a fight that is gone (a null `sim()`), so a test run at that
setting must skip it (it is not a game fault). The tests that are already disabled with a note
stay so.

They are the list to look at, with the owner, before the setting is made the default: the first
kind is a change of numbers to the new ones (the tug's 1,034 and so on), the second want the fights
retuned (starting distances, the fleets' bolts and aim, the gnat's turn) before their bounds are
asked again.

## How to regenerate

The tables above are printed by the test. From a build with the large files:

    EBB_SPEED_REPORT=1 build/<dir>/tests/starspeed_unit_tests --gtest_filter='long_ebb_speed.*'

(The game's files are found by the build; `STARSPEED_REQUIRE_DATA` and the data variables are the
ones the other tests need.) The test asserts every number, so a change that moves one fails it and
says what the new figures are: copy them into the constants at the top of the test and the tables
here.
