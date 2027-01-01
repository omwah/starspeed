# Small Flight

A small example pack that flies and fights with data files and a Lua script, and no module of its own. You are a
courier in a cluster of four systems: Haven (your berth), Gaunt (a cold, empty stop), Skerry (the raiders' rock) and
Ashgate (a wardens' post that sells fuel and buys scrap). The lanes run through the raiders' reach: on a journey the
raiders run alongside the ship in the drive, and then drop it out of warp into a fight. The courier has a cockpit with a
radar, a lance, shields and parts that the raiders knock out and the engine room replaces; the raiders are three ships
that close on you, hold off and shoot. At Haven a depot hangs over a pale moon, with an arm to
[dock at](#docking-at-havens-depot) and a berth to go aboard.

It is the answer to a question the other example, `small-trade`, leaves open: *can a pack fly and fight with no C++?*
Yes. Everything the player sees here (the cockpit, the fight, the ship's parts, the engine room, the raiders' ships and
how they think) comes from the files in this directory. The only code is the pack's script: `scripts/raiders.lua`, which
takes how a raider flies from `scripts/behaviours/close_and_hold.lua`, the 3D scene at Ashgate from `scripts/ashgate.lua` and
the depot's part from `scripts/depot.lua`. What a pack
needs to fly and fight is listed under "What a flying pack needs" below, with the places where a first try goes wrong.

It shows one of each part a pack can give:

| Part | Where |
|---|---|
| Title and menu | `menus.json`, `sequences/title.json`, `pictures/title.png`, `tools/title.py` |
| Pause, Settings and the save and load pages, over the title's picture | [`layouts/window_pages.json`](../../../docs/modding/experimental/layouts-window-pages.md) |
| Star chart and travel | `clusters/1.json`, `layouts/chart.json`, `game.json`, `pictures/chart_table.png` |
| [How the star map looks](../../../docs/modding/experimental/layouts-chart.md#how-the-star-map-looks): shaded balls, a star, a picture of a sun, lines, a grid, small stars far behind that turn with the map, and heights drawn three times as large | `content/star_map.json`, `pictures/suns/ashgate.png`, `tools/suns.py` |
| Meetings on a journey | `encounters.json`, `species.json`, `content/fight_words.json` |
| System page, trade, talk | default pages (no layout files), `content/screen_words.json`, `prices.json`, `dialog/`, `words/` |
| Buttons on the trade page | `layouts/trade_buttons.json`: the default trade page (one page, a heading for each kind of item) gets two buttons, each opening a page; a button may instead run an action a script handles |
| The courier: its parts | `rules/items.json`, `rules/ship.json`, `content/starting_goods.json` |
| Cockpit | `content/cockpit.json`, `layouts/cockpit.json`, `pictures/cockpit.png` |
| Engine room | `layouts/engine_room.json`, `pictures/room_back.png`, `pictures/room_parts.png`, `pictures/room_marks.png` |
| 3D models and hit boxes: the ships are models by Kenney, brought in by a script | `models/`, `content/hit_boxes.json`, `tools/kenney/`, `tools/craft.py` |
| Fight numbers | `rules/fight.json`, `rules/fight_shape.json` |
| The raiders' ships and fleets | `rules/fleet_ships.json` |
| How the raiders fight | `scripts/behaviours/close_and_hold.lua`, `scripts/raiders.lua`, `rules/fight_world.json` |
| A docking port, and a room behind it | `rules/ports.json`, `content/cockpit.json` (`scenery`), `scripts/depot.lua`, `rooms/berth.json` |
| A 3D scene with a choice | `scripts/ashgate.lua`, `scenes/3d/ashgate_hail.json` |
| [Lighting](../../../docs/modding/experimental/lighting.md): a sun, shadows, deck lights, hulls that shine, the courier's wake and a valve that blows off in the scene at Ashgate, and in fights the wakes, leaks, sparks and pieces of the raiders, on a graphics card | `content/lighting.json`, `content/model_looks.json`, `content/particles.json`, `rules/fight_effects.json` |
| [Textures](../../../docs/modding/experimental/textures.md): plating and worn paint on the ships, hull plates on the depot, and a marking on the courier and on the raiders | `textures/`, `content/model_looks.json`, `tools/textures.py` |
| A talk's speaker that is a sprite, drawn in Aseprite files | `scenes/2d/warden.json`, `sprites/`, `tools/sprites.py`, `tools/soft.py`, `tools/aseio.py` |
| Recordings that prove it | `recordings/` |

## Try it

From the top of the source tree:

    build/linux-debug/app/starspeed --data packs/examples/small-flight

New game opens the star chart at Haven. Down chooses the next system, Return sets out. Once the raiders have dropped you
out of warp: arrow keys turn (one tap, a little), Return fires the lance, Plus is full throttle, E opens the engine
room, N the chart (Return there sets out again). A practice fight with no journey: `--fight 2:1`.

Check the pack, and its ledger of files:

    build/linux-debug/tools/starspeed-pack check packs/examples/small-flight \
        --provenance packs/examples/small-flight/ASSETS.toml

Make every screen the game has, or replay a recording and write its last picture:

    build/linux-debug/app/starspeed --data packs/examples/small-flight --walk
    build/linux-debug/app/starspeed --data packs/examples/small-flight \
        --replay packs/examples/small-flight/recordings/flight.input --shot flight.png

Each recording has a line `# expect-screen: <name>` under its first line. It names the screen the recording
ends on, which the test of this pack (`tests/unit/example_pack_test.cpp`) checks.

| Recording | Ends on | What it does |
|---|---|---|
| `dock.input` | the berth (a room) | comes to Haven, is berthed, flies the courier out and docks it again, and reads the berth's log |
| `chart.input` | the chart | New game; chooses Gaunt on the map |
| `fight.input` | the cockpit | sets out for Gaunt, is ambushed, taps the fire key: three bolts, three raiders destroyed |
| `engine_room.input` | the engine room | the same, but stops firing with a raider still up, then E: a lance emitter the raiders knocked out shows its mark |
| `flight.input` | a system's page | as `fight.input`, then N and Return: the journey goes on to Gaunt, which is met in the cockpit; then back to Haven (N, H, Return), the same ambush, and Haven's page |
| `ashgate.input` | the talk | sets out for Ashgate, wins the two ambushes on the way; the scene at Ashgate plays, and the second answer, Down and Return, puts the courier through to the wardens, whose talk opens as the scene ends |

A held key does not repeat in a recording: a turn or a shot is one press of the key, so a recording taps. The raiders
here hold off on the line the lance goes along, so a recording that only fires hits them. The lance charges slowly (a
shot about every 110 frames of the fight) and one bolt destroys a raider, so the three of them take three shots. When the
last one is gone the script writes `fight won: the raiders are gone` in the log, which `--replay` prints and the test of
this pack looks for.

## Docking at Haven's depot

Start a new game and press Return on Haven, where the chart begins: the courier comes to its own berth and, this first
time, is towed in. Choose "Return to ship" on Haven's page. The courier is held at the depot's arm and the message line says what
may be done: B goes aboard into the berth (Escape, or a click on the hatch, comes back), and U lets the courier go. The
port pushes it straight back; tap throttle up (`=`) once and watch the readout: distance, angle and closing speed, with
a lamp each for position, angle and speed. With all three lit for a moment the arm takes hold.

A port is mostly data. From the ground up:

1. **The body.** `content/cockpit.json` gives Haven two bodies in `scenery`: the moon (`models`) and the depot
   (`second`), with the depot's hit boxes (`hull`) and its port's mark (`ports`: an `id`, and `at` in the depot's own
   frame). Bodies are placed only together: `directions`, `world`, `models` and `bodies` are all needed, and
   `rules/fight_world.json` must allow as many (`"scenery_bodies": 2`). The models and their list
   (`models/bodies.json`) are written by `tools/models.py`; the hull boxes are the boxes of its parts.
   What moves on it is for the eye alone: a ship runs into the boxes, wherever the clasps are.
2. **The terms.** `rules/ports.json`, by the port's full name `haven.arm`: how near, how straight and how slow
   (`tolerance`, `lined`, `speed`, `hold`), where the readout begins (`guide`), that the port holds the ship
   (`capture`), how it lets go (`release_speed`, `release_frames`), what the console says (`docked`), the room going
   aboard opens (`board`), and the speed at which running into the hull does damage (`bump_speed`).
3. **The readout.** `dock_readout` in `layouts/cockpit.json` says where it is drawn, and `port_readout` in
   `content/fight_words.json` gives its words.
4. **The room.** `rooms/berth.json` is three hotspots on a backdrop (`pictures/berth.png`, drawn by
   `tools/berth.py`), and `scripts/depot.lua` runs it. A pack with rooms says `format = 4` or more in `game.toml`.
   Two [emitters](../../../docs/modding/experimental/rooms.md#particles) give off particles there, a wisp of air at the
   hatch's seal and a drip from the ceiling, on a graphics card or where the player turned lights and particles on.
5. **The script** (`scripts/depot.lua`), for what data cannot say: `starspeed.dock_ship` berths the courier the first
   time it arrives at Haven, the events `dock_approach`, `docked` and `undocked` say what the pilot does (the dockings
   are counted in a variable), and `starspeed.docked_port` tells the room whether the courier is still held.

6. **What it does as you come.** `moves` in `models/bodies.json`: the dish on a tank turns all the time, the shutters
   of its two guide lights slide up while the courier is near enough for the readout, and while it is docked two clasps swing
   round and take hold of it (a clip of `depot.glb`; the rest are parts of the model, turned and slid). When the clasps
   have come to, at the clip's mark `held`, the script hears `flight_mark`, says so on the message bar and has the dish
   nod (`starspeed.flight.move`). The raiders' guns kick back as they fire, from `models/fleet.raiders.json`. See
   [what a model does in flight](../../../docs/modding/experimental/ship-content.md#what-a-model-does-in-flight-moves).

Every key and call is in [docking ports](../../../docs/modding/experimental/ports.md). Things to know when you make
your own:

- Put the mark well clear of the hull: the ship's middle goes to the mark, so its nose stands half its length
  farther on. The cockpit looks out from there, and a mark too close to a wall fills the window with it.
- A port that lets go should push the ship farther than twice `tolerance`, or the pilot must fly out before it can
  take the ship again. Here the push is 300 units and `tolerance` 96, and the ship has no way to back up.
- A new game here opens on the chart, with the courier a little way off Haven. The script asks for `dock_ship` on
  `arrived`, so that the courier is berthed on its first visit whenever that is, also after a journey elsewhere first
  or in a game saved and loaded before it. Asked for on `game_started`, it holds only if Haven is the first journey.

## What the files are

- `game.toml`: the pack's id, name, the parts of the campaign it has (`chart`, `travel`, `ship`, `fights`, `trade`,
  `talks`), its script and its 1280 by 720 true-colour display. Every screen is laid out in 640 by 360 units, two
  pixels to a unit.
- `species.json`, `clusters.json`, `clusters/1.json`, `encounters.json`, `prices.json`, `game.json`: the game's data.
  The raiders (2) and the wardens (3) are the species; the player's people are 1. The raiders' entry names their fight,
  `raider_wing`, and says they attack always (`attacks`); `encounters.json` says every leg of a journey meets someone
  (`meet_percent` 100) and who (the raiders, on every pick). A species is met on a journey only while it has a system on
  the chart, so Skerry is theirs, and a ship that goes there finds nothing to fight (`takes_no_system`).
- `rules/items.json`, `rules/ship.json`, `content/starting_goods.json`, `rules/numbers.json`: the courier's parts (power
  cell, screen, range eye, drive coil, lance emitter), her five bays of sockets and how she is fitted new, and the
  tank. The ship has no rules of her own, so the program's simple ones apply: a part is a point of what its bay does
  (see "The ship" below).
- `content/cockpit.json`, `layouts/cockpit.json`: the cockpit, which is a picture (`pictures/cockpit.png`) with the
  view cut into it and the instruments drawn on it: where the window, the radar, the target's display, the message line,
  the bars, the lights and the gun's meter are, and the colours of the sky. `tools/cockpit.py` draws on the painted picture
  what the game cuts pieces from (the slider and the fuel gauge) and the wells round the instruments.
- `layouts/engine_room.json`: the engine room, written by `tools/room.py` with its three pictures (a backdrop, a
  sheet of the parts and a sheet of the marks): a band for each bay, the sockets in it, the spare part at the end.
- `models/`: the 3D models, as glTF binaries (`.glb`) with their lists. `models/ships.json` is the list of the player's
  side, in a fixed order the program knows (see below); `models/fleet.raiders.json` is the raiders' own list. Written by
  `tools/models.py` with the Python standard library alone. The courier, the raider, the dart, the missile, the buoy
  and the depot's dish are models by [Kenney](https://www.kenney.nl) (CC0), which lie in `tools/kenney/` as they were published:
  `tools/craft.py` turns and sizes them, gives each face one of the pack's materials (a dark face is the canopy, or the
  wall of an engine's mouth with a fire in it) and says where their hit boxes are. The rest of the depot, the moon, the shots and the
  explosions are built from boxes and wedges.
- `textures/`, `content/model_looks.json`: what the models wear. Kenney's craft have plain colours and no pictures, so
  their plates, seams, rivets and scratches are the pack's own patterns, drawn by `tools/textures.py` and laid on each
  material by name. The game shows patterns and markings only on a ship whose radius is 40 pixels or more on the screen,
  so a raider far off is plain. The courier's wake leaves both of its engines, and its deck lamp stands on a mast.
- `content/hit_boxes.json`: the boxes a shot is tested against, for the courier's models and the raiders': a few close
  about each hull, from `boxes` in `tools/craft.py`.
- `rules/fight.json`, `rules/fight_shape.json`: the numbers of the fight (the courier's size and hull; the fight's table of
  objects and its one kind of launched craft, which a pack must give). `rules/fight_world.json` puts the fights in the
  wide world (places of 32 bits, ships that bump), which the raiders' script flies and which 3D scenes need.
- `rules/fleet_ships.json`: what a raider is (hull, size, speed, turning, model, the numbers of its gun), and which raiders
  a small fleet and a larger one have and where they start. Its `behaviour` says which behaviour a raider has and with what
  values. The script reads it with `require("starspeed.behaviours").fleet("raiders")`.
- `scripts/behaviours/close_and_hold.lua`: how a raider flies and fights, called for each ship each frame: turn toward the
  courier, close in to a stand-off, fire a bolt at a set range and cooldown. It names the values that can be changed, so
  that `starspeed-studio` can show and change them
  ([how to write one](../../../docs/modding/experimental/packs.md#how-a-ship-behaves)).
- `scripts/raiders.lua`: the raiders. `starspeed.species_maker("raider_wing", ...)` names the maker the raiders' entry in
  `species.json` asks for and gives it `spawn` (which sets up the fleet of the fight's level) and `think` (called for
  each ship each frame, which it hands to the ship's behaviour). It
  also names the one kind of raider an [encounter](../../../docs/modding/experimental/encounters.md) may place
  (`kinds`, `placed`); the pack has no encounter of its own, and
  [the studio's walkthrough](../../../docs/modding/experimental/studio-guide.md) makes one. It
  also listens for `fight_ended`, logs a won fight and counts it, and takes `scripts/ashgate.lua` with
  `require("scripts.ashgate")` (a pack's script reads other Lua files of the pack by their path, dots for `/`).
- `scripts/ashgate.lua`, `scenes/3d/ashgate_hail.json`: a 3D scene, `ashgate_hail`, with a choice. The set file holds
  what can be judged without running anything: the courier, a warden of the courier's kind, the post's buoy, two cameras
  and the courier's cockpit. The script says what happens, and when: the courier comes out of the drive at Ashgate,
  slowing as the stars' rush falls away; the camera draws back to show the warden turning to it; then, out of the
  cockpit, the warden asks its business. The first answer (the default, which Escape takes) asks for fuel; the second
  asks for the post, and the wardens' talk opens as the scene ends; the third, offered only once a fight has been won,
  reports the raiders. The answer is kept in the game's variable `mod.small-flight.ashgate_hail`. The scene is placed
  at the `drive_exit` at Ashgate, in place of the cockpit's showing the ship come out, once a game; arriving anywhere
  else is as it was. Watch it alone with
  `build/linux-debug/app/starspeed --data packs/examples/small-flight --scene3d ashgate_hail --args '{"system": 2}'`.
- `content/fight_words.json`: what the raiders say while a journey meets them (`hails.raiders`) and the lines of a fleet
  gone or destroyed. `content/screen_words.json`: the words of the screens.
- `dialog/`, `words/`: the wardens' conversation and its graph (it opens trade). The default talk, trade and system
  pages need no layout of their own: arrow keys and the pointer work on them.
- `scenes/2d/warden.json`, `sprites/`: the wardens' speaker, a sprite (see the guide's
  `docs/modding/experimental/sprites.md`). The conversation's entry in `dialog/conversations.json` names it as its
  `pan`; the talk page shows Warden Oss in its scene's frame, idle (a breath, a blink) while she is silent and talking
  while she says a node's words. Both her sprites are Aseprite files in full colour, with soft edges, that
  `tools/sprites.py` paints four pixels to a unit of the drawing. Her mouth, `sprites/warden_mouth.ase`, is read by the game as it is: three frames, the tags `idle`
  and `talk`, and a slice `origin`; it is a layer that plays its own `talk` tag while she talks and shows its shut
  frame while she rests. Her body, `sprites/warden.ase` (eight frames, the tags `idle` and `talk`, a slice `origin`
  and a slice `mouth` where her mouth is drawn), is brought in by `starspeed-pack sprite import sprites/warden.ase`
  as `sprites/warden.json` and `sprites/warden.png`, which the game reads: the import keeps the JSON's mouth layer and
  its `hit`, written by hand, which an Aseprite file cannot hold. `starspeed-pack check` warns if the JSON is no
  longer what the Aseprite file imports to.
- `menus.json`, `sequences/title.json`, `pictures/`, `fonts/`: the title and its menu, the pictures and the fonts.
- `tools/`: the scripts that made the pictures, models, fonts and `ASSETS.toml`. They use only the Python 3 standard
  library, except `tools/fonts.py`, which needs Pillow and the DejaVu fonts.
- `ASSETS.toml`, `LICENSE`: where each file comes from and its licence. The pack is CC0-1.0, except the font atlases,
  which are made from DejaVu fonts (`fonts/LICENSE-DejaVu.txt`). The models in `tools/kenney/` are Kenney's, CC0-1.0 too
  (`tools/kenney/LICENSE.txt`).

## What a flying pack needs

Besides the chart and the trade a pack already has, a pack that flies and fights has these. Each is checked by
`starspeed-pack check`, which says what is missing, except where this list says it is not.

1. `ship` and `fights` in `subsystems`, and `rules/ship.json` with its items (`family: "ship"`, `kind: "fitted"`, one
   `tank`). `game.json` names the species the empty cockpit is made with (`"fights": {"cockpit": "raiders"}`): without
   it the cockpit cannot be made where no fleet is met, and `starspeed --walk` says so.
2. A cockpit: `content/cockpit.json` with its `picture`, `layouts/cockpit.json`, and `models/ships.json`. A ship also
   needs an engine room, `layouts/engine_room.json`, with its pictures: without it the check says there is none (the
   walk does not). The cockpit's slider, fuel gauge, gun meter and missile crosses cannot be left out: they are drawn
   from pieces of the picture, so the picture must hold pieces to cut and room for them (`tools/cockpit.py`).
3. The radar draws in palette entries 2, 9, 10, 13 and 15, whatever the pack's palette holds there: if they are the
   colours of a painting the radar is a dark smudge. `tools/palette.py` keeps entries 1 to 15 for them.
4. `models/ships.json` lists the player's side's meshes in a fixed order: 0 the craft the courier launches, 1 the
   courier, 2 her missile, 3 an enemy bolt, 4 the courier's own bolt, 5 a spark, 6 to 12 seven explosions, small to
   large, 13 the probe. The program draws a number from it, so an order of another kind draws the wrong thing. The
   raiders' own list is `models/fleet.<name>.json` for each name in the species' `presentation.fleet_files`, and the
   first mesh of it is model `0x100` in the script.
5. `content/hit_boxes.json`: boxes for the courier's models (indexed as `ships.json`) and for each species' models
   (`species` is indexed by species number from 0, so the raiders are entry 2). The raiders in the script are spheres of
   160 for collisions, and the lance hits what the boxes say: keep them to the models' real size.
6. `rules/fight_shape.json` with at least one `launch_types` entry, even if the ship never launches one: without it the
   program has no weapon table and no fight can be made.
7. The species' `fight` names a maker the script registers with `starspeed.species_maker`. The program has no rules of
   its own for the name, so `spawn` and `think` are everything the ships do. Name the script in `game.toml` (`script`):
   the game loads it when it starts, and the pack tool's check reads it to know which makers it registers.
8. A species met on a journey must have a system on the chart (the program asks whether the species has one left).

## The ship

The courier has no rules of her own (`own_rules` is not set), so the program's simple ones read her bays by their
place, not by what the parts are called: the power is five for every working part of every bay; the shields are the
second bay (its first, third, ... sockets face front, the others back); the drive is the fourth bay, a point of speed
for each working part; the lance's shot comes faster for each working part of the last bay (780 less 120 for each, at
most five) and hits harder for each working part of the fourth (150 and 50 for each). So the bays are ordered to
match: cells, screens, eyes, drive, lance. The eyes do nothing in these rules (the radar's range is the cockpit's
`radar_ranges`); they are in the ship for the engine room to show. A hit from a raider breaks parts of one bay chosen
at random, the engine room shows each with its mark, and parts and spares are what is left to spend: the program's
simple rules have no hull, so the courier cannot be destroyed, only stripped. A game that wants a hull and a ship that
can be lost gives its own rules (`own_rules`, see the guides), which is more than an example should hold.

## The pictures

The picture behind the title, the menu, Pause, Settings and the save and load pages is a render of the pack's own
craft (the courier, the raiders, the dart and the missile, with their textures) in a fight over a field of stars.
`tools/title.py` makes it with Blender (`blender --background --factory-startup --python tools/title.py`): where each
craft is, how it is turned and who shoots at whom are the lines under "The picture" in it. Run it again when you
change a model.

The two painted pictures (the cockpit and the depot at Haven) were generated for this pack with an image-generation
tool, from the prompts in `tools/prompts.json`. The original images are far larger than the pack and are not in it:
`tools/pictures.py` reads them from a folder you give it (`title.png`, `cockpit.png`, `depot.png`, `navmap.png`),
averages them down to 640 by 360, shares one palette between them and writes the pictures the pack holds (`title.png`
and `navmap.png`, earlier paintings of the title and the chart, only lend their colours to the palette), then calls
`tools/cockpit.py` (the cockpit's drawn parts), `tools/chart_table.py` (the star chart's sky and its haze) and
`tools/room.py` (the engine room). Run again with the four originals it gives the same files. The small sun of the
star map is rendered with Blender by `tools/suns.py`. Everything else drawn (the warden's sprite included, by
`tools/sprites.py`), the models and the fonts are made by the scripts in `tools/` and make the same files each time.

## Make it your own

1. Change `id` and `name` in `game.toml`, the systems in `clusters/1.json` and the words in `content/screen_words.json`.
2. Change the ship: items in `rules/items.json`, bays in `rules/ship.json`, and the engine room's `SOCKETS`, `BAY_NAMES`
   and `PARTS` at the top of `tools/room.py`, which writes `layouts/engine_room.json`.
3. Change the raiders: their numbers and starting places in `rules/fleet_ships.json` (by hand, or with
   `starspeed-studio . fleet.set people=raiders kind=raider values='{"hull": 150}'`), how they fly by the values of their
   behaviour (`starspeed-studio . fleet.set_behaviour people=raiders kind=raider values='{"stand_off": 600}'`) or by a behaviour of
   your own in `scripts/behaviours/`, their model in `tools/craft.py` (put a model of
   yours beside Kenney's, say how it is turned and sized, what its materials become and where its hit boxes are) and then
   `python3 tools/models.py`.
4. Replace the pictures. They share one 256-colour palette (`tools/palette.py` says which entries are for what).
