# The Long Ebb

A short game on the Starspeed engine, made of files. Seven suns sit in a fold of dust called the Shoal. Every nine
centuries a tide of cold dust, the Ebb, crosses it and stills every drive for a hundred years. It arrives in forty days.
The human ark *Patient Hand* lies crippled at Harbour, and you fly its last working tug, the *Marrow*. The ark can
leave only if the three peoples of the Shoal, the Vellid, the Orrow and the Sesh, each lend the one thing only they
make, and with peoples so far apart, nothing is bought. It is bartered: every agreement is paid for with parts
taken out of your own engine room, or with the last of the ark's garden seed.

It is a [pack](../../docs/modding/experimental/packs.md) (`game.toml`) that runs on its own built-in module
(`long_ebb_module.cpp`, named in `game.toml` as `starspeed.long_ebb`). It uses no file of Lightspeed or Hyperspeed.

## What runs now

The game is being built a screen at a time. Today it starts to its title, with the tune playing, then its menu
(New game, Load game, Settings, Quit) and the Settings, load and quit pages laid out in the game's own frame. A new
game begins with the tug docked at Harbour and the pilot on the bridge of the *Patient Hand*, where the Warden is met in
person (the tug's cockpit is under the room; the chart is one key, N, from it). Escape skips the pilot's walk to the desk, and
the bridge is not left before the briefing is over: until then Escape opens the Pause menu. The four peoples' talks are shown over their own
scenes, in their own faces of the talk font, with the trading page opened from them. The picture is 1920 by 1080 in
true colour; the window shows it whole at any size, filtered where it is scaled (`smooth` in `game.toml`), and the
letters have shaded edges (the fonts are soft; `soft_text = false` in `game.toml` draws them whole again). The body font
has a finer finish for the screens in 960 by 540 units, which are drawn 2 pixels to a unit (the menus, the title's
words, the pause and settings pages): `fonts/body_large_fine.png` is the same letters at twice the size on twice
the measures (`fine_of` in `fonts/body.json`), drawn a pixel to a pixel, where the font itself would be drawn in 2 by
2 blocks and look stair-stepped.

The star chart (`layouts/chart.json`, `pictures/chart_table.png`, `content/star_map.json`) is a map of the Shoal in three
dimensions under the glass of a navigator's table. The seven systems are small shaded balls in the colours of their suns,
with their names, and fill the glass. The map turns slowly by itself, once in 40 seconds; the only bright line is the
course to the chosen system. A faint disc with rings and spokes lies through the middle of the systems, and
small lights, distant stars, drift far behind them: both turn with the map, so that one sees which way it goes, and near suns are larger and brighter.
The legend on the table tells whose each sun is. Pointing at a system chooses it and shows its distance and fuel; a click
on it (or Enter) flies there. The arrow keys (or `,` and `.`) choose a system too. W, A, S and D or a drag turn the map,
Home shows it from straight above, and Space stops the turning ([all its
keys](../../docs/controls.md#the-star-map-in-three-dimensions)).

What to change for another look, all in `content/star_map.json`, which is written by hand: `turn.seconds` (the turning),
`turn.room` (what is left free at the glass's edges for the names; the map is as large as the rest lets it be), `grid` (the
faint disc; `shape` can be `ring` or `squares` too, `uprights` true draws a thin line from each sun to it, and `show` false leaves it out), `dust.count` (the lights), `dots.depth` (how
strongly near and far suns differ), `lines` (lines between
systems) and each system's `colour` and `size`. After a change of a colour run `python3 tools/chart_table.py .`, which draws
the legend's balls again (and its words, `species_names` and `unheld` of `content/screen_words.json`), and then the ledgers' scripts (`tools/pictures_ledger.py`, `tools/assets_ledger.py`).

The systems' heights in `clusters/1.json` go from 0 (Lowwater, which drowns first) to 97. They change a journey's length
but not its legs, so no journey's days or fuel; `tests/long_ebb_star_map_test.cpp` holds each of the 21 journeys to its
legs, with three units to spare. A game keeps the heights it was begun with, so one saved before the systems had
heights still shows them nearly level.

The journey is the cockpit: the drive spins up (the stars streak only at light speed, between systems; at the ship's
own speed they hardly move), and at the destination the ship comes out of the drive with the world and the sun of the system
(models of `models/bodies.json` in the fight's sky, `content/cockpit.json` `scenery`) in the window and the people's ships in sight. No page
opens. The probe key (`P`) launches a hail probe, which spends a hail buoy and brings up the page of the system
(`layouts/system_view.json`, words in `content/screen_words.json`): who holds it, what kind of place it is and where,
and a menu to talk, mine or leave. One probe at a place reads who is there and scans it (the layout's `scan_probes` is 1), and only then are its deposits shown and
mining open; a people in feud with the tug (a grievance at its attack level) refuse the scan of their home worlds. A
place the tug has not yet been to (Harbour, where it starts, excepted) shows only its name, where it lies and that it
is not yet surveyed. Both the visit and the scan are kept in the saved game. Nothing is traded from the page: goods
change hands only in a conversation (a talk's offers open the trade screen over it). Leaving the page, or ending a
talk begun from it, goes back to the cockpit; Escape on the chart goes to the cockpit too (its own menu, `Escape`,
is the pause menu, which has the main menu). Mining turns one scoop pod and one deposit into one ballast ice (the tug starts
with two pods), and each deposit mined at Slag is counted as `slag_mined`, for the story to answer. The ice is a trade good, which each of the three peoples buys, and one lump pays the Sesh's toll; the engine room shows the lumps aboard in a tile of their own. Tab opens the engine room from the cockpit and leaves it again (so does Escape). Under the cell bank a gauge shows the hull from 100 down to 0 percent, in ten lamps and a number, red at 30 and under (see "The hull" below). Its three vent fans turn while it is open, and each socket is outlined in the colour of the one kind of part it is for.

**Hail buoys.** Every probe (P) spends one hail buoy (a hail, O, costs none: it is by radio), and with none the key says there is none aboard (`probes_always_spend`
in `game.json`). The tug starts with six, and being at Harbour makes it up to six again (a tug with more keeps them): as
its cockpit is made there, with a line on the console, and as it sets out. Nothing else gives one:
a tug with none and too little fuel is stuck.

A ship that a ram has set spinning stops its own spin by steering against it, as hard as its torque allows (`rules/fight_world.json`, `hold_torque`; `tools/combat_feel.md` has the numbers). The tug's torque goes with its power cells, and Alt-H in a fight switches its hold off and on again for that fight. The tug flies by thrust (`thrust_accel`, `thrust_power_ref`): with the flight assist on, as a fight starts, the throttle is a speed and the engines work the tug toward it, whichever way it is moving (a tug is slow to get under way: about 3 seconds from rest to full speed and 6 to stop; see "Tuning the tug"); Alt-B switches the assist off, and the throttle is then the engines' thrust and the tug coasts until it is turned against its velocity and burns.

The main menu has an Extras page (`menus.json`) with a ship viewer and practice combat. The viewer (`content/viewer.json`)
turns each of the game's ten ship models, the ark and the three stations in turn (fourteen in all), the tug, the ark
*Patient Hand*, the archive of Lectern, the forge of Anvil, the domes of Shepherd, the Hornet, the Gnat, the
Maul, the hail buoy, the heavy bolt, the Vellid kite, the Orrow hammer and spark and the Sesh skiff, each with its name
and a line about it (the ark is thirty tugs long and the stations 54 to 108; the viewer brings every model as near as it is large). Holding the left
mouse button and dragging turns the model by hand (across the page is half a turn of yaw, up and down tips it so that the end nearest you lifts, from any heading); the
model's own turn waits while the button is down and goes on from the angle it was left at when the button is let go, and
the next model starts square. The mouse's wheel zooms it, from half to three times its usual size. Practice combat offers
each fleet (the kites, the sparks, the hammer and its sparks, two or three skiffs) and fights it in the practice tug; it
leaves the saved game, the hold and the story as they were. The practice tug starts fitted as a new game's, with the
new game's loose things, and is stocked besides (`rules/ship.json`, `practice`) with enough spares of every part to fill
every socket that takes it, 20 each of gnats, hornets and mauls, and 24 plating. A fight flies a copy of it as
fitted, with its craft and plating and without the spare parts. Tab in the fight opens the engine room with the spares to
hand, and the fight holds still: click an empty socket to give it its part, or a fitted part to take it out. Escape, the right button or Tab goes back to the same fight, and the tug flies as it is now fitted. A part
the fight has broken is seen as broken and is mended only with a spare; the plating (which mends the hull
there as in a game), the craft spent and the rest of the harm stay as they are (a screen has no charge to fill: it counts from the first hit after it is fitted). What was moved
stays fitted for the next fight; nothing broken or spent carries over. Refit as a new tug, the button at the room's top
left, fits the sockets as a new tug's from the spares and makes the practice tug and its stock as at first. The tug is
kept until the program ends. Both
lines of Extras are open for now: a line may be locked until a story flag is set (`locked_until`, `locked_says` in the line).

The story runs: each leg flown takes two days; Lowwater drowns on day 16 and Margin on day 30 (they are taken, emptied
and called "Under the Ebb"); each deposit mined at Slag adds three to the Orrow's grievance; a deal that gives the Sesh a
lance part breaks a sworn oath; the loans are noted as they come aboard; the Warden takes the three loans, and day 40
(or a people asked to take the ark in, or the pod) ends the run, with flags that say how (`ebb.ended`,
`ebb.ended_by`, `ebb.handed_over`, `ebb.wronged`). The run then shows its ending: the outcome's scene of the ark, a page under the outcome's title written from the flags (who was wronged, who took the
ark in, how each people stands; `long_ebb_ending.cpp`, with the words listed in `content/screen_words.json` by
`tools/ending_words.py`), then the ark as the outcome leaves her rising in the colours of the outcome, over the closing words (`layouts/ending.json`; the pictures are `tools/ending_art.py`'s).

**The ark's bridge as a room** (`rooms/bridge.json`, `scripts/bridge.lua`; the format is in
[docs/modding/experimental/rooms.md](../../docs/modding/experimental/rooms.md)) is where the boarding walk, below, leads.
`starspeed --data games/long_ebb --room bridge --entry hatch` opens it alone. The pilot comes in by the hatch, walks to the desk and is briefed in the Warden's own conversation, shown in the room; Return, the
other act keys or a click end the walk. The Warden then goes
round between its desk, the window, the seed case and the hatch, stops and turns to a pilot who comes near, and goes on as they leave. The Warden, the chart desk, the window, the case of garden seed, the two pairs of
empty seats, a ship in a bottle, a painting of Harbour, plants from it, cargo and some things to mend can be walked to, by the pointer, the keys or a gamepad, and the hatch leaves. The picture and the set file are
made from one table of measures ([pictures](tools/pictures.md#the-bridge-as-a-room)). The pilot's figure and colours
are those chosen as the game was begun (`pilot.json`; none: the first suit), or since then at the tug's suit locker (below), and the Warden's is `sprites/bridge_warden`. A little dust hangs in the sun's
light between the window and the floor (`emitters` of the set file, `content/particles.json`), where the player has lights and
particles on; `--lights off`, `medium` or `high` opens the room with each.

**About the tug on foot** (`rooms/tug_cockpit.json` and `tug_below.json`, `scripts/boarding.lua`). A click on the plate with
the two arrows on the cockpit's left pillar, Y or a pad's left stick click gets the pilot up from the helm, docked or
not, to walk about the tug's bridge as on the ark's. The seat and the console go back to the helm; the hoist goes down
to the airlock room under the bridge and up again. At the suit locker there the suit and its colours can be changed, and
the name cannot. The windows of the tug's bridge and of the ark's show what is outside as the room is entered (`windows` of
their set files). Escape (a pad's East) returns to the helm from either room, as a line at the foot of both says; the
cockpit has waited as it was. A wisp of steam comes off the farthest air bottle in the airlock room. While the tug is docked the pointer is free to click the plate; in flight the middle mouse
button, held, frees it. With a fleet near, in the drive, with a craft or a probe out and in a call the console says that
the pilot cannot leave the helm.

**Going aboard on foot** (`scripts/boarding.lua`, `rooms/tug_bridge.json`, `tug_lock.json` and `ark_lock.json`). While the
tug lies docked at the ark, B (a pad's left stick click) starts a walk that is watched: across the tug's bridge and down
by its hoist, out of its airlock room by the crew's hatch, in at the ark's airlock past the fitter and the porter, and into her elevator, where the picture
cuts to the ark's bridge. Escape, Return, Space, a click or a pad's South or East go straight to the bridge; a small line at the foot of the picture says so. The
bridge's hatch leads back the same way, to the cockpit, with the tug still docked; Escape on the bridge goes to the
cockpit at once. The game may be saved on the way, and is loaded at the start of the room it was saved in. A new game,
and a homecoming shown by the scene `home_with_loan`, begin docked, as their scenes end there. The rooms' pictures, set files and places are made together
([pictures](tools/pictures.md#the-rooms-of-the-boarding-walk)). `--room tug_bridge` with `--entry out`, or
`--room ark_lock --entry back`, watches the walk alone.

**Going aboard from Harbour's page.** No docking or walk is needed: while the tug is at Harbour, the page of its system
has the line Go aboard (`ss.menu_line` in `scripts/bridge.lua`), which opens the bridge with the Warden at once. The
bridge's hatch, or Escape, goes back to the page, and a game saved there is loaded on the bridge over the page.

**The game's 3D scenes** (`scripts/scenes.lua`, their sets in `scenes/3d/`; Escape skips each, and none puts words up):
the *Patient Hand* before her gold sun and the *Marrow* coming alongside her airlock, as a new game begins and before the
pilot is on the ark's bridge; the tug backing off the airlock and turning out, the first time it leaves Harbour; the tug in the
drive's rush and the place ahead, the first time it comes to each of the other six systems (with no fleet met on the
way); the tug coming in past the ark to the airlock, as it comes home with a loan it has not brought home before; and
the ark, her sails spread, going from Harbour before the Fair wind and the Cast off endings, the *Marrow* at her bow
in the Fair wind, nobody by in the Cast off. The Fair wind's ends with one more shot: the ark come to the world she was bound
for, under its own sun (`far_world`, `far_sun`; `tools/far_world.py`). That last is drawn with the ark and the tug of `models/ships.json` at a
seventeenth of their size (`ark_unfurled`, `tug_beside_ark`), since a set takes the ark at no larger scale. Each plays
alone with `starspeed --data games/long_ebb --scene3d <name>` (the list at the top of the script says the arguments). A game saved
before the scenes were made is marked as it loads with what it has done already (its new game, its first departure
once a day has passed or a system has been visited, each system visited, a loan aboard at Harbour), so that only
what it has not done is shown.

All five are [timelines of starspeed-studio](../../docs/modding/experimental/studio.md#timeline-scenes),
`scripts/studio/<name>.lua`; `scripts/scenes.lua` only plays them. `tools/scene_timelines.py` makes them by the studio's
commands, and `starspeed-studio games/long_ebb window scene=<name>` opens one to change its cameras and ships by hand.
`first_sight` and `leaving_the_shoal` play differently for what they are given: type it in the field above the picture
(`{"system": 3, "view": "middle", "replaced": true}`, `{"outcome": "cast_off"}`). The tool does not write over what was changed in the window: it
lists the differences and leaves that scene, unless it is run with `--replace`.

**The ark changes as each loan is brought home** (docked at her with it aboard), in any order: the tide chart puts a dome on
her forward deckhouse, lights her bow and shows the world she is bound for over a desk of her bridge; the keel weld plates
her wound over; the wake line puts a harness and the line at her bow. `scripts/scenes.lua` keeps which in
`mod.long-ebb.ark_look`, and `content/stand_ins.json` gives the model, the picture of Harbour's page and the bridge for each
of the eight. A loan that leaves the hold (the tide chart can be sold) goes from her again. What she shows changes nothing
of how the tug flies round her or docks: the dome and the line have no hit boxes.

The pause menu has a Log page (the day, what drowns when, the loans, how each people stands), and the `L` key opens it over the cockpit and the chart (`L` or Escape closes it; Alt-L is still the load dialog).

**The Ebb's stages** (`long_ebb_story.cpp`, the words in the `rules` list of `content/screen_words.json`, the numbers in
`numbers.lua`: `tide_warning_days` 10, `tide_grace_days` 1). A system that drowns (its `drowns_on`) is *approaching* in the
ten days before its day: the chart puts a box round it (no words: the days are told by the console, the Log and the clock),
a tug that arrives there is warned on the console (and again every twenty seconds while it stays) and the Log says so. On the last full day before its day, or after, a tug
in the system is *stranded*: the drive is refused with a line, from the chart and from the cockpit, and the Log says so; the
pod, which ends the run on the last day, is its way out. Once its day has come the system is *drowned*: no jump goes into it,
nor into one the Ebb would drown before the journey ends (a journey's days are two for each leg), and the chart shows it
dim, the whole system (its ball dark and dull in its own colour, and its name in a dim steady colour, the chosen system's too; the box round
the chosen one stays), with no words. The tide itself rises over the chart with the day, from the lower
edge of the view: the lower part of `pictures/chart_tide.png` (`map.tide.picture` of `layouts/chart.json`; `tools/tide_art.py`
draws it), a cold dark sea of dust in forty swells, one for each day, whose leading crest is ragged and through whose
seams a drowned system glimmers. The suns shine dully through it, and the course is drawn over it. The navigator's dial under the fuel on the chart reads the day of the run: its needle
(`map.dial` of `layouts/chart.json`, frames from `pictures/chart_dial.png`, `tools/chart_dial.py`) turns from straight up
on day 0 to nearly a whole turn on day 40, over a face with a tick for each day and a red zone over the last ten.

The engine room shows everything the tug holds. A fitted part is in its socket, and whatever is loose stands in the one
column of ten cells down the right (`rack` of `layouts/engine_room.json`): a cell for each kind held, with its picture and
how many (a loan says 1), the spare parts and the plating first, then gnats, the hornet, the maul, scoop pods, hail
buoys, seed cases, fuel, the three loans and ballast ice, filled from the top with no gaps. With more kinds than cells the
column scrolls: the arrows over and under it, the mouse's wheel over it, or the up and down keys moving along it. Pointing
at a cell tells what is in it, in the words of `words/screens.json`. A click on a socket moves a part between it and the
column. Each socket takes one kind of part, and an empty one shows that part's shape, dimmed (`empty` of its socket in
`layouts/engine_room.json`); a click on it fits a spare of the kind. What is no part of a socket goes into none. When a loan comes aboard (a gift in a talk, a deal, the Sesh's
gauntlet) the cockpit's console also says once that it is aboard, on loan from whom.

The trade page is one page (`"one_page": true` in `layouts/trade.json`): there is no second page and no Other button.
Each of the two lists shows the items of both families, `ship` and `cargo`, in the order of `rules/items.json`, with a
heading line for each family in teal (`colours.heading`, palette entry 168, not the cyan of the blinking mark) in the lists' own font; a family with
nothing to show has no heading. A heading is no item: the keys, the wheel and the pointer pass over it, and it scrolls
with its list. The one table takes parts and goods together, fifteen places a side (five rows of three, the pictures drawn at 86 so they fit the pane; the rules allow fourteen), and one deal settles them; the parts are drawn first on it, whatever order they were put on in. The four buttons are Deal, Clear,
Engine and Leave; the backdrop paints five button sockets, so the place the Other button had is left bare. The two lists
show six rows each. A list that holds more has an arrow over and under it, lit where there is
more that way (`scroll_arrows` of `layouts/trade.json`; the head is drawn straight over the picture, with a dark
outline of palette entry 1 to keep it readable on the frame), and scrolls a row by a click on an arrow, by a notch of the
mouse's wheel over it, or by the keys or a pad walking past its first or last row.

Each socket takes one kind of part (`rules/ship.json`). In the drive coils and bells take turns; in the lance the three
sockets on the left take emitters and the three on the right lenses; fore and aft screens take turns; the power bay takes
cell stacks; and the eyes, drawn as a diamond, take the range eye at the top, the Gunner on the right, the Ebb clock at the
bottom and the Wingman on the left (won from the Sesh, below). Whenever the tug is at
Harbour with no Gunner aboard, none working in its socket and none loose (the first visit, and after one is knocked out,
lost or taken), the Warden sends one, and the console says so. A new tug has three coils, three bells, two
emitters, two lenses, two screens a side, two cell stacks, a range eye and an Ebb clock, with a second range eye and Ebb
clock loose. A game saved before the sockets took one kind loads with each part that is now in a wrong socket moved to a
free right one, or else into the hold (`refit_saved_ships`).

The empty sockets are worth filling (`rules/ship.json`, `numbers` and `above_count`, where each number can be changed; the
parts' words in `words/screens.json` must then be changed with them):

| part past a new tug's | adds | most that fit | with all of them |
|---|---|---|---|
| lance emitter | about 20 percent to the lance's rate of fire (24 ticks between shots, then 20) | 3 | 20 ticks |
| lance lens | the third makes the lance's damage 280 (90, 120, 150, then 280; `numbers.full_lens_damage`) | 3 | 280 |
| fore or aft screen | the third turns aside 90 percent of the hits from that side (25, 50, then 90) | 3 a side | 90 percent |
| cell stack | 45 to top speed (90, then 135 and 180); no thrust | 4 | 180 |
| thrust bell | 15 percent to top speed and main drive thrust | 4 | 115 percent, 207 with four stacks |
| spin coil | 15 percent to the turn rate | 4 | 115 percent |

**The hull.** The tug's hull is sound from 100 percent down to 0 (`rules/ship.json`, `hull` and `hit_table`). It is kept between
fights and in saved games (a game saved before there was a hull loads at 100).

A hit the screen on its side does not turn aside lands by chance: the bare hull 30 percent, the screens 20, the eyes 15,
the lance 15, power 10 and the drive 10. A bay hit loses any one of its working parts, a part for each whole 40 points.
The bare hull has no part to break, and neither has a bay with none left working: such a hit wears the hull, a percent
for each 8 points, to the nearest (5 for a light bolt, 10 for a heavy one). So do the points over whole parts, and a
knock under 40, such as a light ram; a point or two, as the emergency spindrive deals, wears nothing. No hit takes
plating or a spare. The Sesh's hits, which upset parts, wear the hull by the same rule. A fleet's demand takes plating
first, as before, and does not touch the hull.

The cockpit's right panel has a window marked HULL under its bars that says "100%", in red at 30 and under. The
console says "Hit on the hull." the first time a fight wears it, and warns the first time it is at 30 or lower. At 0 the tug breaks up: the burst of a ship destroyed
is seen from the cockpit or the turret (a drone's link is lost), and a page offers to load a saved game, go to the main
menu or quit. Nothing is saved of a tug destroyed. In practice combat the end goes back to the practice page. The
escape pod, launched while there is hull left, is the way out.

Harbour mends the hull to 100 whenever the tug is there, and the console says so. What Harbour does (the hull, the hail
buoys, the Gunner) is done as the tug comes out of the drive there and not before (`arrivals_wait_for_the_drive` in
`game.json`), and the console says its lines one after another (`notices_follow_each_other`: the hull mended first, then
the buoys made up, then the Gunner sent, each for four seconds); a line about the hull or
the buoys not yet said as the tug sets out is dropped. Anywhere else a piece of plating mends
10 percent: in the engine room (in a fight too), click the plating in the rack, then the hull gauge, once a piece.

A part a hit knocks out loses its share at once. The shield bars on the console show what is past two screens as a white
strip over them. With one emitter the lance waits 42 ticks between shots and with none 60. Nothing is lost by flying
with fewer parts than a new tug that was not lost before. No coils or bells are spare at the start: in a run the Orrow
sell coils and bells, the Sesh emitters and the Vellid screens (`prices.json`), and practice combat's stock has them
all. A fourth coil and a fourth bell make a fourth drive pair, which burns no less fuel than three.

The engine room and the cockpit are made (the words, pictures, models, sounds and scenes are
here) but not yet shown: each is laid out and wired in as the engine's own screens for it are given the game's files.

## Tuning the tug

**The pace.** `pace_percent` in `rules/fight_world.json` (200) makes the fights as a whole faster: every speed,
acceleration and distance of what flies is taken at that percent, in the files (the enemy ships' in
`rules/fleet_ships.json`) and in the ships' behaviours (`scripts/behaviours/`), which are written for 100 ([what it takes and what it leaves](../../docs/modding/experimental/fight-world.md#the-pace-of-a-fight)).
Change that one number to try another (250 or 300). The speeds below are the files' own: at 200 the tug's top speed is
180 with two cell stacks and 360 with four, a gnat's 1800 and a skiff's 1150; the times are the same at any pace. The
cockpit follows: the speed slider's top stands for 414 (207 at 100), and the flight path marker is hidden under 8.

The tug is built to pull ships: a high top speed and slow acceleration. In the cockpit a speed unit is about an
thirteenth of a metre a second, and the game runs 15 frames a second. The numbers, all in `rules/fight_world.json` unless
another file is named:

| Key | Now | What it does |
|---|---|---|
| `player_speed_percent` | 125 | **Top speed**: this percent of the tug's power (36 for each working cell stack, `numbers.power_per_cell` of `rules/ship.json`). Two stacks, as a new tug has: 90; three: 135; four: 180. The speed slider follows by itself (it stands at the true speed). |
| `thrust_accel` | 64 | **Acceleration**: the most the engines change the velocity in a frame, 32 being a speed of 1. At 64, 0 to 90 takes about 48 frames (3.2 s). It also bends the tug's path in a turn and burns off the drift of a ram. |
| `throttle_spool` | 6 | Frames over which the thrust builds up when more speed is asked. |
| `throttle_catch_up` | 32 | **Braking** with the flight assist on: the most speed taken off in a frame (32 is a speed of 1), and never more than the thrust. At 32, 90 to rest takes 90 frames (6 s). |
| `thrust_power_ref` | 72 | The power at which the engines have the whole thrust; with less the thrust is less in proportion. Leave it at two stacks' power. |
| `thruster_sway`, `thruster_heave`, `thruster_surge`, `thruster_top` | 12288, 12288, 12288, 20 | The maneuvering thrusters (WASD, QE, R and F) and the most speed they give. The numbers above do not change them. |

`player_top_speed` in `rules/fight.json` does not set the tug's speed: the cockpit puts the power's speed in its place
as soon as it opens. The 36 of a cell stack is `numbers.power_per_cell` of `rules/ship.json`. Cell stacks past two raise
the top speed and add no thrust, so the faster tug takes as much longer to reach it, and to stop. Enemy ships'
speeds are in `rules/fleet_ships.json`, and the launched craft's in `rules/fight_shape.json`. The enemy ships fly by thrust, as
the tug does: turning leaves a ship's velocity where it was, and it takes its engines (`accel`) to change it.

**The ships' speed.** `ship_speed_percent` in `rules/fight_world.json` (100 as the game ships: off; 1150 is
the fast setting) takes every ship's top speed and the engines that bring it there and back to that percent: the
tug's top speed, thrust and retro catch-up, each enemy ship's `top_speed` and `accel` in
`rules/fleet_ships.json` (the script reads the percent as `fight.ship_speed`), the launched craft's speed, top
speed and acceleration in `rules/fight_shape.json`, and the speeds the recall and the Wingman fly
them at. Each ship takes the same time to its top speed and to stop from it, over that many times
the distance (the tug takes three seconds to its top and six to stop at any setting). The shots,
the probe, the turns, the maneuvering thrusters, the sights, the leash and every distance are as
they are, so the ships keep their proportions to each other and the shots do not. As shipped, at
100, the farthest base is passed in about five minutes from rest. At the fast setting, 1150, the tug
tops at 2,069 speed units (about 161 m/s), the farthest base is passed in about 31 seconds and a stop
at it takes three seconds more; the game does not ship with it, because the fights were never
rebalanced for ships 11.5 times as fast (owner decision of 2026-12-11), and it stays as an option for
a later design with two speeds: `tools/speed_report.md` says how to turn it on and which tests then
have to be rebalanced. A ram costs by the closing speed and the ships lead none of the
tug's way, so a faster fight rams harder and its crossing ships escape the bolts;
`tools/speed_report.md` has the times, and what each speed-bound number does at 1150.

## Masses

A mass unit is a tonne. The tug weighs 512 (`player_mass`), a hammer 3200, a kite 400, a skiff 40 and a spark 25
(`rules/fleet_ships.json`); the drones the tug sends out weigh 12 (the maul), 4 (the hornet) and 1 (the gnat), each its
`missile_mass` in `rules/fight_shape.json`, in thousandths. A bolt of the lance, the turret or a fleet's guns weighs
0.08 (`bolt_mass`), 80 kilograms, and a bolt of the fighter's blasters 0.02 (`blaster_bolt_mass`). Mass decides what a bump, a shot and a blast do to a body's motion and what a ram
costs; it does not change a ship's hull, a weapon's damage or anyone's speed or turning. The kite, skiff and spark are
given a `hold_mass` as well, their earlier weights, so that being light does not make them stop a tumble any faster.

A ship's death pushes what is near it, a smaller body by less: each takes the share its size takes of the blast, the
square of its radius against the tug's, and none more than the tug would (`blast_by_size` of `rules/fight_world.json`).
Mauls and gnats are not pushed by blasts.

## Tuning the gnat

The gnat is faster than every ship it can be sent at and hard to shake off. Its numbers are on its line of
`rules/fight_shape.json`; a speed of 900 is about 70 metres a second (a skiff's top speed is 575, a hammer's 120 and a
spark's 225), and there are 15 frames a second.

| Key | Now | What it does |
|---|---|---|
| `speed` | 255 | The speed it leaves the magazine at, which is what the tug's recoil is of. |
| `missile_mass` | 1000 | Its mass in thousandths of a unit (1 tonne): the tug's recoil and the shove it gives follow. |
| `top_speed`, `accel` | 900, 40 | **Speed**: its own drive adds `accel` a frame up to `top_speed`, reached in 17 frames (about a second). |
| `steer_after` | 4 | The frames it flies straight out of the magazine before it steers, so that it does not turn back through the tug. |
| `turn_rate` | 32768 | **Turning**: at most a fifteenth of this in a frame, 12 degrees (a skiff turns 4.5). At its top speed it turns in a circle of about 540 units (22 m) radius. |
| `turn_gain` | 15 | **Steering**: each frame it turns all that is left to turn, as far as `turn_rate` allows. At 1 it closed a fifteenth of it a frame and trailed behind. |

It has no fuel limit: it flies until it strikes a ship, or its ship is gone, or a bolt strikes it (any bolt destroys
it; no ship of the three fleets has a turret). `tests/long_ebb_gnat_test.cpp` launches it from 700 to 9000 units with
the tug facing the ship, abeam of it and away from it, and asks that 95 in 100 reach the ship they were sent at; set
`EBB_GNAT_REPORT` to see each fleet's counts and `EBB_GNAT_TRIALS` to fly more. The maul and the hornet are not changed.

## The last copies

Arriving at Margin from day 12 to day 28, with the Vellid not set against the tug and no chart of theirs read by the
Sesh, two Vellid kites hold station (`encounters/last_copies.json`). Hailed, they ask the tug to carry one case of
Margin's copies to Lectern, where the grievance falls; a case taken and not brought by day 30 is entered against the
tug. The Vellid ask the pilot's name there, or at Lectern ("My name, for your record."). To have them ask nowhere,
take the two lines with text 24 out of `dialog/vellid.json` and point `copies_take` at `copies_unnamed`.

## Running it

From the root of the repository, with the program built:

    starspeed --data games/long_ebb

Saved games go to a folder of their own (`packs/long-ebb` in the saves directory).

**Saving and loading.** In the cockpit, with the ship at rest and no fleet closing, Escape opens the pause menu: Save
game asks for a name and writes the file, Load game lists the saved games and takes one. Alt with G saves and Alt with L
loads from the cockpit as well, and on the chart (N from the cockpit) and on a system's page (what a probe brings up).
Load game is also on the first menu. In the drive, and while a fleet is closing, nothing is saved ("NOT HERE", or "Not
while a fleet is closing."), and a game cannot be loaded in a battle. Talks, the trade page and the engine room are not
places a game is saved from: leave them for the cockpit, which is one key away. A saved game holds the day, the tug's
parts, hold and fuel, loans and grievances, the story's flags, which systems have been visited, scanned and taken,
where the tug is, the system the chart's cursor is on, and what the Log says. It resumes where it was saved: at the
cockpit by the system the tug is at (a fleet that was near, and had not turned on the tug, is not there when it
resumes), on the chart, or, from a system's page, on that page again.

**Flying the craft.** The hornet (the fighter, `H`) and the maul (the kamikaze craft, `M`) are drones, flown from the tug:
nobody boards them. (The hornet is ark salvage once built for a pilot, refitted to fly remotely.) Each has a view and a
panel of its own, not the tug's (`crafts` of `layouts/cockpit.json`; the pictures are `craft_hornet*.png` and `craft_maul*.png`, painted in code by
`tools/craft_art.py`, see `tools/pictures.md`). Each has a view of 400 rows over a panel of 140. The **fighter**'s view
is framed by a canopy (a wide window between a thick bow, thick struts close to the sides and a glare shield) over a console with a
radar wider than the tug's (216 x 116 against 200 x 120) and three large instruments: the blasters' charge, the speed and
the hull's integrity, each a bar that stands on the floor of its well and reaches the well's top when whole. It has **all the maneuvering thrusters** the tug has, on the same keys (`W` `S`
heave, `A` `D` sway, `R` `F` surge, `Q` `E` roll), with the same ease-in and fade (`thruster_ramp`, `thruster_settle`) but
numbers of its own, smaller and quicker (`craft_thruster_sway` 36, `_heave` 36, `_surge` 48, `_roll` 240, `_top` 30 in
`rules/fight_world.json`, against the tug's 24 a frame, 160 and 20), and the thrusters' dial reads them while it is flown. The
**kamikaze craft**'s view is framed by an armoured shell (heavy plates and a tall eight-sided window to see through) over a
console with a radar in the middle (200 x 104) and its integrity and its speed either side of it, each a bar in a well of
its own: no charge, no part lights, no thrusters. The gnat and the turret keep the plain panel.

**The fighter's blasters.** `Return` fires both barrels, a bolt of 10 from each, as the charge allows. The sight's yellow
box shows with a ship within 2400 (`blaster_sight_range` of `rules/fight.json`), as the lance's and the turret's do, and
the bolts fly 33 frames, some 4000 units and a little over two seconds (`blaster_life_extra`): far enough that a shot taken
with the box lit reaches the deepest hull of the three fleets, the hammer from below. A bolt takes the fighter's velocity,
and a ship that is crossing has to be led. The fighter's bolts are light, 0.02 mass units (`blaster_bolt_mass` of
`rules/fight_world.json`, against the 0.08 of the other guns), so a volley kicks it back by only some 10 speed units and a
hit shoves what it strikes as little; the damage is the same whatever the bolt weighs. With any throttle on, the drive
takes the kick off at once; at a dead stop nothing does and the kicks add up (some 60 after six volleys, 200 after
twenty), and the bolts fired later carry that backward way, so that a shot at the far edge of the box at a deep hull can
then fall short.

**Seeing where the tug goes.** The blue ring with wings is the flight path marker: the point the tug is really moving
toward. Flying straight it sits on the sight; turn, and it stays behind on the side you turned from until the engines
have dragged the tug round. When it is out of the window two blue chevrons at the view's edge point to it (the red arrow
is the target's). The speed slider stands at the tug's true speed, whichever way she goes, and the pale mark across it
is the part of that along the nose, which is what the throttle asks for with the flight assist on. The green pointer
beside the slider is the throttle's setting: it moves only when the throttle does, and the pale mark comes to it. With
the flight assist off it is hollow, for it then sets how hard the engines push and no speed. The turret and the launched
craft have none of these.

**Flying the tug.** Besides the arrow keys (pitch and yaw, with Shift roll) and the throttle (`=` up, `-` down, Shift with either a
stop or full), the tug has maneuvering thrusters (the numbers `thruster_*` in
`rules/fight_world.json`): `W` and `S` push it up and down along its own up axis, `A` and `D` left and right, `Q` and `E`
roll it about its nose (on a gamepad the d-pad and the West and North buttons), and `R` and `F` give a burst forward
and astern along the nose (the throttle is not moved by them). `O` hails (a fleet met on a journey, or the people of the system the tug is at), on a gamepad the right shoulder button. They are small forces on the tug's mass,
scaled by its power cells and stopped at a modest speed; they ease in over a few frames (`thruster_ramp`), and when you
let go the speed they gave fades gently, about 8% of what is left each frame (`thruster_settle`), as the roll does under the
attitude hold. With the flight assist on it leaves the axis you push alone and lets the speed fade when you let go; with it off the tug coasts. The main drive only pushes ahead; the `F` burst is the
only way to push astern (Alt-B and a turn against the velocity also brake). The engines follow the throttle gently too:
raised, the thrust spools up over 6 frames (`throttle_spool`); lowered, even to nothing, the tug keeps its momentum while
the retro thrusters catch up at one unit of speed a frame (`throttle_catch_up` 32), so a stop from full takes a few seconds. The console's dials: the round dial left of the working-parts dial shows how much the thrusters are used (the needle
rises with the keys and eases back after them; all four axes at their whole force is full; while you fly the fighter it reads the fighter's thrusters, and with the kamikaze craft it reads
nothing), and the big dial on the left is the *Ebb clock*, a part in the eyes' bay: while one works its needle shows how far the
forty days have run, its plate says `DAY n/40` and its lamp lights when a system is close to drowning; with none fitted the
dial is an empty seat. (The part was the star compass; its id `star_compass` is kept for saves.) The speed is the slider's. `V` looks out of the four windows of the tug's cabin in turn (ahead, right, astern, left, clockwise, then ahead again; Alt-V is still the sound switch): only the picture changes, the tug, its sights and the radar do not, and one of four lamps over the console's keys lights to say which window you are at (the console's line also says it for a second and a half, "Looking astern.", and gives way to a warning). A small word at the top left of the view names it as well, so the four are easy to tell apart: `FORE` (a little dimmer, and gone after ten seconds in the forward view; it comes back each time you look ahead again), `STARBOARD`, `AFT` and `PORT`, and `TURRET` in the blaster turret's view, which stay as long as the view is on; a launched craft's view has none. It can be switched off in the Settings, Display, View label (on by default); the words are `view_fore`, `view_starboard`, `view_aft`, `view_port` and `view_turret` in `content/fight_words.json` and the place, colours and fade (`fore_fade_seconds`, 10) the `view_label` of `layouts/cockpit.json`. What moves in the view follows the window: the sky sweeps the same way in all four when the tug yaws, goes the other way in the aft window for a pitch or a roll, the stars' lines of speed run toward the middle astern and away from it ahead, and a blow shakes the view by the side of the view it comes from. To make room, some keys moved from the original games':
the spindrive is `J` (Alt-J the emergency spindrive), the jettison is Ctrl-J, the engine room is Tab, the fighter is `H`
(Alt-H is still the attitude hold), the kamikaze is `M`, the recall is Ctrl-R, the match speed is Ctrl-M, the graphics
detail is Ctrl-D, and the airplane steering has no key (Settings, Controls, Airplane control). `L` opens the Log (a page of the game's own, listed with its key under Mods in the Settings, Controls). The table is in
[docs/controls.md](../../docs/controls.md#the-long-ebb).

**The cinematic views** (`layouts/cinematic.json`; the format is in [docs/modding/experimental/layouts-cinematic.md](../../docs/modding/experimental/layouts-cinematic.md)). `F2` (Back on a gamepad) puts the camera outside the tug, over the whole screen with no cockpit, readout or mark, and goes through four views in turn before it gives the cockpit back: `bow` (from ahead, to the right and above, looking back along the hull), `stern` (from behind and to the left, slowly going round, so the three bells show), `hero` (a three-quarter from the front right, drifting slowly nearer and away) and `chase` (behind and above, late after the tug so a turn is seen; it hears the flying keys, the others do not unless Settings, Display, Cinematic views is *Steer*). Three more come by themselves and the key does not reach them: `launch` (from under the keels and ahead, for 4 seconds, as the tug lets a gnat go), `wreck` (slowly round the tug for 4 seconds as it breaks up) and `dock` (from behind, above and to the left, for as long as the tug stays docked). `hero` also shows the tug for 4 seconds as it comes out of the drive. A flown craft has two views of its own, the same for the hornet and the maul: `craft_chase` (behind it, late; shown for 4 seconds as the craft leaves its bay and as it is taken back in) and `craft_side` (slowly round it). No shot begins while a ship of a hostile fleet is within the radar's reach, and Settings, Display, Automatic shots turns them all off. The file also gives where the lance's beam starts (`muzzle`) and the three bells' throats (`glow`, as bright as the throttle), for the glow and the beams that are drawn later. The views are in the tug's own units (24 to a metre); `tests/long_ebb_cinematic_test.cpp` reads the file, goes through the cycle, keeps every camera outside the hulls and has a picture of each view, written to the folder in `EBB_CINEMATIC_SHOTS`. The views move smoothly and evenly between the fight's frames (15 a second), on a steady clock about a frame (some 80 milliseconds) late, and are drawn at the display's rate between the ticks; the cockpit is as it was. When a view comes up its name (`BOW`, `STERN`, `HERO`, `CHASE`, `DOCKING`, `LAUNCH`, `WRECK`, `CRAFT CHASE`, `CRAFT SIDE`) is flashed in the top right corner for 5 seconds, the one thing drawn over the picture; the pause and Settings stop its time, and returning from them does not show it again.

**The blaster turret.** `Space` goes from the cockpit to the turret (the whole screen, its own aim, the tug holding its
course). Its barrels are the first and second sockets of each side of the lance's bay (`turret` of `rules/ship.json`,
`sockets`): a working part there is a working barrel. `Return` fires them two at a time; a barrel holds three shots, none as a fight begins, and takes one back
every eighth beat. A bolt does 20, with the sound of the blasters, and flies 31 frames, some 3750 units
(`cannon_life_extra` of `rules/fight.json`); the sight's box shows within 2400 (`turret_sight_range`). The turret has the
chosen target's red corners and edge arrow, `T` chooses the next target, the radar is at the bottom, and `G` lets a gnat go
at the target (`turret_guided_launch`): the gnat leaves the tug and the view stays the turret's. What the tug says (a
treaty, a refusal) is put up at the foot of the view. There is no target display there. No hull of the three fleets turns a
small bolt aside (`armour_hull`), so the turret's bolts and the fighter's blasters wear every ship down.

**The Gunner.** With a working Gunner in the eyes (`mind` of the turret in `rules/ship.json`), the turret fights by
itself while you are not in it: from the cockpit, from the cabin's windows and from a hornet or a maul (the engine room
holds the fight still). It fires only once a fight has begun, never at a ship that is not of the fleet that fights, and not
at missiles or craft. It takes your chosen target if it can reach it, else the nearest ship that can move. It is a poor
shot beside you: it reaches 3000, turns its aim slowly, is off by up to 3 degrees, waits a second on a new target and
fires one pair of bolts for every 24 frames (the `gunner_` numbers of `rules/fight_world.json`), by the turret's own
barrels and their shots; fewer barrels fire fewer bolts, and with none it is silent. The console says "The Gunner is
firing." the first time in a fight. Alone it destroys no ship of the three fleets in three minutes
(`tests/long_ebb_gunner_test.cpp`, `EBB_GUNNER_REPORT`).

**A hornet you leave** is on its own unless a working Wingman is fitted: it flies on at the throttle you left it with
(at 0 its engine stops it), the leash turns it back when it strays too far, and it does not fire; turn the view to it to
fly it again. A maul flies on as before. With the Wingman, a hornet it has nothing to fight with keeps a place by the tug
(`craft_station` of `rules/fight_world.json`, 1100 from its middle), going with it and keeping the way it pointed.

**The Wingman.** With a working Wingman in the eyes (`mind` of the fighter in `rules/ship.json`), a hornet you have
launched fights by itself while you are not flying it. It never launches one. With a target chosen it attacks that ship;
with none it attacks a ship that can move and comes within 4000 of the tug, and with nothing to attack it keeps its place
by the tug. It flies and fires only once a fight has begun, never at missiles, and breaks off before it would run into a
ship. It is a poor pilot beside you: slower than the hornet can go, off by up to 3 degrees, a pair of bolts every 18
frames (the `wingman_` numbers of `rules/fight_world.json`). Take the hornet back by turning the view to it; the recall
works as ever. The console says "The Wingman is flying the Hornet." the first time in a fight. Alone it destroys no ship of the
three fleets in three minutes (`tests/long_ebb_wingman_test.cpp`, `EBB_WINGMAN_REPORT`).

**The Wingman holds the tug.** While you fly a hornet, a working Wingman also has the tug, which would else coast with
its engines idle. Only then: not from the cockpit or its windows, the turret or a maul, not before a fight has begun,
and not with no working cell stack. It steps out of the way of a ship that would run into her (a hammer above all),
weaves while bolts come near, in a loop about the place you left her with the engines and the thrusters, and otherwise
brings her to rest near that place. It never fires. It is a poor pilot beside you: half a second late, a slower turn,
and no better engines than yours. It is worth a great deal against the hammer's fleet, whose heavy bolts come from far
off, and next to nothing against skiffs or a pair of sparks close in, whose bolts are too quick for so long a hull to
get out from under. The Wingman is a part like any other: hits can break it, and the tug then coasts on at whatever
speed she had. The moment you take the view back, your throttle, flight assist and thrusters apply as you set them; the
tug itself is where and as the Wingman left her, perhaps turned away and still moving. The Gunner goes on firing
meanwhile. The console says "The Wingman has the tug." the first time in a fight. The numbers are `wingman_tug_` in
`rules/fight_world.json` (`wingman_tug_look` 0 turns it off); `tests/long_ebb_wingman_tug_test.cpp` measures what it is
worth (`EBB_WINGMAN_TUG_REPORT`).

**The wager for the Wingman.** At Shepherd the Sesh wager a Wingman against a fight with three skiffs ("Wager me a
Wingman."), whatever has been done about the wake line, though not while a Wingman is aboard, nor while the gauntlet or
this wager waits. It is met as the gauntlet is: on each leg, attacking, until it is won; the toll or a bluff only puts it
off. Winning it puts a Wingman aboard (the console says so) and wrongs no one. No other fight gives one. A tug that has
lost its Wingman may wager again. The skiffs count for the Orrow's bounty as the gauntlet's do.

**Where a blow struck.** A hit that does harm shows where it struck: a flash and sparks at the place (warm for what
your lance, missiles and craft do to a ship, cool where its shields took it, grey where its armour turned the bolt aside,
red for what is done to the tug and its craft, pale blue where the tug's shields took it), seen from the cockpit and from
a craft that looks back at the tug. When a hit harms the tug's hull the view from the cockpit breaks into a moment of
static (longer for a heavier blow; the cabin's box counts in full, the rest of the hull a quarter as much), and nothing
stays on the window after it. Bolts, missiles, rays and beams also shake the picture by their damage (up to a 120-point blow) and
push the tug a little. The flashes and the static can be turned off in the Settings, Display, Hit effects. The pack's numbers
are `hit_effects`, `hit_shake` and `hit_nudge` in `rules/fight_world.json` and the looks are in `rules/fight_effects.json`
(see [docs/modding/experimental/fight-world.md](../../docs/modding/experimental/fight-world.md#what-a-blow-shows)); the
looks are drawn shapes in palette entries with the sprites of `pictures/hit_effects.png` over them: each look names the
strip meant for it as its `picture`.

**A ship destroyed.** A ship that is destroyed ends as it would where there is no air: a white flash gone in a fifth
of a second, a thin shell of gas that runs out and thins away, pieces of its hull that fly off in straight lines,
turning, and do not slow down, a few glowing pieces that cool from white to a dull red, and sparks. A hammer's hull
flashes in three places before it goes, and its burst is the largest and the longest (2.8 s; a kite's 2.1 s, a skiff's
1.7 s). All of it goes on with the velocity the ship had. It is `destroyed` in `rules/fight_effects.json`
([what each number is](../../docs/modding/experimental/fight-world.md#what-a-destroyed-body-shows)), and the pieces are
strips of `pictures/hit_effects.png` (`tools/pictures.md`, "The pieces of a destroyed ship"). It is only drawn: the
fight goes as it did.

**Particles in flight.** With lights and particles on, every ship leaves a faint trail of its people's own as it burns
(the tug's blue, a kite's violet, a hammer's embers, a skiff's mist) from the whole width of each nozzle, a harmed hull leaks vapour and spits sparks from
its cables, more of both the worse it is, and blows and blasts throw sparks and small pieces that hulls hide, in place
of the dots and lines they are drawn with otherwise. The flashes and the painted pieces of a wreck pass behind the
ships in front of them. The emitters are in `content/model_looks.json`, the kinds in
`content/particles.json`, and which kinds a blow or a blast lets off in `rules/fight_effects.json` (`particles`; see
[Particles in flight](../../docs/modding/experimental/lighting.md#particles-in-flight)). They are only drawn.

**Meeting a fleet.** The tug meets fleets by the program's flow for a journey (the rule `journey_meetings` in
`game.json`; [Meetings on a journey](../../docs/modding/experimental/packs.md#meetings-on-a-journey)):

1. A journey is cut into legs of 60 units (`leg_length` in `encounters.json`). After each leg but the last, one in
   three (`meet_one_in`) meets a fleet.
2. The species is picked by the table in `encounters.json` (Sesh four in eight, Orrow two, Vellid one, the nearest
   home within 60 for the last pick); a people with a treaty, or one that never travels (the Warden), is not met. The
   Lua adds only the gauntlet and the wager (always the Sesh), a people that set out to find the tug, and the size of
   the fleet (small before day 20).
3. Whether the fleet attacks is decided once, by its `attacks` rule in `species.json`: the Vellid never; the Orrow when
   their grievance (`standing`) is 14 or more (a new game starts them at 16, so they attack from the first day until the grievance is mended); the Sesh when it is 6 or more and a coin says so. The Sesh of the
   gauntlet and the wager always attack.
4. The tug stays in the drive: the drive view stays up with the stars rushing, the fleet's line is up ("An Orrow
   patrol runs beside you. Press O to hail it."), the klaxon sounds once a second, and the target's display shows one
   of the fleet's ships turning, as in Hyperspeed. The tug is not flown; the chart, the pause menu and the save keys
   answer.
5. O (or the gamepad's right shoulder button) hails the fleet, by radio and for nothing (the hail buoys are the probe's, on P). A fleet that decided not to
   attack answers, the tug drops out of the drive and the talk decides: a fight (the talk ends with `ebb:attack`) or
   the next leg, in the drive again. A fleet that decided to attack ignores the hail ("No reply to the hail."), and
   so does one with no talk: the tug stays in the drive, nothing is spent and the meeting goes on, except that the
   Sesh of the gauntlet and the wager answer, their talks being the gauntlet's and the wager's. So an Orrow patrol met
   while their grievance is 14 or more cannot be talked to from the tug; their feud is spoken of at Anvil. The chart
   opens in the meeting but refuses every journey ("A fleet is near.").
6. Ten seconds (`meeting_seconds`) after the meeting began, whatever was done in it, a fleet that does not attack lets
   the tug go (it never left the drive: the drive view goes on for the legs that are left, and then the tug
   arrives); one that attacks opens its fight, an ambush, the tug dropping out of the drive into it with the fleet in
   view. The ten seconds stand still only while the pause menu is open: with the chart, the Settings or a save dialog
   over the meeting they run on, and the fleet's let-go or ambush comes as that screen is left. Away from a meeting, O at a system calls the people there at once, as the probe's talk does, with no buoy;
   P is the probe, which spends a buoy and brings up the system's page.

A talk on the translator is a remote call, not a meeting in person. At a system the call is from the tug to the people's hall
(the Vellid's lectern, the Orrow's anvil, the Sesh's shepherd), and goods are traded in it. A fleet met on a journey
calls from its own ship, and the talk is held over that ship from inside (`scenes/2d/vellid_ship`, `orrow_ship`,
`sesh_ship`, the conversations' `ship_terrain`); no goods are traded on such a call, and the entries that offer a trade
are not shown.

A call fills the screen: a thin bezel with the caller's name and a signal light, the speaker, and what is said as
captions, two lines at a time, in the people's own lettering. Return, Space, a click, the right arrow, Page Down, the
wheel or a gamepad's south button turns the page, and the left arrow or Page Up goes back. The replies come under the
last page. The **Review** button (or R, or a gamepad's west button) lists what has been said and answered in this talk;
the same, or Escape, closes it ([the conversation's layout](../../docs/modding/experimental/layouts-talk.md#captions)).

The speaker on the translator (the Warden, the Vellid keeper, the Orrow smith, the Sesh rider) is a sprite: it plays
the frames of its figure with the jaw open while a node's words come up, for a time the
words' length gives (70 ticks and 4 for each letter, at most 20 seconds), and rests on its standing frame, breathing and looking about, while the
player chooses. Its frames are the rendered ones of `sprites/<speaker>.png`, cut by `sprites/<speaker>.json` into the
tags `talk` and `idle`; `scenes/2d/<speaker>.json` puts it where it stands on its hall or its ship
([pictures](tools/pictures.md), [sprites](../../docs/modding/experimental/sprites.md)). Each frame is shown as long as
the speaker's old loop showed it (the Warden excepted, below), so it moves at the pace it did. The frames no talk plays yet (the Vellid's
affront, the Orrow's wronged look and the Sesh's sulk) stay in the sheets.

The Warden's two tags are turns of their own ([pictures](tools/pictures.md#the-warden-toolswarden_body)): silent, it breathes,
blinks, glances about and looks to the window; speaking, its jaw opens and shuts at the pace of speech and its head turns. It is seen from near, at the size it has as it walks about the bridge: as tall as the pilots.

To look at the game without a window:

    starspeed --data games/long_ebb --keys key:return --shot chart.png --save-dir /tmp/saves --settings /tmp/settings.json

## Checking it

    starspeed-pack check games/long_ebb
    python3 tools/check_ledger.py

The first reads every file as the game reads it; the second compares every picture, model and sound with
`ASSETS.toml` (and the area ledgers with their files). The unit tests (`games/long_ebb/tests/`) run the first and
the provenance part of the second, and start the game headless to its menu and its chart.

## Licences

Everything in this directory that is not program code (words, numbers and tables, pictures, models, fonts, sounds,
music, and the stroke, note and colour data the scripts read) is dedicated to the public domain under CC0 1.0: see
`LICENSE`. Some files are not: the SoundFont `music/ebb.sf2`, whose General MIDI instruments are cut down by
`tools/gm_bank.py` from MuseScore's "MS Basic" bank (after FluidR3Mono and FluidR3, by Frank Wen, Michael Cowgill and
S. Christian Collins) and keep its MIT licence; its notices are in `LICENSE-MS-BASIC.md`, which goes with every copy,
and `LICENSE` says what was changed. The recordings of the composed pieces (`audio/*_gm.ogg`) are their General MIDI
files played on MS Basic's samples and are under the same MIT licence and notices. The pieces themselves (the
MT-32 and General MIDI files, `music/*_mt32.mid` and `music/*_gm.mid`) are original music written for this game
(see [the composed music](tools/audio.md#the-composed-music)) and are CC0 1.0 like the rest. The C++ module, its tests and the Python scripts have the repository's licence. Every other file is written
by hand or made by a script of `tools/` from numbers in that script (the letters are drawn from the game's own
stroke lists, and their soft edges are computed from them: no typeface is used, so there is no font licence to
record), but for some of the sound effects, which layer short stretches of field recordings under synthesis: their
authors dedicated them to the public domain (CC0 1.0; they are of the FSD50K set of Freesound recordings), and
`tools/audio.md` lists which recordings are in which effects. `ASSETS.toml` is the provenance ledger of the **art and
the audio**: each picture, scene, font atlas, model, texture, sound and piece of music with the script that made it (or
`hand-written`), the command that makes it again, its SHA-256 and its licence, and over a sound that layers
recordings a `# recording:` line naming each, with its author. Nothing else is in it: tests, tools,
documents, layouts, rules, words and scripts are neither listed nor hashed, so editing one of them does not make the
ledger stale. Which files are art or audio is one table, `tools/art_and_audio.toml` (a directory and the extensions of
its art): `pictures/`, `scenes/2d/`, `sprites/` and `fonts/` `*.png`, `models/*.glb`, `textures/*.png`, `audio/*.wav` and `*.ogg`, `music/*.mid` and `*.sf2`. The
ledger's scripts and the unit test read that table, and a file of a new kind of art is added there.

## Rebuilding the files

Scripts of `tools/` make the fonts, pictures, models, sounds and music, from this directory:

| Files | How | Notes |
|---|---|---|
| `models/*.glb`, `content/ships.json` | `blender --background --factory-startup --python tools/ships.py` | [models](tools/models.md) |
| `models/<place>_station.glb` (Lectern, Anvil, Shepherd), `content/stations.json` | `python3 tools/bodies3d.py .` (the shapes: `tools/stations.py`) | [the three stations](tools/stations.md): one a people, each larger than the ark, with hit boxes and a tug bay |
| `pictures/` (with `pictures/systems/`, the seven places of the system page), `scenes/2d/`, `sprites/`, `fonts/` | `python3 tools/font.py fonts`, then Blender (`rooms.py`, `icons.py`), `pictures.py` (which runs `speaker_sprites.py` for the speakers' sprites; `python3 tools/speaker_sprites.py .` writes them alone from the sheets there are), `sheets.py` | [pictures](tools/pictures.md) |
| `textures/` | `blender --background --factory-startup --python tools/plates.py -- tools/build/plates && python3 tools/textures.py tools/build/plates .`; the round ones: `python3 tools/round_textures.py .`; Anvil's station's: `python3 tools/forge_textures.py .` | [surfaces](tools/textures.md); which model wears what is in `content/model_looks.json`, by hand |
| `audio/*.wav`, `audio/*.flac`, `music/*` | `tools/sfx_design/ship.py` (from a render of `tools/sfx_design/project.json`), `tools/gm_bank.py` (from MuseScore's `MS Basic.sf3`, with `tools/bank.py`'s Ebb instruments) | [sound](tools/audio.md), [the effects' design](tools/sfx_design/README.md) |
| `music/*_mt32.mid`, `music/*_gm.mid`, `audio/*_gm.ogg` | `python3 tools/music_import.py` (from the pieces' working folders, outside the repository) | [the composed music](tools/audio.md#the-composed-music) |
| `dialog/`, `words/` | by hand, checked by `tools/check_words.py` | [words](tools/words.md) |
| `cues.json` | by hand, or in the studio's Sounds workspace | below |
| `ledger/*.toml` | the area's `*_ledger.py` or `check_ledger_audio.py --update` | |
| `ASSETS.toml` | `python3 tools/assets_ledger.py` | the art and audio only: `tools/art_and_audio.toml` |

After a change to a picture, model or sound, run the area's ledger script, then `python3 tools/assets_ledger.py`, and
check with `python3 tools/check_ledger.py`. A change to anything else (a test, a script, a document, a layout, a rules
or a words file) needs no run of `assets_ledger.py`. `starspeed-pack check games/long_ebb --provenance
games/long_ebb/ASSETS.toml` is not the check for this game: it asks for every file of the directory to be listed,
and the ledger lists the art and audio only.
The ship models' colours are entries of the shared palette: `python3 tools/colours.py` sets them, and `--check`
(which `tools/check_models.py` runs) tests it.

## The sounds' names

The sound notes name each effect for what it is, and the program's screens ask for a sound by their own names, which
`cues.json` has:

| Sound file | Name in the notes | Name in `cues.json` |
|---|---|---|
| `title_mt32.mid`, `title_gm.ogg`, `title_gm.mid` | `music.title` | the same (the title theme: on the MT-32, then the recording, then on the bank) |
| `talk_<people>_mt32.mid`, `talk_<people>_gm.ogg`, `talk_<people>_gm.mid` | `music.talk.<people>` | the same: a talk's tune is `music.talk.` and the speaker's name; the talk asks for it by the number of the people's `talk_tune` (242 to 245) |
| (none) | | `control.silence` (the number 240), which fades the tune out as a talk is left |
| `ending_wintering_*`, `ending_cast_off_*`, `ending_fair_wind_*` (the same three files each) | `music.ending.outcome_1`, `_2`, `_3` | the same (the ending's three outcomes, each played once) |
| `flight_<stage>_*` (the same three files each) | `music.flight.<stage>` | the same: the cockpit's tune while no fight is on, by the stage of the run: `early` (days 0 to 15, nothing drowned), `middle` (16 to 29, Lowwater gone) and `late` (from 30, Margin gone too) |
| `fight_<stage>_*` (the same three files each) | `music.fight.<stage>` | the same: the cockpit's tune while a fight is on, by the same stages |
| `lance.wav` | `effect.fight.lance` | `effect.cockpit.main_gun` |
| `explosion.wav` | `effect.fight.explosion` | `effect.cockpit.explosion` |
| `hit_taken.wav` | `effect.cockpit.hit` | the same (a blow on the tug) |
| `system_damaged.wav` | `effect.cockpit.system_damaged` | the same (a part lost to a blow) |
| `blaster.wav` | `effect.fight.blaster` | the same: the fight asks for it by the number 3 (a craft's blasters) |
| `bump.wav`, `bump_heavy.wav` | `effect.fight.bump`, `effect.fight.bump_heavy` | the same: the fight asks for them by the numbers 10 and 15 (two hulls bumping, and bumping hard) |
| `klaxon.wav` | `effect.cockpit.klaxon` | the same (the alarm of a fleet near in the drive) |
| `launch.wav`, `menu_confirm.wav` | `effect.cockpit.launch`, `effect.ui.confirm` | the same |
| `drive_run.wav`, `drive_spin_up.wav`, `drive_loop.wav`, `drive_spin_down.wav` | `effect.drive.run`, `effect.drive.spin_up`, `effect.drive.loop`, `effect.drive.spin_down` | the same (see *The drive* in the [sound notes](tools/audio.md)) |
| `gun_ready.wav`, `ship_engines_start.wav`, `ship_hum.wav`, `craft_engines_start.wav`, `craft_hum.wav`, `drive_slowing.wav`, `pass_by.wav` | the program's names | `effect.cockpit.gun_ready`, `.ship_engines_start`, `.ship_hum`, `.craft_engines_start`, `.craft_hum`, `.drive_slowing`, `.pass_by` |
| `pod_rush.wav`, `engine_room_open.wav`, `chart_mine.wav` | the program's names | `effect.pod.rush`, `effect.engine_room.open`, `effect.chart.mine` |
| `bay_arrival.wav`, `bay_doors.wav`, `bay_doors_open.wav`, `bay_turn.wav` | the program's names | `effect.bay.arrival`, `effect.bay.doors`, `effect.bay.doors_open`, `effect.bay.turn` |
| `ui_refused.wav`, `menu_departure.wav` | the program's names | `effect.ui.refused`, `effect.menu.departure` |
| `hit_given.wav`, `hail.wav`, `deal.wav`, `menu_move.wav` | `effect.fight.hit_given`, `effect.fight.hail`, `effect.trade.deal`, `effect.ui.move` | the same: the program has no name for these, so the game's own code and script ask for them |
| `amb_cockpit.flac`, `amb_engine_room.flac`, `amb_bay.flac` | `amb_cockpit`, `amb_engine_room`, `amb_bay` | `ambience.cabin`, `ambience.engine_room`, `ambience.bay`: the background sounds of places, played where `"places"` says (see [the sound notes](tools/audio.md#the-background-sounds-of-places)) |

`numbers` in `cues.json` are the program's own sound numbers (3 a craft's blasters, 5 launch, 6 main gun, 9 explosion, 10 a
bump and 15 a heavy bump, which are all this game's fights send those two numbers for).
