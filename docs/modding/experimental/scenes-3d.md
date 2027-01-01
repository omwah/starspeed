# 3D scenes

Experimental: a later version may change any of this. A mod that uses it says `experimental = true` in its
`mod.toml` (a pack's own script always does).

A 3D scene is a short piece of film in the game's own 3D world: the game's ship models placed and moved, seen through
cameras and out of their cockpits, struck, blown up and fired on as a fight shows it, against the rush of the drive,
with words, choices, pictures and a fade over them, and sounds. It is made of no new art: the models, cockpits,
effects, fonts and sounds are the game's own. The program runs the picture, a tick at a time, in whole numbers; a
script tells the story: what is shown, what moves, and when.

A scene is

- a **function** of a script's, registered with `starspeed.scene3d`, which runs as a [thread](README.md#threads): it
  waits for ticks, for a body's motion to end or for the player, and goes on where it stopped;
- and, as it likes, a **set file**, `scenes/3d/<name>.json`, with the bodies, cameras, cockpits and paths it starts
  with, which can be read and judged without running anything.

It plays on a screen of its own, `scene3d.<name>`, over the screen the game is at. The game under it waits as under a
page: nothing of a fight runs under a scene, and a scene is never played over a fight.

What a game needs for scenes:

- fights in the [wide world](fight-world.md): `rules/fight_world.json` with `"world": "wide"`. A game whose fights
  are not wide plays none (`starspeed-pack check` says so);
- a script that registers them: a pack's own (`script` in `game.toml`), or a mod's. A pack of data alone has none, but a
  script of a few lines is enough; menus, sequences and talks may then play them too.

This page goes from an example to the reference: [a first scene](#a-first-scene), [registering](#registering-a-scene)
and [playing](#playing-a-scene) one, [the set file](#the-set-file), the calls of [the scene's
function](#the-scenes-function), [skipping, ending and errors](#skipping-ending-errors), [events](#events),
[checking](#checking-scenes) and [trying](#trying-a-scene) a scene, and the [technical
ceilings](#no-limits-but-technical-ceilings).

## A first scene

The example pack [`packs/examples/small-flight`](../../../packs/examples/small-flight/README.md) has one,
`ashgate_hail`: as the courier comes out of the drive at Ashgate, the wardens' post, a warden hails it and asks its
business. Its fights are wide (`rules/fight_world.json`), and the scene is two files.

The set, `scenes/3d/ashgate_hail.json`: the scene is set in the system it is played for; the courier starts far back,
a warden of the courier's kind and the post's buoy ahead; a camera that chases the courier, one that keeps the courier
and the warden both in the picture, and the courier's own cockpit, the game's:

```json
{
  "format": 1,
  "seed": 2,
  "system": {"at": "trigger"},
  "sky": {"stars": true, "dust": true},
  "bodies": [
    {"id": "courier", "model": "ships:courier", "owner": "player", "at": [0, -30000, 0]},
    {"id": "warden", "model": "ships:courier", "owner": "wardens", "at": [520, -3400, 200], "turn": [200, 0, 0]},
    {"id": "buoy", "model": "ships:buoy", "at": [-260, -3900, -40]}
  ],
  "cameras": {
    "behind": {"of": "courier", "at": [0, -1100, 260], "look_at": [0, 600, 0],
               "motion": {"kind": "chase", "place_lag": 120, "turn_lag": 60}},
    "both": {"of": "courier", "target": "warden", "frame": "ship_and_target", "at": [-700, -1300, 380]}
  },
  "cockpits": {"seat": {"of": "courier", "layout": "ship"}}
}
```

The script, `scripts/ashgate.lua` (the pack's script takes it with `require("scripts.ashgate")`), registers the scene
under the set's name and places it at the moment the courier comes out of the drive there. Shortened:

```lua
local ss = starspeed
local ASHGATE = 2 -- Ashgate's place in its cluster, from 0, as the events give a system

ss.scene3d("ashgate_hail", { skip = "escape", walk_args = { { system = ASHGATE } } }, function(s, args)
  local courier, warden = s.body("courier"), s.body("warden")

  -- Out of the drive, seen from behind: the stars' rush falls away as the courier slows.
  s.view(s.camera("behind"))
  s.drive(100, { along = courier })
  s.drive(0, { ticks = 105, ease = "out" })
  courier:move({ to = { 0, -4700, 0 }, ticks = 210, ease = "out" })
  s.wait(140)

  -- The warden turns to the courier, the two of them in the picture.
  s.view(s.camera("both"), { blend = 35 })
  warden:face({ toward = courier, ticks = 105 })
  s.wait_for(courier)

  -- Out of the cockpit, the hail and its answers.
  s.view(s.cockpit("seat"))
  local answer = s.choice({ speaker = "WARDEN", words = "Wardens' post, Ashgate. Courier, state your business.",
                            answers = { "Fuel, and scrap to sell.", "Put me through to the post." },
                            default = 1 })
  if answer == 2 then ss.talk.open(3) end -- the talk opens as the scene ends
  s.say({ speaker = "WARDEN", text = answer == 1 and "Berth two." or "Putting you through.", key = true, ticks = 280 })
  s.fade({ to = "black", ticks = 35 })
  s.wait(35)
end)

ss.on("drive_exit", function(e)
  if e.system == ASHGATE and e.replaceable then
    ss.play_scene3d("ashgate_hail", { system = e.system }, { place = "instead" })
  end
end)
```

The whole file also keeps the answer in a game variable, offers a third answer only once a fight has been won, and
plays the drive's slowing where the game has the sound. To watch the scene alone, to check it, and to play it in a game:

```
starspeed --data packs/examples/small-flight --scene3d ashgate_hail --args '{"system": 2}'
starspeed-pack check packs/examples/small-flight
starspeed --data packs/examples/small-flight --walk                  (walk: scene3d (ashgate_hail): made (2 playings))
starspeed --data packs/examples/small-flight --replay packs/examples/small-flight/recordings/ashgate.input --shot end.png
```

The recording flies to Ashgate, wins the two fights on the way, and takes the second answer: it ends in the wardens'
talk.

## Registering a scene

A scene is registered in the main chunk of a script (or a file it requires as it loads), with its options and its
function. This one is played over the set of [the set file](#the-set-file)'s example (the bodies `tug` and `hammer`,
the cameras `wide` and `hero`, the path `approach`):

```lua
local ss = starspeed

ss.scene3d("flyby", { skip = "escape", music = "keep", music_after = "keep",
                      on_skip = function(s, args) ss.vars.set("flyby_skipped", 1) end },
  function(s, args)
    local tug = s.body("tug")
    s.view(s.camera("wide"))
    tug:move({ path = "approach", curve = "smooth", ticks = 560, ease = "out", nose = true })
    s.caption({ text = args.title or "HOME", x = 480, y = 40, align = "centre", colour = 255, ticks = 210 })
    s.wait(210)
    s.view(s.camera("hero"))
    s.wait_for(tug)
    s.fade({ to = "black", ticks = 70 })
    s.wait(70)
  end)
```

`scene3d(name, opts, fn)` is called in the main script only (`opts` may be left out: `scene3d(name, fn)`). `name` is
1 to 24 lower case letters, digits and `_`, starting with a letter; no two scenes of the game's scripts share one.

| Option | Meaning | Default |
|---|---|---|
| `skip` | `"escape"`: Escape (or a pad's Back) skips the scene; `"any"`: any key, button or click does; `"none"`: nothing does | `"escape"` |
| `music` | the tune at the scene's start: `"keep"` (what plays goes on), `"silence"`, or a cue of `cues.json` | `"keep"` |
| `music_after` | the tune as the scene ends, however it ends: `"keep"` or `"stop"`, and nothing else (it takes no cue) | `"keep"` |
| `on_skip` | `function(s, args)`, run once as the player skips the scene | none |
| `on_end` | `function(s, args)`, run once as the scene ends by itself (its function returned, or `s.done()`) | none |
| `seed` | the scene's own random numbers' seed, 0 to 2147483647 (with the set file's `seed`) | 1 |
| `set` | the name of its set file in `scenes/3d/`, or `false`: it has none, and makes its bodies itself | the scene's name |
| `walk_args` | a list of argument tables the [walk](#checking-scenes) plays the scene with, one playing (and its branches) each | one empty table |

A scene whose set file is missing (and that does not say `set = false`) is not played: the error stream says why.

## Playing a scene

A scene is played when a script asks for it (from an event's handler: as a request, or placed at one of [the game's
moments](#at-the-games-moments)), when a menu line, a sequence's step or a talk's action names it
([below](#from-menus-sequences-and-talks)), and, for the program's own arrival at home, as [that
script](#the-programs-arrival-at-home) places it.

`play_scene3d(name, args, opts)` asks for the scene. It is a [request](README.md#what-a-handler-may-ask-for): nothing
happens as it is called (and it is not for the main script); the scene is played at the next safe point, as a screen
asked for is opened: over the star chart, the page of a system or a cockpit with no fight on. While a fight is on, it
waits for the fight's end. Asked for from inside a scene, it waits until that scene has ended (a scene takes no
requests: what it asks for, a screen, a talk, another scene, waits for it to go). Beginning or loading a game drops
what was asked before.

- `args`: a table of plain values (numbers, words, true or false, tables of them), copied: the scene's function is
  given the copy. A scene may be played with no arguments (an empty table). `args.system`, a system's place in the
  cluster being played as the events give one (`e.system`), is the system a set's `"at": "trigger"` is in. It must be
  a whole number (`3.0` is taken as 3): any other value stops such a scene from being played, with words in the error
  stream.
- `opts.once` (default `true`): a scene the game has seen begin is not played again in that game. Seen is the game
  variable `scene3d.<name>.seen`, set to 1 as the scene begins, and saved with the game. `play_scene3d` answers
  `false` (and asks for nothing) for a scene seen already, `true` where it asked.
- `opts.place` (`"before"`, `"after"`, `"instead"`) places the scene at a [moment](#at-the-games-moments), in the
  handler of a moment's event. Elsewhere it is taken and checked, and the scene is played at the next safe point.

### At the game's moments

In the handler of an event of [the game's moments](README.md#events-of-the-games-moments) (those whose kind is
"moment": `game_started`, `departed`, `meeting`, `drive_exit`, `arrived`, `docked`, `talk_closed`, `fight_ended`,
`ship_destroyed`, `ship_lost`, `ending_reached`, `base_beaten`), `play_scene3d` with `place` puts the scene at that
moment:

- `before`: the scene, then what the moment leads to. The screen the moment leads to (the cockpit of the drive's rush
  as the ship departs, the first screen of a new game, the ending, the screen a talk's end opens) is held back until
  the scene has ended, and is told of then (its `screen_opened`, and the moments told as it comes on display). A moment
  told as a screen comes on display (`drive_exit`, `arrived`) has that screen on display already: the scene goes over
  it before it has run a tick or been drawn, and it begins as the scene ends (the ship comes out of the drive after
  the scene).
- `after`: what the moment leads to is made and on display, and the scene goes over it as its first page.
- `instead`: the scene in place of the moment's own part, where it has one: its event's field `replaceable` is true.
  At `drive_exit` that is the cockpit's showing the ship come out (the slowing, the stars' rush ending), in a cockpit
  where no fight may come (one with no ships that may fight, no meeting and no warning): the ship stands in the
  cockpit at once, its throttle at nothing, the drive's fall unheard, and the scene plays over it. At `arrived` it is
  the arrival movie of a home base (the docking): what follows the movie comes as the scene ends. The part is only
  left out once the scene has been made: one that cannot be (no wide fights, its set file wrong) leaves it shown, and
  the error stream says why. Elsewhere (`replaceable` false, or a moment with no such field) `instead` is an error,
  which ends the handler as any error does (the mod is switched off).

At most one scene is placed at a moment: the first asked, of whichever mod; any other asked there with `place` waits
as a request does. A placed scene goes ahead of what else waits, and is opened at the end of the tick over whatever
screen is on top then, not only at a safe point; scenes placed at two moments told on one tick (`drive_exit` and
`arrived`) play one after the other, in the order they were placed. Never over a fight: a scene placed at a moment
told while a fight is on (a `meeting` whose fleet attacks) waits for the fight's end, and is then
opened over whatever is on top. Holding a screen back (`before`) and leaving a part out (`instead`) are done only on
the tick the moment is told: a placed scene that has waited (for a fight's end, or for another scene) does neither, and
is opened over whatever is on top. Asked from a handler of a script's own events (`named:`), or from what those events
make, a scene is not placed: `place` counts in the moment's own handler only. `once` counts as anywhere: a scene seen in
the game, or asked once a game and still waiting, is not asked again (`play_scene3d` answers `false`).

### From menus, sequences and talks

A scene is also played, with no arguments, by a line of the menus (`"action": "scene3d", "scene3d": "<name>"`), a step
of a sequence (`{"scene3d": "<name>"}`; the sequence goes on as it ends), both in [the front
end](packs.md#the-front-end-a-title-menus-and-sequences), and by a conversation's actions `scene3d:<name>` (over the
talk, which goes on after it; one its opening runs plays as it opens) and `scene3d_after:<name>` (once the talk has been
talked to its end, before what it ends in: the page of its own an action handed it, or what the game's flow opens then):
see [the actions](dialogue-graph.md#actions). From a menu or a title sequence there is no game in hand: such a scene has
no game's variables to read or write (`starspeed.game.playing()` says whether there is one; `vars` is an error without
one), and is played each time (it is not marked seen). From a talk it is played each time the action runs (a talk's
conditions say when). Each of these plays the scene at once, not as a request: it does not wait for a safe point.

### The program's arrival at home

The program carries a scene of its own for a game's arrival at home: the docking movie of the original games told
again in the game's own star system, with its own ship and cockpit. The ship comes out of the drive short of the home's
docking place (that of `sys.second`, else of `sys.world_still` or `sys.world`, whichever has one), slows, flies in to
it with the station in the picture, comes to the mark seen from the side, and the bay's two doors (panels of the
toolkit's colours over the picture) slide apart over its cockpit. In a system with no docking place the ship comes out
of the drive and makes for the system's second body or its world, and the picture fades. A game's script takes it in
its main chunk:

```lua
require("starspeed.arrival").use()
```

That registers the scene `home_arrival` and places it at each `arrived` whose `home` is true: `instead` of the docking
movie where there is one (`replaceable`), else `before` the screen the arrival leads to (the system's page, a
cockpit the game's flow names, or, in a game without `fights`, the arrival's cockpit). `use` takes a table, and answers the scene's name:

| Key | Meaning | Default |
|---|---|---|
| `name` | the scene's name | `"home_arrival"` |
| `model` | the ship's model, `"<set>:<mesh>"` | `"ships:1"` |
| `once` | played once a game only | `false` |
| `skip` | what skips it, as a scene's `skip` | `"any"` (as the movie) |
| `place` | where it goes where there is no movie to replace: `"before"` or `"after"` | `"before"` |
| `play` | `false`: the scene is registered and placed at nothing; the script plays it as it likes (its argument `system`, the system arrived at, is needed) | `true` |

Where the game has not the ship's model (`starspeed.has_model`) it is placed at no arrival, and the arrival is as it
would be without it; played, it then shows the drive's rush falling off alone. The sounds it plays
(`effect.cockpit.drive_slowing`, `effect.bay.arrival`, `effect.bay.doors_open`) are left out where the game has not
them, with nothing said. Played with no `system` (or one below 0), it is in empty space. It needs a game whose fights
are in the wide world, as every scene does. Without it, a game with fights and no docking movie of its own
(no `models/title.json`) shows the home's page as the ship arrives there; a game without fights has no docking movie,
and shows its arrival at home as any other arrival.

## The set file

`scenes/3d/<name>.json`:

```json
{
  "format": 1,
  "seed": 5,
  "sky": {"stars": true, "dust": true},
  "bodies": [
    {"id": "tug", "model": "ships:tug", "kind": "ship", "owner": "player", "at": [0, -9000, 0]},
    {"id": "hammer", "model": "fleet.hammers:hammer", "kind": "ship", "owner": "warden",
     "at": [5200, 7000, 900], "turn": [200, 0, 0]}
  ],
  "cameras": {
    "wide": {"at": [-3000, -16000, 2200], "look_at": [0, -6000, 0], "fov": 50},
    "hero": {"of": "tug", "at": [-1500, 2600, 600], "look_at": [0, 0, 0], "fov": 60}
  },
  "paths": {"approach": [[700, -4000, 400], [0, 0, 0]]}
}
```

| Key | Meaning | Default |
|---|---|---|
| `format` | 1 | needed |
| `seed` | the scene's own random numbers' (with the option `seed`), 0 to 2147483647 | 1 |
| `sky` | `stars` and `dust`, true or false | stars, no dust |
| `space`, `shape` | the space the scene's words and pictures are placed in, as a [sequence's](../schemas/sequence.schema.json): two whole numbers, across and down | the cockpit layout's |
| `palette_species` | in a game drawn in a palette, the species (by name) whose fleet's colours take entries 192 to 239 | none |
| `bodies` | the bodies, below | none |
| `cameras` | the cameras by name, below | none |
| `cockpits` | the cockpits by name, below | none |
| `paths` | long lists of places by name (2 or more each), for `b:move{path = name}` | none |
| `system` | the star system the scene is set in, below | none: empty space |
| `light` | the scene's own [lighting](lighting.md#one-scenes-own) strengths, over the pack's | the pack's |
| `boxes` | the scene's words and choice boxes by name, as [`layouts/boxes.json`](layouts-boxes.md) has them, over the pack's | the pack's |

A body:

| Key | Meaning | Default |
|---|---|---|
| `id` | its name: 1 to 24 lower case letters, digits and `_`, starting with a letter | needed |
| `model` | `"<set>:<mesh>"`: a model set of the game's (`models/<set>.json` in a pack: `ships`, `fleet.<name>`...) and one of its meshes, by name or by number from 0 | needed |
| `kind` | `"ship"`, `"craft"`, `"missile"` or `"shot"` | `"ship"` |
| `owner` | `"player"`, a species' name, or `"none"` | `"none"` |
| `at` | its place, `[x, y, z]` whole units, or a [place found from a body](#places-found-from-a-body) (of the system's, or of a body before it in the list; not `optional`) | `[0, 0, 0]` |
| `turn` | `[heading, pitch, roll]`, whole degrees | `[0, 0, 0]` |
| `shown` | false: hidden until `b:show()` | true |
| `lights` | the eight optional surfaces' bits, 0 to 255 | 0 |
| `radius` | whole units | the mesh's |
| `eye` | where a pilot's eye is in it, `[x, y, z]` whole units from its centre along its own axes (right, ahead, up) | the cockpit layout's `eye` for the player's ship, its centre for the others |
| `animate` | a [clip of its model](#models-that-move) it plays from the scene's start: `{"clip": "Walk", "loop": true, "speed": 100, "start": 0, "blend": 20}`, only `clip` needed (`format = 13`) | none: it stands as its file leaves it |
| `expression` | the look of its model's [face](#faces) from the scene's start, as `"happy"` (`format = 13`) | none |
| `held` | the part of another body's model that [holds it](#held-by-a-part-of-a-model) from the scene's start: `{"by": "crew", "part": "hand_r", "offset": [0, 2, 0], "turn": [0, 90, 0]}`, `by` (the other body's id) and `part` needed (`format = 13`). Its `at` and `turn` are not used then | none |

The player's ship (the first ship whose owner is `"player"`) is body 0, as in a fight; the others are from 2 on.

A camera is a [cinematic view](layouts-cinematic.md)'s record (`at`, `look_at`, `frame`, `roll`, `fov`, `motion`,
`shake`, `avoid_hulls`), measured from a body (`"of": "<id>"`, in the body's own axes, turning with it) or, without
`of`, from the world itself (its middle, square to its axes). It has no `id`, `label`, `mode`, `for`, `cycle` or
`auto`: the script chooses when it is shown. Its motion is any of the views' (`fixed`, `orbit`, `drift`, `chase`,
`flyby`, with their keys), and moves as a view's does in a fight; ticks are the scene's (70 a second). Its `at`,
`look_at` and a drift's `to` may be as far off as the world goes, 4194304 units each way.

| Key | Meaning | Default |
|---|---|---|
| `of` | the body its place, motion and aim are measured from | the world |
| `target` | with `"frame": "ship_and_target"` (which needs it, and `of`): the second body it keeps in the picture with the first, drawing back until both are in | none |
| `look` | a body it aims at, wherever it goes, instead of `look_at` (not with `look_at`, nor with a `target`) | none |
| `cinematic` | a view of the game's `layouts/cinematic.json` by its name, used as the pack has it: then only `of`, `target`, `look` and `optional` may be given beside it | none |
| `optional` | where `of`, `target` or `look` names a body of the star system that it has not, the camera is not cut to (without it the scene is not played) | false |

```json
"cameras": {
  "wide":   {"at": [-3000, -16000, 2200], "look": "tug", "fov": 50,
             "motion": {"kind": "drift", "to": [-4200, -14000, 2600], "seconds": 3}},
  "hero":   {"of": "tug", "at": [-1500, -2600, 600], "look_at": [0, 0, 0],
             "motion": {"kind": "orbit", "degrees_per_second": 12}},
  "both":   {"of": "tug", "target": "hammer", "frame": "ship_and_target", "at": [-900, -2400, 700]},
  "behind": {"cinematic": "chase", "of": "tug"},
  "pass":   {"of": "tug", "at": [0, 0, 0], "motion": {"kind": "flyby", "ahead": 2600, "side": 900,
                                                     "up": 300, "replace_beyond": 9000}}
}
```

A camera of the world orbits about the world's middle and up, and drifts between places of the world; a `chase` or a
`flyby` follows a body and needs `of`. With `avoid_hulls` (the default) a camera of a body is kept out of the hulls of
the scene's ships and craft that are shown, as a view is in a fight: their models' boxes where the game gives them
(the `ships` set's, and a `fleet.<name>` set's for a body whose `owner` is the species), and otherwise the sphere of
the body's radius; a camera of the world has no body to keep in sight and is not moved. A camera is refused, naming
it, where it names a body the scene has not, a view `layouts/cinematic.json` has not, or for any of the above.

`of`, `target` and `look` may name a body of the [star system](#a-star-system) the set is in (`sys.second`, say).

The star system:

```json
"system": {"at": "trigger", "hide": ["sys.sun"], "fleet": "none", "turned": {"sys.second": 16384}}
```

| Key | Meaning | Default |
|---|---|---|
| `at` | which system: a name of a system of the game's clusters (`"Harbour"`, any case; a system called `here`, `bound` or `trigger` is named by its place); `{"cluster": 1, "index": 4}`, its place in that cluster's file, from 0; `"here"`, the system the ship is at; `"bound"`, the system its journey is bound for; `"trigger"`, the system the scene was played for (`args.system`). Where there is no such system as the scene begins (no game is being played for `here`, no `args.system`), the scene is not played, with words in the error stream | needed |
| `hide` | the system's bodies left out of the scene, by their ids | none |
| `fleet` | `"none"`: no ships of the system (`"default"`, the fleet an arrival there shows, is not read yet) | `"none"` |
| `turned` | the starting turn of `sys.world`, `sys.second` or `sys.sun` (65536 to the turn) in place of the data's; a body that turns turns from there at the data's pace | the data's |
| `frozen` | `true`: the bodies that turn do not | `false` |
| `lamps` | `true`: the [lamps](lighting.md#lamps) of its bodies' models (a station's) light the scene, as they do in flight | `false` |

The system's bodies are all put, or none is: where the game's fights take fewer bodies of a system's scenery or sky
than it has (`rules/fight_world.json`'s `scenery_bodies` and `sky_bodies`), none is shown, as in a fight there. The
error stream (and `--log`) says so, and a place or a camera that names one of its bodies is refused with that cause.
They are built with no random number drawn.

A cockpit:

```json
"cockpits": {
  "seat":   {"of": "tug", "layout": "ship"},
  "aft":    {"of": "tug", "layout": "ship", "window": 2, "hud": "none"},
  "raider": {"of": "raider1", "layout": "raider", "picture": "raider_cockpit"},
  "hornet": {"of": "hornet1", "layout": "craft", "craft": 2},
  "bare":   {"of": "raider2", "hud": "plain"}
}
```

| Key | Meaning | Default |
|---|---|---|
| `of` | the body looked out of | needed |
| `layout` | `"ship"`: the game's cockpit (`layouts/cockpit.json` and its cockpit picture); `"craft"`: a craft's panel of the game's cockpit layout (below); another name: the pack's `layouts/cockpits/<name>.json` (letters, digits, `.`, `-` and `_`, up to 64), a file of the [cockpit layout](layouts-cockpit.md)'s keys, laid out in the same space as the game's cockpit; left out: none. `ship` and `craft` are words of their own here: a file `layouts/cockpits/ship.json` or `craft.json` is not named by them | none |
| `craft` | with `"craft"`: the kind of craft, a number of the game's `launch_types` from 0, whose record of the layout's `crafts` gives its panel, frame and places; left out, or a kind with no record: the missile's panel and places | the missile's |
| `picture` | with a named layout: its picture, a picture of `pictures/` the size of the layout's space | none (the panel is black) |
| `hud` | `"layout"` (with a layout only), `"plain"` or `"none"`, as above | `"layout"` with a layout, `"none"` without |
| `window` | with a layout of the ship: one of its `windows` (0 to 7) to look out of, from its place and turned its way | the eye |
| `fov` | the view's field across, 20 to 120 degrees | the layout's focal length (the game's, without a layout) |
| `ship` | what the panel's lights, bars and gauges show: `"current"`, a copy of the player's ship, or `"new"`, a new ship's fitting | `"current"` |

A cockpit is refused, naming it, where it is of a body the scene has not, where the game has no cockpit picture (for
`"ship"`), no missile's panel nor a panel of the craft's own (for `"craft"`), or no such layout file or picture, where
the layout's space or the picture's size is not the game's cockpit's, or where the layout has no such window.

Each body's model is looked for when the scene begins (a set or a mesh the game does not have stops the scene from being
played, and the error stream says which). The file is refused, naming the place, for anything it does not know or that
is out of range. What later versions read is refused with words that say it is not read yet: a system's `fleet`
`"default"`, a body's `kind` `"scenery"` or `"sky"`, `species` or `launch_type`. What is the script's to say
(`timeline`, `choices`, `on_skip`, `length`, `skip`, `music`, `music_after`) is refused too.

## The scene's function

`fn(s, args)` runs on the scene's first tick, and is run on each time what it waits for has come. Each call of `s`
takes effect at the tick it is made in, in the order made; time goes by only at a wait. The function returning ends
the scene.

### Time

| Call | What it does |
|---|---|
| `s.wait(ticks)` | waits `ticks` ticks of the game's clock (70 a second; 1 or more): the function goes on at exactly the tick it was called in plus `ticks` |
| `s.wait_for(body)` | waits until the body's timed motions (a `move`, a `turn`, a `face`) have ended; a body with a velocity, a follow or a spin never ends them |
| `s.tick()` | the scene's tick, from 0 |
| `s.done()` | ends the scene now (its `on_end` runs) |
| `s.space()` | the width and the height of the space the scene's words and pictures are placed in (two whole numbers: the set's `space`, or the cockpit layout's) |
| `s.random(n)` | a whole number from 0 to `n - 1` (`n` from 1 to 32767), from the scene's own numbers: the same each time the scene is played with the same seeds |

A wait inside `pcall` or `xpcall` works. `starspeed.random` and `random15` raise an error inside a scene (`no
random number of the game's is drawn in a 3D scene: s.random gives the scene's own`): in its function, in whatever
that calls, and in its `on_skip` and `on_end`. This is deliberate: the game's numbers are one stream, which
the fights, the journeys' meetings and a pack's rules draw from, and a scene may be skipped at any tick, played by a
menu with no game, or played again by the walk; were it to draw, how long the player watched would change what the
next fight or meeting draws, and the same keys would not play the same game twice. A scene that needs numbers
of its own uses `s.random` (the same every time with the same `seed`). A scene that must vary with the game draws in
the handler that asks for it, outside the scene, and passes what it drew in the scene's arguments:

```lua
local ss = starspeed
ss.on("system_reached", function(e)
    ss.play_scene3d("dice", {rolled = {ss.random(6) + 1, ss.random(6) + 1}})
end)
ss.scene3d("dice", {set = false}, function(s, args)
    -- args.rolled are the game's draws, made before the scene; s.random is the scene's own
end)
```

A number a scene must carry from one playing to the next (a running score) is kept in `starspeed.store`, which a
scene may read and write.

### The bodies

| Call | What it does |
|---|---|
| `s.body(id)` | the body of the set called `id` (an error if there is none) |
| `starspeed.has_model(name)` | whether the game has the model `name`, `"<set>:<mesh>"`, as a body finds its own: a script may `spawn` a body only where the game has its model, where a set's body whose model the game has not stops the scene from being played. Not only in scenes |
| `s.spawn{...}` | makes a body, with the keys of a body of the set file (below), and answers it |
| `b:move{to = place}`, `b:move{path = places or name, curve = "line" or "smooth", ticks = n, ease = e, nose = true}` | from where it is to `to`, or through the places of `path` (a list, or the name of a path of the set file), in `ticks` ticks; `curve = "smooth"` goes through them on a curve (each stretch between two places takes the same time); `ease` is `"linear"`, `"in"`, `"out"` or `"in_out"`; with `nose` the body faces the way it goes |
| `b:move{to = place, ticks = n, arrive = {x, y, z}, leave = {x, y, z}, nose = true}` | to `to` on a curve that leaves where it is at the velocity `leave` (left out: as it goes now) and arrives at the velocity `arrive` (whole units a second), and then goes on so: two movements joined this way neither jump nor jerk. Not with `path`, `curve` or `ease` |
| `b:where()`, `b:going()` | where it was last drawn, and its velocity (units a second), each `{x, y, z}` |
| `s.where(place)` | the `{x, y, z}` of any place; `nil` for an `optional` one the scene has not |
| `s.offset(heading, pitch, length)` | the `{x, y, z}` of `length` units toward a heading and a pitch, for an offset or a velocity |
| `b:place{at = place, turn = {heading, pitch, roll}}` | puts it there at once (either may be left out), ending its motions |
| `b:velocity{x, y, z}` | from where it is, at so many whole units a second, until another motion |
| `b:turn{to = {heading, pitch, roll}, ticks = n, ease = e}` | turns it (whole degrees) the short way in `ticks` |
| `b:spin{dps = {a, b, c}}` | turns its heading, pitch and roll by so many degrees a second, until another turn |
| `b:face{toward = body or place, ticks = n}` | turns it to face the body (following it as it moves) or the place, in `ticks` |
| `b:follow{of = body, offset = {x, y, z}}` | keeps it `offset` from the other body in that body's own axes, turned as it is, until another motion |
| `b:follow{of = body, part = "hand_r", offset = {x, y, z}, turn = {heading, pitch, roll}}` | has the named part of the other body's model [hold it](#held-by-a-part-of-a-model), until another motion |
| `b:show()`, `b:hide()`, `b:remove()` | a hidden body is in no view; a removed one is gone, and its id may be given again |
| `b.id` | its id |

A place is `{x, y, z}` in whole units of the wide world (24 to a metre): x to the right, y ahead, z up. Angles are
whole degrees: a heading from ahead toward the right, a pitch up, a roll lowering the right side. A body handle is
good in its own scene only; two of the same body are equal (`==`). Wherever a place is given (`at`, `to`, the places of a `path` list, `toward`), it may also
be one of the [places found from a body](#places-found-from-a-body).

### Models that move

A `.glb` model may hold clips (animations: a walk, a door that opens) and named parts (the nodes of the file, and the
joints of a skinned character). A scene plays the clips and turns and slides the parts. It needs `format = 13` in
`game.toml`. The example pack [`packs/examples/small-outpost`](../../../packs/examples/small-outpost/README.md) has a scene
of it.

| Call | What it does |
|---|---|
| `b:animate(clip, {loop = true, speed = 100, start = 0, blend = 0})` | the body's model plays the clip of that name from now, in place of the one it played. With `loop` it comes round for ever; without, it plays once and stays at its end. `speed` is in per cent of its own, from -100000 to 100000 and not 0: below 0 it plays backwards, from its end. `start` is where in the clip it begins, in ticks at its own speed. `blend` is how many ticks it takes to [go over to it](#from-one-clip-to-another) from how the model stood. Gives back how many ticks it lasts, or nil for a loop. The table may be left out |
| `b:animate(false, {blend = 0})` | no clip: the model stands as its file leaves it, at once or after `blend` ticks |
| `s.wait_clip(b)` | waits until the clip has come to its end (an error for one that loops) |
| `s.wait_mark(b, mark)` | waits until the clip the body plays comes to its [mark](#marks-in-a-clip) of that name, or to any mark without one, and gives back the mark's name; nil where the clip ended, was taken away or went with its body before |
| `s.on_mark(function(body, mark, clip) ... end)` | has the function called at every mark any body's clip comes to, until another is given; `s.on_mark(nil)` has none. It may do all but wait |
| `b:turn_part(part, {to = {heading, pitch, roll}, ticks = n, ease = e})` | turns the named part about its own origin, the way a body is turned, in whole degrees of the model's axes, from where it has come to. `{0, 0, 0}` is as the file or the clip has it |
| `b:turn_part(part, {dps = {a, b, c}})` | turns it on by so many degrees a second, until another turn |
| `b:slide_part(part, {to = {right, ahead, up}, ticks = n, ease = e})` | slides it so many units of the scene from where the file or the clip has it, along the model's axes; parts of a unit are allowed |
| `b:express(name, {level = 100, ticks = 0, ease = e})` | the face of the body's model comes to an [expression](#faces), or to `level` per cent of it, in `ticks`; `false` in place of the name for none |
| `b:shape(name, level, {ticks = 0, ease = e})` | one shape of the face comes to `level` per cent and the others stay as they are |
| `s.wait_part(b, part)` | waits until the part's turn and slide have ended (an error for one that turns on and on) |

```lua
local crew, lock = s.body("crew"), s.body("airlock")
s.wait(lock:animate("Open"))                      -- the door opens, and stays open
crew:animate("Walk", { loop = true })
crew:move({ to = { 0, 120, 0 }, ticks = 140, nose = true })
s.wait_for(crew)
crew:animate("Wave")
s.body("turret"):turn_part("gun_head", { to = { 90, 20, 0 }, ticks = 70, ease = "in_out" })
```

- **What is in a model**: starspeed-studio lists the clips and parts of a model and plays them, and a name a model has
  not is refused with those it has, by the scene and by `starspeed-pack check`. A clip with no name in the file is
  `clip 1`, `clip 2` and so on, by its place in it.
- **What goes with a part**: everything below it in the file's tree, and the [lamps and emitters](lighting.md#a-lamp-or-an-emitter-on-a-part)
  that name it.
- **It is a picture only.** A body's place, its radius and its hull are those of the model at rest, whatever its clip
  does: move the body itself with `b:move`. A model whose clip reaches far out of it (a boom that unfolds) wants a
  `radius` in `models/<set>.json` that takes that in, or it may be left out at the edge of the picture.
- A clip that walks on the spot goes with a `b:move`: choose the `speed` and the `ticks` so that the feet do not slip.
- Between two ticks the picture shows the clip that far on, so it is as smooth as the picture is fast.
- **Several at once.** Each model that plays a clip is bent by the processor for every picture, whoever draws it:
  the cost goes with its corners. Ten characters of 500 to 1500 triangles cost little on a slow machine; give a
  character of many thousand triangles [coarser forms](ship-content.md) for when it is small.

#### From one clip to another

Without `blend` a model changes from one clip to the next in an instant. With it, each part goes from how it stood to
how the new clip has it, slowly at first and at last. The old clip plays on meanwhile, so that a walk does not freeze
as it turns into a run. 10 to 20 ticks suit a character. A blend that another comes upon is not broken off: the
third clip blends from what was seen. `s.wait_clip` and the ticks `b:animate` gives back count from the call, not
from the blend's end.

```lua
crew:animate("Walk", { loop = true })
s.wait(140)
crew:animate("Idle", { loop = true, blend = 15 })
```

#### Clips that several models share

Free packs of characters often put their animations in a file of their own, made for one skeleton that all the
characters have. Name such files as `clips` of a mesh in `models/<set>.json`, and their clips are the model's too:

```json
{"meshes": [{"name": "astronaut", "file": "astronaut.glb", "clips": ["crew_moves.glb"], "scale": 24, "radius": 54},
            {"name": "marine", "file": "marine.glb", "clips": ["crew_moves.glb"], "scale": 24, "radius": 54}]}
```

- The files are in `models/` too. What else they hold (a model to show the clips on) is not used.
- The parts go by their names. The clips turn them as they are; where a clip moves a part from its place, the move is
  measured by the model's own limbs, so that a short character is not stretched to a tall one's size.
- A file whose clips are not made for the model's skeleton is refused, with the part at which they differ: one the
  model has not and on which others hang, one that hangs on another part than in the file, or one that stands another
  way at rest. The model then has its own clips only; `starspeed-pack check` reports it as an error.
- A part at the end of a limb may be missing (a finger, a tail): nothing moves in its place, and the check warns.
- Where two files have a clip of one name, the model's own comes first, and then the files in their order.

#### Marks in a clip

A mark is a named moment of a clip: a foot comes down, a door is open. The list of the models names them, in
seconds from the clip's start, for the file the clip is in, so that all who share a clip share its marks:

```json
{"meshes": [...],
 "marks": {"crew_moves.glb": {"Walk": [{"at": 0.22, "name": "step", "sound": "effect.step"},
                                       {"at": 0.68, "name": "step", "sound": "effect.step"}]},
           "airlock.glb": {"Open": [{"at": 1, "name": "open"}]}}}
```

- A mark's `sound`, a name of `cues.json`, is heard as the clip comes to it while the body is shown. It needs no script.
- A script waits for a mark with `s.wait_mark`, or has a function called at each with `s.on_mark`.
- A mark is come to on a tick of the scene, the first at which the clip is at it or past it, so it is the same in
  every playing, however fast the pictures come. One at the clip's start is come to on the tick after the clip begins.
- A clip that loops comes to its marks on every round, and one that plays backwards comes to them from the other side. A
  clip so fast that it passes a mark several times in a tick comes to it once.
- A clip that another takes the place of comes to no more marks, though it is still seen while the two blend.

```lua
lock:animate("Open")
s.wait_mark(lock, "open")
s.on_mark(function(body, mark)
  if body == crew and mark == "step" then
    s.burst{ effect = "dust", body = crew }
  end
end)
```

#### Held by a part of a model

`held` in the set file, or `part` in `b:follow`, puts a body in the hand of another: it goes and turns with the named part,
whatever clips and turns move it, with its lamps and its particles. `offset` is how far from the part's origin its
middle is, in units of the scene along the part's own axes; `turn` is how it is turned there. Both are zero if left
out. How a part's axes lie depends on who made the model: try the turns in starspeed-studio until the thing lies right.

- What is held may hold or lead others itself, and may play clips.
- It is a picture only, as a clip is. For the rest of the scene (the ends of moves, `b:where()`, what a shot aims at)
  a held body is at the middle of the one that holds it.
- It is let go by the next motion it is given. From the middle of its holder: give it a place first
  (`b:place{at = ...}`), where it is to lie.
- When the body that holds it goes, it stays where that one was.

#### Faces

A `.glb` model may hold **shapes**: further places for the points of a mesh, a smile, a shut eye, an open mouth. The
glTF format calls them morph targets, and Blender calls them shape keys. Nothing has to be written for them: a clip that
moves them plays as any clip does (eyes that blink as a character stands), and `b:shape("smile", 100)` gives one of them
to the face. What a script gives comes on top of the clip's, and a shape goes no farther than its whole unless the clip
or the level by itself does.

The list of the models may make **expressions** of the shapes, each in whole per cent, so that scripts need not know how
a face was made:

```json
{"meshes": [{"name": "officer", "file": "officer.glb", "scale": 24, "radius": 42,
             "expressions": {"happy": {"smile": 80, "eyes_smile": 70}, "worried": {"frown": 100, "eyes_wide": 30}},
             "mouth": {"open": "mouth_open", "round": "mouth_round", "level": 70}}]}
```

```lua
officer:express("happy", { ticks = 20, ease = "in_out" })
s.say{ speaker = "Officer", text = "Good morning!", body = officer, letters_per_second = 24, key = true }
officer:express(false, { ticks = 20 })
```

- `b:express` takes the name of an expression, or that of a shape, which then is an expression by itself. An expression
  takes the place of the one before, and of what `b:shape` gave.
- **The mouth moves by itself** while the body says a line (`body` in `s.say` and `s.choice`): it opens for the vowels,
  closes for a pause and for the letters said with the lips, and is shut when the line ends, is taken away, or is shown
  whole by a key. It goes by the letters as they are typed out or, where the words are there at once, by fifteen letters
  a second. The same line moves it in the same way every time. It does not listen to a voice.
- `mouth` says what a model speaks with. `open`, `wide` and `round` name shapes (for "ah", "ee" and "oh"); only one is
  needed. A model with no such shapes may have a jaw: `{"jaw": "jaw", "turn": [0, -15, 0]}` names a part and how it is
  turned when the mouth is wide open (heading, pitch and roll). `level` is how far the mouth opens, 0 to 1000 per cent.
- Without `mouth` it is looked for by name, whatever the case and the signs between: a shape `mouth open`, `jaw open` or
  `viseme aa` to open it, `mouth wide` or `viseme e`, `mouth round` or `viseme o`, and, where no shape opens it, a part
  `jaw`. A model that has none of them speaks with its mouth shut.
- A shape or a part that the list names and the model has not is left out, and `starspeed-pack check` reports it.
- A mesh and its coarser forms have shapes of their own. A form without them keeps its face still, which is not seen
  from so far off.
- Shapes cost only what they move: a face of a thousand points adds little to a model that plays a clip.

### Movements and timelines

`require("starspeed.movements")` gives the movements a body can be given by name, and
`starspeed.register_movement{name, version, title, params, run}` adds one. The program has `starspeed.fly_to`,
`fly_past`, `move_to`, `stop`, `coast`, `orbit`, `dock`, `follow`, `face`, `face_place`, `turn_to` and `place`, and for the camera `starspeed.camera_hold`,
`camera_push_in`, `camera_pull_back`, `camera_pan`, `camera_orbit` and `camera_follow`
([the studio's page](studio.md#camera-movements) says what each does). A pack's own go in
`scripts/movements/*.lua`: the game loads them, and [starspeed-studio](studio.md) reads them to make its forms. A
released movement does not change; a better one takes the next `version`. `run(s, body, p, ticks, later)` gets the
scene, the body, the values and how long it lasts; `later(offset, fn)` calls `fn` so many ticks after its start.
A movement with `moves = "camera"` is given `camera` in the body's place: `camera.new(record)` makes a camera of
the scene from a set file's keys, and `camera.pass(records, ticks, ease)` cuts to the first and goes through the rest
in turn over `ticks`.

`require("starspeed.timeline")` plays a scene written as a table of clips on beats (movements, camera shots, sounds,
music, [clips of models](#models-that-move), [expressions](#faces) and patterns of them), which is what the studio writes; the module's first
lines say the table's form. Its
times are turned into ticks from the scene's start, so that nothing drifts.

### A star system

A scene may be set in a star system of the game's: its world, its still mesh, its second body (a station, say) and its
sun as a flight there has them, built from the same data by the same code (the pack's `content/cockpit.json`
`scenery`), turning as they turn there. Without one, a scene is empty space with stars. Its coordinates are the
system's own, the fight's space: the origin is where a ship comes in to it.

The system is the set file's [`system`](#the-set-file), or the script's:

| Call | What it does |
|---|---|
| `s.system{at = ..., hide = {...}, turned = {...}, frozen = true, lamps = true}` | sets the scene in the star system `at`, with the keys of the set file's `system`; only before the scene's first wait, and only in a scene not in one already |
| `s.has(id)` | whether the scene has the body `id` (of its own, or of its system: a body of the system's sky too); for `"<body>.dock"`, whether it has that body and the body has a docking place |
| `starspeed.system_name(index)` | the name of the system at `index` (from 0) of the cluster being played, as the events give a system (`e.system`), or nil; with no game begun, of the cluster a game begins in. Not only in scenes |

The system's bodies have ids of their own, the same for every system:

| Id | What | There where |
|---|---|---|
| `sys.world` | the world | the pack shows the system's world (its `scenery.models` place) |
| `sys.world_still` | the world's still mesh | the place has `still` |
| `sys.second` | the system's second body (a station, say) | the place has a `second` body |
| `sys.sun` | the sun | the pack shows the system's sun |
| `sys.<body>.dock` | the docking place of that body: its mark and the attitude it asks of a ship, in the body's own axes | the body has a `dock` |
| `sys.arrival` | the place a ship comes in at: the origin | always |

A body of the system is a body of the scene: `s.body("sys.second")` answers it, a camera may be of it, look at it or
frame it, and `b:follow{of = ...}` and `b:face{toward = ...}` may name it. It is never moved by the script: it keeps its
place and turns as its data says (`b:move`, `b:place`, `b:remove` and the other motions raise an error naming it); it
may be shown and hidden, and turns on while hidden, so that it is shown again where a flight has it then. A world or a
sun the pack puts in the system's sky (at its true size and distance, `sky`) is drawn as a flight there draws it and may
be named by `s.has`, `hide` and `toward` only: it is too far off for a place or a camera to be measured from. Showing a
system changes nothing of it in the game: not its owner, its deposits, what was beaten there, nor whether it was
visited.

#### Places found from a body

| Place | Where |
|---|---|
| `"sys.arrival"` | the origin, where a ship comes in to the system |
| `{of = body, at = {x, y, z}}` | `at` in the axes of the body (right, ahead, up) from its middle, as it is at the tick the place is given (a body of the scene or of its system; a handle or an id) |
| `{dock = "sys.second.dock", offset = {x, y, z}, turn = "dock"}` | `offset` along the axes of the body's docking place from its mark; with `turn = "dock"`, a body put there (`b:place`, a set file's `at`) takes the mark's attitude, and one moved there (`b:move{to = ...}`) turns to it over the same ticks (unless it has `nose`) |
| `{toward = body, distance = n}` | `n` whole units from the origin toward the body (a body of the sky too): where to look for a world drawn in the sky |

Each of the last three may say `optional = true`: where the scene has not the body it names (a system without a second
body, say), the call does nothing (a camera that names one is not cut to). Without it, that is an error: the call
raises one naming the body, and a set file's camera or body that names one stops the scene from being played, with
words in the error stream.

### The cameras

| Call | What it does |
|---|---|
| `s.camera(id)` | the camera of the set called `id` |
| `s.new_camera{id = name, ...}` | makes a camera with the keys of a camera of the set file, and answers it; `of`, `target` and `look` may be body handles or ids |
| `s.view(camera)` | cuts to the camera (or to a cockpit: [below](#the-cockpits)): from this tick on, the picture is its view, and its motion begins afresh (a chase at rest behind its body, a flyby put out ahead of it) |
| `s.view(camera, {blend = ticks, ease = e})` | goes from the camera shown to this one over `ticks` ticks instead of cutting: the place in a straight line, the heading, pitch and roll the short way, the field of view evenly, as `ease` says (`"linear"`, `"in"`, `"out"` or `"in_out"`, the default). Both cameras go on moving meanwhile. With no camera shown yet it is a cut; a blend begun during another starts from the picture as it is then; a cut ends a blend |
| `s.shake(amount, ticks)` | shakes the picture as a blow of `amount` (0 to 256) that dies away evenly over `ticks`; each camera shakes by its own `shake` per cent of it (100 by default), and the picture out of a cockpit moves to and fro as a fight's does at a blow on the ship (by the pack's `shake_most` pixels at 256, `rules/fight_world.json`). A new shake takes the place of the last |

Until the scene cuts to one, the picture is its set's first camera's (in the file's order; an `optional` camera of a
body the scene has not is passed over), or, with none, a view from the world's middle looking ahead. A blend is between
outside cameras: from a cockpit, `blend` is a cut.

### The cockpits

A cockpit is a pilot's view out of a body: any body, the player's ship, a craft, a species' ship. The view is from the
body's eye, along its nose, turning as it turns, and the body itself is not drawn; every other body is. Over the view
is what the cockpit's `hud` says:

- `"layout"`: the cockpit's layout, as a fight has it: its picture, with the view in its window, and its instruments,
  driven by the script's readings (below): the speed slider and its throttle tick, the gun's meter, the missiles, the
  fuel, the bars and the gauges (those of the hull and the shields from the readings, the others from the ship), the
  lights of the panel (from the ship), the lamps, the compass, the flight path marker, the sight, the mark on the
  target (or the bracket, in a layout with no mark of its own), the target turning in the display and the bar of its
  hull, the radar (the scene's bodies, as a fight's radar marks them, the target boxed as the layout's mark says), the
  gauges' plates, the line under the view and the word that names the view. A craft's cockpit (`layout` `"craft"`)
  is its panel as a fight has it when the craft is flown: the view across the top, the panel under it with the
  craft's hull, speed and blasters' charge as pieces risen, the ship's bars gone dark as its systems are, the radar,
  the craft's frame over the view, the sight and the view's word;
- `"plain"`: the plain view of a fight with no cockpit picture: the view at the top left, its sight, and under it the
  lines `SPEED n  HULL n%` and the message, in the layout's message colour. Its places are the original games' (a
  view of 320 by 150 in a space of 320 by 200) taken across and down to the layout's space;
- `"none"`: the view alone, filling the whole picture.

A cockpit with a layout uses that layout whatever its `hud`: its focal length, its plain view, the colours of its sight
and its lines.

| Call | What it does |
|---|---|
| `s.cockpit(id)` | the cockpit of the set called `id` |
| `s.new_cockpit{id = name, ...}` | makes a cockpit with the keys of a cockpit of the set file, and answers it; `of` may be a body handle or an id |
| `s.view(cockpit)`, `s.view(cockpit, {hud = h})` | cuts to the cockpit: from this tick on the picture is its view; `hud` (`"layout"`, `"plain"` or `"none"`) in place of the cockpit's own for this shot. A cockpit is always cut to (`blend` and `ease` are refused) |
| `s.readings(cockpit, {...})` | what its instruments show, from this tick on; each call changes what it gives and keeps the rest |

The readings, nothing of them read from the game's ship (the numbers whole, any a 32-bit number holds where no range
is given: an instrument shows what is past its ends at them):

| Key | Meaning | Before it is given |
|---|---|---|
| `speed` | the speed slider's reading, in its units (the layout's `slider.full` at the top) | 0 |
| `throttle` | where a slider with a throttle tick puts it | no tick |
| `hull` | per cent: the bars and gauges of the hull | the ship's |
| `shields` | `{before, behind}`, per cent: the bars and gauges of the shields | the ship's |
| `fuel` | the tank, 500 full | 500 |
| `missiles` | carried, as the crosses show them | 0 |
| `gun_wait` | the gun's meter: what it has still to wait | 0 |
| `target` | a body (a handle or an id) marked as the chosen target, turning in the display and boxed on the radar; `false`: none | none |
| `target_hull` | per cent, 0 to 100: the bar of the target's hull | 100 |
| `message` | the line under the view | none |
| `lamps` | the layout's lamps in order (16 at most, the layouts' technical ceiling), each `true` or `false`; `false`: as a fight has them (the lamp of the window looked out of) | as a fight has them |
| `flight_path` | `{x, y, z}`, the way the body goes in the world's axes (only the way counts): the flight path marker, in a layout that has one; `false`: none | none |
| `compass` | `{bearing, elevation, name, in_sight}`: a place chosen, `bearing` whole degrees round to the right of the nose (-360 to 360), `elevation` above the level (-90 to 90), its `name` on the compass's plate, `in_sight` the lamp of the nose on it; `false`: none chosen. A compass dial shows it where its part is fitted and working | none |
| `label` | the word that names the view, in the window's corner (the layout's `view_label` place, colour and font); `false`: none | none |
| `label_dim` | `true`: the word dim, as the forward view's is | `false` |
| `charge` | per cent, 0 to 100: a craft's blasters' charge | 0 |

The panel's lights, and the bars and gauges the readings do not give, show the cockpit's `ship`: a copy of the
player's ship as it is when the scene begins, or a new ship's fitting.

### Effects

Blows, blasts, beams and shots are drawn as a fight draws them, with the game's own models, the pack's effects
(`rules/fight_effects.json`: the flashes and sparks of blows, the bursts of blasts, the marks on a window, their
sprites) and its sounds; nothing of them is new art. They draw no number of the game's: what a blast's attitude takes
is from the scene's own numbers.

| Call | What it does |
|---|---|
| `s.blast{body = b, radius = n, keep_velocity = true, sound = cue}`, `s.blast{at = place, radius = n}` | a blast where the body is (the body goes: one of the scene's is taken out, one of its star system's hidden) or at a place (a `radius` is needed there). It is drawn as a fight's: the pack's burst for a body of that radius where its effects have one, else the seven models of a fight's blast (`ships:6` to `ships:12`), the next of them each frame of four ticks, for the fights' `explosion_life` frames; `radius` is the body's own (whole units) unless given. With `keep_velocity` it goes on as the body went by its motions in its last tick (a body just put somewhere, or brought to a body it has begun to follow, went nowhere). It plays the game's sound of a fight's blast (its `cues.json` number 9), or `sound` (a cue, or `false` for none) |
| `s.hit{body = b, weapon = w, result = r, from = body or place, offset = {x, y, z}, damage = n, flash = ticks, sound = cue}` | a blow on the body: the pack's flash and sparks for the `weapon` (`"bolt"`, the default, `"missile"`, `"ram"`, `"beam"` or `"ray"`) and the `result` (`"hull"`, the default, `"shield"` or `"turned"`) where it struck, following the body; the body lit up as a fight's blow lights it (a hull: lit; a shield: its shield's boxes; turned: nothing), or for `flash` ticks. It struck at `offset` (whole units from the body's middle, in its own axes), or on the body's sphere on the side of `from`, or at its middle. On the hull of a body a cockpit of the scene looks out of, it marks that cockpit's window as a fight's blow on the ship marks it (soot and cracks on the side it came to, as many as `damage` makes in the pack's `viewport`, counted as a blow on the cabin where it names one; one mark's worth where no `damage` is given): seen when that cockpit is shown |
| `s.flash{body = b, ticks = n, shield = true}` | lights the body up for `ticks` (as long as a fight's blow does where none is given), or shows its shield as the pack's shield box over each of its hull's boxes (a body without boxes, or one of the star system's, is lit instead) |
| `s.beam{from = b, to = b, ticks = n}` | a beam from one body to the other, as a fight draws an enemy's beam (to the foot of the view where it comes to the body looked out of), for `ticks` |
| `s.shoot{from = body or place, to = body or place, speed = n, model = "set:mesh", effect = "hit", ...}` | a shot (the model, `ships:4` by default) flown straight from `from` at `speed` whole units a second to `to` (a body it follows as it moves); it is taken away as it comes there, and then does its `effect`: `"hit"` (a blow on the body, with the keys of `s.hit`: `weapon`, `result`, `damage`, `flash`, `sound`), `"blast"` (a blast of the body, or at the place, with `radius` and `sound`) or `"none"`. It comes there in as many ticks as its way takes at its speed (1 at the least), and answers one more: `s.wait` of them goes on just after it has struck |
| `b:glow(level)` | the drive's burn at the glows of `layouts/cinematic.json` on the body, `level` per cent (0 to 100, 0: none). Each glow is a point of the ship in the body's own axes (`x` right, `y` ahead, `z` up), and a flame runs back from it along the body's `-y`: its `radius` wide there, white hot at the point and its `colour` along its length, darker toward its tail, from 2.5 to 12 radii long and brighter as `level` goes up where the glow goes with the throttle (whole where not); it flickers a little, the same each time the scene is played. The flame is a mesh drawn with the body, in its place and turned as it is: the body's own hull and anything else nearer hide it (a body drawn as an original game's model, in a game that draws meshes, does not: the burn shows over it), and its throat glows where it is in sight, as `burn_glow` of `layouts/cinematic.json` says. A game whose presentation draws no meshes shows each glow as a disc of its colour instead, of its `radius` (times `level` where it goes with the throttle), over what is drawn. A body looked out of shows none |
| `b:light(id, level)` | how brightly the lamp `id` of the body's model shines, `level` per cent (0 to 100; 100 until set). Its glass on the model dims with it and is dark at 0. The lamps are those of [`content/model_looks.json`](lighting.md#lamps); a body whose model has none takes the line as nothing |
| `b:emit(id, level)` | how strongly the emitter `id` of the body's model gives off its particles, `level` per cent (0 to 100). Until it is set it is 100, or 0 for an emitter with `from_damage`. The emitters are those of [`content/model_looks.json`](lighting.md#particles); a body whose model has none takes the line as nothing |
| `s.burst{effect = name, body = b, offset = {x, y, z}, facing = {x, y, z}, level = n}`, `s.burst{effect = name, at = place, facing = {x, y, z}}` | a burst of the kind of particles `name` of [`content/particles.json`](lighting.md#particles), which must give it a `burst`: off a body, from `offset` in the body's axes (its middle without it) and with the body's own speed, or at a place. `facing` is the way it goes (up without it), in the body's axes or the world's. `level` is 1 to 100 per cent of the `burst` (100) |
| `b:lights(bits)` | which of the body's eight optional surfaces show (0 to 255) |

The `sound` of a blast, a blow or a shot is one that ends by itself: a cue that plays until it is stopped is refused
there (play it with `s.sound`, whose handle stops it). A hidden body shows nothing of a blow (it is heard). What a blow
shows follows its body while it lasts, and stays where it was when the body goes: a body that takes its place after
takes none of it, nor the marks of its glass. A body is lit up as the game's painter lights one: an original game's
model is filled in the flash colour, and a mesh is drawn as it is (as in a fight). The body of a blow, a flash, a beam
or a blast may be a body handle or an id, a body of the star system's too: a blow shows its flash and sparks on a
station; a blast of a world hides it and blows up where it was. Showing them changes nothing of the system in the game.
A blow's flashes and sparks follow the player's Settings switch for them and the pack's `hit_effects`, as a fight's do;
a blast's burst is shown either way.

### The drive

A scene may show the drive: the stars of the sky drawn out into the lines of its rush, as the cockpit draws them
between systems, around whatever the scene shows. Out of a cockpit it is the cockpit's own sight of the drive; from a
camera, the ship is seen against the rush (what a fight's cameras do not show). The bodies of a star system the scene
is set in are drawn against it too, at their places and true sizes. Only the picture changes: no journey is flown and
nothing of the game changes.

| Call | What it does |
|---|---|
| `s.drive(rush)`, `s.drive(rush, {ticks = n, ease = e, along = body})` | the drive's rush from now on: 0, the stars still (as before any `drive`), to 100, the full rush of the drive as the cockpit shows it. With `ticks` it goes from the rush it is at now to `rush` over that many ticks (exactly there at both ends, never going back between), as `ease` says (`"linear"`, the default, `"in"`, `"out"` or `"in_out"`); without, at once. A ramp begun during another goes on from where the rush is then |
| `s.drive{to = rush, ticks = n, ease = e, along = body}` | the same, in one table |

`along` is the body the stars stream from (a handle or an id, a body of the star system's too; `false`: none). The
lines run away from the point it goes toward: the way it went in its last tick where the cockpit layout's sky streams
from motion (`streak_from_motion`) and it moved, else its nose. It is kept until another `along` is given, and is
none once the body has gone. With none, out of a cockpit it is the body looked out of; from a camera, the lines run
from the middle of the view.

The lines are as long as the cockpit layout says (its `streak.light` at the full rush, its sky's `stretch`); the dust,
where the scene shows it, goes by as much faster as the layout's `dust.drive_speed` says at the full rush, in step with
it (it goes by as the camera or the body looked out of goes). A pack whose sky has no stars has no lines to draw.

The drive's hum is a sound like any other: `s.sound` of the game's cues `effect.drive.run` (the spin-up, then the
steady note, until stopped), `effect.drive.loop` (the steady note alone, until stopped), `effect.drive.spin_down` (the
fall) and `effect.cockpit.drive_slowing` (the slowing as the ship comes out), where the game has them. Coming out of
the drive is a ramp of the rush to 0 while the ship slows (`b:move` with `ease = "out"`), as the test fixture's
`drive_out` does ([scenes to watch](#scenes-to-watch)):

```lua
s.view(s.camera("warp"))
s.drive(100, { along = tug })
tug:glow(100)
local hum = s.sound("effect.drive.loop")
s.wait(280)
s.stop_sound(hum, 10)
s.sound("effect.cockpit.drive_slowing")
s.drive(0, { ticks = 70, ease = "out" })
tug:move({ to = { 0, -30000, 0 }, ticks = 210, ease = "out" })
```

### Over the picture

| Call | What it does |
|---|---|
| `s.caption{text, x, y, colour, align, font, ticks, layer}` | words at (`x`, `y`) of the scene's space; `colour` [a colour](packs.md#how-a-colour-is-given) (entries 240 to 255 are the toolkit's colours; 255 the default); `align` `"left"`, `"centre"` or `"right"` of `x`; `font` `"body"` or `"small"` (the cockpit's lettering); `ticks` how long it stays (0, the default: until cleared) |
| `s.picture{name, x, y, ticks, layer}` | a picture of the game's `pictures/` at (`x`, `y`) |
| `s.rect{x, y, w, h, colour, ticks, layer}` | a filled rectangle in `colour`, [a colour](packs.md#how-a-colour-is-given) (entry 0 by default) |
| `s.clear(id)` | takes one away (each of the three answers its number); `s.clear()` takes them all |
| `s.fade{to, ticks, out}` | fades the whole picture to `to` (`"black"`, the default, `"white"` or [a colour](packs.md#how-a-colour-is-given)) over `ticks`; `out = false` fades in from it. A fade out stays until another fade. In a game drawn in a palette the fade is the palette's, and the toolkit's colours (240 to 255) are not faded |
| `s.sky{stars = true or false, dust = true or false}` | the starfield and the dust |

What is over the picture is drawn in the order of `layer` (0 by default), then in the order made, and what has had
its `ticks` is gone. Nothing is moved to keep it inside the picture: words or a picture placed past an edge are cut
there (a caption's `y` is the top of its letters).

#### A scene that is only a picture

A scene needs no camera and no bodies. One registered with `set = false` that places none has the sky behind
(the starfield, which `s.sky{stars = false}` takes away), and what it puts over the picture on top: a picture that
fills its space (`s.space()`: the cockpit layout's, for a scene with no set) covers the sky, and the captions, the
words boxes and the choices are drawn over it as in any scene. So a full-screen 2D page that waits for a choice, plays
sounds and changes as it goes (a game of dice, a notice board, a still with words) is a scene of a few lines:

```lua
local ss = starspeed
ss.scene3d("notice", {set = false}, function(s, args)
    local w, h = s.space()
    s.picture{name = "notice_board", x = 0, y = 0}          -- pictures/notice_board.png, w by h
    s.caption{text = "WANTED", x = w // 2, y = 20, align = "centre"}
    local answer = s.choice{words = "Take the job?", answers = {"TAKE IT", "LEAVE IT"}, default = 2}
    ss.store.job_taken = answer == 1
end)
```

The game must still fly its fights in the wide world (above): the scene is played on the same screen as any other. It
is checked, walked and tried as any scene is (`--scene3d notice --shot notice.png`, `--answers 1`).

### Sounds

| Call | What it does |
|---|---|
| `s.sound(cue, {fade_in = ticks})` | as `s.sound(cue)`, rising to its volume over `ticks` |
| `s.music(cue, {fade = ticks})` | the tune rises over `ticks`; `s.music("stop", {fade = ticks})` fades it out |
| `s.sound(cue)` | starts a sound of `cues.json` and answers its number (a name the game has no sound of plays nothing, and the log says so once, as for `starspeed.sound`) |
| `starspeed.has_sound(cue)` | whether the game has the sound `cue`: a scene may leave a sound out, unsaid, where there is none. Not only in scenes |
| `s.stop_sound(number, ticks)` | stops it, fading over `ticks` (0: at once) |
| `s.music(cue)` | plays a tune; `"stop"` ends the tune playing |

Every sound the scene started and has not stopped is stopped as the scene ends, however it ends (by itself, skipped,
by an error, or as its screen goes with a game left). The tune follows `music_after`. Sounds are only heard: nothing
the game keeps depends on them, and with the sound off nothing plays.

### Words and choices

| Call | What it does |
|---|---|
| `s.say{text, speaker, box, ticks, key, body, letters_per_second}` | puts `text` in a words box, in place of what the box said; `speaker`, a name over the words (none: no line for it); `box`, the box (below); `ticks`, how long they stay (0, the default: until `s.unsay`, or other words in that box); with `key = true` the function waits for a key, and the words go with it (with `ticks` too, it waits that long at most): it gives back `true` where a key came, `false` where the ticks ran out. `body`, the body that says it: the [mouth](#faces) of its model moves. `letters_per_second`, 1 to 1000: the words are typed out so fast (0, the default: they are all there at once); a key pressed meanwhile shows them all, and the next goes on. Both need `format = 13` |
| `s.unsay(box)` | takes away what the box says (`"words"` by default) |
| `s.choice{words, speaker, box, answers, default, timeout, name, body, letters_per_second}` | puts up the answers and waits for one: it gives back the answer's number in the list (from 1). `words` and `speaker`, a question in the `words` box, taken away with the choice; `answers`, a list of words, or of `{text = ..., shown = true or false}` (an answer not shown is not offered: the numbers are still the list's); `default`, needed, the number of an answer that is shown, taken by Escape and by the timeout (and chosen as the choice comes up); `timeout`, ticks after which the default is taken (0, the default: none, the choice waits for ever); `box`, the box (below); `name`, the choice's name in `scene3d_choice` (1 to 24 lower case letters, digits and `_`; none: its number in the playing); `body` and `letters_per_second`, as in `s.say`, for the question |
| `s.wait_key{ticks}` | waits for a key, `ticks` at most (left out: for ever); gives back `true` where a key came, `false` where the ticks ran out |

The words, the answers and the question are text a script builds as it likes: `("Debt stands at %d"):format(n)`.

A key that goes on is any key or button of the player's, or a click, but Escape (the pad's Back): Escape skips the
scene (where it skips; under `skip = "none"` it does nothing there). While words up have more than one page, Left and
Right, Page Up and Page Down and the wheel turn their pages, and a click in their box shows the next; at a choice the
wheel over answers that scroll is theirs, and a choice of one answer goes through the pages first. What turns a page
neither goes on nor skips the scene (under `skip = "any"` too). In a scene that any key skips (`skip = "any"`),
`wait_key` and a `say` with `key` are errors.

At a choice the keys and the pointer are the default talk page's: Up and Down (passing over nothing: every answer
shown can be taken), Return, the pointer over an answer, a click, the wheel three answers a notch, a click on the
scroll bar; a menu box's lines are chosen as a menu page's are, and the wheel moves them three a notch. Answers
past the room their box has scroll, the chosen one always shown (a scroll bar beside
them says there are more, and which part is shown; a click on it moves them): any number of answers can be reached. Escape takes the default, whatever `skip` says, and
the scene goes on; no other key skips a scene while a choice is up. The scene's tick goes on meanwhile: cameras move,
bodies with a velocity, a spin or a follow move on, words go at their ticks, fades run.

`scene3d_choice` is told as the answer is taken, before the function goes on. What the function writes with
`starspeed.vars` after the answer is the game's at once, and saved with it.

#### The boxes

The words and the answers are drawn in boxes taken from the game's own pages: a `words` box (the default talk page's
words), an `answers` box (its menu of answers, as wide as they need) and a `menu` box (a menu page's lines).
Where nothing says otherwise they are laid out from the default talk page's measures for the game's body font: the words
along the bottom of the picture, as wide as it is less its margins and as tall as a speaker's name and three lines of
words, and the answers
over them, four buttons at most shown and no more than there is room for (more scroll), or as many of a menu's lines
as there is room for over them. The places and sizes a box gives are in the scene's space, and are taken into the
picture; the lines of words are the font's, as it is drawn in the picture, whatever the scene's space. A box says
otherwise, key by key (each over the one before it), in:

1. the pack's [`layouts/boxes.json`](layouts-boxes.md);
2. the set file's `boxes` (the same records);
3. the call's own `box`.

A call's `box` is the name of a box of the scene's (`"words"`, `"answers"` or `"menu"`, or a named box of the pack's
or the set's, of a kind the call takes: `say` takes words boxes, `choice` answers and menu boxes), or a table of a
box's keys (`{x = 40, y = 20, panel = -1}`; for a choice `kind = "menu"` to have a menu), which lies over the scene's
box of that kind. A font a box names is one of the game's (`fonts/<name>.json`): a pack whose `layouts/boxes.json`
names one it has not is refused, a set file's stops the scene from being played, and a call's raises an error.

### The game

`starspeed.vars` and `starspeed.store` work in a scene as in a handler, and what they write is the game's at once
(saved with it, and the same in a replay). The game's own script may write any of the game's variables with
`vars.set_any` and `vars.add_any` (a mod writes its own). Requests (`screen.open`, `talk.open`, `flow.raise`,
`play_scene3d`) wait until the scene has ended.

## Skipping, ending, errors

The skip key is the screen's, not the script's: no script can keep it from working (at a choice, Escape takes the
choice's default instead: [above](#words-and-choices)). Skipped, the scene's thread is
dropped where it waits, its `on_skip` runs once, its sounds stop, and it ends (`scene3d_ended` with `skipped`). Ended
by itself, its `on_end` runs once. `on_skip` and `on_end` are run as a handler is: they cannot wait (`s.wait` there is
an error), and what they draw over the picture is not seen.

An error in the scene's function, or a limit it reaches (the mod's 64 MiB, or the
[`script_instructions`](packs.md#a-limit-on-the-scripts-script_instructions) of a pack that sets them, from one wait to
the next), ends the scene: the log says why, with the file and the line; neither `on_skip` nor `on_end` runs; the
mod stays on. An error in `on_skip` or `on_end` is said in the log and leaves the mod on too. Every call checks what
it is given and raises an error naming the call where something is wrong (an unknown body, camera or path, a value
out of range, a key a call does not take).

A scene is never saved, and no save is made while one plays: it is no checkpoint, it opens no page and the game's
save keys do nothing over it. Beginning a game or loading one ends a scene that plays (its thread is dropped and its
sounds stop); `scene3d.<name>.seen` was set as it began, so a load does not play it again.

## Events

`scene3d_started{name}` is told as the scene's screen first runs, before its function; `scene3d_ended{name, skipped}`
as it ends; `scene3d_choice{scene, choice, answer}` as an answer is taken. All are
[experimental](README.md#3d-scenes).

## Checking scenes

`starspeed-pack check` reads every set file of `scenes/3d/` as the game reads it and judges it against the game as the
launcher loads it, the pack with its bundled mods over it, without running anything (its models, owners, cameras of
`layouts/cinematic.json`, cockpits, star system, boxes and space: see [the pack tool](pack-tool.md#check)). It loads the
game's scripts as the launcher does, and refuses a scene registered with a set file that is not there, and a menu line,
a sequence step or a conversation's action that names a scene no script registers; a set file no scene is played with is
a warning. The schema of a set file is [`scene3d.schema.json`](../schemas/scene3d.schema.json).

What the script does is known only by playing it. `starspeed --data <game> --walk` (see [testing](testing.md)) plays
each scene the scripts register to its end with no player, as `--answers` does: each choice answered at once, each key
waited for pressed at once. It plays the default answers first; then, for each choice that playing met, each other
answer shown there (the defaults after it), and so on down every branch, each playing on the walk's game, which is
thrown away. It plays the scene with each of its `walk_args` tables (with none, an empty one), and a scene whose set is
in the system it is played for (`"at": "trigger"`) at each system of the cluster, unless the table gives `system`. The
walk's game has no journey: a set in the system the journey is bound for (`"bound"`) or the ship is at (`"here"`) is
played at each system of the cluster too, that system taken for the journey's or the ship's. A scene set in a system
of the cluster where the walk's cluster has none is `not played`, which fails the walk.

    walk: scene3d (hail): made (3 playings)
    walk: scene3d (harbour): not made: with the arguments {} at the system 1 (Margin): scenes/3d/harbour.json: the body "tug": 'at': the star system has no body "sys.second" (where it may not, say 'optional')

A scene is `not made`, the failing playing named by its arguments, its system and the answers it was given, where it
cannot be made, where its script ends in an error (a call refusing what it is given, a technical ceiling, an error in
`on_end`), where a camera with `avoid_hulls` false is inside a body's hull at the tick it comes to be shown (cut to, or
the end of a blend to it), where its picture is all one colour at every tick looked at (the ticks 1, 2, 4, 8 and so on
to its end), and where it is still playing after 360,000 ticks, having waited for nothing the player does, with
`skip = "none"` (`--walk-ticks N` plays a scene for N ticks at the most instead). A scene still playing then that can be
skipped, or that waits for the player, is `made`, with a note that it plays until the player skips it or answers
otherwise (a playing that does not end goes down only its first choice of its own, not each time a loop meets it again).
Once a playing of a scene has been seen not to end, its later playings (its other branches, arguments and systems) are
played for 4,200 ticks at the most (a minute of the game's clock), and one cut short so is not judged by its length. The
walk's technical ceilings are 1024 playings of a scene and 360,000 ticks of a playing.

**A menu that loops back.** A choice the scene shows again after each answer (a dice table's ROLL, RAISE and
LEAVE, LEAVE the default that ends it) is a new choice of the playing each time it comes up, so the walk branches at
every one: the default path ends at once, then ROLL and RAISE are each played with the next menu at its default, then
each of them is followed by ROLL and by RAISE again, and so on, three times as many playings at each depth. Such a
scene ends every time, so it is never "still playing"; it is walked until the 1024 playings of the ceiling are spent,
which is slow, and is reported `made (1024 playings; stopped at the walk's technical ceiling of 1024 playings)`. Two
ways keep it finite:

- Count the turns in the playing and stop offering what loops after a few (`shown = false` takes an answer out of a
  choice without changing the others' numbers). The walk then plays every answer to that depth and no deeper, and
  the player meets the same menu until the count is reached:

  ```lua
  local rolls = 0
  while true do
      local more = rolls < 2 -- (a real game might count far more: the walk plays 1 + 2 + 4 + ...)
      local a = s.choice{words = "Roll?", default = 3,
                         answers = {{text = "ROLL", shown = more}, {text = "RAISE", shown = more}, "LEAVE"}}
      if a == 3 then return end
      rolls = rolls + 1
  end
  ```

  This one is walked in 7 playings (1, then 2 after one turn, then 4 after two).
- Give the walk an argument of its own (`walk_args = {{walk = true}}`) and hide the looping answers when it is
  there (`shown = not args.walk`). The walk then plays only LEAVE, in one playing, and nothing of the loop is
  played by it: use it where a turn of the loop cannot fail in a way the walk should find, and try the loop itself
  with `--scene3d <name> --answers 1,1,2,3`. The game never passes `walk`, so the player sees every answer.

For an editor, [`docs/modding/lua/starspeed.lua`](../lua/starspeed.lua) gives the scene calls' arguments and what they
give back as annotations of the Lua language server (LuaLS): put its folder in the editor's library.

## Trying a scene

```
starspeed --data <game> --scene3d <name> [--args JSON] [--answers N,N,...] [--log] [--ticks N] [--shot FILE.png [--shot-tick N]]
```

plays the scene alone, with no game being played (so `starspeed.vars` raises there), in a window or, with `--shot` or
`--ticks`, with none. `--args` is the table it is given, as JSON. `--log` writes a line for each call the scene's
script makes, with its tick. `--shot` writes the picture after the scene's tick `--shot-tick` (0 by default);
`--ticks` stops the scene after so many ticks. `--answers` plays it with no player: its choices are answered at
once, in order, with the numbers given (past their end, or for an answer not shown, the default), and each key it
waits for is pressed at once; without it the scene waits for the player's keys, which a window has and a run without
one has not. With neither, a scene played with no window stops after 360,000 ticks
(about 86 minutes), and the exit status says it did not end.

A pack that asks for [lighting](lighting.md) has its scenes' ships lit from the sun, with shadows, and may have
engines, valves and torn cables give off [particles](lighting.md#particles).

A player may have the edges of the models in 3D scenes smoothed (Settings, Display, Scene anti-aliasing, or `--antialias 4`
beside `--scene3d`; off by default). A script is not told and need do nothing for it: look at a scene both ways.

### Scenes to watch

The example pack's [`ashgate_hail`](#a-first-scene) is one. More, made of the Long Ebb's models, are a mod among the
tests:

```
starspeed --data games/long_ebb --mods tests/fixtures/scene3d --scene3d flyby
```

and one of words and choices over the flyby's set, `hail` (`--answers 2,1` to play it with no window), one of
blows, shots and blasts over it, `strike`, and one of the drive at the system it is played for, `drive_out`
(`--args '{"system": 0}'`).

## Making a video of a scene

```
starspeed --data <game> --scene3d <name> --video FILE.mp4 [--video-size 720p|1080p|1440p|4k] [--video-fps 30|60]
          [--args JSON] [--answers N,N,...] [--ticks N] [--renderer=software] [--no-sound]
```

makes a video of the scene, with no window: its pictures, its sounds and its music, as long as the scene is. The file
ends in `.mp4`, `.mkv` or `.mov`. The video is 1080p at 60 frames a second unless said.

- **The FFmpeg program writes the file**, so it must be installed: on Linux the package `ffmpeg`; on Windows
  `winget install ffmpeg`, or `ffmpeg.exe` in the folder of `starspeed.exe`. `STARSPEED_FFMPEG` may name the program
  by its full path. If it is not found, the game says so and makes nothing.
- **The graphics card draws the pictures where there is one**, else the processor (`--renderer=software` asks for the
  processor). Every frame is drawn however long it takes, so the video is smooth on a slow machine too. A frame
  that falls between two of the game's ticks shows the bodies and the camera part of the way; what is put somewhere,
  and a cut, are shown at once.
- **The sound is mixed as the scene is played**, tick by tick, so it keeps in step with the pictures. It is the
  sound the player's settings choose (the MT-32 or the other). Music the scene keeps (`music = "keep"`) is not
  heard, for nothing plays when the scene starts alone.
- **Where the scene waits for the player**, the video holds what is shown long enough to read it (2 seconds and
  1 second for every 15 letters, 10 seconds at the most), then goes on. `--answers` says the answers taken.
- **A scene that never ends** is stopped after 20 minutes. `--ticks N` stops it after N ticks (70 a second), 6
  hours at the most.
- **The player's settings** choose the sound device only: the video is drawn by the graphics card where there is
  one (only `--renderer`, `--software` or their variables say otherwise) and runs at the game's own speed.
- **No file is written** where the scene's script fails, or where the program is stopped before the video is done.

A file ending in `.png` is one picture instead: of the tick `--shot-tick`, in the size asked for, drawn by the
graphics card where there is one. It shows the same moment as `--shot` does: its choices are answered at once by
`--answers`, and nothing is pressed for the player.

In the studio, `scene.video scene=<name> out=FILE.mp4` does the same (with `size=`, `fps=`, `args=` and
`answers=`; `scene.video_start` for one not waited for), as does the window's **Make a video** button in a scene's workspace.

## No limits but technical ceilings

There is no limit to how long a scene is, how long it waits, how many scenes follow each other, or how many bodies,
cameras, captions or sounds it has. What remains are technical ceilings, kept only so that a damaged or hostile file
or script cannot run the program out of memory or out of its numbers' range; each is said as such where it is met:

| Technical ceiling | Value |
|---|---|
| a set file's size | 16 MiB |
| objects and lists inside each other in a set file | 256 deep |
| bodies in a scene at once | 4096 of its own (those of its star system are not counted) |
| points of one path | 65536 |
| model sets the bodies of one scene are of | 256 (and 128 meshes of each) |
| captions, pictures and rectangles up at once | 4096 |
| sounds that loop playing at once | 4096 (a sound whose cue loops counts until it is stopped or the scene ends; one that does not loop ends by itself and is not counted, nor is a name with no sound: told from the game's `cues.json`, the same with the sound off) |
| cameras of one scene | 4096 |
| cockpits of one scene | 4096 |
| the letters of a cockpit's message, its view's word and its compass's name, and of a speaker's name | 4000 |
| the letters of words said, of a choice's question and of one answer | 65536 |
| the answers of one choice | 4096 |
| a cockpit's lamps | 16 (the cockpit layouts') |
| a place, each axis | 4194304 whole units either way (the wide world's range); a body with a velocity stops at the edge |
| the ticks of one wait, one motion, one blend, one shake or one ramp of the drive | 2147483647 |
| blasts shown at once, shots in flight at once, beams shown at once, blows struck in one tick | 4096 each |
| flashes and sparks of blows shown at once | 64, the fights' own (the oldest goes first) |
| the instructions run from one wait to the next | no limit, or the one the pack sets on a call ([`script_instructions`](packs.md#a-limit-on-the-scripts-script_instructions)) |
| the memory of the script | 64 MiB (the sandbox's, shared with its handlers) |
