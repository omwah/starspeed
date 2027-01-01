# Small Outpost

A small example pack of 3D models that move: two short scenes, a 2D room with sprites drawn from the same models, and a 2D
room with the models themselves, made of data files and one short Lua script. It is experimental, as the pages on
[3D scenes](../../../docs/modding/experimental/scenes-3d.md#models-that-move),
[3D models in rooms](../../../docs/modding/experimental/rooms.md#3d-models-in-a-room),
[speakers that are 3D models](../../../docs/modding/experimental/sprites.md#a-speaker-that-is-a-3d-model) and
[sprites from 3D models](../../../docs/modding/experimental/sprites.md#sprites-from-3d-models) tell.

```
starspeed --data packs/examples/small-outpost
starspeed --data packs/examples/small-outpost --scene3d outpost --video wave.png --shot-tick 600
starspeed --data packs/examples/small-outpost --scene3d watch --video face.png --shot-tick 120
starspeed --data packs/examples/small-outpost --room bay
starspeed --data packs/examples/small-outpost --room bay_watch
starspeed --data packs/examples/small-outpost --talk officer
starspeed-pack check packs/examples/small-outpost
```

An airlock opens, an astronaut walks out, looks aside and waves, a mate hammers at a chest, a robot mends a crate, and a
gun turns. In the other scene the officer of the watch makes a report: the face changes with what is said, and the mouth
moves with the words. These are the menu's lines **Watch the outpost** and **Hear the watch officer**.

Its first two lines, **Play as the astronaut** and **Play as the watch officer**, offer the same two places each: **Look
after the bay** and **Walk the hangar**.

As the astronaut, in the hangar, you walk where you click: the robot stops and starts its work, the window gets a wave,
and the airlock (or Escape) leads back.
In the bay the people are the models: the officer turns to you, smiles and answers what you ask, and a click
on the mate passes the hammer from hand to hand. With `--talk officer`, or with **Talks as menus** on (Escape,
Settings, Display), the same conversation is on a page of its own, with the officer's head and shoulders beside the
words.

As the watch officer you walk the same hangar and the same bay. In the bay the astronaut answers your questions, and the mate stops hammering when you say so, and starts again.

In all four rooms the arrow keys walk the player's figure while they are held, two together aslant, the space bar makes it
jump, and **E** acts on the nearest person or thing, whose name shows over it: the figure walks up and talks, looks or
knocks off the work as a click would have it. A click still works too, Tab goes from one thing to the next (the chosen one's name is yellow while
another's shows as the nearest), and while words
or a choice are up the arrows, the space bar and Return belong to those.

| Part | Where |
|---|---|
| Two characters bent by joints (a skin) who share their clips: to stand, walk, run, work and wave | `clips` in `models/ships.json`; `models/astronaut.glb`, `models/marine.glb` and the clips, `models/crew_moves.glb` |
| A machine of stiff parts that move, with clips | `models/repair_bot.glb`, `models/base_airlock.glb` |
| A model with no clip, one part of which the script turns | `models/base_turret_gun.glb`, the part `base_turret_gun_head` |
| A clip that a body plays from the start | `animate` in `scenes/3d/outpost.json` |
| Clips played, waited for and played backwards; parts turned | `animate`, `s.wait_clip`, `turn_part`, `s.wait_part` in `scripts/outpost.lua` |
| One clip that goes over into the next | `blend` in `scripts/outpost.lua` |
| Moments of a clip with names: steps and doors that are heard, a blow that the script gives sparks | `marks` in `models/ships.json`, `cues.json`; `s.wait_mark` and `s.on_mark` in `scripts/outpost.lua` |
| A hammer in a hand, turned so that its face comes down on the chest | `held` and its `turn` in `scenes/3d/outpost.json` |
| A face with expressions, made of the shapes of its model | `expressions` in `models/ships.json`; `b:express` and `b:shape` in `scripts/outpost.lua` |
| A mouth that moves while a line is typed out | `mouth` in `models/ships.json`; `body` and `letters_per_second` of `s.say` |
| Words and numbers of a scene in a file of their own, which starspeed-studio can change, and what each may be | `data/watch.json` and `data/watch.schema.json`; `starspeed.data` in `scripts/outpost.lua` |
| Eyes that blink in a clip | the clip `Idle` of `models/officer.glb` |
| A lamp and sparks on a part, which go where the part goes | `node` in `content/model_looks.json`: the astronaut's head, the robot's arm |
| A figure of a 2D room drawn from a model: it stands, walks and waves four ways | `sprites/astronaut.json`, an actor of `rooms/hangar.json` |
| Steps heard in the room: the marks of the walk's clip, which became events of the sprite | `events` in `sprites/astronaut.json`; `crew:on_frame` in `scripts/outpost.lua` |
| A machine with two clips, and a crate that stands still, drawn so | `sprites/repair_bot.json`, `sprites/crate.json` |
| 3D models in a 2D room, beside a painted picture: they walk, turn to any side and go behind the crates | `rooms/bay.json`, where the hangar's has sprites |
| The camera of a picture made in Blender, given to the room | `camera` and `scale` in `rooms/bay.json`; `tools/bay.py` prints them |
| People who walk as fast on the floor whichever way they go, so that their feet stay where they are put down | `"walk": "floor"` in the `camera` of `rooms/bay.json`, `rooms/bay_watch.json` and `rooms/hangar_watch.json` |
| Keys that walk the player's figure, make it jump and act on what is nearest | `"arrows": "play"` in each file of `rooms/`. None of the models has a clip to jump with, so they jump as they stand |
| No frame about what the keys chose or what is nearest: its name alone tells | `"outline": false` in each file of `rooms/` |
| A clip under another name, that goes round | `actions` of the marine in `models/ships.json`; `mate:play("hammer")` |
| An expression and a mouth in a room | `officer:express` and `r.say` in `scripts/outpost.lua` |
| A conversation with a look for each thing that is said | `expression` in `dialog/officer.json`; its words in `words/officer.json` |
| A conversation that follows what goes on in the room: who hammers, or who did before it went quiet | `hammering` in `scripts/outpost.lua`; `when` in `dialog/officer.json` |
| The 3D model as the speaker of a talk's page, in the place of a sprite | `scenes/2d/officer.json`, which `dialog/conversations.json` names as `pan` |
| The same rooms with another person as the player | `rooms/bay_watch.json`, `rooms/hangar_watch.json`; the pages `as_astronaut` and `as_officer` in `menus.json` |
| Questions and answers in a room without a conversation | `r.choice` in the room `bay_watch` of `scripts/outpost.lua` |
| A hammer that goes from hand to hand | `held` in `rooms/bay.json`; `hammer:held` in `scripts/outpost.lua` |

## The sprites

`starspeed-pack sprite render` drew them from the models, with these commands. They draw the same files again, after a
model is changed for instance, and write their entries in `ASSETS.toml`:

```
cd packs/examples/small-outpost
starspeed-pack sprite render models/astronaut.glb --clip Idle=stand --clip Walk=walk --once Wave=wave --ways s,e,n,w --down 12 --scale 100 --feet
starspeed-pack sprite render models/repair_bot.glb --clip Idle=rest --clip Work=work --turn 50 --down 12 --scale 100 --feet
starspeed-pack sprite render models/cargo_crate.glb --name crate --still crate --turn 25 --down 12 --scale 55 --feet
```

The tags `stand_s`, `walk_e` and so on are what a room's actor needs. The same `--scale` keeps the astronaut and the
robot as large beside each other as they are in the scenes. (The hangar is seen from nearer than the bay.) The
astronaut's clips are the shared ones of `models/crew_moves.glb`, which the command finds through `models/ships.json`,
with their marks.

## Files

- `game.toml` asks for pack format 13, the first with models that move.
- `rules/new_game.json` has **Look after the bay** begin a game for the astronaut, in the bay: the talk with the officer
  needs one. The officer's questions there need none, so the officer's line opens the room by itself. The airlock ends it.
- `models/ships.json` names the models. A set that a game's scenes use may have any name; a game with no ships of its own
  still needs one called `ships`, an (empty) `content/hit_boxes.json` and a `content/cockpit.json` whose picture gives
  the colours, before a 3D scene can be drawn.
- The `scale` of each model in that list makes the officer 1.8 metres tall (24 units are a metre) and the robots, the crew
  among them, about half of that, wherever they are seen. So their walk is played at half again its speed, and a little
  faster still in the bay: short legs take quick steps. The speed they move at, 26 units a second in the scene and `speed`
  in the bay, goes with it.
- `tools/space-armada/` and `tools/survival-kit/` have the models as their makers released them. `tools/models.py`
  writes `models/` from them: it gives each face the plain colour its picture has there, leaves out the clips the pack
  does not want, and puts the crew's in a file of their own, as free packs of characters often come. The marine's rifle
  is left out, for the hand holds the hammer.
- `tools/officer.py` writes `models/officer.glb` with Blender from the download of its maker, which is too large to keep
  here: it makes the face a mesh of its own, keeps eleven of its shapes, and adds the blink to the clip.
  The `speed` of the officer in `rooms/bay_watch.json` and `rooms/hangar_watch.json` goes with the length of the steps in
  the clip `Walk`, so that the feet stay where they are put down, and so does the astronaut's in `rooms/bay.json`. The `camera` of
  those rooms says `"walk": "floor"`, which keeps that true for a walk toward the viewer, away and aslant.
  The maker's surprised eyes have a small iris: the script keeps the lids of that shape, and leaves the iris as it is.
- `tools/room.py` draws the hangar, `pictures/hangar.png`, and `tools/bay.py` the bay, `pictures/bay.png`, with Blender
  from the pack's own models.
- `tools/ledger.py` writes `ASSETS.toml`, the list of every file with its licence and what made it. Run it last.

## Credits

The models and their clips are from the
[Space Armada Sampler](https://pocket-heart.itch.io/space-armada-sampler) by Pocket Hearth, released under CC0 1.0. Its
maker says they were made with scripts written with the help of AI. The officer is the
[3D Anime Female Adventurer](https://dawn-to-dusk-games.itch.io/3d-anime-female-adventurer) by Dawn to Dusk Games,
whose page says CC0. The hammer is from the
[Survival Kit](https://kenney.nl/assets/survival-kit), and the sounds are from the
[Impact Sounds](https://kenney.nl/assets/impact-sounds) and the
[Sci-Fi Sounds](https://kenney.nl/assets/sci-fi-sounds), all by Kenney and under CC0 1.0. The letters are
drawn from the DejaVu fonts. The rest is dedicated to the public domain under CC0 1.0 too: see [LICENSE](LICENSE).
