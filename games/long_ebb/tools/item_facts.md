# Facts for the item descriptions

What each item of the game is, and what the game's rules do with it, for whoever writes the one-to-two sentence
description of each (`words/screens.json`, `names.about`, one line for each item id). Every number below is read from
the game's files (`rules/`, `prices.json`, `talk_prices.json`, `numbers.lua`, `long_ebb_rules.cpp`, `dialog/`,
`content/starting_goods.json`); where the rules do nothing with an item, that is said. A description must not claim more
than these facts.

## How the room shows them

The engine room has five bays of sockets (the ship's `rules/ship.json`), and each socket takes one kind of part: DRIVE 8
sockets (spin coils and thrust bells in turn), LANCE 6 (the three on the left emitters, the three on the right lenses),
SCREENS 6 (fore and aft in turn), POWER 4 (cell stacks), EYES 4 (a diamond: the range eye at the top, the Gunner on the
right, the Ebb clock at the bottom, the Wingman on the left). The tug starts with in DRIVE 3 coils and 3 bells, LANCE 2
emitters and 2 lenses, SCREENS 2 fore and 2 aft, POWER 2 cell stacks, EYES a range eye and an Ebb clock, with a second
range eye and a second Ebb clock loose and no spare of any other. Every part and the plating can be pointed at in the room (a
fitted part in its socket, or a spare in the rack at the right); the other items are in the hold and are shown only on the
trade screen a talk opens and in talks. The tip shows the item's name and its description, wrapped to two lines of about 100 letters each.

How the rules count parts: only a part that is fitted and working counts. A hit of 40 points knocks out one working part
(in the order of the sockets) of one bay drawn at random; what the struck bay has no working part left to give passes to
the plating item, then to the other spares. A fleet's demand for parts takes plating first, then the other spares, then
fitted parts. A hit or a demand never takes a seed case. The tug is never lost to damage: only by taking the escape pod
is it lost (and the run ends). A part
that has been knocked out is lost (its socket stays empty, marked, until a spare is fitted by a click). The tug's drive is
the pairs of one working coil and one working bell; it cannot leave a system with no working pair.

Prices are in the game's one trade unit (the peoples barter: no coin is good between them): `sells` is what a people charges for one, `buys` what it pays. A people
that is not listed does not sell (or buy) it. Nobody sells Ebb clocks, range eyes, hornets or seed cases.

No people sells or buys a Gunner or a Wingman. Whenever the tug is at Harbour with no Gunner aboard (none working in its
socket and none loose), the Warden sends one. A Wingman is won from the Sesh by a wager at Shepherd (three skiffs).

Talk tables (the prices a people takes in a talk): the Vellid council pays 5 each for an Ebb clock or a range eye against a
tide chart at 9, and a friend of the Vellid has a second chart at 6 (Ebb clock or range eye 6 each); the Orrow pay 4 for an
emitter or 3 for a lens against a keel weld at 9; the Sesh pay 3 for a coil or a bell against a wake line at 7.

## The parts

| id | name | what it does in the rules | without it | sold by | bought by |
|---|---|---|---|---|---|
| `spin_coil` | Spin coil | one half of a drive pair (with a thrust bell): the drive works as far as the pairs of working coil and bell go; in a fight a fourth working coil also turns the tug 15 percent faster (`rules/ship.json`, `above_count.turn`) | no working pair, no flight: "No working coil and bell. The Marrow cannot leave." | Orrow 9 | Orrow 2, Sesh 6 |
| `thrust_bell` | Thrust bell | the other half of a drive pair; in a fight a fourth working bell adds 15 percent to top speed and main drive thrust (`above_count.drive`) | same | Orrow 9 | Orrow 2, Sesh 6 |
| `lance_emitter` | Lance emitter | each of the first two working emitters makes the lance fire sooner: the wait between shots is 60 less 18 for each (`numbers` of `rules/ship.json`); a third adds about 20 percent to the rate of fire (`above_count.gun_rate`: 20 ticks against 24); a working part in the first or second socket of either side of the lance's bay is also one of the turret's four barrels | the lance still fires, but at its slowest (wait 60, against 24 with two and 42 with one) | Sesh 9 | Orrow 8 |
| `lance_lens` | Lance lens | each of the first two working lenses adds 30 to the lance's damage, over a base of 90; with three the damage is 280 (`numbers.full_lenses`, `numbers.full_lens_damage`) | the lance still fires, for 90 only (with two lenses, 150) | Orrow 7 | Vellid 2, Orrow 6, Sesh 3 |
| `fore_screen` | Fore screen | each working screen gives a shield of 2 against hits from ahead, up to 4 (that is 2 in 8, or 4 in 8, for a chance to turn a hit aside); a third turns aside four hits in ten more, to nine in ten (`above_count.shield_front`; `shield_back` for aft) | no shield ahead | Vellid 6 | Vellid 3, Sesh 5 |
| `aft_screen` | Aft screen | the same against hits from astern | no shield astern | Vellid 6 | Vellid 3, Sesh 5 |
| `cell_stack` | Cell stack | each working stack gives 36 of power and 45 of top speed in a fight (45, 90, 135, 180); two give all the thrust there is | with none, power is 0: the tug cannot get up speed in a fight | Orrow 4 | Vellid 3, Orrow 2, Sesh 3 |
| `star_compass` | Ebb clock | the rules give it no job in the flying or the fight (the id is the old one, from when it was a star compass, and keeps the saves valid), but the cockpit's clock dial reads it: while one is fitted and working, the dial's needle shows the day of the Ebb's forty, its plate says "DAY n/40" and its lamp lights when a system is close to drowning; with none the dial is an empty seat. It is a part of the EYES bay (and so a socket a hit can fall on) | the clock dial on the console works; the Vellid prize it | nobody | Vellid 8, Sesh 2 |
| `range_eye` | Range eye | lengthens the radar's scans: the working eye adds 50 percent to how far the radar sees (`radar_percent_per_eye`), at all three of its levels, and the marks are drawn nearer the middle by as much, so the field shows the longer range: the middle level's 6400 units become 9600. The ship has one socket for it. A fitted eye that was hit, or taken out, adds nothing | the radar sees its usual 3800, 6400 and 16384 | nobody | Vellid 6, Orrow 1, Sesh 2 |
| `gun_mind` | Gunner | works the blaster turret by itself in a fight while the player is not in it (reach 3000, a pair of bolts every 24 frames, off by up to 3 degrees) | the turret fires only when the player is in it | nobody (the Warden sends one to a tug at Harbour with none aboard) | nobody |
| `wing_mind` | Wingman | flies a launched hornet by itself in a fight while the player is not flying it (attacks the chosen ship, else one that comes within 4000 of the tug; a pair of bolts every 18 frames, off by up to 3 degrees); while the player flies a hornet it steers the tug (out of the way of ships, a loop about its place under fire, never fires); never launches one | a hornet you leave only keeps its place by the tug | nobody (won from the Sesh by a wager) | nobody |

Only a lens sold to the Sesh breaks the Oath of Cold Barrels if it has been sworn (the Orrow's grievance rises and the
treaty ends); the Sesh do not buy emitters. When the Vellid have grown cold to the tug, one Ebb clock given with the line "I spoke
badly." (`ebb:give:star_compass:1`; a fitted Ebb clock if there is no spare) lowers their grievance by 6; the line is offered
only when giving cannot leave the dial dark: the tug has one that works and either a spare in the hold or a second that
works (`have.giveable.star_compass`, which counts the spares and the working ones but one), so that the clock dial keeps
one when it is given.

## The stores and goods

| id | name | what it is and does | start | sold by | bought by |
|---|---|---|---|---|---|
| `gnat` | Gnat | a small homing craft launched from the tug: 240 damage when it hits, leaves at speed 255 and drives itself up to 900, steers itself on its target. Each launch spends one gnat from the hold, and with none the key launches nothing (gnats, hornet and maul are counted each by itself) | 4 | Sesh 2 | Orrow 3 |
| `hornet` | Hornet | the flown drone: you launch it and fly it from the tug, with two blasters; it does no damage by ramming. Each launch spends one from the hold; one still flying when a fight is won (or given up with the return key) comes back aboard | 1 | nobody | Vellid 32, Orrow 36, Sesh 34 |
| `maul` | Maul | the ram drone: you steer it from the tug (it does not home); it leaves at speed 250 and does 500 damage when it hits. Each launch spends one from the hold | 1 | Orrow 5 | Orrow 4 |
| `scoop_pod` | Scoop pod | mining: the page of a system lets you mine a deposit, which uses up one scoop pod item of the hold and one deposit to give one ballast ice. Without a pod: "No scoop pod to mine with." The tug starts with two (hold and ship's spares). | 2 | Vellid 3 | Sesh 1 |
| `hail_buoy` | Hail buoy | a probe launched in the cockpit; every launch spends one buoy (a system's page, a warning in the drive, a hail of a fleet the tug stands with), and with none no probe goes: "No hail buoy aboard." Out in a system's reach it reads the place (the chart) or calls a people who live there; in a fight or adrift: "No reply to the hail buoy." Being at Harbour makes the tug up to six (more are kept); a tug with none, among a people, whose tank cannot pay the way to Harbour finds one | 6 | Vellid 2 | nobody |
| `plating` | Plating | the tug's spare armour, not a part: it has no socket. A hit that finds no working part left in the bay it fell on is taken by the plating item before any other spare; a fleet's demand takes plating first. The Orrow take it as payment of a grievance ("Plating for your pardon": two plating buy back "I spoke badly"; three, in a feud, reset the grievance to 13) | 6 | Orrow 2 | Orrow 2, Sesh 1 |
| `seed_case` | Seed case | living seed from the ark's old gardens, sealed to last a hundred years. The Vellid carry no seed: one case left with them, and their archive carried out, and they lend the tide chart with their friendship. In flight it does nothing. | 6 | nobody | Vellid 5, Sesh 2 |
| `fuel` | Fuel | what the drive burns: a leg of the journey costs 40 with three working pairs, 55 with two, 80 with one. The tank holds 360. The Warden refills it ("Fuel") | full tank | Vellid 1, Orrow 1, Sesh 2 | nobody |
| `ballast_ice` | Ballast ice | what a deposit gives (mined at a system with a scoop pod). The peoples buy it. The Sesh's toll is one lump of ice (or a part, or a wager) | 0 | nobody | Vellid 2, Orrow 3, Sesh 4 |
| `tide_chart` | Tide chart | a Vellid loan: the way out of the Shoal. One of the three loans the Warden needs (with the keel weld and the wake line) to leave. Lent, not given: the Vellid sell it at 14; the Sesh pay 20 for one, but a chart shown to the Sesh wrongs the Vellid | 0 | Vellid 14 | Sesh 20 |
| `keel_weld` | Keel weld | an Orrow loan: holds the ark's spine; one of the three loans. The Sesh sell it at 30, but a weld bought from them is a stolen one | 0 | Orrow 16, Sesh 30 | nobody |
| `wake_line` | Wake line | a Sesh loan: pulls the ark clear of the dust; one of the three loans. Winning the Sesh's gauntlet also puts one in the hold | 0 | Sesh 12 | nobody |

A fight won against a people whose loan the tug holds wrongs that people (the ending reads it). The Warden's ending takes
one of each loan from the tug.

## The game's voice (three samples)

From the Warden (`words/warden.json`):

> There is no money between peoples. A coin is only as good as whoever stands behind it, and nobody stands behind one
> across the whole Shoal. We hardly deal with each other. So it is goods for goods: the Marrow's parts, and the last of
> our garden seed. Coils, lenses, screens, a case of seed. Spend it carefully.

From the Orrow (`words/orrow.json`):

> You are in debt to the clans past all counting, and still you come. Plating might buy our patience. Nothing else you
> carry will.

From the Sesh (`words/sesh.json`):

> Toll or tumble, little tug! This stretch of dark is ours today. One lump of ice and you pass. Or a part off that pretty
> engine. Or make it a wager. We do love a wager.

Also useful: the Vellid speak in numbered clauses ("Clause one: a tide chart is lent by the council."); the game's own
lines for the player (`words/screens.json`) are short and plain ("No working coil and bell. The Marrow cannot leave.",
"One ballast ice aboard.", "Hail buoy away.").

## What the descriptions must do

Each is a few short sentences (at most about 190 letters: two lines of the tip): what the item does first, then what
more of them adds, and what the player loses without it, in the plain voice above. It never says who sells, buys, takes
or wants a thing, or what it buys: that is found out at the worlds (a loan may be named as the people's it is). A part
the rules do not read must not be said to do a job. An item the drive cannot fly without (coil and bell: a pair) is to be
said to be essential.
