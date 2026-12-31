# Architecture

Starspeed is an engine for games made of content packs, and also runs *Lightspeed* (1990) and *Hyperspeed* (1991)
from the player's own game files. No data of those two games is in this repository: the pictures, models, text, music and tables are read from the player's copy when the program starts.
What the repository holds is the program, and the descriptions it needs of where things are in those files and of
how the games' rules use them.

## Layers

A layer uses only the layers above it in this list.

1. `engine/core`: errors (`result<T>`), a byte reader, fixed-point, angle and wrapping types, the random number
   generator (one stream per game, as the original has), `sim_clock`, SHA-256.
2. `engine/ext`: a service registry with decorator chains, an event bus, the discovery of mods and their layering on
   the file system, and the loader of modules and mods in order.
3. `engine/vfs`, `engine/content`: a layered, case-insensitive file system, and the neutral content model (image,
   palette, font, string table, data tables, clusters).
4. `engine/formats`: decoders for the original formats both kinds of game draw with (`original/`: pictures,
   animations, 3D models, dialogue files and the packed tables of the screens), writers for PNG, WAV and MIDI and
   readers of sound files and MIDI (`modern/`). The decoders only the original games read (fonts, packed and program
   files, catalogs, clusters, saved games, text lists, Ad Lib banks and songs) are in `engine/dos16/formats`; the
   readers only the packs' games read (glTF models, Aseprite sprites, PNG pictures) in `engine/wide/formats`.
5. `engine/dos16/import`: recognising the game by its files, the import manifests, and the content-pack exporter.
6. `engine/sim`, `engine/save`: the EnTT world, the schedule, the fixed-step simulation; versioned JSON saves with a
   serializer per component.
7. `engine/render`, `engine/audio`, `engine/input`, `engine/settings`: the `renderer` interface and its indexed
   implementation; the `sound_driver` interface, the MT-32 synthesiser (libmt32emu, optional, from the player's ROMs)
   and the music played on it, the mixer, and a switch over whichever device is in use, with the original games'
   drivers in `engine/dos16/audio` (an OPL2 synthesiser, the vendored ymfm, and the AdLib sequencer; the MT-32 driver,
   which sends MIDI); actions and their bindings; the settings file. The cadence the original games' cockpit is shown
   at is in `engine/dos16/sim`.
8. `engine/platform`: the SDL3 window, input events, gamepads and audio output. This is the only layer that includes
   SDL, and the rest builds without it.
9. `engine/script`: the runtime of mods written in Lua (the vendored `third_party/lua`): one sandboxed state for
   each mod, with its limits and errors, kept from files and the machine. It knows nothing of games:
   `games/common/script` loads the mods and gives them the game. How the program watches a call that runs long (the
   limit a tool sets itself, and the window closed meanwhile) is in `core/script_watch.h`.
10. `games/`: the games themselves.
11. `app/starspeed`: the launcher. `app/studio`: [starspeed-studio](modding/experimental/studio.md), the editor
    of packs' scenes: a core with no window, which every change goes through, its command line and its window.

## The games

Both games run on one campaign (`games/common/campaign`): the world and its rules, journeys, conversations, fights,
saved games and the ending. What differs between the two is data each game's module gives (its `game.json` and the
files beside it) and what the module puts in place of the common services: Hyperspeed's (`games/hyperspeed`) are its
opening and briefing, menus, events, rating and ending.

The launcher makes a host (`games/common/host`), which holds what a run is made of: the player's files and what was
found in them, the registry, the event bus, the loader, the stream of random numbers and the loaded campaign. It
loads two built-in modules through the same loader as mods (`games/builtin_modules.cpp`): the common one, then the
game's own, before any mod. The modules register the rules, each game's start, screens and sound, and the flight
control layers; the launcher asks the host's services for them. The headers a module sees are in
`games/common/hooks`, and are not settled.

How a run goes for each kind of game is a run policy (`games/common/host/run_policy.h`), picked once as the game's
files are found (`games::run_policy_for`): a pack's where they hold a game.toml (`games/wide/host/pack_run.cpp`, the wide side:
the module its manifest names, the mods it bundles and its own script, its data before the modules load and its display
after, its saved games in a folder of its own, its window's title and size), else an original game's
(`games/dos16/host/original_run.cpp`, the dos16 side: the release found by its files, `game_host::open` defined there, its models
drawn by the GPU on request, and each frame of its cockpit held to a 60 Hz display's refreshes). The launcher asks the
policy at each point where the kinds differ, and tests the kind nowhere else.

The kind of game (`hooks::game_kind`, `games/common/hooks/game_kind.h`: an original game or a pack) is decided once, as
the host is opened (`game_host::open` for an original game, `open_pack` for a pack), and the modules see it
(`mod_host::kind`). It picks what each side makes for the game, and nothing else tests it: the common module is given
the makers of its kind (`games::make_side_makers(kind)`) and the scripts the parts and worlds of its kind (the common
module's `builtin_module::scripts`). A pack flies its fights in the wide world only: its cockpits are the wide world's
(`make_wide_cockpit_maker`), its scripts' species fly the wide world, and a pack whose `rules/fight_world.json` names
the original games' world is refused as it loads; a pack that gives no such file flies no fight and has no cockpit
(the cockpit maker says which world it flies, `cockpit_maker::flies`). The original games' fight, cockpit and flat
script world are so made only for an original game.

| Directory | Contents |
|---|---|
| `games/common/campaign` | the game both kinds share; the Settings, Pause and practice menus |
| `games/common/combat` | what a fight is made of in either world: the player's ship and weapons, the species interface and its catalogue, the fight's interface to the screen |
| `games/common/host`, `hooks`, `module` | the host of a run and the run policy's interface; what modules are given to see; the common module |
| `games/common/controls` | flight control layers: from input to what the pilot asks for |
| `games/common/flight`, `space3d` | the flight arithmetic, the cockpit's instruments, the 3D arithmetic |
| `games/common/dialog` | the conversation runner |
| `games/common/trade`, `survey` | the trade model; survey and mining |
| `games/common/screens`, `ui` | the screens both kinds use (the cockpit's frame loop, chart, trade page, engine room, status page, menus, file dialog) and the toolkit under them |
| `games/common/art` | the pictures built into the program for the pages a pack gets by default, their ledger, and the scripts that make them |
| `games/common/animation`, `present` | the animation interpreter; the presentation's interface |
| `games/common/world`, `audio` | the world's components and variables; the names of the sound cues |
| `games/dos16` | the engine parts only the original games run on: their fight's world (`combat`), their fight view, cockpit and opening screen (`screens`), the opening movie (`opening`), their presentation and renderer of models (`present`, `space3d`), their content and pages' layouts (`supply`), their campaign's loading and saved games (`campaign`), their run (`host`), the scripts' flat world (`script`) and their sound drivers' description (`audio`) |
| `games/wide` | the engine parts only the packs' games run on: the wide world (`combat`), its views, cockpit, cinematic camera, scenery and effects (`screens`), the packs' files (`supply`, `pack`), their 3D scenes and rooms (`scene3d`, `room`, and `campaign`, `module`, `script` for what the campaign, the walk and the scripts make of them), the mesh painters (`present`) and a pack's run (`host`) |
| `games/originals` | what the two original games share: one file per enemy species, the ships' numbers, and the registration of both |
| `games/lightspeed`, `games/hyperspeed` | each game's module, import manifest, sound description and conversation graphs |
| `games/long_ebb` | the Long Ebb's module and files |

The libraries of `engine/` and `games/` each have a layer, given in `cmake/layers.cmake`: the core (what both kinds of
game run on), dos16 (the original games and what only they use: their fight's world in `starspeed_game_dos16_combat`,
their content from their files, their fight view and opening screen, their sound drivers' description, the import
and the engine's parts only they use) and wide (the wide world, its views,
the packs' files, scenes and rooms, the pack module and the Long Ebb's, the readers of the packs' files). Each layer
has its directories: dos16 is `games/dos16`, `games/originals`, `games/lightspeed`, `games/hyperspeed` and
`engine/dos16`; wide is `games/wide`, `games/long_ebb` and `engine/wide`; the top (the table of built-in modules) is `games/builtin_modules.*`; the rest of `engine/` and
`games/` is the core. The libraries of each side are made in its directory's own `CMakeLists.txt` (those of the
original games and of the Long Ebb in `games/CMakeLists.txt`), and the configure fails on a library's source outside its
layer's directories. A library links only the core and its own layer; the core links neither side. None breaks the rule now: a link that had to would be listed there with the step
that removes it, and the configure fails on a link that is neither allowed nor listed, or on a listed one that is gone.
The configure reads a library's sources and the sources it hands on (`INTERFACE_SOURCES`) alike, and fails on a source
or a link written in a generator expression it cannot read. The test `layers.includes` does the same for includes,
a file's layer, header, source or piece included into one (`.inc`, `.hpp` and the like), being its directory's; the
games' own tests (`games/long_ebb/tests`) are held to their directory's layer too and may also include the top. Its
list is `cmake/layer_known_includes.txt` (one include: the Long Ebb's test pilot aims with the flat world's `aim_at` in
its branch for a fight not flown wide). The unit tests are built as one program for each layer
(`starspeed_core_tests`, `starspeed_dos16_tests`, `starspeed_wide_tests`, each linking only the core and its own
layer, and `starspeed_unit_tests` for those that need both sides or the built-in modules), so the link shows that each
side's code needs nothing of the other; the configure checks every chain of their links
(`starspeed_check_layered_programs`). `tools/lint.sh` fails where a directory of the layered code is not read by the
lints that read its layer (the names of games, the original games' species, the hooks' building blocks).

The campaign's class names the two sides only as friends: `original_save_codec` (the original games' saved games,
`games/dos16/campaign/original_save.cpp`) and `wide_campaign_scenes` (the packs' 3D scenes and rooms,
`games/wide/campaign/wide_campaign.h`), whose code reads and keeps the campaign's own state; it declares no member of
either side. The data the program ships for each game's module (`species.json`, `clusters.json` and the rest, read by
`shipped_game_data`) is still one table of the core's campaign, looked up by the module's name.

What both worlds' fights share is in the core's `starspeed_game_combat`: the models' boxes (`combat/hit_boxes.h`), the
ships' stats as data (`ship_stats.h`), the events of a frame and what is in the sights (`fight_event.h`), the weapons
and the tables and numbers a fight is given (`fight_environment.h`), the approach, the fight's interface to the screen
(`fight_sim.h`) and the species as the campaign sees it (`enemy_species.h`). A species' rules are given for each world
apart: the flat world's (`dos_species`, in the original games' `games/dos16/combat/world.h`) and the wide world's
(`wide_species`, in `games/wide/combat/wide_species.h`). The flat world's record of a thing in its fight, and how a
ship of that world takes its stats (`object`, `apply`), are the original games' side's own
(`games/dos16/combat/flat_object.h`), as are the fields of that record a mod's species functions read and write
(`games/dos16/script/lua_flat_fight.cpp`); the wide world's bodies are its own (`games/wide/combat/body.h`), so the
core names no flat-world type. The wide world and most of the hooks include only these (the hooks that paint wide scenes still reach the original fight world through the wide painter); the cockpit's panel lights and the
pause menu's answer, which the hooks and the cockpit's parts name, are in `screens/cockpit_parts.h`, so neither needs
the combat screen's header.

How a game is drawn is split the same way. The core's `starspeed_game_present` holds only the presentation's interface
(`present/presentation.h`: the renderer and the painter of models a screen asks for, what a view and a model to draw
are) and the graphics report; the 3D view's own types (the picture drawn on, the view's window, the rotations from three
angles) are in `space3d/view.h`. Those rotations are the original games' Q15 matrices (`space3d::mat3`, made from 16-bit
angles with their tables). A pack's views give the painters of meshes the same rotations unrounded as well
(`view3d::real_camera` and `draw_object::real_orientation`, `space3d::real_mat3` of `space3d/real_matrix.h`, made from
the wide world's 32-bit attitudes by `screens::real_camera_of`, `real_orientation_of` and `real_view_camera`, and from
16-bit angles by `real_rotation_zyx` and `real_object_orientation`, in `games/wide/screens/real_turns.h`, on the
drawing's side: the fight and what is seen of it, `seen_wide` with the attitude it is turned by, stay in whole numbers),
and where they are given the painters of meshes place and turn a mesh in double precision, so that a large body far off
is placed and turned as finely as its attitude says. Both painters of meshes keep a depth of near / z (1 at the nearest
the original draws toward 0 far off, in a float, the greater kept) and have no far plane, so the GPU draws a ship
however far off it is, as software does (but on a device with only a 16-bit depth buffer, whose far end runs out past some 260,000 units).
A body drawn nearer and smaller than it is, to the same picture (scenery more than 60,000 units off, and the bodies of
the sky), is tested in that depth as at its true distance (`draw_object::nearer`), so that a ship in front of it is in
front though the ship is drawn farther off than the body is (but not with a 16-bit depth, which cannot hold it). A face
laid on another (`mesh_model::part::raised`) is tested nearer only where it is turned to the eye. The original games give none: their painters, and the meshes' Q15 arithmetic without them, are as
they were. The original games' presentation (`games/dos16/present/original_presentation.h`: the
indexed renderer and the original's software renderer of models, `games/dos16/space3d/object_renderer.h`) and their
models drawn by the GPU (`games/dos16/present/original_meshes.h`) are the dos16 library `starspeed_game_dos16_present`;
the truecolour presentation and the painters of meshes (`games/wide/present/mesh_painter.h`) are the wide
`starspeed_game_wide_present`. Neither the core nor the
wide side makes the original games' presentation: the program's common module is given it (`load_common_module` in
`games/builtin_modules.cpp`, `originals::default_rules` for a campaign with no modules), and a pack's truecolour display
replaces it and does not draw with it: a pack's catalogues are stand-ins for its meshes, whose shapes draw nothing, and the
painters of meshes leave out a model they have no mesh for, so a pack with a truecolour display reaches none of the
original games' drawing code. A screen given no
presentation draws no models (`present::make_painter`); the original games' own screens that may be given none (the
opening, the second game's briefing) draw with the original's renderer then (`make_painter_or_original`).

The campaign (`starspeed_game_campaign`, core) makes what each side brings through makers the top level gives a game's
rules with its presentation (`common::side_makers`, `campaign/side_makers.h`): the cockpit of a fight
(`screens::cockpit_maker`), the original games' opening movie and arrival (`screens::opening_maker`; the opening screen
is the dos16 side's), the codec of their saved games (`common::original_saves`; `original_save.cpp` is the dos16
library `starspeed_game_dos16_campaign`, with `campaign::load`, which detects a release of an original and reads its
content), what the wide world's fights are dressed with (`screens::wide_fight_parts`: a system's bodies placed with the
wide maths, the art of the blows) and the packs' 3D scenes and rooms (`common::scenes_and_rooms`: `campaign_scene3d.cpp`
and `campaign_room.cpp`, in `games/wide/campaign`, are the wide library `starspeed_game_wide_campaign`, which reaches the
campaign as its friend, with the walk of `--walk`, `games/wide/module/screen_walk.h`), and the numbers of a default rule
each side keeps its own copy of (the damage unit of the player's ship: the original games' in
`games/dos16/combat/damage_unit.h`, the packs' in `games/wide/combat/damage_unit.h`), and how the default ending rules
reckon how the expedition went (`common::ending_reckoner`, `campaign/ending_reckoner.h`). The campaign gives that
reckoning a record of the expedition with one entry for each species it asks for (`expedition_record`,
`campaign/ending_report.h`): the original games' reckoning (`games/dos16/campaign/original_ending.h`) asks for the first
game's 17 aliens and keeps their record (`ending_state`), its numbers and the sentence plan of the ending's page; a
pack's (`make_own_species_reckoner`, also the default where none is given) asks for the species numbered from 2 to the
game's highest and cuts the outcome by the first game's numbers over them, a species it does not reach counting as gone,
as the record of the 17 counted one with no systems; it has no sentence plan. The table of built-in modules
gives the makers of the game's kind (`games::make_side_makers(kind)`: for an original game the cockpits of its world,
the opening movie, the saved games and the first game's ending record; for a pack the wide world's cockpits, the
opening movie of its title models, the fights' dressing, the 3D scenes and rooms and the record of its own species); `originals::default_rules` gives the original games' to a campaign
run without modules, and a campaign given none has none of those parts (but for the ending, which is reckoned for the game's own species when no reckoner is given). (`games::make_side_makers()` and
`make_cockpit_maker()`, with both worlds' cockpits, are for the tests and tools that run either world without a host.)
The cockpit itself is the core's `combat_screen` (the frame loop, input, ship, messages, pauses, meetings, the drive
and the cockpit's picture) with a screen for each world: `dos_combat_screen` (games/dos16/screens) and
`wide_combat_screen` (games/wide/screens). What only the wide world has (the shake and scrapes of its blows, the
attitude hold's and the flight assist's keys, the thrusters' dial, the windows the view looks out of, the views from
outside) is the wide screen's, reached from the shared loop through hooks at fixed points that do nothing in the
original games' world; whether the cockpit's picture goes over the meshes is the original games' screen's. The scripts are split the same way: the loader (`starspeed_game_script`,
core) is given, by the host from the modules' table for the game's kind, the parts of the API each side brings
(`script/lua_parts.h`: the wide side's `ss.scene3d` and `ss.room`, in `starspeed_game_wide_script`, for a pack) and the
world a species' functions fly (`script/lua_species_binding.h`: the flat world of `starspeed_game_dos16_script` for an
original game, the wide one of `starspeed_game_wide_script` for a pack); `ss.species` keeps the mod's functions, `fight` and its objects' proxies in the core and
asks the fight of the call for the rest.

The subsystems have a page each: [flight](subsystems/flight.md), [combat](subsystems/combat.md),
[3D](subsystems/space3d.md), [conversations](subsystems/conversation.md), [trade](subsystems/trade.md),
[survey and mining](subsystems/survey.md).

## Data shipped with the program

These files describe the games without holding their text, pictures or sound, and are compiled into the program. A
data mod can replace the sound description, the conversation graphs and the ship numbers (see
[modding](modding/README.md)).

| File | What it is |
|---|---|
| `games/<game>/manifest.toml` | where the tables and strings are in the game's program files (see [importing](importing.md)) |
| `games/<game>/sound.json` | where the AdLib driver's tables are, and what each numbered effect starts |
| `games/<game>/mt32.json` | the same for the MT-32 driver |
| `games/<game>/cues.json` | the names the program asks for sounds by, and the effect each plays (`audio::cue_map`) |
| `games/<game>/dialog/*.json` | the conversation graphs: which node of a dialogue file is shown when; no text |
| `games/originals/combat/ship_stats.json` | the enemy ships' numbers, which the original has in its code |
| `games/common/world/world_fields.json` | names for the world's variables |
| `games/originals/world_fields.json` | the names the two original games give theirs |

## Time

The simulation runs in fixed steps, 70 a second unless the settings say otherwise, and the screens advance once a
step. A fight's frame is four of the original's 60 Hz ticks, so 15 frames a second
([combat](subsystems/combat.md#how-long-a-frame-is)).

The window's loop runs the steps by a monotonic clock (`sim::display_clock`, engine/sim/display_clock.h): each pass reads
the clock once, runs the whole ticks due since the last pass (at most eight; the rest of a long stall is dropped, so the
game never spirals catching up), and keeps what is left over, under a tick. A picture drawn in that pass is drawn that part
of the way into the next tick (`ui::screen_context::sub_tick`, 0 to 65535 65536ths), a tick late, so that it shows the time
between two presents and not a whole number of ticks (at 60 pictures a second and 70 ticks, 7/6 of a tick each, with no
10 Hz beat). The part goes into the picture only: the simulation runs whole ticks and never reads it, so a recording, a
replay, a walk and the state's hash are the same with pictures between the ticks and without. A run with no window (a
replay, a walk, a shot, the golden and hash tests) and a window with smooth motion off (`[video] interpolation = false`)
draw every picture at its tick (`sub_tick` 65536, `sim::at_tick`); only a window with it on, the default, gives a part,
and only a screen that says it moves between the ticks (`ui::screen::moves_between_ticks`) is drawn at the display's rate
for it. With smooth motion on and vsync working, the time a pass reads is the refresh its picture is expected to be shown
at (`sim::refresh_grid`, engine/sim/refresh_grid.h: the refreshes found from the times the presents that waited for one
came back, followed by an eighth of each present's distance from them, locked once they come within a tenth of a refresh
on average and let go only over a fifth, or when no present has waited for a refresh for 120 refreshes, the first
present after such a gap starting it again; a picture is expected at the refresh after the one nearest the pass's
wake), not the moment the pass woke, so that what moves goes on by the time between the refreshes it is shown at and
not by the scheduler's lateness. The time run to goes there through `sim::pass_clock`: it is the time asked, but never
goes back, moves on from the last pass's by at least half the time between the two wakes (at most half a refresh; not
at all where the time asked is the very time it stands at) and by at most that time (at least a refresh) and half a
refresh, so that where the time asked jumps (the grid locks or lets go: about a refresh) it gets there over two or
three passes, neither standing still nor running two refreshes at once. Only the moment the ticks are run changes (up
to a refresh and a half earlier); what they do does not. A pass that drew nothing waits until the first wake at which
the time run to reaches the next tick (`sim::next_tick_wall`: with the grid locked, half a refresh before the refresh
before the first refresh at or after the tick, as the time asked goes by whole refreshes; without it, the tick's time
after the wake), so that it neither wakes to run nothing nor waits a refresh too long. Without a locked grid the wake
is taken, as before. Only vsync turned off or another refresh interval forgets the grid; a window hidden or covered for
120 refreshes lets it go stale, and the first present that waits after that starts it again. Tests drive the clock by hand.

What moves between the ticks is a pack game's fight (the wide world): a steady render clock counts the fight's frames at
their average rate a frame behind the newest (`render_clock`), the screen keeps the bodies' places of the last frames
(`smoothed_places`, with each body's count of set-downs so that a body put somewhere is never drawn part of the way
there) and, for a picture between the ticks, puts every body, the one the view is flown from among them, at its place on
that clock while the picture is drawn, then back. The eye of the cockpit's view, a craft's and the turret's is its body's,
so it is on the same clock as what it sees; a view from outside steps its camera once a tick from the bodies on the clock
and draws it between its last two steps. Such a picture keeps the parts of a unit of every place (`seen_wide::part`,
`present::draw_object::part`) for the meshes, which are placed by them at picture resolution on either painter, and sees
the dust from where the eye is drawn. A 3D scene, drawn at its ticks, keeps them in every picture
(`scene3d::screen::draw`): its camera is aimed at a body's fine place, and a body placed at whole units would stand off
that aim by a different part of a unit each tick, which shook a large body far off to and fro by a twentieth of a pixel. What it keeps of the frame's own look (`wide_combat_screen::keep_frames_lights`, taken
once a frame from the newest frame) is only what the frame counts down: which bodies are lit by a hit, the picture each
blast shows, the ray, and which ships are shown as their shield's boxes. Every body is turned as it is where it is drawn
(its attitude on the clock, as its place and the camera are; a shield kept by the body's own attitude, a ship by the
tipped one), never by the frame's, which is a frame or two ahead and changes only when a frame runs. Two rules move the dust then, and they compose without counting a move twice: the
render clock's shift (`flight::dust::project`'s `shift`, whole units, `screens::dust_shift_between`: the specks moved
back by the rule that moved them, the eye's move from where it is drawn to where they were moved for, plus the part of
the last glide of the ship's speed not yet gone, times the drive's pace) is applied first, on every path, and the
finer offset (`eye_beyond`, 256ths of a unit: the specks' finer places, at which the GPU's brushes draw them and to the
nearest unit of which every path plots them) is then only the eye's fraction of a unit; at a tick there is no shift and
the finer offset is what it was (the eye past the place the specks were last moved about). A picture of the
fight under a page (the screen not updated in the game's last tick) is drawn at the clock's last reading, so that the
picture before the page, the ones under it and the first after it go on without a step back. The stars of the sky are directions
and are only turned by the drawn attitude: neither rule moves them. Stars and specks are plotted at the nearest unit of
their finer places (see the world's brushes below), so they move a unit at a time with the meshes. The original games' fights, their 320x200 picture, the 2D starfield, the sky's
worlds and sun, the bursts of a blow and the pages stay at the ticks; so does every picture at a tick, which is why the
picture hashes and goldens are untouched by the clock (the stars and the dust are placed to the nearest unit of their
finer places at a tick too: that rule is not the clock's).

An original game's cockpit (`dos_combat_screen`) tells the window the frames it has made
(`ui::screen::frames_made`), which the original games' run policy gives the loop (`run_policy::cadence_frames`; a
pack's gives none, and its frames are shown as they come); on a display at 60 Hz with vsync and a locked `refresh_grid`, the loop presents at every
refresh and `sim::frame_cadence` (engine/dos16/sim/frame_cadence.h) says, from the refresh each picture is expected at and the
frames made, whether a new picture is drawn or the last one, kept, is presented again, so that each frame stays 4
refreshes (another screen on top starts the cadence again). The rate must be the display's own: one the platform does
not know, taken as 60 Hz for the pacing, is not held. The picture kept is a copy of the whole picture of indices and its
palette; on the GPU executor it is the frame's whole picture (an original game's frame is told whole), presented again
as a whole picture through the executor; where the executor tells a frame in layers (the original games' models drawn
by the GPU) nothing can be kept, and that screen's frames are shown as they come, drawn only when a tick has run as
before. Nothing the game does or draws changes; at other rates the frames are shown as they come.

Presents wait for the display's refresh by default (vsync): the GPU executor's swapchain presents in FIFO, the window's
renderer with `SDL_SetRenderVSync`; low latency asks for immediate, else mailbox, presents (`platform::choose_present_mode`,
engine/platform/present_mode.h, with the fallbacks where a mode is missing). Where the presents do not wait the loop paces
them by its clock (`sim/frame_pacing.h`); where they do, it does not sleep after a present.

## Extending

Behaviour is changed by substitution, not by editing the core. Three things can be substituted:

- files, by a data mod layered over the game's ([modding](modding/README.md));
- rules, species' ships and what happens at events, by a mod of the kind `lua`, whose script
  (`games/common/script`) lays its functions over the program's;
- the flight control layer ([flight](subsystems/flight.md#control-layers)).

The shared code knows no species of the two original games. A game's module registers its species with the host as it
loads: the makers of their rules (`register_species_maker`, and `register_species_from_files` for those built from
numbers in the player's own files), the book of their ships' numbers (`register_ship_stats`, which today only the start-up data check reads: a fight takes its ships' numbers from the content the campaign was loaded with), the stock rules and the
sheet of what a won fight does to the standings (`register_stock_rule`, `register_fight_sheet`), what happens as time
passes in a cluster (`register_story_event`), what its conversations ask for beyond the common actions
(`register_talk_extras`), and the names it gives
places among the world's variables (`common::register_world_fields`). The two originals' modules do this through
`games/originals`; a game made of only the common module starts with none of it, and `tools/lint_species.sh` fails
when a species of the originals is named in `games/common`, `games/dos16`, `games/wide`, `engine` or `app` (the few files it allows are listed,
with a reason each, in `tools/lint/original_species_allowed.txt`).

The campaign is cut into subsystems (`games/common/campaign/subsystem.h`): `chart`, `travel`, `ship`, `fights`,
`trade`, `mining`, `talks` and `ending`. A subsystem is a `campaign_subsystem`: it has a name, the names of the
subsystems it needs (`fights` needs `ship`, `mining` needs `trade`), the catalogue screens it owns, and an `attach`
the campaign calls once as it registers it, in that fixed order, in a `subsystem_registry`. What a subsystem keeps
(its state, loaded data and pictures) is its own and the campaign reaches it through the registry; what is left in
the campaign is the core: the world of systems and speakers, the variables, the clock, the game's flow, saving, the
menus, pause and settings. Today the state is held in the subsystems as plain data and the campaign's methods use it directly; the
state that other subsystems read (the ship, the prices, the journey, the cockpit) is reached through the small
interfaces of `subsystem_services.h`, which the owner implements, so those calls can be answered when a subsystem is absent. `screen_owners()` is the table that gives each screen of the catalogue to one subsystem or to the
core, and a test checks it against `campaign::screen_names()`. Every subsystem is always present today.

How a game is drawn is a service too (`games/common/present`, with each side's in `games/dos16/present` and
`games/wide/present`), for modules built into the program: it makes the
renderer the screens draw with and the painters of their 3D models. The program's own is the originals' 320x200 picture
of palette indices and their software renderer.

Each screen lays itself out in a space of its own (`ui::screen::layout`, 320x200 where it says nothing). The renderer
draws pictures for that space, of as many pixels to a unit as the presentation says; the session tells the pointer in
its units and counts steering as if every space were as wide as the default one.

A pack game's renderer (`render::two_plane_renderer`) keeps the frame in layers: when a screen puts the meshes in
(`renderer::place_layer`), what it has drawn so far becomes the planes under them, the painters' meshes stay a list of
passes on a layer (`render::mesh_layer`), and what is drawn after goes on planes over them that note what each pixel
holds. `session::draw_frame` returns that description (`render::frame`); the software executor
(`render::execute_software`) makes the picture of it, the same bytes as drawing the meshes at once, and the renderer's
own picture (`session::draw`) is made the same way. The original games' renderer tells only its picture.

The GPU executor (`platform::gpu_frame_executor`, engine/platform/gpu_frames.h) makes the picture of a frame on the
GPU, for a window that is the GPU device's own (its swapchain: 8-bit colour, not converted, one frame in flight, the
present mode the vsync setting asks for, as SDL's GPU renderer had it). It is how a pack game's pictures are made
with the GPU in use. There is no drawing on the GPU without it: a pack game's picture is made either wholly by the
executor or wholly by the processor, and where the window cannot be had for the GPU or the executor not made, the GPU
is let go and everything is drawn on the processor. (The studio, which shows its pictures in its own window, has the
painters draw on a GPU and read each picture back.)
The original games, which draw nothing on the GPU, open one only when asked for it (`--gpu-executor` or
`STARSPEED_GPU_EXECUTOR=1`, or their models drawn by the GPU): their frame is
the indexed renderer's whole picture of 320x200 palette indices, sent as the index plane (only the rows that changed)
with its palette, and composed by the same pass (`compose.frag` looks the palette up), so that their picture is the
default path's byte for byte; a lost device or a picture it cannot take leaves them to the window's own renderer as it
does a pack game. The renderer the player chooses (`[video] renderer`, `--renderer`,
`STARSPEED_RENDERER`: auto, gpu or software; `games::present::choose_renderer`) decides only whether the GPU is
opened, and with it the executor (`games::present::gpu_opened`): never for `software`; else for a game that draws on
the GPU, and for an original game only as above. Each plane of the frame is a texture of the picture's size (indices and marks as 8-bit
whole numbers, colours as four, read with `texelFetch`, so no sampler rounds an index); each frame the executor
compares every row it would send with a copy of what the texture holds and sends only the rows that changed, through
one transfer buffer cycled by SDL, and the two palettes (the frame's, and the one the meshes were put in under) only
when they change. One pass draws the picture: the shader (`compose.frag`) lays the layer of meshes on the under planes
and what the over planes hold on that, in whole numbers as the software executor does; the colours laid partly over
pixels that held nothing (`render::cover::blends`) follow as points blended by the GPU, in the order drawn (a channel
may differ by one from the software's rounding). A second pass shows the picture on the swapchain letterboxed as SDL's
renderer placed it, scaled as `[video] scaling` says (`platform::picture_scaling`: the nearest pixel or the linear
filter by a sampler, or sharp-bilinear in `sharp.frag`, which moves each place on the picture to its pixel's centre
but within the seam a whole-number scale leaves; "auto" is the pack's `smooth`, else the nearest pixel), with the F3
overlay over it (drawn from a public-domain 8x8 font; it is never part of the frame), and the pointer is mapped by the
same arithmetic (engine/platform/letterbox.h). Where `[video] correct_aspect` asks for it, a 320x200 picture is placed
in the shape 320x240 (`platform::shown_shape`) and stretched to it, by the executor and by the window's own renderer
(whose logical size is then that shape) alike; the window is sized as a multiple of the shape, and the pointer is
still told in the picture's pixels. Without it the window does not correct the aspect: the 320x200 picture is shown
with square pixels, 16:10 (`view3d::wide_pixels` is a flag of the 3D projection, not of the present).

A layer may be started with several samples a pixel (`mesh_layer::start`), which smooths the meshes' edges; the 3D
scenes of a pack ask for it (`scene3d::screen::assets::antialias`, from `[video] antialias`), nothing else does, and a
layer of one sample is drawn as it always was. The painters then add a pass for each sample (`mesh_layer::pass::sample`),
its meshes placed a part of a pixel aside (`render::sample_place`, `place_mesh`'s `looked_at`), its glows of their usual
size in pixels and seen or hidden sample by sample. Each sample is drawn on a clear picture of its own, and the layer's
picture is the mean of them in whole numbers: the colour of the samples that drew on the pixel, and as alpha their share
of all, so that a smoothed edge is laid over the stars behind it with no dark fringe. In software the samples are drawn on
several threads, and each drawing of the meshes, with one sample or many, is shared among threads in bands of rows
(`core/work_pool`). On the GPU one drawer records them all (`platform::gpu_layer_drawer`, engine/platform/gpu_layer.h): each
sample is drawn on the layer's target, added to a target of half floats (add.frag), and the sums divided (average.frag,
the same arithmetic), for the executor in the frame's command buffer, and for a layer read back (below) by
`gpu_surface::draw_samples`, which reads one picture back; a layer of one sample is drawn by it too, so that its glows
have the pass's depth to be hidden by. Everything a layer needs is made on the device before any of it is recorded
(`gpu_layer_drawer::ready`): making a texture submits a command buffer of SDL's own, at which SDL may move textures in
memory, and before SDL 3.4.24 what an open command buffer had drawn on one so moved was lost. A new target is cleared
once, and that waited for, before anything is drawn on it (`settle_targets`, engine/platform/gpu_parts.h): Intel's Vulkan
driver on Windows now and then gets the first drawing on a new texture wrong, blocks of four by four pixels at a time.
A device that
cannot blend on half floats has each sample of several read back and the mean made on the processor, and there, as where
a layer has a pass the processor draws, the glows are laid with no look at the depth.

The layer of meshes is drawn by the executor itself where its passes allow it: every pass is the GPU painter's (each
holds the draws a GPU takes and its lamps' glows, `mesh_layer::pass::on_gpu`) and nothing was drawn on the layer's
pixels before. Then the executor records, in the frame's own command buffer, each pass's draws into a target of the
layer's size with the painters' pipeline (`sdl_gpu_surface::record_draws`), with a depth of the pass's own (D32 where
the device has it, else D16) and the pass's scissor, a pixel drawn laid over what the passes before drew; then the
pass's glows: for each lamp triangle the painter placed, three discs about its middle laid on in its colour by the
GPU's blending (glow.vert and glow.frag, the same sizes and weights as the painters' glows), drawn where the pixel the
pass left at the middle shows the lamp's own colour (within 4 a channel, as the painters take it; the glows read a copy
of the pass's colours made before them), and of a disc only the pixels where the pass drew nothing in front of the
lamp's surroundings (`gpu_glow::depth`: the nearest the lamp's own plane comes as far off as the glow reaches, and that
reach nearer, against the pass's depth, as the software painter does); and the compose pass reads that target where it read
the layer sent. Nothing is waited for or read back, and no picture of the layer is made on the processor. The passes
stay on the layer: if the renderer later makes that frame whole (a palette change with colours waiting, a read of the
page) it draws them on the GPU and reads the picture back. A layer with a pass drawn on the processor alone (the mask a
body's fade cuts into it, the software painter's; or pixels laid on it at once, as a 3D scene's fade lays its colour
with `mesh_layer::fill`) is not drawn in the frame's command buffer: its passes are drawn one by one
(`render::draw_layer_passes`), the GPU painter's on the GPU and read back, and the layer is sent as a plane. A screen that reads the page (a dissolve's snapshot) makes the renderer make the frame
whole in software first, as it always does; the description is then a frame without a layer. Where the executor does
not make a frame, the layer's passes are drawn when it is presented, whatever becomes of it after
(`sdl_platform::present_frame`), so that none holding the device's meshes is left for a later tick. A frame the executor cannot take (planes shorter than
the picture) is made in software and shown through the executor as a whole picture; one it cannot show even so (a
picture wider or higher than 16384 pixels) has the executor given up, and the GPU with it: the window is given back to
a renderer of its own and every frame after is made in software, its meshes too. A device that fails gives the window
back the same way. While the window is the GPU's there is no SDL renderer, so
SDL's lost-device event (`SDL_EVENT_RENDER_DEVICE_LOST`) does not come: a lost device shows as a command buffer, a
swapchain picture or a submission refused, and each of those is taken as the device failing.

Where the executor's picture differs from the software executor's: the colours laid partly over pixels that held
nothing are blended by the GPU one at a time, each rounded on its own, so a pixel with one or two of them may differ by
one in a channel and one with three or more may drift further (the tests hold every such pixel to 2, and every other
pixel byte for byte); the GPU lays only those within the over planes' rows (`over_top` to `over_bottom`), where the
software executor lays every one, which is the same picture while the renderer's rows take in every such colour, as the
two-plane renderer's do; a whole RGBA picture is shown as opaque, its alpha not used; and where the executor draws
the layer of meshes, the glows: each disc is blended by the GPU, which rounds where the processor drops the fraction,
so a pixel may differ by up to one in a channel for each disc laid on it, 3 for a lamp of one triangle and more where a
lamp of many triangles is far off (the tests hold the glows' pixels to that, and the meshes' pixels byte for byte), and whether a lamp is in sight is taken from the colour its pass left at its middle, where the painters
take it from the colour there once the glows laid before it are on (the same but where an earlier glow has tinted the
lamp's middle). A pixel a pass draws fully clear (a texture's clear texel) also
covers what an earlier pass drew there, where the read back left that pixel as it was.

The world's brushes are drawn by the executor too, where the renderer keeps them (it does while it keeps layers for
the executor: `renderer::keeps_brushes`; the software path never does, and draws exactly as before).
The combat screen's sky and dust (`combat_screen::draw_sky`) are then drawn on the cockpit's picture as ever and also
told as strokes (`render::brush_stroke`: from one unit's middle to another's, a unit thick, in a palette entry, 20
bytes) at their finer places; `cockpit_compositor::show` shows each unit of the view that still holds what the brushes
left as it was before them, and gives the renderer the brushes (`renderer::keep_world`, a `render::world_brushes`),
which leaves those units' pixels open (mark 0, colour wholly clear: a state no drawing leaves) and keeps the colour
each takes on the processor. The executor sends the strokes (only when they changed) and draws them on a target of
the picture's size (brush.vert and brush.frag: each pixel covered by as much of the stroke as falls on it, a box
filter, so that a stroke whose ends lie on the units' middles covers its units' pixels wholly and no other; each
stroke is drawn as the rectangle along and across it, a pixel more each way, so that a long slanting streak reaches no
more pixels than it covers), cut to the view, and a stroke wholly off the view is not told at all; `compose.frag` shows an open pixel in its index's colour with the strokes laid over it, under the meshes. So the
under planes no longer change as the stars and the dust move, and only the strokes are sent for them (in The Long
Ebb's cockpit some 250 strokes, 5 kB, where the view's rows were sent before). The effects of blows (`hit_effects`'
flashes and sparks, `burst_effects`' bursts and the death burst) are offered through the effects' brush
(`renderer::keep_effect`): while a layer is kept and nothing but effects is over it yet, each dot and line is kept
(`render::effect_brushes`: the call, for the processor, and a stroke moved to the blow's finer place; a row of dots one
stroke) and the executor draws the strokes on a second target laid over the meshes and under the over planes; a sprite
of the pack's art is drawn at once, and what follows it too. Wherever a frame is made whole on the processor (the
software executor, the renderer's own picture, a read of the page, a frame the executor refuses), the open pixels take
their colours (`render::resolve_world`) and the effects' calls are drawn (`render::replay_effects`) where they lie in
the frame's order, which is the picture drawn at once byte for byte (the frame tests compare every picture of the
packs' runs so).

The finer places are for drawing only, and pure functions of what the fight already holds: a star's and a speck's
place is the projection's three sums divided once in double precision (`flight::project_point_fine`, rounded to
256ths of a unit) where the whole-number projection rounds the depth to whole units and divides in steps of the focal
length's 256ths, so that at the cockpit's focal length a star moved in steps of some three units; the dust is moved by
the eye's whole units (`flight::dust::advance`), and is drawn as far the other way as the eye is past the place it was
last moved about (in 256ths of a unit, from the wide world's place of the eye); a blow's flash and a burst's parts are
drawn at their places divided the same way. No simulated value reads them. In a pack game's fight (the wide world:
`wide_combat_screen::draw_sky_of_world`) the whole place a star or a speck is plotted at, on every path, is its finer place
rounded to the nearest unit (`flight::sky::project`'s and `flight::dust::project`'s `nearest`), and the finer offset
(`fx`, `fy`) is what is left, at most half a unit; a star's line and a speck's trail keep their offsets from it, and
the dust's finer place counts the eye's part of a unit on the software path too. So on the default and the software
path a star or a speck moves a unit at a time in step with the meshes as the view turns, where the whole-number
projection left it standing for some refreshes and then moved it three units at once (nine in a long view from outside),
and placed a near speck tens of units off; the executor's strokes are where they were (a speck that the whole-number
projection put more than eight units off its finer place, which the strokes then left at the whole place, is now drawn
at its finer place). The original games keep the whole-number projection (`draw_sky_original`), so their pictures are
as they were. Where the executor's picture differs from the software executor's for them: the strokes lie at the finer
places, a unit thick at the picture's pixels with their edges shared by coverage, slanting lines as lines and not as a
unit's steps, and overlapping strokes blended where the processor's last one covers; a stroke is cut to its view but
shows only on the pixels left open (a unit drawn on after the brushes, as a beam over a star, hides it in both, but a
unit drawn after them in the colour they left there is taken as theirs); and the brushes are looked up in the frame's
palette. The tests compare every other pixel byte for byte, and the brushes' own by what they draw: on the units'
middles the same as the software's, finer the light moved by the fraction and kept, a streak along its line.

The original games' models can be drawn by the GPU too, as an option of the settings (`[video] gpu_models`;
games/dos16/present/original_meshes.h). The launcher reads the setting, and `STARSPEED_GPU_MODELS` over it
(`original_models_asked`, graphics_report.h), and asks the run policy whether the run may have them
(`run_policy::offers_gpu_models`: an original game, in a window, on a path that is not software, not recording: a
recording keeps the pointer in the picture's pixels, and its replay draws a pixel a unit). The settings menu then offers
the line, once a GPU is found to be likely as its page is opened (`sdl_platform::gpu_likely`). The session begins with the
original games' own renderer. Between a pass's ticks and its picture the launcher compares the setting with what is in
use: turned on, the platform opens the GPU and hands the window to the executor (`sdl_platform::use_executor`, which
leaves the window's own renderer in place where it cannot), the presentation is told the pixels a unit
(`original_games_presentation::use_original_meshes`, by `original_models_per_unit` from the size the picture is shown at,
again whenever that changes) and the session takes a new renderer from it (`session::renew_renderer`): the two-plane
renderer, whose index plane at k pixels a unit is the indexed renderer's picture a block of k by k pixels a pixel. Turned
off, or with the executor lost, the same steps go back to the indexed renderer. The presentation's painter is the same
throughout, so that a screen keeps the one it was made with: given a layer of meshes it puts the models there, and
otherwise draws as the original painter. The original's renderer still
works out each model as it draws it (`object_renderer::trace`: the level of detail, the plain version, the parts' and
conditions' animation values, the faces in sight and their order, from the BSP tree or the list, the colour of each
polygon, shaded or lit, of each line and of each point); the painter projects what it tells as the original does (256
x / z from the window's centre, divided towards 0), cuts it where it goes behind the eye and to the view's window, and
makes triangles of it in the picture's units: a polygon the hull of its edges' ends grown by half a unit (the original
fills the whole pixels its edges pass through), a line a quad a unit wide, a point a square of one unit. Each thing
drawn is nearer than all drawn before it (its depth is its place in the order), so the GPU draws them as the original's
painter does, coplanar faces and all. Their colours are palette indices, carried in red by a texture of 256 indices,
and the pass says so (`mesh_layer::pass::indices`). A layer of such passes alone (`mesh_layer::indices_only`) is laid on the
under planes as indices, by the executor's compose and on the processor alike (`render::lay_indices`), so that a palette
change later in the frame (a fade, a flash) reaches the models as it does what else is drawn by index. A frame made whole
on the processor (the original games' shake along the rows copies the screen) reads the pass back from the GPU; where the GPU cannot draw it (none,
a lost device) the pass's own drawing is the original renderer's picture of the same models, a block of k by k pixels a
pixel, and the picture the default path's. The screens that draw their models into a picture of their own (the opening
and the arrival, Hyperspeed's briefing) keep that picture as it was without them, and the models
(games/dos16/present/kept_models.h), to draw them again on a layer. The models are drawn
at the picture's k pixels a unit with sharper edges, within about a unit of the original's (the tests hold them to the
original's shape and colours on the shipped models). What the cockpit draws on its own picture after the models
(the beams, a ray, the glare, the bay's doors) goes over them, as in the original (the original games' cockpit asks
their presentation, `original_games_presentation::cockpit_over_meshes`, through the combat screen's
`cockpit_over_meshes`):
the combat screen keeps a copy of the picture as it was before them and one with every byte turned over, draws them on
the picture and on the turned copy alike (a pixel the same on both was drawn by them), shows the picture as it was
before them, and lays what they drew on the renderer after the layer (an indexed picture, its index 0 by a pen). The
pack games keep their order (those under the meshes). The larger picture is shown
4:3 where the 320x200 one is (`platform::shown_shape`, by the game's own size).

Handing the window over while the game runs has two conditions, both kept in `sdl_platform`. On Wayland a window that
has had an OpenGL renderer cannot become the GPU's: SDL keeps its EGL surface as long as the window, the surface holds
the window's one explicit-sync (or FIFO) object, and the Vulkan swapchain's asking for another ends the connection to
the display. So in a run that may switch (`platform_config::executor_switchable`), on Wayland with a hardware Vulkan
device, the window's own renderer is made on Vulkan (SDL's `gpu` renderer) unless `SDL_RENDER_DRIVER` names another;
a window that has been drawn with OpenGL all the same is refused (`use_executor` false, `executor_trouble`), and the
setting is taken at the next start. And the window's renderer goes before a GPU device is opened for the executor:
NVIDIA's driver was seen to crash on Wayland making the swapchain of a device opened while a renderer on a device of
its own was still there.

Mods are written for a version of the mod interface, which each names (`api`); the
[modding guide](modding/README.md#what-stays-the-same) says what stays the same through a version. A manifest can name
the kinds `plugin` and `static` too: the files of such a mod are layered like a data mod's; the program does not run
their code, and says so.

## Tools and tests

`tools/import` is `starspeed-import`, which writes a content pack from a game directory, and `tools/inspect` is
`starspeed-inspect`, which looks inside the program files ([importing](importing.md)). `tools/mt32_render` is
`starspeed-mt32-render`, which plays a MIDI file through the emulated MT-32 into a WAV file, to hear a pack's music
before a cue names it ([MT-32 sound](playing.md#mt-32-sound)); `tools/pack` is `starspeed-pack`
([the pack tool](modding/experimental/pack-tool.md)).

`tests/unit` needs no game files; its tests are built into the four programs named above. `tests/assets` reads the
player's copy and runs only when `STARSPEED_DATA` names it (see the [tests](building.md#tests)).
