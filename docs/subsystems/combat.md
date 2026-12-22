# Combat

How ships fight: what is in space, what a shot does, how the enemy species decide what to do, what the cockpit
shows. The rules below are the original's, for every species of both games. The first two species are described in
full; the others in a line each, with the details in each species' class header (`games/originals/combat`).

## What is in space

A fixed table of 30 objects. The first two are the player's own (the ship, and a second one riding
on it). Everything else is created as the fight goes on: ships, the parts that ride on them, shots,
sparks and explosions. An object is free when its state is zero.

An object's state is two bytes. The low byte is its kind: 1 a shot from the player's cannon, 2 a shot,
3 a missile, 5 a ship, 7 a part that rides on a ship. The high byte is whose it is: 1 for the player,
2 and up for the enemy species (the species' number); the top bit means it is being destroyed. A ship's
part keeps the ship's angles and sits at a fixed offset from it, turned with it.

Each object has a position (and where it was a frame ago), three angles, a speed, how much more
turning it was asked for and how fast it may turn, a lifetime, a gun delay, a collision radius, the
damage it has taken, what it does when it hits, and its hull.

## One frame

1. Everything moves along its heading by `speed x frame length / 32` (see flight). Parts follow
   their ship.
2. Each object decides: a shot looks for what it hit; an enemy ship runs its species' rules; an object
   that is being destroyed counts down its explosion.
3. Each object then turns toward what it was asked, by at most its turn rate, divided over the
   frame.

## Hits

A shot hits what is on its path if two tests pass: the paths of the two objects this frame overlap
when grown by their radii, and the shot (a point as big as its radius plus half the distance it
travelled) is inside one of the target's collision boxes. Each model has a short list of boxes in the
model's own frame. Hits on the player are checked against a smaller player radius when the shot is
an enemy's.

On a hit:

- the shot's life is cut to one frame;
- the target takes the shot's damage; when twice its hull is reached it is destroyed: an explosion
  object replaces it, its parts go, and the score goes up by twice its hull;
- a player's cannon bolt that does not destroy a ship either turns into a spark (if the ship's hull is
  under 201) or is shrugged off (the damage is taken back). **The cannon cannot hurt a ship of 201 or
  more hull** (the Broodmasters' cruisers and battleships).

- a hit on the player rolls a random number against the shield on that side, and if it gets through
  adds to the ship's damage.

## The player's cannon

Fires a bolt (speed 400, damage 20) from 30 units either side of the place it is fired from, aimed to
cross the line of fire up to 800 units ahead. A bolt lives five frames, so about 250 units. It is the
blaster turret's gun (see "The blaster turret"): the original fires it from the turret only.

## The player's weapons

Three kinds of craft are launched from the ship's missile chassis (the manual calls them the
kamikaze, the guided missile and the fighter), from a table in the program's data segment, and
there is a main gun. In the original the launch keys are K, G and F.

| Type | What | Damage | Speed | Guided |
|---|---|---|---|---|
| 0 | kamikaze | 400 | 100 | no: you fly it |
| 1 | guided missile | 100 | 100 | yes: turns toward its target by up to 0x3000 a frame |
| 2 | fighter | 0 | 200 | no: you fly it; its damage is done by its blasters |

(The manual's damage ratings agree: 6.3 for a kamikaze, 1.6 for a guided missile; a kamikaze is half
as fast as a fighter.)

A missile is a ship-sized object (radius 25) that hangs under the ship (50 units for the homing one,
`80 + 5 x move ticks` for the others), takes the ship's heading, effectively never times out and lives until it
hits something. Types 0 and 2 (the kamikaze and the fighter) count as unguided: at most four can be in flight, and a fifth launch is
refused. The cockpit also keeps a list of every missile in flight (up to 20). Both lists lose a
missile when it is removed. A homing missile needs a target and is lost with it.

The main gun fires one bolt of 150 damage (more with ship upgrades) at speed 300 from 100 units ahead
of the ship; it lives four frames. Firing it alarms the enemy ships: they may swerve in that frame and
stay alarmed for three frames. The cannon and the missiles do not alarm them.

Launching a kamikaze or a fighter hands the controls to it (see "Flying a kamikaze or a fighter").

## The Broodmasters

Four kinds of ship (the manual's patrol ship, light cruiser, cruiser and battleship), each with its own hull, speed, turn rate and number of guns (1, 2, 4 or 6):

| Kind | Hull | Top speed | Turn rate | Guns |
|---|---|---|---|---|
| 0 | 100 | 50 | 4096 | 1 |
| 1 | 200 | 40 | 3072 | 2 |
| 2 | 400 | 30 | 2048 | 4 |
| 3 | 800 | 20 | 1024 | 6 |

(The tables come from the user's program file.) A ship is made with a part riding on its nose.

Each frame a ship aims at the player. If it is within 2000 units and the player is within about
15 degrees of dead ahead (both ways), it stops, and when its guns are ready fires all of them at once:
shots of speed 200 that live 28 frames, doing 64 damage (kind 0) or 64 to 191 (the others). Otherwise
it turns toward the player and goes full speed. It swerves only in the frame the player fires the main gun, and stops dodging three frames
after the last shot (see the main gun below).

The Broodmasters have two model files: the single-ship fights use the second, the fleet fights the first.

### The carrier and its turrets

The fleet fights (levels 0 and 1) start with a carrier at (0, 6000, 0): hull 1000, radius 1152, it
does not move but turns toward the player (at most 0x400 a frame). Six turrets ride on it (hull 1,
radius 24, each spinning on its own axis at its own rate and sitting at its own offset; the tables are
in the program's data segment). When the player is within 2000
units of its surface and its guns are ready (every ten frames) it fires four shots at once, speed 200,
life six frames, damage 64 to 191, aimed at the player.

A turret looks for the player's missiles and cannon-class shots (an object of kind 2 or 3 owned by the
player). It can reach what is within `0x46 x 16` units plus both radii and in the half of space in
front of its line of sight (the turret's own heading and pitch, which spin). It looks only on some beats
of a slow clock (one beat about every sixteen move-ticks, every fourth beat for a new target; a target
it already has is checked on beats, odd or even, that a random draw matches). When it has one, a quarter of
the time it does 25 damage to it, and the target is destroyed at twice its hull: a damaging missile
(hull 1) in one hit, a fighter (hull 25) in two. A turret destroyed in a fight, or a dying one, clears its
light on the carrier.

The two levels: 0 has the carrier and a kind 3 ship at (2000, -4000 or -2000, 0) (a game variable
decides which), 1 the carrier and a kind 2 ship at (2000, -4000, 0).

### The object table is full

When all thirty slots are in use, a new object is given the last slot again, uncleared, so it overwrites
what was there field by field. The rules keep this (a fight with a carrier fills the table).

## The Cicisbeo (the second species)

Three kinds of ship and a mothership, with no data tables: the numbers are in the original's code.
Every enemy species is the same shape: a `dos_enemy_species` (`world.h`), whose flat world's rules
(`dos_species`) have a set-up per level and a decision per object; the turrets are shared (see the
Broodmasters'). What the campaign and the hooks see of a species is `enemy_species`
(`enemy_species.h`): its number and its rules for each world it flies.

| Kind | What | Hull | Speed | Turn rate | Radius |
|---|---|---|---|---|---|
| 3 | bird (fighter) | 50 | 90 | 0x2000 | 52 |
| 4 | monitor, two turrets (reach 480) | 200 | 40 | 0xC00 | 168 |
| 6 | mothership, two turrets (reach 1600) | 750 | 0 | 0 | 768 |

- **Bird.** Goes full speed at the player, turning toward it. When it is within 0x2FFF of dead ahead
  (both ways) and has come right up against the player's ship (the gap between surfaces, plus 512,
  is no more than the player's sight of 250: it is inside the ship's hull) it breaks away instead
  (a quarter turn one way, an eighth the other) and stays in that mode until it is
  more than 1500 away. Within 600 units and 0x500 of lined up it fires a bolt, speed 400, damage 10,
  every half frame-length. The bolt is a kind 1 object (like the player's own), model 17.
- **Monitor.** Turns toward the player; close (under 2000) and facing it, it swings a quarter turn to
  one side so as to circle. Every ten frame-lengths, in range, it fires a homing shot (speed 200,
  turns up to 0x7FFF a frame, 64 to 127 damage, lives sixteen frames). While the player fires the main
  gun it dives or climbs instead of following (the same rule as the Broodmasters').
- **Mothership.** Does nothing but keep its lights and weapon count right: while its second turret
  stands the cannon cannot hurt it, and the lights go out with the turrets.
- **The set-ups.** Levels 0 and 1: the mothership at (0, 6000, 0), a monitor at (-6000, 0, 0) and one at
  (6000, 0, 0), and three birds. Levels 2 and 3: one monitor at (0, 6000, 0) and three birds.

### Running away

From level 2, a ship that has taken more than its hull in damage (but is not yet destroyed) turns about
and runs. The first time any ship does, the fight changes state: the enemy are retreating (`phase` 3, the
original's fight state), the score at that moment is kept (the reward is worked out from it), and when a
runner is more than 4000 units away it is taken out of the fight. While the enemy is retreating the
fighters stop hunting: each keeps off the player and falls in behind the first ship, a little further
back for each place in the object table, slowing to that ship's speed once close. The fight ends as
usual when none of the species is left, and the screen says the enemy has retreated. Before the
fight proper (phases 0 and 1, below) enemy ships do not act.

## The approach (phases 0 and 1)

A fight met in flight does not start with shooting. In phase 0 nobody has fired. Each frame
(`world::approach_step`), if the player has a ship picked out and the ship has power, the enemy puts up
its warning and phase 1 begins, with five seconds of frames to count down; when it
runs out the enemy says so and the fight (phase 2) begins. If the power fails during
the countdown, the phase falls back to 0. Picking or firing any weapon in phase 0 or 1
(`world::weapon_chosen`) opens hostilities at once. Two things forbid fighting instead: a treaty with the
species, and the species the original calls the Dignee (species 13), which never fights; the player is told so
and the weapon is not used. The lines come from the game's own data (the manifest's `combat.messages`).

The practice fights (the first menu's practice combat, `--fight`) start in phase 2, as the original's own
practice fights do; `--approach` starts one in phase 0 instead. In a game, arriving at a system with a species in
sight starts the approach, and the treaty is the one in the species' record.

## The player's ship and what hits do to it

The rest of the program holds the ship through `combat::ship_model` (`combat/ship_model.h`), which answers what the
fittings give, what a hit does, what a demand takes and what a talk takes or restores. `original_ship_model` holds
the ship described below and answers by its routines unchanged (same results, same random draws in the same order;
`systems()` gives the ship itself to what reads it by place: the engine room, the cockpit's lights and the saved game of
an original). `declared_ship_model` holds a ship of a game's own shape (`rules/ship.json`, see the
[pack notes](../modding/experimental/packs.md#the-ship)) and asks the game's `ship_rules` service for the arithmetic. The
campaign's ship subsystem owns the player's ship and the new one an escape pod brings; the cockpit holds a copy
(`ship_holder`) and gives it back when the fight ends. The engine room, the cockpit's lights and its dark bars, the
turret's barrels and the saved game of an original are of the original games' ship only for now: a ship of another shape
has none of them.

The ship is a set of fitted items in five groups (`combat::ship_systems`), kept as the original keeps
them: for each group what is fitted, what is working (an item needs the things it hangs on; clean-up
clears the rest), and when each item was last hit; eleven counts of items by kind; three rows of spare
parts in the hold; and a reserve of armour. A new ship's fitting and the table that says which group a
hit goes to are read from the game's data (the manifest's `ship.new_fitting` and `ship.damage_picks`);
the counts and the armour a new ship starts with are in the original's code.

A hit that gets past the shields (`world::hit_player` works the shields out from the working items:
`ship_systems::shield_front` and `shield_back`) adds up damage; each time it passes one damage unit a
`player_hit` event gives the number of units, and `ship_systems::damage` breaks that many things, one
point each. A group is picked at random from the table; each group has its own rule for which item goes
first (the group with the most items attached, the main items before the smaller ones...). Damage that
the group cannot take goes to the armour reserve and then to the spares in the hold, at random; what is
still left is lost. The original has no death by damage: a ship stripped of everything simply has
nothing more to lose; a ship is given up only in the escape pod, which takes the player home to a new one.

What the fittings give in a fight is worked out by `main_gun_delay` (how long between main-gun shots, in
the original's timer ticks: shorter for each working item of the gun group), `main_gun_damage` (a base, more for a damage item and for each working
item of the fourth group) and `power_capacity` (the power gauge; with nothing to supply it the ship has no
power and cannot even be warned off, see the approach). The ship's top speed in a fight is what its engines
give (`power_capacity`). A game with a ship of its own shape may also say how far the radar sees with the fittings
(`ship_rules::radar_reach`, a percent of the radar's usual range, 100 when the game does not say): the radar's field
then shows that much more, a mark nearer the middle by as much, and a thing is out of sight past the longer range.

When an enemy has made a demand (the species that ask for components: the original
counts it up), the player can answer with `J` (jettison): `world::surrender` ends the fight (the enemy
leave, phase 4) and `ship_systems::jettison` gives up that many things, spares first and then fitted
items, with a different spread over the groups. With nothing demanded the key does nothing but say so.

Two species hit the ship's systems directly. The Didin beam, while it rests on the player, does one point
of damage every few frames (`systems_hit`: the same routine as a hit, and it counts towards the
salvage). A Balath ship rams: it is destroyed and breaks one place on the ship's panels
(`ship_systems::break_panel`): one of eight places, picked at random with a few tries that skip the ones
already broken, and the item fitted there is taken out of the ship (but not out of the count of items,
as in the original).

## The end of a fight and the salvage

The end is announced once (`world::finish`; the original's `over` flag): when the leader (a
carrier or mothership) is destroyed (the cockpit says the aliens surrender), or when the last enemy
ship goes, either destroyed or having run (the cockpit says which; the ship that runs is removed before the
phase turns to 3, as in the original). The fight's phase then
goes back to 0. Then the wreckage is salvaged: the score (what the destroyed ships were worth, or the
score at the moment the enemy began to run, in phase 3) divided by 100 is the most pieces there can be; a
random number below that, plus half of the damage the player's ship's systems took (`world::absorbed`),
makes the number of pieces, and each piece is one of the species' eight possible items (a table in the
program, eight bytes a species; 0xFF is nothing) picked at random. Each lands in the ship's spares
(`ship_systems::add_spare`; seventeen items, each with its own place among the spares), and what is picked
up or lost in a fight reaches the hold. The ship is kept from one fight to the next.

A won fight is also recorded as the original records it (`campaign::win_fight`): beating a base fills
the spindrive's fuel and takes the system, then the species' counters of fights go up and each cluster's
species take stock of it. Hyperspeed keeps two kinds of base from being taken
(`campaign::spares_beaten_base`), changes the mark of a system it does take, and may land the Trajans
there once the fight is over.

## The sight

`world::in_sight()` finds what the player's ship is pointing at: the nearest object that is not
the player's side, not a shot and not a fixed part, within 0x1000 (about 22 degrees) of the ship's
heading and of its pitch, with its distance and its distance less its own radius (the gap; a
negative gap reads as a huge unsigned number, so a target closer than its own size shows no box).
The cockpit draws the sight from it: four ticks round the middle of the view, or, when the gap is
inside the guns' range (2400), a box that shows on every other game frame. The chosen target gets a
17 x 11 bracket (cut from a picture of the cockpit's set) centred on where `flight::project_point`
puts it: the point through the camera matrix, divided by its depth (doubled, for the screen's tall
pixels), clipped to the window.

### How long a frame is

The original times each frame against its 60 Hz clock and never lets one run shorter than 4 ticks
(`flight::measure_frame`). Two numbers come of it: the frame's length in ticks (what movement,
acceleration, the guns' charge and the target's spin go by: `environment::move_ticks`) and the frames
in a second, `(ticks / 2 + 60) / ticks` (what the AI's timers, the turn a frame allows and the stars go
by: `environment::frame_ticks`). The game runs at the fastest pace, 4 ticks a frame and so 15 frames
a second: its clock skips one simulation tick in seven, as the original's does on a 70 Hz display, so
a frame is 4⅔ simulation ticks on average. (The original's pace falls on a slow machine; this one's
does not.)

### The stars

The cockpit view has thirty stars (`flight::starfield`), each a point in 64ths of a pixel round the
middle of the view with a depth of 0 to 4 and a colour from a small table. Each frame: flying
forward pushes a star out by a share of its distance (a divisor taken from the ship's speed in tens,
shifted left by the star's depth: the nearer ones move faster) and one that has left the field comes
back near the middle; the angles the ship turned slide them (yaw sideways, pitch up and down) and
roll turns them about the middle; one that crosses the edge of the field (the view's size, 255 x 105) wraps
round. The stars draw from the fight's generator, as the original's do, and move when the view is
drawn, after everything else in the frame.

### The radar

`flight::radar` is the field under the view (100 x 75, at (161,124) on the cockpit): rings round the
ship (ellipses, in three sizes by range level 6, 7 or 8; the `.` and `,` keys change it), and for
each thing within range a mark: the thing's place through the view's matrix, tipped by a fixed
slant, a line from the point on the flat plane under it up to it, and a mark by kind (a pixel for
other things, a ship up to four pixels in white, shots in a different colour, friends in green). The
chosen target has a box round its mark. The range limits and box sizes come from the game's data.

While the spindrive runs the original draws neither the sight nor the radar: the radar's field and the
target display show the cockpit picture as it is.

### The target display, the lights and the meters

Under the view, left of the radar, is the target display (100 x 75 at (60,124)): the chosen target's
model turns slowly in it, drawn by the same renderer as the view, and a bar along the line above
shows its hull. The cockpit picture also carries 55 small status lights (rectangles whose colour is
read from the game's data): each starts in the lit colour and takes the dark, bright or hit colour
as the ship's systems change. On the right panel the gun's meter is a block 12 x 21 that goes dark
from the top as the gun is fired and waits, and a grid of crosses (20 x 10) shows the missile
chassis still in the store, four columns to a chassis, the lower row filling first. The store is
one for the three kinds (the manual: ten missile chassis): a new ship has ten, each launch takes one,
and a fight that ends gives back the kamikazes and fighters still flying. What is left stays with the ship
between fights (`ship_cargo::missiles`); a ship lost in a fight is replaced by a new one with ten.

The ship's own state is shown only by these instruments, as in the original (there is no text
strip in the cockpit). A slider on the right panel (a 10 x 39 piece of the cockpit picture) sits at
the bottom when the ship is stopped and rises with its speed, on a scale of 54: its top is at
61 + (54 - speed) * 37 / 54, sums done on 16 bits, and nothing is drawn below row 99. Beside it is
the fuel gauge (13 x 40), which sinks from row 61 by (500 - fuel) * 38 / 500 as the tank empties;
the fuel is the ship's cargo's.

### The glow

The red lights along the cockpit's lower edge are not drawn differently from frame to frame: they
use five palette entries (26 to 30) whose colours are changed instead (`flight::palette_cycle`).
Every game frame the first entry takes the next of six shades (entries 163, 163, 164, 165, 165,
164 of the palette, listed in the game's data), the second entry goes to the end, and the others
move up one, so a pulse seems to run along the lights. The original stops it when a flag word in
the game's settings has its lowest bit set; the fights never set it.

### The blinking colours

Four more palette entries change with the game's clock, one step every tick (`flight::palette_blink`;
the original does it in its timer interrupt, so it runs on any screen of a fight, whatever the
frame rate). Entry 13, the colour of lamps on ships and the alarm, flashes at random: each tick a
16-bit generator (seed 1234, `seed * 5 + 1`) picks one of light red, red, light red and yellow.
Entries 16, 17 and 18 step through tables in the game's data: a blue and white pulse (4 colours, a
step every tick), an amber sweep (16, a step every second tick) and a blue sweep (16, every fourth),
all driven by one counter that goes up three times a tick. A ship's lit lamps use these colours, so
they blink in the view and in the target display.

The same generator shakes the screen. A hit on the ship's systems (the Didin beam) or a ram (the Balath)
starts thirty ticks of it: each tick the whole picture is read 0 to 3 steps of four pixels along
(0, 4, 8 or 12 pixels left, chosen by the generator's high bits), so the end of a row shows the start of
the next and the last row runs out into black; the last tick puts it back. A shot that gets through the
shields and does damage shakes it too (both only while the ship or its turret is viewed). The combat screen draws the picture as usual and then moves it
(`combat_screen::shake_screen`).

**Sounds of the cockpit.** The engines are heard starting, falling quiet and, after a change of view,
running (their note differs between the ship and a craft, `flight::cues_of_view`, `engine_cue`); a hit
that does damage, a ram, a bump and a craft's strike are heard with their shake; the main gun sounds when
it is ready again, the end of a fight has its own cue, and opening the engine room has one. Leaving the
cockpit silences it. Most enemy shots are heard only when aimed at what the player looks from: shots at the
ship are heard from the cockpit and the turret but not from a craft, and shots at the craft being flown are
heard from it (`world::shot_heard`). A few species' missiles are heard wherever the player looks from.

**The bay's doors.** On arriving at the home base the bay is heard as its animation plays
(`opening_screen`), the doors as they open over the cockpit's view and again once they are open, with the
ship leaving (`combat_screen`). After the opening movie of the first game the same doors open before the five
pages of credits (`credits_screen`), and then comes the first menu. A key during the movie cuts short the part
that is playing: the stream of stars (the title follows), the title (the menu follows) or the bay; one during
the cockpit's part ends the credits as their first page comes up.

**Leaving the first menu.** Starting a new game or loading one from the first menu of the first game empties
the view, and the stars rush past with a sound for about three seconds before the game begins
(`cockpit_menu_screen::departure`). The later game goes straight to the game; there the tune that began with
the company logos plays through the opening and the menus and stops as a game is started. The screens ask for
sounds by name (`games/common/audio/cue_names.h`); each game's `cues.json` says which of its driver's effects a
name plays, and the numbers differ between the games.

**Keys in the later game's opening** (`front_screens::make_opening`). A key during the logos ends them. One
during the title's animation ends the whole opening, and the first menu follows. During the briefing Escape goes
to the closing animations (the words and ships are left out), any other key ends the wait the page or the model
is in, and a key during the closing animations goes to the menu without the credits.

## Flying a kamikaze or a fighter

A kamikaze or a fighter (the two craft that are not guided) is flown from the moment it leaves: the
controls and the view go to it (`world::viewpoint`, the original's viewpoint; 0 is the ship). The
craft that is made becomes the
viewpoint, and the throttle's target is its speed. A guided missile leaves the controls with the
ship. While one is flown no other is launched.

The craft is steered with the ship's keys (the turns and the throttle, up to its own top speed), and
the ship goes on as it was. The view is the whole width of the screen and the top 114 rows of a
different picture (the one the target bracket is cut from); below it are the craft's own
instruments: the radar's field is in the middle (at x = 109 instead of 161), three bars at the right
show its hull, speed and range (the manual's Blaster, Speed and Damage holograms; pieces of the
picture that rise with each), and five bars along the edges show how much of each group of the ship's
systems is working (the manual's damage readout of the main ship; the rest goes dark). When a hit
lands on the ship, the name of the group it took (or the hold) stands under the ship's outline for
three seconds, or until the view is changed. The ship
itself is one of the things seen, and a mark on the radar.

The space bar changes the view (the original's way): from the ship to the blaster turret (see below),
then to each craft in flight, oldest first, and then back to the ship. A launch goes straight to the
craft it made.
`R`, the manual's Return Chassis key, gives the craft up: it is taken out of
the sky and goes back in the store. (The manual says a craft left alone flies straight on its last
course; here it does too, until it hits something or the fight ends.)

The flight ends by itself when the craft is gone or hits a ship that it can damage: the world
says which (`view_lost`, `missile_struck`) and the screen goes back to the ship. A hit also
whites out the view with colour 13 for fifteen ticks, with nothing moving, and shakes the screen for
the same time, as in the original. The fight's end takes back the craft still in flight into the
store. (The message line of the cockpit is for the ship's view only: the original draws no messages from a craft
or the turret, so the ship's hits show there as the five edge bars alone.) The launch and the hit play their sound cues.

**The fighter's blasters.** The fire key shoots from the craft that is flown if it has blasters (the
fighter has two; the kamikaze none). The craft's own charge (the blaster bar at the right) is empty
when the fight starts and gains the frame's ticks times five each frame, up to 0x800. A volley needs
more than 0x40 in the charge and takes 0x155; the next one cannot come for twelve ticks, and after
the view has changed (a launch, the space bar, `R`) the key must be let go before it fires again. A volley is
one bolt per blaster, a barrel's length out from the craft, alternately from the two sides, each
doing 10 damage (the main gun's are 20) and flying for one frame less than the main gun's. The
manual says they cannot hurt very big ships but can destroy pinpoint targets such as turrets and
screen generators; that falls out of the damage numbers. The sight of a craft is the ship's, taken
from the craft, with a range of 800 (the ship's is 0x960), and it also sees the shots in the sky.
`M` (the manual's Match Speeds) sets the craft's throttle to the speed of what is in its sights, no more than the craft's top speed.

A game may let the blasters' bolts live longer (`blaster_life_extra` of the fight's numbers) and give the view of a craft
that has blasters its own distance for the sight's box (`blaster_sight_range`); both are 0 in the original games. In the
wide world the bolts of a volley all take the velocity the craft had before it: the recoil of one barrel does not slow the
bolt of the next. A game may also give a flown craft's bolts a mass of their own there (`blaster_bolt_mass` of the fight's
world numbers), which its recoil and the push on what is struck follow.

## The blaster turret

The space bar goes from the main cockpit to the blaster turret: the same screen-wide view as a craft's,
but over the whole height of the screen and with no instruments but the radar (at x = 109) and the
sight (range 800). The turret is the second object of the world, a part that sits at the ship's place
(`world::viewpoint` = 1); while it is looked from it keeps its own angles instead of falling in with the
ship's each frame, so the arrow keys turn the turret and the ship goes straight on at its own speed (the
throttle does nothing). The ship is not drawn from it, being the place it is at; the target's brackets
are drawn from the ship's view only, in the original, and not here either.

The fire key shoots the turret's barrels, one bolt each of the cannon (damage 20, a barrel's length out
from the turret, alternately left and right, upper and lower, meeting the line of fire where the sight
sees something, at most 800 units out). A new ship has two of the four barrels fitted (a linkage
and a blaster each) and the targeter's count says how a volley goes: with 1 the barrels take it in
turn, one a press (the places of the four count, so two of four shots fire nothing), with 2 two at a
time, with 3 all four. A barrel has up to three shots in it, none at the start; each eighth beat of
the game's clock gives every barrel one back; a shot costs one unless the barrel has a radiator, which
is what a new ship has. The delay between volleys is twelve ticks, as for a craft's blasters, and the key
must be let go after the view changes.

A game may add to the view (all off in the original games): the chosen target's mark and arrow (the cockpit layout's
`target_mark.turret`), the ship's lines (`message.turret`), the guided missile launched from the turret at the chosen
target (`turret_guided_launch` of the fight's numbers; the view stays) and its own distance for the sight's box
(`turret_sight_range`). In the wide world a turret's bolt that takes its shooter's velocity takes the ship's.

Under the `quick` control layer the turret keeps its aim, in space, while another view is used; under the
original's it starts straight ahead each time it is looked from (see [flight](flight.md#control-layers)).

Sound effects the fight asks for are played by the sound driver (`world::events`, kind `sound`). A species gives a
sound by its effect number, the original's own numbering, which the two games share for the fight's sounds;
`cues.json` names every number.

## The other fifteen species

Species 4 to 18 follow the same shape as the second species (a `dos_enemy_species` with a set-up per level and a
decision per object; parts that are turrets use the shared turret rule). The original
keeps their numbers in its code (here the ships' are in `games/originals/combat/ship_stats.json`, which a mod can
change), except the Automata's, which come from a table in the game's data (`combat.drone_species_stats` in the
manifest). What each does, in one line (the class header has the details):

| No. | Species | Ships |
|---|---|---|
| 4 | Didinium | beam ship: holds a beam on its target (stops the player's ship, hurts its systems, drags and destroys anything else); from level 2 the first ship demands components be jettisoned |
| 5 | Fel | fighter, ship and carrier with spinning parts; keep their distance, lay mines, fire homing missiles |
| 6 | Lutin | long-range carrier, diving fighters, an escort that keeps beside its carrier |
| 7 | Stentor | chains of up to four followers behind a leader; a destroyed ship takes the ones behind it down |
| 8 | Acari | small missile ship, fighter with a turret, carrier with two spinning parts |
| 9 | Athdal | sweeping ship firing a fan of three homing missiles |
| 10 | Automata | five kinds of machine; a carrier that launches (at most two) drones; missiles fired alternately from either side |
| 11 | Balath | rammers |
| 12 | Dacian | fighters, a ship that bursts into five fighters when destroyed, a spinning carrier that launches fighters (while fewer than ten objects exist) |
| 13 | Dignee | huge stationary leader and smaller ships, all firing spreads of three missiles |
| 14 | Halicot | fragile diving fighters, a stationary carrier |
| 15 | Jot | fighters, escorts that follow the carrier until it picks a target, a gunship, a spinning carrier |
| 16 | Monad | three small ships; a fight at level 0 or 1 is raised to level 2 |
| 17 | Venge | missile ship (three at once) and a carrier with five parts |
| 18 | Vort | fighters and gunships, the first ship making demands |

Rules common to several: the "alarm" of the player's main gun makes ships swerve; a carrier looks every
fourth beat for the nearest of the player's craft in reach, and keeps the *last* candidate it checked rather
than the nearest when something is in reach (a quirk the original has and the rules keep); a ship hurt
past its hull runs from level 2 on (the retreat above); destroying the leader (a kind 6 object) clears
the fight.

## Hyperspeed's species

Hyperspeed fights the same species 2 to 18 (with its own small differences, kept per game) and twelve more, 19 to 30,
each with its own rules in the same shape:

| No. | Species | Ships |
|---|---|---|
| 19 | Blephar | ships that fade out of sight, come back to fire once as they line up, and fade again |
| 20 | Human | a station that sits still and one ship that circles it |
| 21 | Vitagen | a station with blinking lights that fires homing shots from far off, and a large ship that weaves about the player |
| 22 | Thoth | a turning carrier and a slow cruiser that sends out up to four fighters |
| 23 | Trajan | a station, fighters that go for the player's craft, a gunboat and a torpedo ship |
| 24 | Vorc | fighters, a cruiser that holds its target in a beam, and a mothership |
| 25 | Zor | very fast ships that weave and let go pairs of homing missiles; from level 2 the one ship demands components |
| 26 | Collector | a great station that fires in spells, or a heavy ship that comes in, fires and turns away |
| 27 | Moonchi | a column of small fighters, each following the one before |
| 28 | Rill | small fast ships that ram |
| 29 | Zeveult | a fleet of one of three kinds, led by a mothership |
| 30 | Archzeveult | a single huge craft that sends back the damage it has taken as one homing shot |

Species 19 and 29 fade, as the original draws them in its VGA mode.

## Practice fights

The first menu's "Practice Combat" asks for a cluster and then for one of the species living there, and fights the
hardest of that species' fights (level 3) with a new ship, as the original's practice does for the first cluster's
species. A practice fight has no star chart, status page, engine room or probe. Escape opens the Pause menu, whose "Leave
practice" goes back to the list of species.

`starspeed --data DIR --fight SPECIES[:LEVEL]` starts in a fight against any species (2 to 18 in Lightspeed, 2 to 30 in
Hyperspeed) at any level (0 to 3; 2 unless given).
