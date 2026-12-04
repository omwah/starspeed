# The fights' files

What a fight of The Long Ebb is made of, and which tool writes which file.

| File | What it is | Written by |
|---|---|---|
| `models/ships.json` | the list of the tug's side (`ships`): the tug itself (number 1, seen from a craft it has launched), hornet, gnat, maul, hail buoy and bolt | `tools/fight_tables.py` |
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
- The Orrow's hammer charges the tug and fires heavy bolts (two parts a hit); its sparks hold formation on it and chase
  the craft the tug launches.
- The Sesh's skiffs circle the tug at a set gap, dart in one at a time, run when the first of them is destroyed, and
  upset the tug's controls with a hit.

A bolt's damage is in points, and the tug's ship rules take a part for each 40 of them.

Meeting a fleet on a journey (all three species are `hailable`):

- The cockpit holds the tug for ten seconds with the fleet in sight. Any key hails it: the fleet's talk opens (the variable
  `talk.on_journey` makes `ebb:where` give it no place), and its end decides. The talks set `ebb.parley`: 1 is peace (the tug
  flies on), 2 is an attack. The Sesh's toll is paid with a ballast ice or a loose part, or bluffed with a wager (won with
  respect or a wake line); the Orrow are answered at their challenge; the Vellid are only left.
- If no key is pressed the Orrow and (by the attack rule) the Sesh open their fight; the Vellid let the tug go.
- The gauntlet: once asked for (`ebb.gauntlet`), every leg meets two skiffs, the small size, until they are broken, and they
  attack. A fight won against the Sesh while it waits puts one wake line in the hold and sets `ebb.skiffs_beaten`
  (the species rules' `after_fight`); the wake line is not counted as a wrong. Paying the toll puts the gauntlet off to the next leg.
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
| two sparks (the Orrow's small size) | 19 to 27 | 0 to 4 | they start 11000 units off, rush in and stop 1500 short and fire now and then; the first hit comes at about 15 seconds |
| hammer and two sparks | 36 to 53 | 4 to 8 | the hammer starts 14000 off, rushes in, then flies at the tug at its own top speed (280, 25 m/s) firing heavy bolts; it passes close by a tug that holds still, and rams one that flies into its way (at 25 to 31 m/s, for 11 to 17 points: under one part), then draws off; the hard one |
| two skiffs (the gauntlet) | 20 to 35 | 0 to 4 | they start 7000 off and dart in one at a time, firing every 10 frames, and run when the first is lost; the first hit at about 6 seconds |
| three skiffs | 20 to 32 | 0 to 3 | the third comes in from 7000 off to the left and behind; the nuisance: their hits upset the controls |
| kites | none | none | they never fire, and a fight cannot be opened against them |

The numbers that set this are the ships' hulls, speeds and turns and the bolts' damage, life and cooldown in
`scripts/fights.lua`, and `gun_life_ticks` (how far the tug's gun carries) and `heavy_hit` (the least damage that hurts a
big hull: the bare gun's 90 is enough) in `rules/fight.json`. The fights are flown in the wide world, where a bolt meets
the boxes of the hull it is fired at (the tug's whole hull, and a ship's own boxes, not a sphere round it):
`player_struck_radius` in `rules/fight.json` is the original world's number and is not read. That is why the skiffs' hull
is 1250 where it was 1700: many of the tug's bolts that met the sphere of 410 round a skiff miss its boxes, and it took
the tug one and a half to two times the shots to break one (the skiffs' bolts do as much as they did). An enemy bolt
keeps its owner's side alive, so a fight is not over until the last one has flown its life: keep it under four seconds.
