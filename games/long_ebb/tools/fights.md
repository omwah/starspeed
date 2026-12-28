# The fights' files

What a fight of The Long Ebb is made of, and which tool writes which file.

| File | What it is | Written by |
|---|---|---|
| `models/ships.json` | the list of the tug's side (`ships`): the tug itself (number 1, seen from a craft it has launched), hornet, gnat, maul, hail buoy and bolt, and after them (number 18) the ark at a seventeenth of her size, which only the ship viewer shows | `tools/fight_tables.py` |
| `models/fleet.kites.json`, `models/fleet.hammers.json`, `models/fleet.skiffs.json` | each fleet's ships: a model's number is its place in the list (`0x100` is the first) | `tools/fight_tables.py` |
| `content/hit_boxes.json` | the boxes shots are tested against, from each model's size: the tug's are its model's five (hull, two keels, stern, cabin), so a bolt hits the tug where a launched craft sees it | `tools/fight_tables.py` |
| `rules/fight.json`, `rules/fight_shape.json` | the numbers of a fight and the kinds of craft the tug launches | by hand |
| `rules/fleet_ships.json` | each fleet's ships: their hull, size, speed, engines, turning and mass, what their weapons do, how each behaves, and which ships a small and a full fleet have and where they start | by hand |
| `scripts/fights.lua` | how each fleet is set up (`ebb_kites`, `ebb_hammers`, `ebb_skiffs`) | by hand |
| `scripts/behaviours/*.lua` | how the ships fly and fight: hold station (the kites), charge and pass (the hammer), escort (the sparks), circle and dart (the skiffs), each with the values that `rules/fleet_ships.json` may change ([how](../../../docs/modding/experimental/packs.md#how-a-ship-behaves)) | by hand |
| `scripts/flying.lua` | what the behaviours share: turning, aiming, slowing down, keeping clear, drawing off after a ram, firing | by hand |
| `layouts/cockpit.json` | the cockpit: the view, the lance's meter, the crosses, the slider and fuel gauge, the radar, the displays, the lights, the bars and the hornet's panel | `tools/layouts.py` |
| `content/cockpit.json` | the names of the cockpit's pictures, its stars, and the places of its panel lights | by hand, the lights by `tools/layouts.py` |

`python3 tools/fight_tables.py` writes the lists and the boxes from `content/ships.json`; `--check` exits 1 if the files
differ from what it would write. After a model changes, run `tools/models_ledger.py`, then `tools/assets_ledger.py`.

The fleets:

- The Vellid's kites hold station and never fire; the Vellid forbid combat, so the fight cannot be opened by the player.
- The Orrow's hammer charges the tug and fires heavy bolts (two parts a hit); at a gap of 1400 it takes a line that passes
  the tug at an offset (a near miss the first time) and holds it, whatever the tug does; once the tug is behind it and
  1500 off it comes about for another charge. Its sparks hold formation on it and chase the craft the tug launches.
- The Sesh's skiffs circle the tug at a set gap, dart in one at a time, break away to one side at a gap of 1400 (after firing), run when
  the first of them is destroyed, and upset the tug's controls with a hit.
- The ships fly by thrust, as the tug does: a ship's velocity is its own, turning leaves it where it was, and its
  engines move it by at most its `accel` a frame toward its nose times the speed it asks for (`thrust_flight`). Slow turn
  rates, a lean into turns (`bank_gain`, `bank_limit`), and every ship turns away from what it has bumped. A ship steers
  aside from another ship, or the tug, that it would run into. How and why is in [how the fights feel](combat_feel.md).

A bolt's damage is in points, and the tug's ship rules take a part for each 40 of them.

Speeds and distances in the files and the script are written for a pace of 100; the game's fights fly at
`pace_percent` 200 (`rules/fight_world.json`), twice as fast over twice the distances. The gaps above are the script's
numbers (at 200: 2800 and 3000).

Meeting a fleet on a journey (all three species are `hailable`; the program's own flow, see the README's "Meeting a fleet"):

- Whether the fleet attacks is decided once, as it is met, by its `attacks` rule in `species.json`, and kept. The tug is never held:
  its own cockpit is flown as ever with the fleet's line up and the klaxon each second, for `meeting_seconds` (ten) of
  `encounters.json`. A fleet that decided to attack ambushes at the end of them; any other lets the tug go.
- The probe key (`P`) hails the fleet and spends a hail buoy: a fleet that did not decide to attack opens its talk (the variable
  `talk.on_journey` makes `ebb:where` give it no place), and the talk's end decides. The talks set `ebb.parley`: 1 is peace (the tug
  flies on), 2 is an attack. The Sesh's toll is paid with a ballast ice or a loose part, or bluffed with a wager (won with
  respect or a wake line); the Orrow are answered at their challenge; the Vellid are only left. A fleet that decided to attack
  ignores the hail (the console says so), except the Sesh of the gauntlet and of the wager. The Vellid never attack; the Sesh by
  standing and a coin; the Orrow at a grievance of 14 or more (a new game starts them at 16, so they attack, and are not to be
  talked to from the tug, until the grievance is mended).
- The held meeting this replaced (`meeting_still_frames`, `meeting_approach_gain` and the rest in `rules/fight.json`) is kept only so
  that a game saved in one still loads: a standing-still hold of 150 frames, an approach (the speed rising by 10 within 30
  frames) and a limit of 900 frames. Nothing makes a new meeting of that kind.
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

| Fleet | Length (seconds) | Parts lost of the tug's 22 (mean) | Notes |
|---|---|---|---|
| two sparks (the Orrow's small size) | 25 to 45 (30) | 5.0 | they start 14000 units off, come in at 450, turn at 0x2000, slow to a stand-off 3000 short and fire every 40 frames; 13 bolts in a fight |
| hammer and two sparks | 47 to 104 (60) | 9.3 | the hammer starts 18000 off (its sparks behind it, 18800) and comes at 240 firing heavy bolts from 8000 off; 24 bolts in a fight; the tug ended 4 times in 24 |
| two skiffs (the gauntlet) | 24 to 42 (28) | 3.0 | the first two start 17000 ahead (10000 to either side) and dart in one at a time (turn rate 0x3000; half speed until the tug is within 0x1000 of the nose, then three quarters of the top speed of 1150), firing from 4800 off every 6 frames, break away at a gap of 2800 once they have fired (below 1800 whatever they have done) and run when the first is lost; 10 bolts in a fight |
| three skiffs | 31 to 46 (36) | 3.7 | the third comes in from 19500 off to the left and behind; the nuisance: their hits upset the controls; 15 bolts in a fight |
| kites | none | none | they never fire, and a fight cannot be opened against them; their places are not paced (they are there to be looked at) |

(24 seeds of each, with the starting tug at a pace of 200: the numbers are not a promise of any one fight, and the
difficulty is not tuned yet: the ships stand twice as far off and look half as large, so fewer of the tug's bolts hit,
and the damage, hulls and weapons are as they were.)

The hammer's passes were measured at a pace of 100, against a tug that lasts longer than the pacing pilot's fights do.
With a tug that sits still and is kept whole it made some twelve passes in ten minutes (about 30 seconds from taking its
line to coming about, and three or four bolts in each charge) and never touched it. A tug that flies across its path at
full speed the whole time ran into the hammer's line about twice in three minutes; one that steps aside only while the
hammer comes at it, about once in eight minutes.

A ram costs by the speeds, and `damage_floor_speed` (220, below which a ram costs nothing) and `damage_ref_speed` are
not paced. At 200 a hammer at its top speed (240) rams a still tug for 42 points, a tug with four cell stacks or more
flown into it, or the two head on, for up to the cap of 120; a skiff at its top speed costs 81. A struck ship that
cannot thrust (a kite, or the tug once its power cells are gone) drifts on for ever at the speed it was thrown, as it
should: there is no timeout and no automatic brake.

A bolt or a missile leaves with the velocity of the ship that fired it plus its own (`shots_inherit_velocity` is 1 in
`rules/fight_world.json`), and a ship drifts. So a ship does not point at the tug to fire: it points where its bolt, with
the ship's own velocity added, goes to the tug (`bolt_place` in `scripts/flying.lua`). It leads none of the tug's own way
(`TARGET_LEAD` 0, as before: the ships pointed at where the tug was), so a tug that keeps moving gets out from under the
bolts; with the whole of it led, a tug that flies across the hammer's path would take some four times the damage.

The numbers that set this are the ships' hulls, speeds and turns and the bolts' damage, life and cooldown in
`rules/fleet_ships.json` (the fleets' starts too), the gaps and waits in the ships' behaviours (`scripts/behaviours/`), and `gun_life_ticks` (how far the tug's gun carries) and `heavy_hit` (the least damage that hurts a
big hull: the bare gun's 90 is enough) in `rules/fight.json`. The fights are flown in the wide world, where a bolt meets
the boxes of the hull it is fired at (the tug's whole hull, and a ship's own boxes, not a sphere round it):
`player_struck_radius` in `rules/fight.json` is the original world's number and is not read. That is why the skiffs' hull
is 1250 where it was 1700: many of the tug's bolts that met the sphere of 410 round a skiff miss its boxes, and it took
the tug one and a half to two times the shots to break one (the skiffs' bolts do as much as they did). An enemy bolt
keeps its owner's side alive, so a fight is not over until the last one has flown its life: keep it under four seconds.
