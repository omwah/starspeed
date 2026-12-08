# The fights' files

What a fight of The Long Ebb is made of, and which tool writes which file.

| File | What it is | Written by |
|---|---|---|
| `models/ships.json` | the list of the tug's side (`ships`): the tug itself (number 1, seen from a craft it has launched), hornet, gnat, maul, hail buoy and bolt, and after them (number 18) the ark at a seventeenth of her size, which only the ship viewer shows | `tools/fight_tables.py` |
| `models/fleet.kites.json`, `models/fleet.hammers.json`, `models/fleet.skiffs.json` | each fleet's ships: a model's number is its place in the list (`0x100` is the first) | `tools/fight_tables.py` |
| `content/hit_boxes.json` | the boxes shots are tested against, from each model's size: the tug's are its model's five (hull, two keels, stern, cabin), so a bolt hits the tug where a launched craft sees it | `tools/fight_tables.py` |
| `rules/fight.json`, `rules/fight_shape.json` | the numbers of a fight and the kinds of craft the tug launches | by hand |
| `scripts/fights.lua` | how each fleet is set up and how its ships think (`ebb_kites`, `ebb_hammers`, `ebb_skiffs`) | by hand |
| `layouts/cockpit.json` | the cockpit: the view, the lance's meter, the crosses, the slider and fuel gauge, the radar, the displays, the lights, the bars and the hornet's panel | `tools/layouts.py` |
| `content/cockpit.json` | the names of the cockpit's pictures, its stars, and the places of its panel lights | by hand, the lights by `tools/layouts.py` |

`python3 tools/fight_tables.py` writes the lists and the boxes from `content/ships.json`; `--check` exits 1 if the files
differ from what it would write. After a model changes, run `tools/models_ledger.py`, then `tools/assets_ledger.py`.

The fleets:

- The Vellid's kites hold station and never fire; the Vellid forbid combat, so the fight cannot be opened by the player.
- The Orrow's hammer charges the tug and fires heavy bolts (two parts a hit), stops charging at a gap of 1800 and passes the
  tug at an offset (a near miss the first time) and comes about; its sparks hold formation on it and chase the craft the tug
  launches.
- The Sesh's skiffs circle the tug at a set gap, dart in one at a time, break away to one side at a gap of 1400 (after firing), run when
  the first of them is destroyed, and upset the tug's controls with a hit.
- The ships fly like ships: a speed they ask for (`want_speed`) and reach in about 2.3 seconds (`accel`), slow turn rates,
  a lean into turns (`bank_gain`, `bank_limit`), and every ship turns away from what it has bumped. How and why is in
  [how the fights feel](combat_feel.md).

A bolt's damage is in points, and the tug's ship rules take a part for each 40 of them.

Meeting a fleet on a journey (all three species are `hailable`):

- The fleet is not rolled for when it is met. The cockpit holds the tug with the fleet in sight, the throttle works (the tug does
  not turn: a turn is no approach), and the probe key (`P`) hails the fleet: the fleet's talk opens (the variable
  `talk.on_journey` makes `ebb:where` give it no place), and its end decides. The talks set `ebb.parley`: 1 is peace (the tug
  flies on), 2 is an attack. The Sesh's toll is paid with a ballast ice or a loose part, or bluffed with a wager (won with
  respect or a wake line); the Orrow are answered at their challenge; the Vellid are only left.
- Approach: the tug's speed rising by 10 within 30 frames (2 s; one step of the throttle) is an approach (`meeting_approach_gain`
  and `meeting_approach_frames` in `rules/fight.json`). The Vellid and the Sesh hail the tug and ask what it is doing (the
  `approach` line of their `hails`, up for 2 s, then the talk as a hail opens it). The Orrow are `warrior`s in `species.json`:
  they do not hail but warn the tug off (their `approach` line, 2 s) and the fight begins.
- Standing still: the tug at a speed of 2 or less for 150 frames (10 s; `meeting_still_speed`, `meeting_still_frames`) has the
  species' attack rule rolled then (`species.json` `attacks`): when it attacks the fight opens, else the tug goes on. The Vellid never
  attack; the Sesh by standing and a coin; the Orrow at a grievance of 14 or more (a new game starts them at 16). While the tug
  moves the hold does not run, but a meeting is held at most 900 frames (60 s; `meeting_max_frames`): a tug that creeps along
  below an approach, and is never still, has the same roll taken at the end of it.
- The gauntlet: once asked for (`ebb.gauntlet`), every leg meets two skiffs, the small size, until they are broken, and they
  attack. A fight won against the Sesh while it waits puts one wake line in the hold and sets `ebb.skiffs_beaten`
  (the species rules' `after_fight`); the wake line is not counted as a wrong. Paying the toll puts the gauntlet off to the next leg.
- The wager for the Wingman: once agreed (`ebb.wing_wager`), every leg meets three skiffs, the full size, in the same way.
  A fight won on a leg against three or more while it waits puts one Wingman aboard, ends the wager and sets
  `ebb.wing_skiffs`; a fight at a system does not count. A tug with a Sesh treaty is asked whether it is ready.
- Words: `content/fight_words.json` (`hails` for what the cockpit says; the rest is the approach, the demand and the probe's lines).
- The cockpit's stars and system names are in `content/cockpit.json`, and so are the places of its 28 panel lights (one for each
  socket of the tug's bays, a column of the dash's keypad to a bay: `tools/layouts.py` writes them from `tools/places.py`). The
  lights and the eight bars (power, drive, the two screens, plating, and the gnats, hornets and mauls aboard) are not in the cockpit's
  picture: `layouts/cockpit.json`'s `lights` (`fill`, and the four colours: nothing, fitted but idle, working, hit) and `bars` paint
  them over it as fills of palette colours, from the tug's state as the fight changes it (see
  [the cockpit's layout](../../../docs/modding/experimental/layouts-cockpit.md)).
- The target's display and the view from a launched craft draw the ships' meshes; the display looks down on the chosen target.
- The ships of the fleets are drawn one and a half times the size of their models (`ENEMY` in `fight_tables.py`).

How long a fight lasts (flown by `tests/long_ebb_pacing_test.cpp`, which steers the starting tug through the real cockpit
with the keys: it stands still, turns to the ship nearest its sights, leads it and fires; the seed sets its reaction
time and how true its aim must be; set `EBB_PACING_REPORT` to a file to have the table written there):

| Fleet | Length (seconds) | Parts lost of the tug's 22 | Notes |
|---|---|---|---|
| two sparks (the Orrow's small size) | 17 to 25 | 1 to 5 | they start 7000 units off, come in at 225 (20 m/s), turn at 0x2000 and ease off to 1500 short and fire every 40 frames; 6 to 8 bolts in a fight; the first hit comes at 8.6 to 12 seconds |
| hammer and two sparks | 36 to 45 | 4 to 10 (6.6 on the mean) | the hammer starts 9000 off (its sparks behind it, 9400), flies at the tug at its own top speed (280, 25 m/s) firing heavy bolts from 4000 off, stops charging at a gap of 1800 when the tug is within 0x2000 of its nose and goes by (the first pass a near miss, a radius off), holding off for 135 frames at most (it comes about once the tug is behind it and further off than the diameter of its turning circle, worked out from its speed and turn rate, 2700 units, and the hold-off gap; a charge whose gap has not fallen by 100 units in a half turn and a half again, 180 frames, ends in a hold-off as it is, so that it neither circles a still tug nor chases a thrown one without a pause), then comes about (turn rate 0x1000: a half turn in some seven seconds); 10 to 16 bolts in a fight; the first hit at 6.4 to 10 seconds; no contact with a tug that holds still; the hard one |
| two skiffs (the gauntlet) | 19 to 21 | 0 to 4 | the first two start 8500 ahead (5000 to either side) and dart in one at a time (turn rate 0x3000, at half speed until the tug is within 0x1000 of the nose), firing from 2400 off every 6 frames, break away at a gap of 1400 once they have fired (below 900 whatever they have done) and run when the first is lost; 6 bolts in a fight; the first hit at 5.8 to 7.1 seconds |
| three skiffs | 20 to 21.5 | 0 to 2 | the third comes in from 9800 off to the left and behind (9300, -3000); the nuisance: their hits upset the controls |
| kites | none | none | they never fire, and a fight cannot be opened against them |

(Five seeds of each, as the table's runs flew them: the numbers are not a promise of any one fight. The lengths, parts
lost and first hits are those of the ships' masses now; the other figures of the notes and of the next paragraph were
taken when the ships were heavier.)

A ram costs a good deal now (`damage_ref_speed` 330: a hammer at its top speed on a still tug costs 58 points, on a tug
flying at it at its top speed of 90, 101: one and a half to two and a half parts) and a struck ship that cannot thrust (a kite, or the tug once its power cells
are gone) drifts on for ever at the speed it was thrown, as it should: there is no timeout and no automatic brake. The
pacing pilot, which keeps the hammer's passes clear of the tug, has almost no contact (0 to 0.2 bumps a fight), so the
lengths, parts lost and first hits of the table above did not move at all (the hammer fleet 36.2 to 56 seconds, 8.2 parts
on the mean, the first hit 5.8 to 10.3 seconds; the skiffs 19.9 to 23.7 seconds). A tug that holds still or turns on the
spot meets more rams than the pacing pilot does, and loses more parts to them: in 120 seconds a still tug lost 8.4 parts
to the hammer fleet before and 10.2 now (4 to 13 before, 3 to 15 now), 8.0 and 7.1 to the small skiff fleet, 8.6 and 9.5 to
the full one (a skiff that circles a still tug bumps it often: some 260 bumps in 120 seconds, most of them below the 220 under
which a bump costs nothing); a tug turning in place lost 3.4 and 3.6 (hammers), 4.9 and 4.5, 7.2 and 7.2.

A bolt or a missile leaves with the velocity of the ship that fired it plus its own (`shots_inherit_velocity` is 1 in
`rules/fight_world.json`), so a bolt from a ship under way flies faster over the field than 1000 a second: a hammer's
(speed 280) at 1280 along its nose, a skiff's (575) at 1575. That brought the skiffs' first hit down to 5.2 seconds, under
the 5.5 second bound, so the first two skiffs start 8500 ahead (they started 8000) and the third 9300 behind and to the left
(it started 8500); nothing else was changed. The ships fire only when the tug is in their sights and their drift is
cancelled by their engines, and a ship that has been bumped draws off and does not fire: the deviation of an enemy bolt from
the ship's nose, measured over five seeds of every fleet, is 0.2 degrees at most (about 10 units at 3000 off, against hit
boxes of hundreds), so the enemy script does not lead by its own sideways drift. The sights and aim of the enemies stay
geometric.

The numbers that set this are the ships' hulls, speeds and turns and the bolts' damage, life and cooldown in
`scripts/fights.lua` (the fleets' starts and hold-off gaps too), and `gun_life_ticks` (how far the tug's gun carries) and `heavy_hit` (the least damage that hurts a
big hull: the bare gun's 90 is enough) in `rules/fight.json`. The fights are flown in the wide world, where a bolt meets
the boxes of the hull it is fired at (the tug's whole hull, and a ship's own boxes, not a sphere round it):
`player_struck_radius` in `rules/fight.json` is the original world's number and is not read. That is why the skiffs' hull
is 1250 where it was 1700: many of the tug's bolts that met the sphere of 410 round a skiff miss its boxes, and it took
the tug one and a half to two times the shots to break one (the skiffs' bolts do as much as they did). An enemy bolt
keeps its owner's side alive, so a fight is not over until the last one has flown its life: keep it under four seconds.
