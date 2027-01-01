# starspeed-studio

New to it? [The guide](studio-guide.md) makes a first scene and a first encounter, step by step.

The editor of packs' scenes. It works on a pack's own files and has no format of its own. What there is of it so far
is its core and its command line: it looks at a pack, changes the set files of 3D scenes and rooms, edits conversations, takes a change
back, copies a 3D scene, checks the pack and draws a moment of a scene or a room to a picture. It edits encounters too. It has a first window for
3D scenes, conversations, rooms, encounters and star systems, described [below](#the-window).

```
starspeed-studio [--by NAME] [--game FILE] [--history DIR] [--script-limit N] <pack dir> <command> [name=value ...]
starspeed-studio [options] <pack dir> session
starspeed-studio [options] <pack dir> agent
```

Every answer is one line of JSON: `{"ok": true, "result": ...}` or `{"ok": false, "error": "..."}`. A value that
reads as JSON is taken as such, anything else as text. `describe` lists the commands with their arguments.

```
starspeed-studio my-pack pack.list
starspeed-studio my-pack scene.show scene=ashgate_hail
starspeed-studio my-pack render scene=ashgate_hail tick=60 out=before.png args='{"system": 2}'
starspeed-studio my-pack scene.set_camera scene=ashgate_hail id=behind values='{"at": [600, -1100, 500]}'
starspeed-studio my-pack render scene=ashgate_hail tick=60 out=after.png args='{"system": 2}'
starspeed-studio my-pack undo
```

A command that changes the pack saves it at once. `session` reads one command a line,
`{"command": "scene.set_camera", "args": {...}}`, and holds the changes until `save`; `render`, `scene.log` and
`check` then work on the changes held, in a copy of the pack.

`agent` serves the commands to an AI agent's program by the Model Context Protocol, one JSON message a line on the
input and output. Each command is a tool, named with `_` for the dot (`scene_set_camera`); `save`, `discard` and
`describe` are not tools, since every change is saved at once and the protocol lists the tools itself. Its changes are
kept in the history as the agent's. See [the guide](studio-guide.md#7-with-an-ai-agent).

## Commands

| Command | What it does |
|---|---|
| `pack.info`, `pack.list` | the pack's name and script; its scenes (and whose each script is), rooms and the rest |
| `scene.show`, `room.show` | a set file, as JSON |
| `set.get`, `set.set`, `set.remove` | a place of a set file, as `bodies/courier/at` (a key; in a list, an index or an id) |
| `scene.set_body`, `scene.set_camera` | changes a body or a camera, or adds one |
| `scene.remove_body`, `scene.remove_camera` | takes one away, unless the scene's script names it |
| `scene.copy`, `scene.shots` | a new scene of the studio's own (below) |
| `check` | what `starspeed-pack check` says of the pack |
| `movement.list`, `sound.list` | the movements and the values each takes; the pack's sounds and tunes |
| `timeline.new`, `timeline.show`, `timeline.set` | a new [timeline scene](#timeline-scenes); its clips; its tempo and length |
| `timeline.made` | marks a timeline as made by [a program](#scenes-made-by-a-program) |
| `resource.list`, `resource.show`, `resource.preview`, `resource.star` | [everything the pack has](#everything-a-pack-has), what uses it, and pictures of it |
| `model.set_move`, `model.remove_move` | [what a model does in flight](#what-a-model-does-in-flight) |
| `timeline.drop` | puts a sound, music, a movement or a model [on a timeline](#everything-a-pack-has) at a time |
| `clip.add`, `clip.set`, `clip.remove` | a clip of a timeline: a movement, a camera shot, a sound, music or a pattern's use |
| `clip.move_cut` | moves the cut between two shots, both of them at once |
| `sprite.make` | a [sprite drawn from a model's clips](#sprites-from-models) |
| `pattern.add`, `pattern.set`, `pattern.copy`, `pattern.remove` | patterns: clips used in several places |
| `render` | the picture of a scene or a room after a tick, or after each of several |
| `scene.log` | the calls a 3D scene makes, each with its tick (`--log`) |
| `room.info`, `room.click` and the others | what a [room](#rooms) holds and does |
| `talk.list`, `talk.show` and the others | the [conversations](#conversations) |
| `encounter.list`, `encounter.show` and the others | the [encounters](#encounters) |
| `body.list`, `body.move`, `body.reset` | where a system's [bodies](#where-a-systems-bodies-stand) stand |
| `system.list`, `system.show` and the others | the [star systems](#star-systems) |
| `starmap.show`, `starmap.set` and the others | [how the star map looks](#how-the-star-map-looks) |
| `price.show`, `price.set`, `price.adjust` | the [prices](#prices) |
| `people.show`, `people.set`, `journey.show`, `journey.set` | the [peoples and whom a journey meets](#peoples-and-journeys) |
| `ship.show`, `ship.set`, `ship.fit`, `craft.show`, `craft.set` | the [player's ship and the craft it launches](#the-players-ship) |
| `part.list`, `part.show`, `part.set` and the others | what the [parts of the player's ship](#the-parts-of-the-ship) do |
| `item.list`, `item.show`, `item.add`, `item.set` and the others | [everything the game trades in](#items) |
| `fleet.list`, `fleet.show`, `fleet.set`, `fleet.set_ships` | the [ships of other peoples and their fleets](#other-ships-and-their-fleets) |
| `behaviour.list`, `behaviour.show`, `fleet.set_behaviour` | [how those ships behave](#how-a-ship-behaves) in a fight |
| `behaviour.phases`, `behaviour.new`, `behaviour.set`, `behaviour.remove`, `behaviour.add_phase`, `behaviour.set_phase`, `behaviour.set_ends`, `behaviour.move_phase`, `behaviour.remove_phase` | [behaviours made of phases](#a-behaviour-of-your-own), with no script |
| `ship.compare`, `ship.try` | all ships [side by side, and a fight](#comparing-ships-and-trying-a-fight) tried in the game |
| `fight.show`, `fight.set`, `fight.keep`, `fight.kept`, `fight.compare`, `fight.use`, `fight.forget` | [how fights feel](#how-fights-feel): all their numbers in groups, and sets of them to go back to |
| `lighting.show`, `light.list`, `shine.list` and the others | [lighting](#lighting): its strengths, the models' lights and their shine |
| `sound.show`, `sound.set` | [sounds and music](#sounds-and-music): when each is heard, what is missing, and what plays |
| `particle.list`, `emitter.list` and the others | [particles](#particles): the kinds there are, and what gives them off on models and in rooms |
| `words.find`, `words.set` | the [words the player reads](#the-words-the-player-reads), all in one list |
| `data.fields`, `data.get`, `data.set` | [any value](#any-value-of-a-data-file) of a data file |
| `scene.video` | a [video](scenes-3d.md#making-a-video-of-a-scene) of a 3D scene with its sound: `scene=`, `out=`, `size=`, `fps=`, `args=`, `answers=` (needs FFmpeg) |
| `scene.video_start`, `scene.video_status`, `scene.video_stop` | the same video started and left to be made, in a studio that stays open (`agent`, `session`): `start` takes what `scene.video` takes and answers with a `job` number; `status job=` says `making`, `done`, `failed` or `stopped`; `stop job=` gives it up. The videos end with the studio |
| `history`, `undo`, `redo`, `save`, `discard` | the changes made |

The pictures and the log are made by `starspeed` itself (the one beside `starspeed-studio`, or `--game`), with no
window, the random seed 1 and settings of its own, so the same scene gives the same picture. `render` of a 3D scene
takes `size=720p`, `1080p`, `1440p` or `4k` for a larger picture, drawn by the graphics card where there is one, and
`lights=` for [how its lighting is drawn](#lighting); the answer's `drawn_by` says what drew it. A
video is made with the player's own settings, so that it sounds as the game does for them.

## Everything a pack has

`resource.list` lists the pack's scenes, models, particles, pictures, sprites, sounds, music, movements, rooms, conversations,
encounters, star systems and scripts. Each is called by its kind and its name, as `model:ships:tug` or
`sound:effect.door`; where only one thing has a name, the name alone does.

```
starspeed-studio my-pack resource.list kind=model find=tug
starspeed-studio my-pack resource.show name=model:ships:tug
starspeed-studio my-pack resource.list used_by=scene:fly_by
starspeed-studio my-pack resource.preview name=model:ships:tug out=tug.png yaw=215 down=22
starspeed-studio my-pack resource.star name=model:ships:tug
starspeed-studio my-pack timeline.drop scene=fly_by name=model:ships:tug at=6
```

- `resource.show` tells a resource's files, what names it (`used_by`) and what it names (`uses`). It reads the pack's
  data files and the words between quotes in its scripts. A name that a script puts together as it runs is not found, so
  an empty `used_by` is a strong hint and no proof that a thing can be taken away.
- Of a model, `resource.show` also tells its `clips`, each with its length in seconds, the file it is from
  where the model shares it with others, and its marks, the names of its `parts`
  (see [models that move](scenes-3d.md#models-that-move)), and the `shapes`, the `expressions` and the `mouth` of its
  [face](scenes-3d.md#faces), and its `moves`, [what it does in flight](#what-a-model-does-in-flight).
- `resource.expression name=model:ships:officer expression=happy shapes='{"smile": 80}'` writes an expression of a
  model into its list, and `resource.mouth name=model:ships:officer mouth='{"open": "mouth_open"}'` its mouth; `null`
  takes either away.
- `resource.preview` draws a picture into `out`, no more than `size` pixels (256) wide or tall. The game draws a model, a
  star system, a room, a conversation, an encounter, and a scene or a movement at `tick`. `yaw` and `down` turn a model or
  a star system. With `clip`, a model plays that clip, over and over, and is drawn at `tick` of it. With `move`, it makes that one of its movements in flight, by its place in `moves`. With `expression`, `shapes` (each in per cent, over the expression's) and `says` (words its mouth says, drawn at `tick` of them), it shows its face, from near by. Particles are drawn as they leave one place. A sound is drawn as its shape. A script has no picture.
- `resource.star` marks what you use often (`on=false` takes the star away). Stars are yours: they are kept beside the
  undo histories, not in the pack, and `resource.list starred=true` lists them.
- `timeline.drop` puts a resource on a [timeline](#timeline-scenes) as one step to undo. A sound goes on the row `row`,
  or on the first free one. Music plays until the next tune; a tune that would still be playing is made to end where the
  new one begins, and the answer says so (`says`, and its clip in `shortened`). A movement needs the `body` it moves,
  unless it moves the camera, and lasts 4 beats, or less where the next one starts sooner. A model becomes a new body
  beside the others: at beat 0 it is there from the start, and at a later beat it is first seen then, by a `values`
  clip. Particles need the `body` that gives them off: its model's emitter of that kind runs from then on. Nothing else
  can be put on a timeline yet, and the answer says so.

### Sprites from models

`sprite.make` draws a model's clips into a [sprite](sprites.md#sprites-from-3d-models), as
[`starspeed-pack sprite render`](pack-tool.md#sprite-render) does:

```
starspeed-studio my-pack sprite.make name=model:ships:astronaut sprite=walker \
  'clips=[{"clip": "Idle", "tag": "stand"}, {"clip": "Walk", "tag": "walk"}]' 'ways=["s","e","n","w"]' feet=true
```

The clips may be [shared ones](scenes-3d.md#clips-that-several-models-share), and their
[marks](scenes-3d.md#marks-in-a-clip) become events of the sprite, unless `marks=false` is given.

The sprite, its sheet and their entries in the pack's ledger are one change: one undo takes them all away. Where a tool
of the pack writes the ledger, the command says so and leaves it to that tool. A sprite that was not made from a model is
written over only with `replace=true`.

In the window, choose a model in the Browser and open **Make a sprite of it** in the Inspector. Tick the clips, choose
the ways, the size and the light, and watch the sprite play as it will be, with the name of each event as its frame
comes. **Make the sprite** makes it, and **Show the
sprite** shows it in the Inspector.

### What a model does in flight

`model.set_move` writes [what a model does in flight](ship-content.md#what-a-model-does-in-flight-moves) into the list its
mesh is in: a clip it plays or a part it moves, always, for as long as something lasts, or as something happens. Without
`index` it adds one; with `index`, the place in the list `resource.show` tells, it puts `move` in place of that one.
`model.remove_move` takes one away. A clip or a part the model does not have, or a key the game would refuse, is refused
here in the same words, and each change is one step to undo. The pack must say `format = 13`.

```
starspeed-studio my-pack model.set_move name=model:bodies:depot move='{"part": "dish", "spin": [30, 0, 0]}'
starspeed-studio my-pack model.set_move name=model:bodies:depot index=0 move='{"part": "dish", "spin": [45, 0, 0]}'
starspeed-studio my-pack resource.preview name=model:bodies:depot move=0 tick=70 out=dish.png
starspeed-studio my-pack model.remove_move name=model:bodies:depot index=0
```

In the window, the Inspector lists them under a model's picture, in "In flight": Play shows one on the picture, over and
over, Change opens it in a form, and "Add a movement" begins a new one.

## What it writes and what it leaves alone

- Only set files (`scenes/3d/*.json`, `rooms/*.json`), conversations (`dialog/*.json`, `words/*.json`), the speakers of talks that are sprites or 3D models (`scenes/2d/*.json` with `"kind": "sprite"`), encounters it wrote (`encounters/*.json`), systems' layouts it wrote (`bodies/*.json`), [data files](#any-value-of-a-data-file), the `expressions`, the `mouth` and the `moves` of models (`models/<set>.json`) and scripts. A change to a set file keeps the rest of the
  file as it was, byte for byte: its layout, its order, its numbers' spelling.
- Of pictures only the small ones of suns that `starmap.make_picture` makes (`pictures/suns/*.png`). Undo takes one away
  again, or brings back the one it was put in the place of.
- Of sprites only those it [draws from models](#sprites-from-models) (`sprites/<name>.json` and `.png`), and in the
  pack's ledger their entries.
- A set file the game's own reader does not take is left alone, and so is any change that would make one.
- A script a person wrote is only read: the studio never changes it. The set file of its scene is changed as any
  other.
- A script the studio wrote says so in its first line, with a checksum. Changed by hand, it is only read from then on.
- A data file is changed by one value at a time, and the whole game is read with the change first. What the game would
  not read is not written.
- A change after which saved games would no longer load is refused, unless it is given `breaks_saves=true`. So is one
  that takes away a checkpoint, or what lets earlier games be read (`added_later` and `formerly` of an item,
  `refit_saved_ships`).
- A file that a tool of the pack writes is only read ([the list of such files](#files-that-a-tool-writes)), but for
  words the tool copies as they are, which change with the words it reads.
- In the pack's other files with words for the player, as `menus.json`, `sequences/`, `pilot.json` and `layouts/`, only
  those words are changed.
- A file something else changed since it was read is not written over.
- The undo history is kept outside the pack: in `starspeed-studio` in the user's state folder
  (`XDG_STATE_HOME`, `~/.local/state`, `%LOCALAPPDATA%`), or `STARSPEED_STUDIO_STATE`, or `--history`.

## Conversations

A conversation is named as the [index](dialogue-graph.md#the-index) names its graph. A change writes the graph and
the words together as one step, keeps the rest of both files as it was, and is made only if the game's own readers
take both.

```
starspeed-studio my-pack talk.list
starspeed-studio my-pack talk.create talk=clerk speaker="The clerk" text="Papers, please."
starspeed-studio my-pack talk.set_entry talk=clerk values='{"pan": "office"}'
starspeed-studio my-pack talk.set_look talk=clerk values='{"sprite": "ships:officer", "turn": -12}'
starspeed-studio my-pack talk.show talk=wickers
starspeed-studio my-pack talk.add_state talk=wickers state=berth_later text="Come back when you have thought." then=hub
starspeed-studio my-pack talk.add_answer talk=wickers state=berth values='{"text": "Let me think.", "target": "berth_later"}'
starspeed-studio my-pack talk.play talk=wickers state=berth
starspeed-studio my-pack talk.render talk=wickers state=berth out=berth.png
```

| Command | What it does |
|---|---|
| `talk.list`, `talk.show` | the conversations; one conversation's states, what each says and offers, and its variables |
| `talk.check` | states never reached, states that may leave the player with no answer, answers that do nothing, words that take more than three captions, words and replies never used |
| `talk.play` | walks it with the game's own walker: `state=` to start at, `values=` set by hand, `picks=` the answers taken; says what is offered and why anything is left out |
| `talk.render` | the talk screen at a state, drawn by the game: `values=`, `caption=` (needs a studio built with its window) |
| `talk.create` | makes a conversation: `talk=` its name (at most 64 letters, and none that Windows keeps for its devices, as `con`), `text=` the words it opens with, `speaker=` who it is with, `values=` the keys of its [entry](dialogue-graph.md#the-index) (with neither `species` nor `name` it belongs to its own name) |
| `talk.set_entry` | the keys of its entry in the index: `species` or `name`, `cluster`, `pan`, `terrain`, `terrain_number`, `ship_terrain`, `font`; `null` takes one away. A conversation with several entries has them numbered by `talk.show`, and `entry=` says which |
| `talk.set_speaker` | `text=` the name of who it is with, as the words file has it |
| `talk.set_look` | `values=` the keys of the scene that shows who it is with, where that is a [sprite](sprites.md#a-speaker-that-is-a-sprite-scenes2dnamejson) or a [3D model](sprites.md#a-speaker-that-is-a-3d-model): `sprite`, `turn`, `expression`, `camera` and so on, `null` to take one away. A conversation that shows neither gets a scene of its own, and its entries name it. `talk.show` has the scene as `look`, with the sprites and models there are and the `expressions` a model has |
| `talk.set_words` | what a state says |
| `talk.set_answer`, `talk.add_answer`, `talk.remove_answer` | an answer: a `line` of the list, which may have a condition (`when`) or stand for [a script's answers](dialogue-graph.md#answers-a-script-gives) (`from` in place of `text`), or a `button` |
| `talk.add_state`, `talk.remove_state`, `talk.rename_state`, `talk.set_state`, `talk.set_start` | the states and where the talk starts. `talk.set_state` sets a state's `expression` too, [the look its words are said with](dialogue-graph.md#the-look-of-the-speaker) |
| `talk.set_names` | what the [names in braces](dialogue-graph.md#a-variable-in-the-words) stand for (`inserts`) and the names of [those who speak](dialogue-graph.md#another-speaker) for a state (`speakers`) |
| `talk.place` | where the window draws each state's box, kept in the graph file under `_studio`, which the game passes over |

In the window, the **Talk** workspace (`window talk=NAME [state=NAME]` opens it) shows the conversations, the values
to try them with, a graph of the states, their words with a mark where one caption ends and the next begins, the
talk screen as the game draws it with the answers offered under it, and an inspector of the state chosen. An answer
clicked under the picture goes on to where it leads. **New conversation** makes one, and **Who and where** has the name
of who it is with and the keys of its entry in the index, and under **How it is seen** the sprite or the 3D model that
shows it, with the model's size, turn, camera, light and look. The inspector of a state lists the looks the model has. It shows a talk as a call only, not as a room shows it.

`talk.create` writes `dialog/NAME.json`, `words/NAME.json` and the entry as one step, which one undo takes back. The
game's list of conversations must be named in `game.toml` (`[program] conversations`); the list's file is made where it
is not there yet. In a pack with a ledger of its files the two new files are given entries like those of the files
beside them (the answer says so: look at the author and the licence). The studio takes no conversation away: remove its
entry and its two files by hand.

**Play in the game** starts the game in the conversation shown, from its opening, in a new game of which nothing is saved
and which ends as the talk does. The values you have set hold; one left empty is as a new game has it. While the button
is grey, point at it to read why: there are changes to save first, or the game would not open this conversation. It is
`starspeed --data <pack> --talk NAME [--args '{"species.2.met": 1}']`.

## Encounters

[Encounters](encounters.md) are files of their own, and these commands look at and change them:

| Command | What it does |
|---|---|
| `encounter.list`, `encounter.show name=N` | the encounters; one of them, whether the studio may change it, and what the checker says of it |
| `encounter.options` | what one can name: systems, species and their kinds of ship, the ship's bays |
| `encounter.new name=N at=SYSTEM`, `encounter.copy name=N to=M` | a new one; a copy, which is another encounter |
| `encounter.improve name=N`, `encounter.merge name=M`, `encounter.seen_new name=M` | an improved version of a hand-written one; takes what changed in the original; says you have looked |
| `encounter.set name=N values={...}` | any member but the ships; `player`, `keeps` and `bodies` are merged, and `null` takes a member away |
| `encounter.add_ship name=N species=S kind=K place=[x,y,z]` | one more ship, with `heading` and `pitch` if wanted |
| `encounter.set_ship name=N ship=1 values={...}`, `encounter.remove_ship name=N ship=1` | ships are counted from 1, as the checker counts them. `ships=[1,3]` takes several out as one step |
| `encounter.move name=N ships=[0,2] by=[x,y,z]` | several ships moved together as far, as one step; 0 is your ship |
| `encounter.why name=N values={"var": 1} seen=0` | whether it would happen, question by question |
| `render encounter=N out=FILE.png` | the cockpit as the game draws it, 140 ticks in |
| `render encounter=N view=behind out=FILE.png` | the ships where they are placed, as the window's composed view shows them: `behind`, `cockpit` or `free`, the last with `eye=[x,y,z] aim=[x,y,z]` if wanted, each number from -4000000 to 4000000 |
| `render encounter=N view=grid select=ship:2 out=FILE.png` | an editing box: `grid`, `above`, `side`, `front` or `composed_edit`, the last with `of=behind`, `cockpit` or `free` |
| `encounter.in_view name=N view=behind` | for each ship, the sun and the worlds: whether it is in the composed view, where in it, how large, how far off, and which way |

`encounter.in_view` gives `at` and `width` as parts of the whole picture (`[0.5, 0.5]` is its middle), and
`degrees_right` and `degrees_up` from the way the view looks. In a cockpit `window` is the part of the picture that shows
the world. These pictures need a studio that has its window, though none is opened.

The studio changes an encounter only if it wrote the file: it says so under the key `_studio`, with a checksum of the
rest. A file written or changed by hand is only read. To try one, run `starspeed --data <pack> --encounter N`.

To change what a hand-written encounter does, make an improved version of it: `encounter.improve name=N`
(**Improve this one**). It is a full copy, `encounters/N_improved.json` (or the name given with `to=`), that
[stands in for the original](encounters.md#improved-versions): the game plays it under the original's name, so a
`"once"` encounter cannot happen twice. The original is not touched, and the version copied is kept beside yours
as `N_improved.json.base`. (`encounter.copy` instead makes a new encounter, which happens beside the original.)

When the original has changed since, `starspeed-pack check` and `encounter.show` say so and name the parts that
changed. `encounter.merge` (**Merge the original's changes**) goes part by part: each member of the encounter, and
each member of `player`, `keeps` and `bodies`. What you did not touch takes the original's, what only you changed
stays, and what both changed stays yours and is listed. The ships are merged as one list. `encounter.show` and the
window say beforehand what it would do, and `undo` takes it back. Or copy what you want by hand and run
`encounter.seen_new` (**I have looked at the changes**), so that the newer original is the one compared with. To go
back to the original, `undo`, or delete your file and its `.base` yourself: the studio takes no file away.

```
starspeed-studio my-pack encounter.new name=ambush at=Margin
starspeed-studio my-pack encounter.add_ship name=ambush species=vellid kind=kite place=[0,6000,0] heading=32768
starspeed-studio my-pack render encounter=ambush out=ambush.png
```

## Where a system's bodies stand

A pack's own [layout of a system](system-bodies.md) and the places an [encounter](encounters.md#changed-numbers) gives
its bodies are changed with these commands. Places are in whole units: across, ahead and up from where the ship
arrives, as an encounter places its ships.

| Command | What it does |
|---|---|
| `body.list` | the systems that have bodies |
| `body.list system=S` | each body's `place`, `radius`, `usual` place (the scenery's) and `from` (`scenery`, `layout` or `encounter`), where the ship arrives, the layout's file and whether the studio may write it |
| `body.list encounter=N` | the same as the encounter has them, at its first system unless `system=` names another |
| `body.move system=S body=sys.sun place=[x,y,z]` | puts a body there in the system's layout; with `encounter=N`, only while that encounter lasts |
| `body.reset system=S body=sys.sun` | puts it back; without `body`, all of them; with `encounter=N`, the encounter's places |

The studio writes a layout or an encounter only where it wrote the file itself. A hand-written layout is read, shown
and left alone.

```
starspeed-studio my-pack body.list system=Harbour
starspeed-studio my-pack body.move system=Harbour body=sys.world place=[-9000,30000,-2000]
starspeed-studio my-pack body.move encounter=ambush body=sys.world place=[0,14000,0]
```

## Star systems

A system's values stand in several files: its place, kind, holder, deposits and the fields of `rules/systems.json` in
`clusters/<n>.json`, its words in `content/screen_words.json` (and, where the pack has them there too,
`words/screens.json`). These commands find them by the system's name, in large or small letters.

```
starspeed-studio my-pack system.show system=Margin
starspeed-studio my-pack system.set system=Margin values='{"position": [80, 70, 10], "drowns_on": 28}' preview=true
starspeed-studio my-pack system.set_deposits system=Harbour deposits='["ice", "ice"]'
```

| Command | What it does |
|---|---|
| `system.list` | the systems, each with its place, its holder and its kind |
| `system.show system=S` | all of one system: each value with its file, what it may be and the command that changes it; the lengths and the legs of the journeys from it |
| `system.set system=S values={...}` | `position`, `kind`, `holder` and the pack's own fields |
| `system.move systems=[...] by=[x,y,z]` | moves one system or several together, across, down and up |
| `system.distances` | every two systems with their distance and the legs, the fuel and the days of the journey between them; `system=S` only the journeys of one |
| `system.set_distance system=S from=T distance=N` | moves `S` along the line from `T` until it is so far away. `legs=N` in place of the distance moves it no farther than it must to have so many legs. Refused where the two are at one place |
| `system.set_deposits system=S deposits=[...]` | what the scoop finds there, five places at most |
| `system.set_words system=S text=T` | what the system's page says of it |
| `system.add name=N position=[x,y,z]` | a new system at the end of the list, so that no number changes. With `like=S` it gets the look (that on the star map too, unless `content/star_map.json` has one for the new name already), the docking terms and the page line of that system; without, it has none. A name with blanks or other signs in it gets a plain `id` for the files (`Far Reach`: `far_reach`). `cluster=C` where the pack has several. The answer says so where `starspeed-pack check` fails until the system has a picture |
| `system.rename system=S name=N` | changes the name that is shown. The old one is kept as the system's [`id`](packs.md#a-systems-id-and-systems-taken-out), so every file and script still finds it. Where the system had another `id` already, the old name is kept under `formerly`, for games saved before it had one. Under `still_say` are the words that still have the old name |
| `system.mentions system=S` | where the pack mentions the system, by file and line |
| `system.remove system=S` | takes it out of new games ([`retired`](packs.md#a-systems-id-and-systems-taken-out)). Refused while anything mentions it, and for the system a game begins at |
| `system.restore system=S` | brings it back |

The answer to a change tells the journeys whose legs, fuel and days it changes, those that a full tank no longer pays,
and a number the words still have. With `preview=true` it tells this and changes nothing. The fuel is what the ship of a
new game burns, by the game's own rules; one with a damaged drive can burn more. A `data.set` of a system's position
tells the same. The days are known where the pack has a `numbers.lua` with a line such as
`days_a_leg = 2`; elsewhere they are `null`. What a new game
copies from a system (its place, kind, holder, deposits and fields) reaches new games only; a game already begun keeps
the system as it was: it has no system added since, and keeps one removed since, with its look.

`system.mentions` reads the encounters, scenes, rooms, conversations, stand-ins, menus, words and scripts. Its answer
has five lists:

| List | What is in it |
|---|---|
| `found_by` | what finds the system by its name (also `system.is_named:SLAG`), and what gives exactly its number: a scene's `{"cluster": 1, "index": 4}`, and in a pack of one cluster `rename_system:4:...` and `system.4.kind` |
| `said_in_words` | words that say the name |
| `its_own` | its look, its look and its lines on the [star map](layouts-chart.md#how-the-star-map-looks), prices, docking places, page line and place in the list of names. They stay in the pack and do not hinder a removal |
| `numbers` | lines that give a system by a bare number or compare one with it, such as `e.system == 4`, also by a name the same script gives the number (`local SLAG = 4`), and tables looked up by a system's number (`tolls[e.system]`) |
| `written_by_tools` | mentions in what [the pack's own tools write](#files-that-a-tool-writes). They do not hinder a removal: run the tools named there again after it |

A program cannot tell which system the lines under `numbers` mean, so `system.remove` shows them and is refused until
`numbers_checked=true` says that a person has looked; `needs_numbers_checked` is then `true`, and `can_be_removed` is
`true` only where a removal needs nothing more. A script that says `starspeed.system("slag")` in place of the number has
no such lines.

Not everything can be found. Not found are: a number that a script gets from a list, a function, another script or a
calculation; a number that the pack's own data holds under a key other than `system`; and a name that a script puts
together as it runs. Comments are not looked at. After a removal, play the parts of the pack where the system mattered.

Two clusters may each have a system of one name. The commands then ask for `cluster=C`. Files call both by the one name,
so give one of them an `id` of its own where they are to be told apart.

With `preview=true` each of the commands of this section and the next three says all of this and writes nothing.

## How the star map looks

These commands change `content/star_map.json`, which says how [the star map in three
dimensions](layouts-chart.md#how-the-star-map-looks) looks. A pack that has no such file gets one with the first change
(it needs `format = 10` in `game.toml`).

```
starspeed-studio my-pack starmap.show
starspeed-studio my-pack starmap.set values='{"dots": {"shape": "ball", "size": 12}, "turn": {"yaw": 30}}'
starspeed-studio my-pack starmap.set_system system=Harbour values='{"colour": [255, 214, 150], "size": 14}'
starspeed-studio my-pack starmap.set_system system=Harbour values='{"colour": null}'
starspeed-studio my-pack starmap.set_line from=Harbour to=Margin values='{"dashed": true}'
starspeed-studio my-pack starmap.picture out=/tmp/map.png yaw=60 tilt=40
```

| Command | What it does |
|---|---|
| `starmap.show` | the file as it is (`look`); each system's colour, size, shape, picture and frame, and what sets each (`set_by`: `hand`, `all dots`, `usual`, and for a colour `sun`, `holder` or `name`); the lines |
| `starmap.set values={...}` | the look of the whole map: `dots`, `lines`, `course`, `grid`, `names` and `turn` with the keys of the file; `turn` has the angle the map opens at (`yaw`, `tilt`) |
| `starmap.set_system system=S values={...}` | one system's `colour`, `size`, `shape`, `picture`, `frame` and `frame_colour` |
| `starmap.set_line from=S to=T values={...}` | draws a line between two systems, or changes the `colour`, `width` and `dashed` of the one there |
| `starmap.remove_line from=S to=T` | takes a line of the list away |
| `starmap.keep_colours by=sun` | writes the automatic colours into the file, so that they no longer change by themselves; `by=holder` takes those of whoever holds each system. Colours set by hand stay |
| `starmap.make_picture system=S` | makes a small round picture of the system's sun from its model (`sun` under `scenery/models/places` in `content/cockpit.json`), saves it as `pictures/suns/<name>.png` and shows it on the map. A picture of that name is written over only with `replace=true` |
| `starmap.picture out=F.png` | the map as the game draws it, for a first look at a change: `yaw=` and `tilt=` in degrees, `size=` the longer side in pixels |

In each of them `null` in place of a value makes it automatic, or the usual one, again.

## Prices

`sells` is what the player is charged and `buys` what the player is paid, from 1 to 127; `null` is not traded.

```
starspeed-studio my-pack price.show people=vellid
starspeed-studio my-pack price.set people=vellid item=ballast_ice buys=6
starspeed-studio my-pack price.adjust system=Margin item=ballast_ice buys=+1
starspeed-studio my-pack price.show system=Margin
```

| Command | What it does |
|---|---|
| `price.show` | all the peoples' prices; `people=P` one people's; `system=S` those at a system, each with the people's price, what the system changes and what comes out; `table=T` a table of `talk_prices.json` |
| `price.set people=P item=I sells=N buys=N` | the people's price, which holds at all its systems; `table=T` in place of `people` for a conversation's table |
| `price.adjust system=S item=I sells=N buys=N` | what is [added at one system](packs.md#prices-of-a-single-system), in place of what was added there before; `outright=true` gives the price itself; `null` takes it away |

The answer tells the systems a price holds at, and an item that can now be bought at one system and sold at another
for more than before. Prices take effect in games already begun too, except where a conversation has changed the
prices of that people.

## Peoples and journeys

```
starspeed-studio my-pack people.set people=orrow values='{"standing": 12}'
starspeed-studio my-pack people.set people=orrow values='{"attacks": {"what": "chance", "chance": {"percent": 30}}}'
starspeed-studio my-pack journey.set values='{"meet_one_in": 4, "leg_length": 60}'
```

| Command | What it does |
|---|---|
| `people.show` | each people: when it attacks, what a new game begins with, the systems it holds; `people=P` for one |
| `people.set people=P values={...}` | `attacks` (`"always"`, `"never"` or a rule of `species.json`; `cluster=N` for one cluster), the fields of `rules/species_fields.json`, `hailable`, `warrior`, `never_met_on_journeys`, `takes_no_system` |
| `journey.show` | how often and whom a journey meets, and the legs of every journey |
| `journey.set values={...}` | `meet_one_in` or `meet_percent`, `leg_length`, `meeting_seconds`, `pick_modulus`, `near_from`, `near_radius`, `ranges` (each with `low`, `high` and `people`); `cluster=N` for a cluster other than the first |

A script of the pack may have a rule of its own for who is met (`travel.roll_encounter`). The studio does not change
it, and says so.

## The player's ship

The numbers of the player's ship lie in four files: `rules/ship.json`, `rules/fight.json`, `rules/fight_world.json` and
`rules/numbers.json`. Those of the craft it launches are in `rules/fight_shape.json`. These commands call each by one name,
whichever file it lies in.

| Command | What it does |
|---|---|
| `ship.show` | the bays, what each socket takes and what a new game's ship has in it; `comes_to`, what those parts give, worked out by the game's own rules; where hits land; and every number, with its file, what it means and what it may be |
| `ship.set values={...}` | changes numbers, by the names `ship.show` gives |
| `ship.fit bay=B parts=[...]` | the parts a new game's ship has in one bay: an item's id for each socket in order, `null` for an empty one |
| `craft.show` | each kind of launched craft, with its speeds as written and as flown |
| `craft.set craft=C values={...}` | changes one; `C` is the craft's item, or its number from 1 |

```
starspeed-studio my-pack ship.set values='{"player_mass": 600, "thrust_accel": 72}'
starspeed-studio my-pack ship.fit bay=cells parts='["cell", "cell", "cell", "cell"]'
starspeed-studio my-pack craft.set craft=1 values='{"damage": 300}'
```

The answer to a change says what the ship's parts then come to, where that is something else than before: its top speed,
its thrust, the damage of its gun, and whether it still flies by thrust. A value the file leaves out is shown as the game
has it, with `there` false. `comes_to` gives speeds at the [pace of the fights](fight-world.md#the-pace-of-a-fight).
`player_top_speed` of `rules/fight.json` cannot be changed here, because it does not set how fast the ship flies:
`player_speed_percent` and the ship's power do.

A tank made so small that it no longer pays for a journey between two star systems is warned of, with the systems a
player can then not leave.

A change of `ship.fit` reaches new games only, as does `starting_pods`. The others reach games already begun too.

## The parts of the ship

A part is an item of `rules/items.json` whose `kind` is `fitted`. Which sockets take it, what a new game's ship has of it
and what it adds lie in `rules/ship.json`. A pack without that file has the original games' ship, whose parts the studio
does not change.

```
starspeed-studio my-pack part.list
starspeed-studio my-pack part.show part=cell_stack
starspeed-studio my-pack part.set part=cell_stack 'values={"power_per_cell": 40}'
starspeed-studio my-pack part.sockets part=range_eye bay=eyes sockets=[1,2]
starspeed-studio my-pack part.bonus adds_to=turn part=spin_coil above=3 percent=20
starspeed-studio my-pack part.add name="Deep eye" like=eye
starspeed-studio my-pack part.add name="Deep eye" like=range_eye words="Deep eye: sees ships from farther off." 'sockets={"eyes": [1, 2]}'
```

| Command | What it does |
|---|---|
| `part.list` | every part, the bays whose sockets take it, and how many a new game's ship has fitted |
| `part.show part=` | what the part does, its sockets, who uses and trades it, and its values |
| `part.set part= values=` | changes values of the part |
| `part.sockets part= bay= sockets=` | says which sockets of a bay take the part, by their numbers from 1 |
| `part.bonus adds_to= part= above= percent=` | says which part adds something where more of it is fitted than a count (`above_count`); without `part`, none does |
| `part.add name= like= sockets= words= picture= outline=` | adds a part, with the sockets and prices of another where `like` names one; `sockets` says which [sockets](#the-sockets-of-a-new-part) take it instead; `words` and `picture` are for the pack's own [trade page](#a-new-part-on-the-trade-page), and `outline` is that of its [plain picture](#a-new-part-in-the-engine-room) |
| `part.rename part= name=` | changes the name the player reads |
| `part.mentions part=` | every place in the pack that mentions the part, and whether it can be removed |
| `part.remove part=` | removes it with its prices, its stores, its place in the sockets and what the trade page and the engine room have for it |

- What a part does is not written in a file: the game's rules work it out. `part.show` measures it. It gives a new game's
  ship none of the part, one, two and so on, with the other parts as they are, and tells what the ship then does in a
  fight: metres a second, degrees a second, seconds between shots, the percent of hits turned aside. A result that the
  part does not change is left out. The part goes in empty sockets first. Where it needs the socket of another part,
  `in_place_of` names the part it replaces. The table stops at 16, and `part.show` says so where more sockets take the part.
- The values listed for a part are the numbers of `rules/ship.json` that change its results, what it adds above a count,
  its stores, and the values of a job it has: the turret, the part that fires the turret or flies the craft, the probe,
  the plating. How the rules use them is in code, so a rule that reads no number has none to change.
- What a new game's ship has fitted, its spares and the loose things reach new games only. The other values, the sockets
  and the names reach games already begun too.
- A socket must take at least one part. Where a socket no longer takes what a new game's ship had in it, it is left empty.
  A socket that an encounter fits the part in keeps it: change the player's parts in the encounter first.
- A new part's id is made from its name. It is never a word that a file or a script of the pack has already, such as a
  bay's name or an id that an item had formerly, nor a common one such as `trade`: a part called Drive gets the id
  `drive_2` where a bay is `drive`.
- A new part does what the game's rules make of it. The program's own rules count the working parts of a bay, whatever they
  are. Rules that count a part by its id do not know a new one.
- `part.rename` leaves the id, by which files and scripts find the part. It changes the name on the trade page too, also
  where the page's line about the part starts with it, and lists the words that still say the old name.
- The game's fonts have English letters only. A name with others is refused, and so is one with `%`, `{` or `[`, which the
  game reads as the place of something it fills in.
- `part.remove` is refused while a socket takes nothing else, while the ship needs the part, or while anything else
  mentions it. A person who has read the mentions can go on with `mentions_checked=true`. The items after it move up by
  one, so a script that gives an item by its number has to be changed.
- Of the layouts the studio changes only the entries for items on the trade page, and in the engine room those for goods
  and for parts without a picture. A part with pictures of its own in the engine room cannot be removed.

### The sockets of a new part

`sockets` gives the numbers of the sockets, from 1, by the names of the bays: `{"drive": [1, 3], "power": [2]}`. A bay may
be named as the ship's file has it or as the player reads it in the engine room. Without `sockets`, the part goes in the
sockets that take the part `like` names. With `{}`, or with neither, no socket takes it, and the answer says that it cannot
be fitted. The same argument is there in `item.add` for an item of the kind `fitted`.

In the window the boxes begin as the sockets of the part it is like, and follow them if those change.

The part comes last in what a socket takes. A socket's first part stays the one that its outline shows and that an
[empty socket is called by](layouts-engine_room.md).

### A new part in the engine room

Where the pack's engine room has a rack of spares and [a plain picture](layouts-engine_room.md#a-part-without-a-picture)
(`unpictured`), as The Long Ebb's has, `part.add` gives the new part a column there, with its name, the word for
several of it and the line of the trade page. The player then sees it with the plain picture among the spares, in a socket, and
knocked out. Where [the plain picture has outlines](layouts-engine_room.md#a-part-without-a-picture), `outline` chooses one, for
example `outline=round`; without it the new part has the outline of the most of its sockets. `item.set` changes it later
(`values={"outline": "hexagon"}`, or `null` for the usual one), and so do the squares under the picture in the window. The word for several is made from the name (`Deep eyes`). `part.rename` and a change of the words
change the column too, and `part.remove` takes it away. In a room without these the part is not shown, and `left` in
`item.show` says so.

### A new part on the trade page

A pack that lays out its own trade page, `layouts/trade.json`, has three lists there with an entry for each item: its
picture, its name and, if the page has them, a line of words. `part.add` adds the three entries and `part.remove` takes
them out. Nothing else of the page changes.

- `words` is the line, needed where the page has such lines. It must be English letters, digits and signs, and fit the
  one line the page has for it.
- `picture` is an item, by its id or name, whose picture the part has. Without it, the part has the page's plain picture,
  which `items.unpictured` in [the page](layouts-trade.md) names, and where the page has none, the picture of the item
  `like` names. The studio draws no new picture.
- The page needs no more room for a new item, because its lists scroll. A pack can have 64 items.

Where [a tool writes the page](#files-that-a-tool-writes), the studio also writes the words and the picture where the
tool reads them, which `trade_page` in `tools/made_files.json` says. Running the tool then keeps the part. A pack whose
tool does not say so can have no parts added or removed here.

## Items

An item is anything the game trades in: goods in the hold, a part of the ship, or what the fuel tank holds. The pack lists
them in `rules/items.json` ([the file](items.md)), and has more to say of each in other files. These commands change
all of them at once, and tell what they cannot do.

```sh
starspeed-studio my-pack item.show item=oil
starspeed-studio my-pack item.add name="Lamp salt" like=oil words="Lamp salt: burns blue."
starspeed-studio my-pack item.set item=lamp_salt 'values={"in_new_game": 2, "prices": {"traders": {"sells": 3, "buys": null}}}'
```

| Command | What it does |
|---|---|
| `item.list` | every item with its kind and family, and how many things are left to do for it |
| `item.show item=` | the item in every place the pack has it, and what is left to do |
| `item.add name= kind= like= sockets= family= words= picture= outline= prices= in_new_game=` | adds an item at the end of the list |
| `item.set item= values=` | changes its `name`, `words`, `picture`, `outline`, `family`, `currency`, `in_new_game` and `prices`, all in one step |
| `item.mentions item=` | every place in the pack that mentions the item, and whether it can be removed |
| `item.remove item=` | removes it with its prices, how many a new game has, and what the trade page and the engine room have for it |

- `kind` is `carried` (goods in the hold), `fitted` (a part of the ship) or `tank`. It is needed unless `like` names an
  item, whose kind, family and prices the new one gets. A pack has one item for its tank.
- `words` and `picture` are for a [trade page of the pack's own](#a-new-part-on-the-trade-page). `picture` is another item,
  whose picture this one shows. Left out, a new item has the page's plain picture, if there is one. `item.set` with
  `{"picture": null}` gives an added item that picture again.
- In `prices`, `sells` is what a people charges and `buys` what it pays. `null` ends the trade. A people or a side left out
  stays as it was. Prices at one system are changed with [`price.set`](#prices).
- The answer's `left` says what is still to be done, for example that the item has no picture of its own, or that a player
  has no way to get it. The studio draws no pictures.
- In a pack with an engine room of its own (`layouts/engine_room.json`), goods get an entry under `keepsakes` without a
  picture. The room shows them with its plain picture, or with a plain mark if it has none. The room has at most 16 such entries.
- The kind of an item is not changed, because saved games count an item by its kind.
- A saved game from before an item was added still loads. One from before an item was removed does not, so `item.remove`
  asks for `breaks_saves=true`, and so does a change of `currency`.
- What a part does in the ship is changed with [the commands for parts](#the-parts-of-the-ship). `part.add` and
  `part.remove` do for a part what these do.

A script finds the items in `ss.game.items`, each with its `number`, `id` and `name`, so it needs no list of its own.

## Other ships and their fleets

The ships of the peoples a game fights, their weapons and their fleets are in
[`rules/fleet_ships.json`](packs.md#the-ships-of-other-peoples). Where a pack has them in its script and not in that file,
the studio says so and does not change them.

| Command | What it does |
|---|---|
| `fleet.list` | the peoples, their kinds of ship, and how many of each come in a fleet of each size |
| `fleet.show people=P` | every number of the ships and their weapons, as written and as flown (`as_flown`), and each fleet's ships with their places |
| `fleet.set people=P kind=K values={...}` | changes a kind of ship: `hull`, `radius`, `top_speed`, `accel`, `turn_rate`, `model`, `mass`, `hold_mass`, and a weapon's `damage`, `reach`, `cooldown`, `speed`, `life` and `model` with the weapon's name before it, as `heavy.damage` |
| `fleet.set_ships people=P size=N ships=[...]` | the ships of one fleet: `size` is `small` (the first fleet), `full` (the second) or a number from 1, and one more than there are adds a larger fleet. Each ship has `kind` and `place`, and may have `heading` and `pitch` |

```
starspeed-studio my-pack fleet.set people=raiders kind=raider values='{"hull": 150, "bolt.damage": 25}'
starspeed-studio my-pack fleet.set_ships people=raiders size=small ships='[{"kind": "raider", "place": [0, 3000, 0]}]'
```

The answer says how fast a changed speed is flown, and which ship now flies or turns faster than which. It warns of ships
that start inside each other. Journeys meet only the first two fleets, small and full: a third or a fourth comes only in
a fight that asks for a larger one, such as a practice fight, and the answer says so. A fleet with more of a kind than the
pack's script can set up is refused, and so is a model that is not in the list it is drawn from. Games already begun take
these changes too, at their next fight.

### How a ship behaves

What a kind of ship does in a fight is a behaviour, with values, where the pack's script
[flies its ships so](packs.md#how-a-ship-behaves). The studio reads the behaviours from the pack's `scripts/behaviours/`.
Where the script has it all itself, `fleet.show` says "written in the pack's script", and the studio does not change it.

| Command | What it does |
|---|---|
| `behaviour.list` | the behaviours of the pack, what each needs of a ship, and which ships have it |
| `behaviour.show behaviour=B` | one behaviour: its values, what each may be, and why a ship cannot have it |
| `fleet.set_behaviour people=P kind=K values={...}` | changes values of the behaviour a ship has; null puts one back to the usual |
| `fleet.set_behaviour people=P kind=K behaviour=B` | gives the ship another behaviour, with the usual values and those in `values`; `version` asks for another version than the newest |

```
starspeed-studio my-pack behaviour.show behaviour=ebb.circle_and_dart
starspeed-studio my-pack fleet.set_behaviour people=sesh kind=skiff values='{"circle_gap": 3000}'
starspeed-studio my-pack fleet.set_behaviour people=sesh kind=skiff behaviour=ebb.charge_and_pass
```

A distance is written as the ships' own numbers are, and the answer says what it is at the pace of the fights. It also
says what does not go together, for example a ship that breaks off further out than it circles, one that never fires, or
one that makes a fight that may never end. A behaviour that needs what the ship has not got (engines, a weapon, another
ship to follow) is refused, and so is a change of the ship that takes away what its behaviour needs. Encounters fly
their ships by the same behaviours. The studio chooses among the behaviours there are, those [made of
phases](#a-behaviour-of-your-own) among them; any other new one is written in Lua. A file in `scripts/behaviours/` that
cannot be read is named in the answers, and does not stop a change of the ships' numbers.

### A behaviour of your own

A behaviour can be put together from phases, with no script: approach, circle, dart in, break away, keep formation, hold off
and run. Each has values and what ends it, and [the pack keeps them as data](packs.md#a-behaviour-made-of-phases).

| Command | What it does |
|---|---|
| `behaviour.phases` | what there is: each kind of phase with its values, and each thing that can end one |
| `behaviour.new title=T` | makes one, with the usual phases to begin with. `people` and `kind` give it to a ship, `copy` begins from another, and `phases` and `always` say it all at once |
| `behaviour.add_phase behaviour=B do=D` | adds a phase, at the end or `at` a place, with `values` and `ends`. After a `run` added at the end, what led round to the first phase still does |
| `behaviour.set_phase behaviour=B phase=P values={...}` | changes values of a phase; null puts one back to the usual. `do` has it do another thing, and `name` renames it |
| `behaviour.set_ends behaviour=B phase=P ends=[...]` | says what ends a phase; without `phase`, what is looked at whatever the phase is |
| `behaviour.move_phase`, `behaviour.remove_phase` | moves a phase to the place `to`, or takes it out. What led to it then leads to the phase after it |
| `behaviour.set`, `behaviour.remove` | changes the title and the words about it, or removes one that no ship has |

```sh
starspeed-studio my-pack behaviour.new title="Jab and break away" people=sesh kind=skiff
starspeed-studio my-pack behaviour.set_phase behaviour=built.jab_and_break_away phase=hold_off values='{"gap": 1200}'
starspeed-studio my-pack behaviour.set_ends behaviour=built.jab_and_break_away phase=close_in ends='[{"when": "nearer_than", "value": 1300}]'
```

`behaviour.show` tells such a behaviour in sentences too. The answers warn of a ship that never fires, a phase that nothing
ends or that nothing leads to, and an end that cannot come true. They warn too of a
phase of attack that is over before the ship has its aim, and of a ship that flies so far off that the fight may never
end. A change that a ship with the behaviour could not fly by is
refused, and nothing is written.

## Comparing ships and trying a fight

| Command | What it does |
|---|---|
| `ship.compare` | the player's ship, its craft and every people's ships in one list, as they fly in a fight: the damage each takes, its radius, mass, top speed, seconds from rest to top speed, turning and weapons |
| `ship.try against=P size=N` | starts the game in a practice fight against a people; `size` is `small`, `full` or a number from 1 to 4 |
| `ship.try encounter=E` | starts the game in an encounter of the pack |
| `ship.try ... set=N` | flies either with [a kept set](#how-fights-feel) of the fights' numbers in place of the pack's |

```
starspeed-studio my-pack ship.compare
starspeed-studio my-pack ship.try against=raiders size=small
```

Speeds are given in the game's own units and in metres a second. A metre is 24 units, a speed of 8 is one unit a frame,
and a fight has 15 frames a second. Pushes such as a ram's or a world's pull are not counted. A ship without
`seconds_to_top_speed` does not fly by thrust.

`ship.try` plays a temporary copy of the pack with the changes held, so nothing has to be saved first. The fight has saved
games of its own, and the copy is deleted when the game is closed. On the command line the command waits until then, and
Ctrl+C ends the game and deletes the copy. The copy is made in the system's temporary folder, which `TMPDIR` (on Windows,
`TMP`) names and which must not be inside the pack. In a studio that stays open it answers at once, one fight can be
open at a time, and closing the studio ends the game.

## The words the player reads

| Command | What it does |
|---|---|
| `words.find` | the words the player reads, from every file of the pack |
| `words.set place= text=` | changes words, at every place that keeps a copy of them |

```
starspeed-studio my-pack words.find text="fleet has gone"
starspeed-studio my-pack words.find too_long=true
starspeed-studio my-pack words.set place=content/fight_words.json#fleet_gone text="The fleet turns for home."
```

`words.find` looks for `text` in the words, in where they are shown and in their places; capital letters do not count.
`place=content/fight_words.json` keeps to one file. It lists 100 unless `most=` says more. Each row has:

- `place`: the file, `#` and the place in it. `words.set` takes it.
- `shows`: where the game shows the words, as "Said in the cockpit when a fleet has gone."
- `fits` and `room`: whether they fit there, and about how many letters there is room for. What the game fills in counts
  as its longest name or as two figures. `fits` is `null` where the studio does not know the room. What is said in a
  conversation always fits, and `room` says how many captions it makes. `too_long=true` lists only what does not fit.
- `copies`: the other places that have the same words, by hand or written by a tool. They change together.
  `copies_differ=true` lists only words whose copies do not say the same.
- `also_at`: other places that say the same and are not known to be copies. They do not change.
- `days`: the days they say, also in words ("day thirty"). A day in a sentence that names a star system is compared with
  that system's own values that are days, those whose names end in `_on` or have `day` in them. `wrong_days=true` lists
  only words that say another day than the system has. `system.set` names such words too, when it changes the day.
- `can_change` and `why`: words in a script a person wrote, words that a tool makes, and the names in a room that
  something else makes are only listed.

Of a [data file of the pack's own](packs.md#data-files-of-the-packs-own) every text is listed, with the `description` of
its schema as what it `shows`, but for names that only scripts use: a text of small letters, digits and signs without a
space (`effect.door`), and one of a list of values the schema allows (`enum`).

`words.set` takes one line of English letters, digits and signs. What the game fills in, as `%d` or `{pilot}`, must stay.
Words that do not fit are taken, and the answer says so. The name of a star system, a part or another
item is changed by `system.rename`, `part.rename` or `item.set`, which it runs. Undo takes all the places back at once.

### Words a pack has twice

A pack that keeps the same words in two files says so in `tools/made_files.json`, beside `tools`:

```json
"same_words": [
  ["words/screens.json#fight/*", "content/fight_words.json#*"],
  ["rules/items.json#items/*/name", "words/screens.json#names/items/*/0"]
]
```

Each pair is two places. All the words at the place or below it are meant. A `*` stands for any part, and for the same one in
both: a key, or the id or the number of a thing in a list. Any command that changes one of the two changes the other,
where they said the same.

A tool that copies words as they are says from where and to where, as `words` in its own entry:

```json
"words": [["words/screens.json#log", "log_words.lua"]]
```

A script has no places, so all its texts in quotes are meant. The words are matched by what they say. Where a text is
not there as often as where it is read, the studio leaves it, and the answer names the tool to run again. `reads` may
name a place too, as `words/screens.json#log`, so that the tool is named only after a change there.

Where the studio does not know how much room words have, the pack can say it: `"word_rooms": [{"words":
"words/screens.json#log", "font": "body", "size": 0, "width": 560, "lines": 1}]`. `font` is the name of one of the pack's
fonts and `size` its number in that file, `width` is in the units of the page, and `lines` may be left out.

## How fights feel

The numbers of every fight of a pack are in `rules/fight.json` and `rules/fight_world.json`. These commands have all of
them, in groups such as `gun`, `flight`, `bumps` and `gravity and scenery`. They need a pack whose `rules/fight_world.json`
says `"world": "wide"`.

| Command | What it does |
|---|---|
| `fight.show` | every number by group, what they come to for the player (`comes_to`) and what is wrong with them (`take_care`) |
| `fight.show group=G` | each value of a group: what it means, its unit, what it may be, what is usual and what it comes to |
| `fight.set values={...}` | changes values, whichever of the two files each lies in |
| `fight.keep name=N` | keeps the numbers as they are now as a set; `replace=true` puts them in place of a set of that name |
| `fight.kept` | the sets kept, and in how many values each differs from the pack |
| `fight.compare a=N b=N` | only the values in which two sets differ, and what each set comes to; without `b`, the pack as it is |
| `fight.use name=N` | gives the pack the numbers of a set, as one change |
| `fight.forget name=N` | takes a set away for good |

```
starspeed-studio my-pack fight.keep name="as it was"
starspeed-studio my-pack fight.set values='{"gun_speed": 900, "restitution": 500}'
starspeed-studio my-pack ship.try against=raiders
starspeed-studio my-pack fight.compare a="as it was"
starspeed-studio my-pack fight.use name="as it was"
```

`ship.try against=P set=N` flies a fight with a set without giving it to the pack.

A set lies beside the pack's undo history, in the studio's own folder on this computer. It is not in the pack, it does not
go with it to others, and undo does not bring back a set that was forgotten. A set kept with another version of the game is
used as far as the two have the same values, and the answer names the others.

A change that would leave a fight nobody can play is refused, whichever command makes it: a main gun whose shots stand
still, a ship that cannot turn or move, blasters that never have enough charge to fire. One that makes a fight strange is
made, and the answer begins that sentence with "Take care:". So it is where an enemy can outrun the shots of the main gun,
or a ship set spinning never stops.

The group `not read` has the numbers that only the original games' fights read. They do nothing in a pack's fights. Both
files have a `bump_rest_frames`: the one that a pack's fights read is `bump_rest_frames`, and the other is called
`narrow.bump_rest_frames` here.

## Any value of a data file

The data files are `species.json`, `clusters.json`, `encounters.json`, `prices.json`, `talk_prices.json`, `game.json`,
`clusters/<n>.json`, the files of `rules/` and `content/` that have a [schema](../schemas), and the
[data files of the pack's own](packs.md#data-files-of-the-packs-own) in `data/`.

| Command | What it does |
|---|---|
| `data.fields` | the data files, and which the studio only reads and why; with `file=F`, the file's values, each with what it means, what it may be and what it is where it is left out; `at=PLACE` for a part of them |
| `data.get file=F at=PLACE` | one of them |
| `data.set file=F at=PLACE value=V` | sets one; `null` takes it out of the file |

```
starspeed-studio my-pack data.fields file=rules/fight_world.json
starspeed-studio my-pack data.set file=rules/fight.json at=gun_speed value=900
```

A place is written with `/` between its parts. A `/` in a key itself is written `~1` (and `~0` is a `~` that a `0` or
a `1` follows), as `data.fields` lists it: `systems/Ash~1gate/change/buys/scrap`.

A file of the pack's own is told by the schema beside it: what each value means, what it may be, and what is refused. One
without a schema has the values it gives, each of which stays of its kind (a whole number a whole number, a text a text)
and can be changed but not taken out. Where the schema has a fault, the file is not changed until that is mended, and the
answer says what it is. The studio makes no new file in `data/`, and does not change a schema.

Where the pack has no such file and the game has the values from the program's own copy of it (see
[packs](packs.md#the-games-own-data-files)), the answers say `from_program`, and nothing can be changed until the file is
copied into the pack. A pack in which a file the game reads is a link is not judged, because the studio follows no
links.

### Files that a tool writes

A pack whose own tools write some of its files says so in `tools/made_files.json`:

```json
{"tools": [
  {"run": "python3 tools/layouts.py", "writes": ["layouts/*.json", "content/cockpit.json#lights"],
   "reads": ["rules/items.json"]}
]}
```

`writes` are the files the tool writes, which the studio only reads (`*` stands for any part of a name, and
`#lights` is only that key of the file). `reads` are the files it makes them from: after a change to one of them the
answer names the tool to run again. The file is not needed, and the game does not read it.

A pack whose script lists the ids of all its items, one to a line in quotes, names that script beside `tools`:
`"item_list": "items.lua"`. Adding or removing an item then changes that list too.

A tool that writes `layouts/engine_room.json`, and makes the entries under `keepsakes` from the pack's list of items, says so
with `"hold_slots": true` beside its `writes`. Only then does the studio add, change or remove those entries. In the same way
`"part_columns": true` says that the tool makes an entry under `columns` for each part it has no picture of.

Such a tool may also make what the engine room says of each empty socket (`empty_about` under `board`) with the name of the
part the socket takes, as in "This socket takes a spin coil." It says so with `"socket_words": true`, and a renamed part is
then renamed there. The studio writes `a` or `an` as the new name needs it, and its first letter small or large as the old
name's was, so the tool must do the same.

### Checksums of files

A pack may keep a checksum (`sha256`) of its files in `ASSETS.toml`, or in `.toml` files in a folder `ledger/`. Every
change the studio makes brings the checksums of the changed files up to date there, as part of the same step, and the
answer says so. One that was wrong before the change is left as it is, and the answer names it. Where
[a tool writes the ledger](#files-that-a-tool-writes), the studio leaves it to that tool, and the answer says which to
run. A file new to the pack is not added there.

A tool that writes `layouts/trade.json` can also say where it reads what the page has for each item:

```json
"trade_page": {"words": "words/screens.json#trade/about", "pictures": "tools/trade_pictures.json"}
```

`words` is a file in `words/` and the place in it of the lines, by each item's id. `pictures` is a file in `tools/` that
gives, for an item without a picture of its own, the id of the item whose picture it has: `{"deep_eye": "range_eye"}`.
An item that is neither there nor pictured by the tool has the page's plain picture. The file may be `{}`, and must be there. The studio then writes an added part's entries [there and in the
page](#a-new-part-on-the-trade-page), and the tool must make the same page of them.

## Lighting

The [lighting](lighting.md) of a pack: `content/lighting.json`, `content/model_looks.json`, and the `light` of a
scene's set file.

| Command | What it does |
|---|---|
| `lighting.show` | how strong the pack's lighting is; with `scene=S`, the scene's: each strength, whether it is the scene's own, and which lights its bodies have |
| `lighting.set values={...}` | sets `sun`, `shade`, `lamps`, `shine`, `particles`, `shadow_edge`, `flight_shade` (per cent), `sun_from` and `own_light` of the pack; with `scene=S`, the scene's own (all but `flight_shade` and `own_light`). `null` takes one away: the scene then has the pack's |
| `light.list` | the models with lights; with `model=M`, its lights and the scenes that have a body of it |
| `light.add model=M light={...}` | puts a light on the model. Only `at` is needed; the light is then warm white, reaches as far as the model is large and is named by its number |
| `light.set model=M id=I values={...}` | changes one; `null` takes a key away |
| `light.remove model=M id=I` | takes one off; refused while a scene's script names it. Where another model has a light of that name too, the answer lists the hand-written scripts that may mean this one |
| `shine.list model=M` | the model's parts and how much each shines |
| `shine.set model=M part=P shine=N` | sets it, 0 (dull) to 100 |

```
starspeed-studio my-pack lighting.set values={}
starspeed-studio my-pack light.add model=tug light='{"id": "work", "at": [0, 526, 9], "reach": 900, "cone": 40, "facing": [0, 1, 0]}'
starspeed-studio my-pack lighting.set scene=fly_by values='{"shade": 140}'
starspeed-studio my-pack render scene=fly_by tick=60 lights=high out=lit.png
```

A light belongs to the model, so it shows in every scene with a body of it, and the answer names those scenes. A model
is named as `tug`, or as `ships:tug` where sets have different models of the name. The two files under `content/` are
made by the first change that needs them, if the pack's `game.toml` says `format = 8`. Every change takes
`preview=true`.

A body whose light a timeline scene names keeps a model with that light: `scene.set_body` and `set.set` refuse another.
The first light of a model has the answer list the scripts that name lights the model has not, because the game stops
a script that asks a model with lights for one it has not.

`lights=` of `render` and `scene.video` is `off`, `medium`, `high` or `no-card`, which is what a computer without a
graphics card draws. The picture is 1080p unless `size` says otherwise. Without a graphics card there is no lighting to
draw, and the answer says so.

## Particles

The [particles](lighting.md#particles) of a pack: the kinds in `content/particles.json`, and the emitters that give them
off, on a model (`content/model_looks.json`) or [in a room](rooms.md#particles) (its set file).

| Command | What it does |
|---|---|
| `particle.list` | the kinds, and which models, rooms and scripts give each off |
| `particle.show name=P` | one kind, with its values |
| `particle.set name=P values={...}` | changes a kind, or makes a new one: a little pale steam, or with `like=Q` a copy of another; `null` takes a value away |
| `particle.remove name=P` | takes a kind away; refused while anything gives it off |
| `emitter.list` | the models and rooms with emitters; with `model=M` or `room=R`, the emitters of that one |
| `emitter.add model=M emitter={...}` | has the model give particles off somewhere. Only `at` is needed: they are then the pack's first steady kind, and leave away from the model's middle. With `room=R` in place of `model`, the room |
| `emitter.set model=M id=I values={...}` | changes one (or `room=R`); `null` takes a key away |
| `emitter.remove model=M id=I` | takes one off (or `room=R`); a model's is refused while a scene's script names it |

```
starspeed-studio my-pack particle.set name=steam values={}
starspeed-studio my-pack emitter.add model=tug emitter='{"id": "valve", "at": [-90, -200, 80], "effect": "steam", "from_damage": 40}'
starspeed-studio my-pack emitter.set model=tug id=wake values='{"nozzle": 30}'
starspeed-studio my-pack emitter.add room=berth emitter='{"at": [420, 57], "effect": "steam", "facing": [0, 1]}'
```

An emitter gives its particles off steadily, so its kind needs a `rate`. A kind with only a `burst` is for a scene's
script (`s.burst`). A model's emitter shows in every scene with a body of it, as its lights do, and a timeline scene
runs it with a clip of the kind `particles`. Particles are drawn only in a pack with `content/lighting.json`
(`lighting.set values={}` makes it).

## Sounds and music

A pack's sounds are in its [`cues.json`](sound.md): under each name, the files that are played and how. The game asks
for a sound by such a name, or by a number that `cues.json` gives to one.

| Command | What it does |
|---|---|
| `sound.show` | every sound the game asks for and every one `cues.json` has; `state=missing` for those of one state |
| `sound.show name=N` | one of them, with the length of its files in seconds and the values that can be changed |
| `sound.set name=N values={...}` | changes it, or gives a missing sound its file |

```
starspeed-studio my-pack sound.show state=missing
starspeed-studio my-pack sound.show name=effect.cockpit.main_gun
starspeed-studio my-pack sound.set name=effect.cockpit.main_gun values='{"recording": "audio/gun.wav", "volume": 0.8}'
starspeed-studio my-pack sound.set name=effect.room.creak values='{"recording": "audio/creak.wav"}' new=true
```

`heard` says when the game itself asks for a sound, and `named_by` which scenes, rooms and scripts name it. Only the
sounds of screens the pack has are asked for: a pack without a cockpit is not told of the main gun. `state` is

- `plays`: it is there and is asked for;
- `missing`: it is asked for and not there, so the game is silent then. With `optional` true the game is made to go
  without it;
- `broken`: a file it names is not there or cannot be read, or the game asks for it by a number that `cues.json` gives to
  no sound. `troubles` says which;
- `unasked`: nothing the studio can see asks for it. A script may put a name together as it runs.

The values of `sound.set` are

- `recording`: a WAV, OGG, FLAC or MP3 file of the pack, of one or two channels;
- `midi`: a MIDI file, played on the pack's soundfont, and `mt32` (music only): one made for a Roland MT-32;
- `volume`: 0 to 1, 1 being as loud as the file;
- `priority` (effects only): 0 to 100. Where more effects sound at once than the game can play, those of a lower priority
  end first;
- `loop`: whether it starts again at its end, and `loop_start_ms`: where in the recording it goes on then.

`null` takes a value away. Another recording drops the `loop_start_ms` of the old one, and where the game counts how long a
tune is, it is counted from the new file. The answer says both, and also when another file of the sound is played
before the one just given: `files` in `sound.show` has them in the order in which the game tries them.

A missing sound is given what it needs besides its file: the number a fight asks for it by, and for the tune of a people's
talk (`music.talk.NAME`) a number of its own, `talk_tune` in `species.json`, and the sound `control.silence` that ends it.
A name that nothing asks for needs `new=true`, so that a slip of the pen makes no sound. The studio takes no sound away, and which
screen has which [background](sound.md#background-sounds-of-places) is written in `cues.json` by hand.

## A scene of the studio's own

`scene.copy scene=ashgate_hail to=quiet_hail` copies the set file and writes `scripts/studio/quiet_hail.lua`,
which shows each camera of the set in turn; `scene.shots` changes which cameras, in what order and for how long.
The movements, words and sounds of a hand-written script are not copied. The game loads every script of
`scripts/studio/` itself ([packs](packs.md#a-games-own-module-script-and-mods)), so no other file is changed.
A new scene's name may not start with `room_`: the studio keeps those file names for the scripts of rooms.

## Timeline scenes

A timeline scene is made of clips on beats (to a quarter of a beat, or to a whole tick of the game's clock, 70 a
second; 120 beats a minute unless told otherwise). The
studio writes it as `scripts/studio/NAME.lua`, a table that the game's `starspeed.timeline` module plays
([3D scenes](scenes-3d.md#movements-and-timelines)).

```
starspeed-studio my-pack timeline.new scene=fly_by beats=20
starspeed-studio my-pack scene.set_body scene=fly_by id=tug values='{"model": "ships:tug", "at": [0, -4800, 0]}'
starspeed-studio my-pack clip.add scene=fly_by clip='{"at": 0, "beats": 8, "kind": "move", "body": "tug",
    "movement": "starspeed.fly_to", "params": {"to": [600, -1000, 100], "speed": 600}}'
starspeed-studio my-pack clip.add scene=fly_by clip='{"at": 0, "kind": "music", "cue": "music.title",
    "beats": 20, "fade_in": 2, "fade_out": 4}'
```

`timeline.new` also takes `from=SCENE`, which copies that scene's set file (its bodies and cameras, not its script).
The kinds of clip, each with `at` (its beat) and what follows:

| Kind | Keys |
|---|---|
| `move` | `body`, `movement`, `version`, `params`, `beats` (a movement may run past the scene's end, which cuts it off), `over` |
| `camera` | `camera`, `blend` |
| `camera_move` | `movement`, `version`, `params`, `beats`: a [movement of the camera](#camera-movements) |
| `cockpit` | `cockpit` (of the set file), `hud` |
| `sound` | `cue`, `beats`, `fade_in`, `fade_out`, `row` |
| `music` | `cue`, `beats`, `fade_in`, `fade_out` |
| `words` | `text`, `speaker`, `beats` (left out: until other words). With `body`, the [mouth](scenes-3d.md#faces) of that body's model moves as the words are said; `letters_per_second` types them out (`format = 13`) |
| `choice` | `answers`, `default`, `words`, `speaker`, `name`, `timeout`. With `body`, the [mouth](scenes-3d.md#faces) of that body's model moves as the words are said; `letters_per_second` types them out (`format = 13`) |
| `fade` | `fade` (`"out"` or `"in"`), `to` (`"black"` or `"white"`), `beats` |
| `values` | `cockpit` and `values` (the readings of `s.readings`), or `body` and `values` (`lights`, and `shown`: false hides the body, true shows it); with `beats` the numbers go to their new values over that time |
| `glow` | `body`, `level`, `beats` (to go to it over a time) |
| `light` | `body`, `light` (one of its model's lights), `level` (0 to 100), `fade_in`, `beats`, `fade_out`: goes to the level over `fade_in`; with `beats` it goes back to what it was, over `fade_out`, by the clip's end, and without it stays |
| `particles` | `body`, `emitter` (one of its model's emitters), `level` (0 to 100), `beats`: gives off so much from then on, 0 being none; with `beats` it goes to the level over that time |
| `animate` | `body`, `clip` (one of its model's [clips](scenes-3d.md#models-that-move)), `loop`, `speed` (per cent, below 0 backwards), `beats`, `blend`: the model plays the clip; with `beats` it stands at rest again at the clip's end, unless it plays another by then. Over `blend` beats it goes to the clip from how it stood, and so back to rest. It needs `format = 13` in `game.toml` |
| `express` | `body`, `expression` (one of its model's [expressions](scenes-3d.md#faces), or a shape), `level` (per cent, 100), `beats`, `blend`: the face comes to it over `blend` beats; with `beats` it goes back so at the clip's end, unless it has another by then. It needs `format = 13` in `game.toml` |
| `hold` | `body`, `by` (another body), `part` (a part of that one's model), `offset`, `turn`: from then on the part [holds the body](scenes-3d.md#held-by-a-part-of-a-model), until a movement takes it or another part holds it. It needs `format = 13` in `game.toml` |
| `drive` | `level`, `beats`, `ease`, `along` |
| `blow` | `body`, `weapon`, `result`, `from`, `damage` |
| `blast` | `body` |
| `shake` | `amount`, `beats` |
| `end` | the scene ends at its beat, before its length |
| `pattern` | `pattern` |

Any clip may also have `title`, its name (up to 60 letters), and `note` (up to 500), which the game does not read. The
window shows the name on the playlist and the note as the pointer rests on the clip, and both are in the inspector.
On the command line:

```
starspeed-studio my-pack clip.set scene=fly_by id=2 values='{"title": "The approach", "note": "Slower at the end."}'
starspeed-studio my-pack clip.move_cut scene=fly_by id=3 at=7.5
```

`clip.move_cut` moves the cut at the start of the shot `id` (a `camera`, `cockpit` or `camera_move` clip) to the beat
`at`: a camera movement that ends there and the shots that start there change together, as one step to undo. A movement that ends before the cut is left as it is, and the cut goes
no further back than its end. In the
window, drag the line between the two shots on the camera's row; with Shift, only the clip under the pointer changes.

A scene may play differently for what it is given. Any clip but a pattern's use may have `when`, which names an
argument and one value it is or is not: `"when": {"arg": "replaced", "is": true}`, or `"is_not"`. Two clips that are
never both played may be at the same time. An `end` clip with a `when` ends the scene early for those arguments.
`timeline.set walk_args=[{"replaced": false}, {"replaced": true}]` says what `starspeed-pack check` plays the scene
with.

In the window, the inspector's **Plays** of a clip is *every time*, *only when* or *except when*; under it, **What is
given** names the argument and **has the value** its value, each typed or picked from those the scene is known to be
given (by its `walk_args`, its clips and what is given now). Such a clip has a dashed amber line along its top and foot
on the playlist, and is drawn pale while what is given above the picture leaves it out. To see the other way, type the
arguments there, or pick one of the scene's `walk_args` with the arrow beside the field.

A movement may be cut off before it is over, so that another takes the body from there: `"over": 6` beside
`"beats": 5` times the movement as one of 6 beats and ends the clip after 5. Put the other movement there: with none,
the body goes on with what it was doing last. In the window, tick **Cut the movement short** in the movement's
inspector: **Cut off at beat** says where the clip ends and **Movement takes** how long the movement is timed for. Such
a clip has a torn amber end on the playlist. A glow or a drive set at once (no
`beats`) may start at the same beat as one that changes it over a time: it is what that one changes from.

A body cannot make two movements at once, nor the camera, nor one light, nor two tunes play, two lines of words be up or two fades run. At a choice
the timeline holds until it is answered, and every later clip comes that much later; what was chosen is told to the
pack's script by `scene3d_choice`. In the window the default answer is taken unless answers are given; `render` and
`scene.log` wait at a choice with no `timeout` unless they are given `answers=[1]`. A compass may name a system given to the scene:
`"compass": {"from_arg": "to", "bearing": 0, "elevation": 0, "in_sight": true}`. A pattern is changed in one place
for all its uses; `pattern.copy` makes one that can be changed for one use. The sounds and tunes are the pack's own,
by their names in `cues.json`: [the Sounds workspace](#sounds-and-music) says what each plays, and the files
themselves are made outside the studio.

A timeline has no clips yet for pictures and captions over the picture, shots, beams or boxes of its own, and a
choice cannot lead to different clips: a scene that needs those is written by hand.

### Camera movements

A `camera_move` clip moves the scene's camera. It needs no camera of the set file: `target` names the body it looks
at. It lies on the camera's row with the cuts. It may start where a cut does, and takes the camera from there; no
cut may fall inside it, and the camera stays where the movement left it until the next cut.

| Movement | What the camera does | Its values beside `target` |
|---|---|---|
| `starspeed.camera_hold` | stands and keeps its eye on the target | `at`, `look_at`, `level` |
| `starspeed.camera_push_in` | goes from `from` to `to`, looking at the target | `from`, `to`, `look_at`, `level`, `ease` |
| `starspeed.camera_pull_back` | the same, set out going away | `from`, `to`, `look_at`, `level`, `ease` |
| `starspeed.camera_pan` | stands at `at` and turns from the point `from` to the point `to` | `at`, `from`, `to`, `ease` |
| `starspeed.camera_orbit` | goes round the target | `degrees`, `start` (0 ahead of it, 180 behind), `radius`, `height`, `ease` |
| `starspeed.camera_follow` | keeps a place behind or beside the target, late by `lag` hundredths of a second | `at`, `look_at`, `lag` |

All have `fov` (degrees across). A point is three whole numbers from -4194304 to 4194304: right, ahead and up
of the target, riding with it as it turns. With `with_target` false (every movement but `follow`) the points are the
world's. The first three look at the target's middle, or at the point `look_at` where it is given, and a push in and a
pull back keep looking at it all the way. With `level` true they
are level with the world and not with a target that leans: their points are found from the target as the clip starts, and
do not ride with it after that. The target may be a body of the scene's star system, such as `sys.second`.

```
starspeed-studio my-pack clip.add scene=fly_by clip='{"at": 0, "beats": 8, "kind": "camera_move",
    "movement": "starspeed.camera_orbit", "params": {"target": "tug", "degrees": 120}}'
```

In the window, right-click the camera's row and choose *Move the camera*. With the clip chosen, the preview shows
the scene at that moment seen from outside, with the camera's path over it: a grid at the target's level, a line
dropped to it from each point, and where the scene's camera is now. Drag a circle to move that point, with Shift to
raise or lower it; drag with the right button to slide the view and with the middle one to turn it, and use the wheel to come nearer. Take the tick from
*Show the camera's path from outside*, or play the scene, to see what the camera sees. The inspector shows the same
path from above and from the side, with the same circles. A pack's own camera movements (`moves = "camera"`) play
and have their form, but no path is drawn for them.

### Ship paths

With a `move` clip chosen, the preview and the inspector draw the way the body goes during the clip, as the game flies
it, for the program's movements and a pack's own. A circle is a place the movement is given (`to`, `past`, the
`offset` it keeps beside another body, the dock it docks `at`, the `end` of an orbit), and `start`, where the body's
first movement sets out from, which is kept in the set file. Drag a circle to move it: a place found from a body or a
dock stays found from it, and a dock place let go close to its dock is at the dock again. Where that other body moves, the
circle stands where the place is as the clip starts, which is where the movement goes. While a circle is held the
way is shown as straight lines; letting go flies it again.

### Scenes made by a program

A script of your own may make a timeline scene by these commands, and make it again when it changes: it begins with
`timeline.new scene=NAME made_by=tools/my_scene.py` and ends with `timeline.made scene=NAME`, best in one `session`
with one `save` at the end. `timeline.made` keeps a fingerprint of the timeline and its set file in the scene's script.

The scene can then be opened in the window and changed as any other. From then on `timeline.show` answers `"edited":
true`, and `timeline.new` with the same `made_by` refuses to begin the scene again, so that the changes are not lost.
With `replace=true` it begins it again and they are lost (`undo` brings them back, a step at a time). A scene's script
changed by hand outside the studio is never written over.

The Long Ebb's 3D scenes are made so, by [a script of its own](../../../games/long_ebb/tools/scene_timelines.py).

## Rooms

| Command | What it does |
|---|---|
| `room.info` | a room's set, the 3D models its things can be (`models`), its things (objects and actors), what a click on each does, and what is wrong |
| `room.set_thing`, `room.remove_thing` | changes, adds or takes away an object, an actor (it has a `costume`) or, with `entry=true`, an entry |
| `room.set` | the room's own keys: `outline`, `backdrop`, `walkable`, `walk_behinds`, `scale`, and the `camera` and the `light` of its [3D models](rooms.md#3d-models-in-a-room) |
| `room.click` | the steps a click on a thing takes (without `steps`, shows them; an empty list takes them away) |
| `room.offers` | what the game's scripts offer the steps of a room: the talks its own script lets it show, and the actions |
| `room.triggers` | what happens by itself: as the room is entered, or again and again |
| `room.take_over`, `room.merge`, `room.seen_new` | makes a generated room yours; merges what the generator changed; says you have looked |
| `room.copy`, `room.new` | a room of the studio's own, from another room or on a picture of `pictures/` |
| `room.try` | a picture of the room after a click on a thing, as the game plays it; `particles=false` leaves out what its emitters give off |

```
starspeed-studio my-pack room.set_thing room=bridge id=brass_lamp values='{"name": "A brass lamp", "area": {"box": [1050, 800, 90, 90]}, "walk_to": [1010, 900]}'
starspeed-studio my-pack room.click room=bridge id=brass_lamp steps='[{"do": "say", "text": "Somebody keeps it polished."}]'
starspeed-studio my-pack room.try room=bridge id=brass_lamp out=lamp.png
```

A click takes a list of **steps**, one after the other. Each says what it does in `do`:

- `say`: `text`, said `by` a thing of the room, or standing `at` a place (`[400, 300]`) where nobody is there to speak.
  Without either, the pilot says it, or the thing clicked in a room with no pilot. `box` is the box it is in: the name
  of a `words` box of [`layouts/boxes.json`](layouts-boxes.md), or the keys of one, as `{"w": 300}`.
- `choice`: a question (`text`, with `by` or `at` as `say` has them) and its `answers`, a list of words. The number of
  the answer given, from 1, is kept in the room's variable `var`. `default` is the answer chosen first (1).
- `caption`: a line of `text` on the picture `at` a place, which is its `left` end, its `centre` or its `right` end
  (`align`). It stays `ticks` ticks: 0 until the room is left, and without `ticks` as long as the same words are said.
- `face` (`who`, `facing`), `walk` (`who`, `to`), `state` (`of`, `state`), `play` (`of`, `tag`, `wait`), `show` and `hide`
  (`of`), `sound` (`cue`) and `wait` (`ticks`).
- `set`: sets the room's variable `var` `to` a whole number. This and `choice` need a game being played, so they are not
  for a room opened from the title menu.
- `go` (`room`, `entry`): leaves for another room. `visit` (`room`, `entry`) opens one [over this
  room](rooms.md#a-room-over-a-room), and the next step is taken as the player comes back. `leave`: leaves the room.
- `talk` (`with`, and `species` or `talk`): the conversation of a species' number, or of a name.
- `action`: runs an action that the pack's own script offers with
  [`starspeed.action`](dialogue-graph.md#answers-a-script-gives), by its whole name in `action`. What follows a `:` is
  given to it, as in `"mod.my-pack.ring:twice"`. The script needs no change to be used by conversations and rooms alike. The
  pack's `game.toml` must say `format = 13`.

Any step takes `"if": {"var": name, "is": n}` (or `"not"`, `"at_least"`, `"below"`), and is passed over where that
does not hold. A name without a `.` is a variable of the room's own, as `set` and `choice` keep them. A name with a
`.` is a variable of the game's that holds a number, which scripts, conversations and other rooms set:
`mod.my-pack.day`, or `room.cellar.answer` for the variable `answer` of the room `cellar`. A step cannot set one of
those, but an action can. A variable that nobody has set is 0.
So a question and what follows it are:

```
starspeed-studio my-pack room.click room=attic id=chest steps='[
  {"do": "choice", "text": "Open it?", "answers": ["Yes", "No"], "var": "answer"},
  {"do": "visit", "room": "chest_inside", "if": {"var": "answer", "is": 1}},
  {"do": "say", "text": "Another day.", "if": {"var": "answer", "is": 2}},
  {"do": "action", "action": "mod.my-pack.ring", "if": {"var": "mod.my-pack.day", "at_least": 3}}]'
```

A **trigger** is `{"when": "enter", "entry": name, "first": true, "steps": [...]}` or `{"when": "every",
"ticks": 700, "steps": [...]}`. With `first`, the entry's name has at most 19 letters. A thing that a click or a trigger
names cannot be removed until that step is taken out. What happens again and again (`every`) blocks nothing, so it cannot
ask a question, walk, talk, leave or open a room. Nothing happens yet when somebody walks to a place.

An object's `sprite` and an actor's `costume` may be a 3D model of the pack (`"ships:marine"`). The studio then sets the set
file's format. In the window, **Drawn as** lists the sprites and the models together, and a model also has its height and
its turn. With nothing chosen, the room's own panel has the camera and the light of its models,
and whether their walking speed is even on the picture or [on the floor](rooms.md#walking-on-the-floor-as-it-is-seen). The picture shows them as
the game does.

The studio keeps a room's steps and triggers in `scripts/studio/room_<name>.lua`: plain Lua, with the same held as
data in its second line. Where a script a person wrote registers the room, the studio's script adds to it with
[`room_add`](rooms.md#registering-a-room): it can answer clicks on things that script does not answer (where both
do, the person's script wins). Such a room shows the talks that the person's script registers it with
([`talks`](rooms.md#talks-in-a-room)), so a `talk` step there is for one of those, with any thing of the room; for
another, the studio says what to add to the script. `room.offers` lists them. A room may also be registered by a function that is given
its name, for example `local function shop(name) ss.room(name, ...) end`. To find such a room the studio loads the
game's own scripts as the game does. Where they do not load, it cannot tell, so it writes no script for the room and
says what is wrong with them.

**Set files made by something else.** A set file with `made_by` (a generator writes it) or with a Tiled map beside it
(`rooms/<name>.tmj`) would be written over, so the studio does not change it as it stands. New objects for such a
room go into the studio's script.

**Improving a generated room.** `room.take_over` (**Improve this room** in the window) makes the set file yours:
`made_by` gives way to `"improved_from"`, the studio changes it freely, and a copy of the version you started from is
kept beside it as `rooms/<name>.json.base`, named by `base_print`. The generator then leaves your file alone and
writes what it makes now as `rooms/<name>.json.new`; so does `starspeed-pack room import` for a Tiled map. A
generator that records a fingerprint (`made_print`) treats a file changed by hand in any editor the same way.

When what is made now is no longer the version you started from, the generator, `check` and `room.info` say so and
name what was changed, added or taken away. Nothing is merged by itself. `room.merge` (**Merge the new version**)
goes thing by thing (objects, actors, entries, and each of the room's own values): what you did not touch takes the
new version, what only you changed stays, and what both changed stays yours and is listed. `room.info` and the window
say beforehand what it would do, and `undo` takes it back. Floor outlines and walk-behinds have no names, so each is
merged as a whole list. The room's pictures are not made again: where things moved, make them yourself. Or copy what
you want by hand and run `room.seen_new` (**I have looked at the new version**), so that the newer version is the one
compared with. The studio
and the pack check see a generator's changes only once it has been run; for a Tiled map the check imports it itself.

## The window

```
starspeed-studio my-pack
starspeed-studio [options] my-pack window [scene=NAME] [tick=N]
starspeed-studio [options] my-pack window talk=NAME [state=NAME]
starspeed-studio [options] my-pack window room=NAME [select=ID]
starspeed-studio [options] my-pack window encounter=NAME [select=player|ship:N] [view=behind|cockpit|free] [top=BOX] [bottom=BOX]
starspeed-studio [options] my-pack window system=NAME
starspeed-studio [options] my-pack window ship=player|CRAFT|PEOPLE/KIND
starspeed-studio [options] my-pack window part=NAME
starspeed-studio [options] my-pack window words=all|WORDS TO LOOK FOR|FILE#PLACE
starspeed-studio [options] my-pack window sound=NAME
starspeed-studio [options] my-pack window item=NAME
```

The window is built where the game has SDL3. It does everything through the commands above, and shows each one it
runs at the bottom. It has one workspace each for scenes, conversations, rooms, encounters, star systems, ships, parts, items, words and sounds, chosen at the top; each keeps its
own arrangement of panels.

The **Browser** is the same in every workspace: [everything the pack has](#everything-a-pack-has). It is at the left; in
Encounter, where the pictures need the room, it is a tab beside the Inspector.

- Type to search (`room:bridge` finds the room and not its pictures), choose one kind, or choose **Used here** (what the scene, conversation, room, encounter or system shown
  uses), **Starred** or **Recent**. **Large pictures** shows a grid. The small pictures are drawn by the game, a few at a
  time while nothing else is going on, and are kept beside the undo histories, not in the pack.
- A click shows a thing in the Inspector: its picture, its files and what uses it. A model turns (drag it, and use the
  wheel to come nearer), a sprite, a scene and a movement play, and a sound or a tune is heard. **Back**, or a click in
  another panel, brings back what the Inspector had.
- Below a model are its clips, if it has any: choose one and it plays, round and round, and its marks are listed with their sounds. **Parts** lists the names of its
  parts, as a lamp, an emitter and a script call them. **Play a clip of its model**, in the menu of a body's row on the
  playlist of a timeline scene, puts a clip there.
- A model whose [face](scenes-3d.md#faces) has shapes has a slider for each. **Expression** shows one of its list's; move the sliders, give the
  look a name and **Save as an expression** writes it there. **Talks** has the mouth say a line, over and over.
- A double click opens it where it is edited: a scene in Scene, a conversation in Talk, a room in Room, an encounter in
  Encounter, a star system in Systems. The other kinds have no such screen yet.
- Drag a sound, a tune, a movement, a model or particles onto the Playlist of a timeline scene. The rows that can take it light up
  and a line shows the beat. A movement goes on the row of the ship it moves, and
  particles on the row of a body with an emitter of them. Let go on the hull of the body chosen, or on the picture of a
  room, particles make a new emitter there.
- Particles move in the Inspector as the game draws them, over sliders for all their values. The picture follows a
  slider while it is held, and the change is made when it is let go. **Make a copy to change** leaves the first as it is.
- A body's **model** and a sound clip's **Cue** can be chosen in the Browser: the button beside the field shows only what
  fits, with the present one marked. The choice is dropped when another scene, clip or body is shown. They also take what is dragged onto that button or field.
- Right-click for the star, the folder and the rest.

`show=ID` on the command line starts the window with a resource in the Inspector, as `show=model:ships:tug`.

The scene's other panels:

- **In this scene:** the bodies and cameras of the scene chosen, with a field to find one by its name or its model.
- **Preview:** the scene's own cameras, drawn by the game itself at the moment chosen, with its sounds and music
  while it plays (the Sound box turns them off; music made only for the MT-32 is silent here). The fields
  above the picture hold what the scene's script is given (a scene set where its trigger was is given the first
  system, until told otherwise) and the answers taken at its choices (else the defaults). No key is waited for.
- **Inspector:** the values of the camera or body chosen. A change is held and shown, and written by Save.
- **Playlist:** for a timeline scene, its clips, one row for the camera (and cockpits), each body and its effects, each
  cockpit's instruments, the patterns, words, fades, the drive, shakes, sounds and music. Right-click a row to add, drag a clip to move it and its right end to make it longer, Delete removes it,
  and the Inspector holds its values. It can show the scene or one pattern. New timeline scene (under In this scene) makes
  one; it is saved at once. For any other scene the playlist shows what the scene does, taken from `scene.log`, and
  is read only.
- **Transport:** play, pause, loop, undo, redo, what the checker says, and Play in the game (with the pack as saved; while it is
  grey, point at it to read why).

In the scene's workspace Space plays, Home goes to the start and the arrows step a tick, a second with Shift. In
every workspace Ctrl+S saves, Ctrl+Z and Ctrl+Y undo and redo, and F5 reads the pack again. A scene's set file or a
conversation changed by something else is noticed and read again; a room is read again with F5. Panels can
be dragged to dock elsewhere or float in the window, and are found as they were left.

In a pack that asks for [lighting](#lighting), the scene's workspace has it too:

- **Lighting**, above the picture, draws the preview at Off, Medium or High, or as a computer without a graphics card
  draws it. It is for looking only: nothing in the pack changes.
- With nothing chosen, the inspector has the scene's strengths. Tick one to give the scene its own, or choose **The
  whole pack** to set the pack's. In a pack without lighting, **Ask for lighting** is there instead.
- With a body chosen, the inspector has its model's lights and how much each of its parts shines. The lights are circles
  over the picture: drag one along the hull, or the square at the end of its line to turn it. **Add a light**, then a
  click on the hull, puts one there that shines away from it. **Look around it** looks at the body from outside:
  right-drag slides, Shift with a right-drag turns, and the wheel comes nearer.
- Below the lights are the model's emitters of particles, with **Add an emitter**. They are the diamonds over the
  picture, moved and turned as the lights are. Choose one to say what it gives off, with a small moving picture of each
  kind, when it runs (all the time, with the drive, or once the hull is damaged), and what it leaves from: one place, or
  a round nozzle or one with corners, with its size.
- In a timeline scene, right-click a body's effects to turn one of its lights or emitters up or down.

**Room** (at the top) shows a room as the game draws it, with its floor (and holes), its things and what hides the
pilot laid over it. Choose a thing to see its values and the steps a click takes; drag it, the place the pilot stands
to use it, an entry, or a corner of the floor or of what hides. Add a thing draws a new one with a box; Show what a
click does draws the room after the click. **Only when** makes a step depend on a variable; after a question it asks
for the question's answer, shown by its words. The room's emitters of particles are listed below its things and are the diamonds
over the picture: drag one, or the end of its line to turn it. The wheel comes nearer, a right-drag slides, and Home shows
the whole room. The arrow keys move what is chosen by 1, with Shift by 10, F looks at it, and Delete takes it out. **Add an emitter**, then a click on the picture, puts one
there. The particles move over the picture; untick **Moving particles** to see the game's own picture, with them standing
still behind and before the things they belong among. With no thing chosen, the inspector has the room's outline setting, what
happens by itself and Copy. What the studio may not change is greyed, with the reason.

**Encounter** (at the top) has what the player will see at the left, and beside it two boxes to place the ships in. The
ships chosen stay chosen from one to the other. With little room there is one box, and with less still the three share
one place under tabs.

- **Composed view** shows the ships as they stand, before anything moves: **From behind** your ship (the pack's `chase`
  [view](layouts-cinematic.md), where it has one), from the **Cockpit**, or **Free**, from wherever you look. It opens with the
  one you used last. Looking changes nothing in the pack, and a ship is only chosen here: click it, or the arrow at the
  edge that stands for a ship outside the picture. Under it stands how many ships are in the picture, and where the
  others are.
- The view from the cockpit leaves out what the game draws only as it plays: the ships' first moves, the message line,
  the name of the view and the marks round the target. **As the game draws it** plays two seconds and shows that
  picture instead, which stands still while you edit.
- **Edit** has two boxes, each with a list of what it shows: the **3D grid**, **From above**, **From the side**, **From
  the front** or **Composed edit**. The last is flat and faces the way the composed view looks, with a cross where that view
  looks at: a ship dragged in it stays as far from the camera, so it goes across the picture as the pointer does. In the
  others a blue mark is the camera, with lines round what it sees. **Show sun and worlds** draws a box to take them
  in, and **Show all** comes back to the ships.
- Drag a ship to move it, and Shift-drag it to raise or lower it. Double-click empty space to place one more there. The
  chosen ship has three handles: the double arrow above it raises and lowers it, the knob on the level ring turns it,
  and the square on the arc puts its nose up or down. A flat box has those that can be told apart from its side.
- The sun and worlds are shown with how far they are from your ship, at a box's edge when they are off it. **Lock sun
  and worlds** is ticked, so that placing ships cannot disturb them; opening another encounter ticks it again. Unticked,
  they can be dragged: an encounter moves them only while it lasts. In the boxes each stands at its
  [place](system-bodies.md), and the picture draws it that way from the middle.
- Choose the sun or a world in the inspector's list (or take hold of it) to type its distance from the middle, its
  degrees round from ahead (to the right is above 0) and its degrees above level, for what is too far off to drag
  finely. **Put it back** takes the move away.

The views take the same buttons and keys everywhere, as far as they fit what is shown: here, in **Systems** and **Ships**, on
the star map, over the preview of a scene and over a room.

| With | It does |
|---|---|
| Click; with Shift or Ctrl | chooses; adds to the chosen or takes from them |
| Drag a thing; with Shift | moves it; raises or lowers it |
| Drag empty space | chooses all in the box you draw |
| Right-drag | slides the view |
| Middle-drag, Shift with a right-drag, or the ball in the corner | turns the view; a click on an end of the ball looks from there |
| Wheel | nearer to what the pointer is on, and farther from it |
| Double-click a ship, or F | puts it in the middle of the boxes |
| Arrow keys, Page Up, Page Down; with Shift | move the chosen by 10; by 100. Keys pressed one after the other are one change |
| Tab, Shift+Tab | the next ship, the one before |
| Delete | takes the chosen ships out, as one change |
| Escape | drops a drag; else chooses nothing |
| Home | shows all; from behind, back behind your ship |
| C | the next of the three composed views |

The keys go to the view the pointer is over or that was clicked last, and never while you type.

Where the sun and worlds stand in every flight at a system is changed in the Systems workspace, with the same views.

The inspector holds the ship or yours, or with neither chosen the encounter: where, how often, the
conditions, what stays and what is changed while it lasts. **Would it happen?** answers each question with the values
you give it, under what the checker says. **Try it now** (or Play in the
game) starts the game on the encounter, once it is saved. The [body commands](#where-a-systems-bodies-stand) do what
the views do with the sun and worlds.

**Systems** (at the top) shows the pack's star systems. Choose one in the list at the left, on the chart, or with the
arrow keys while the chart has them. Every change is one step of the undo, and **What changed**, below, names its files with
the old and the new value and says whether games already begun take it. The [system](#star-systems) and price commands do the same.

- **Chart** shows the cluster from above, and under it from the front, or from the left with the button **Heights from the left**, which gives each system's height. The numbers on
  the lines are the legs of the journeys from the system chosen. Drag a system to move it: the numbers follow, and those
  that change are marked. Drag it in the strip below to raise or lower it. Shift with the arrow keys, Page Up
  and Page Down moves it by 1, as one change once Shift is let go. The wheel comes nearer, right-drag slides, and
  **Show all** comes back. The fuel and the days are on the star map.
- **Star map** shows the [star map in three dimensions](layouts-chart.md) as the game draws it, for a pack that has it,
  with handles over it:
  - Drag a system to move it at its height: a disc shows the level, and a thin line how high it is. The double arrow over it
    changes the height alone, as Shift-drag does. Escape drops the move, and each drag is one undo step. A view that is nearly level cannot
    tell how far away the pointer means; the studio then says so. Tilt the map, or use the Chart.
  - The arrow keys move the system by 1, with Shift by 10, and Page Up and Page Down change its height. Keys pressed one
    after the other are one change, made when the keys rest, and at once where the pack is saved or something else is done.
  - A click with Shift takes one more system, and a drag beside the systems takes all in its box. They then move together.
  - Right-drag slides the map; Shift with a right-drag, or the ball in the corner, turns it; the wheel comes nearer. F looks
    at the system chosen, and Tab goes to the next. **As it opens** (or Home),
    **From above**, **From the front** and **From the side** look from there. The map stands still here; **Turn by
    itself** shows how it turns in the game.
  - Click a system and then another: the line between them says how far apart they are, with the legs, the fuel and
    the days of the journey. Type another distance or number of legs under the picture and press Enter: the second system moves along the
    line. **Join with a line** draws a line between the two on the game's map.
  - The rings lie where the first, second, third and fourth leg end. While a system is moved, the lines tell every journey from it,
    and those whose legs change are marked.
  - The inspector has the dot, colour, size, picture and frame of the system, each with **Automatic**, and the lines, the
    grid, the names and the turning of the whole map ([the same as the commands](#how-the-star-map-looks)). **Open it as it is seen now**
    makes the game's map open at the angle you see.
- **Goods** has every item, with what each people charge and pay, and first what is charged and paid at the system
  chosen. Click a price to change it above the table. A people's price holds at every system they hold, which are named
  there. A price at one system is as elsewhere, more or less than elsewhere by a number, or a price of its own (0: not
  traded there), and is marked `*`. The arrow keys go from price to price, `+` and `-` change one by 1, Enter types one,
  and Delete ends the trade, or takes away what is the system's own.
- **Sun and worlds** has the layout views of the Encounter workspace, with your ship where ships arrive: what you move
  there is kept in `bodies/` and holds in every flight at that system. A layout written by hand is only shown.
- The inspector has the system's name, place, holder and kind, what a new game begins with, the game's own facts, its
  deposits and the line on its page; then the encounters that happen there (a click opens one), its docking places, its
  picture and its journeys.
- **A new system**, under the list: type a name, choose one it is to look like, and click the chart where it is to be.
- A new name leaves what files call the system as it is. The words that still say the old name are listed below.
- **See what mentions it**, at the end of the inspector, lists every place in the pack that names the system or gives
  its number, and has the button that takes it out of new games. The button waits until nothing names the system. Where only numbers are
  left, tick that you have read those lines. A system taken out stays in the list, with **Bring it back**.

**Ships** (at the top) has [your ship](#the-players-ship), the craft it launches and the [ships of the other
peoples](#other-ships-and-their-fleets). Choose one in the list at the left, in the table, or with the up and down arrow
keys. Every change is one step of the undo, and **What changed**, below, tells what it does.

- The inspector begins with what the ship comes to in a fight, in metres and seconds. Below are its values in groups, each
  with its unit, what it may be and what it usually is. Point at one to read what it means and which file it lies in. Drag a
  number, or Ctrl-click it to type. A value the studio cannot change is grey, with the reason.
- Your ship also has a choice for each socket: what a new game's ship has fitted there.
- A model is chosen by name, in the Browser, or by dragging it from there onto the field.
- **Model** shows the ship. Drag it or use the arrow keys to turn it.
- **Behaviour**, in the Inspector of another people's ship, is [what the ship does in a fight](#how-a-ship-behaves): choose
  another in the list, where those the ship cannot have are grey and say why when you point at them, or change its values.
- **Compare** has all ships in one table, as they fly.
- **Fleets** has the layout views of the Encounter workspace for the ships of a small and a full fleet, with your ship
  where it is in every fight. Drag a ship to place it, and double-click or **Place a ship** to add one. Tab chooses
  the next ship, the arrow keys, Page Up and Page Down move those chosen by 10 (with Shift by 100), and Delete takes them
  out. The views show places at the [pace of the fights](fight-world.md#the-pace-of-a-fight), and
  the inspector has the numbers of the file.
  **Your seat**, over the 3D grid, looks ahead from your ship until you turn the view, and **Any angle**, in the list of
  views, is a flat view that you turn by its ball.
  The distances that the behaviour of the ship chosen goes by are drawn as circles round your ship.
- **Fight feel** has [the numbers of every fight](#how-fights-feel) in groups, with what they come to at the top. Type a word
  to find a value by its name or its meaning.
- **Kept sets** keeps those numbers under a name. Choose a set to see where it differs from the pack or from another set,
  to try a fight with it, or to give the pack its values.
- **Behaviours**, a tab in the middle, builds [a behaviour of your own](#a-behaviour-of-your-own). The row at the top shows the
  phases and what leads to what; a click on one goes to its card. Each card has what the ship does, its values and what ends
  it. Warnings are above the row, and the whole behaviour is told in words at the foot.
- **Try a fight**, below, starts the game in a practice fight or an encounter, as **Play in the game** does here. It plays
  [a temporary copy](#comparing-ships-and-trying-a-fight), so changes need not be saved first.
- A change after which saved games would no longer load is asked about before it is made.

**Parts** (at the top) has [the parts of your ship](#the-parts-of-the-ship), bay by bay, and below them what no socket takes.
Choose one in the list or with the up and down arrow keys.

**Sounds** (at the top) has [every sound the game asks for](#sounds-and-music) on the left: a click plays it, as loud as
the game does, and the arrow keys go from one to the next. An open ring marks one that is missing, and **Only what is
missing** leaves just those. The middle says when the sound is heard and what names it; its other tab, **Sound files**, has
every sound file of the pack to listen to, with **Use it** to have one played for the sound chosen. The Inspector has its files,
volume, priority and loop. A sound dragged from the Browser onto **Recording** gives its recording. A double click on a sound in the
Browser opens it here.

- **What it does** has a row for each number of the part fitted and a column for each thing that changes. The row of a new
  game's ship is marked. Below, tick what more of the part than usual adds to.
- **Sockets** has a box for each socket: tick it and the socket takes the part. Beside it is what a new game's ship has there.
- The inspector has the name, the values with their units, the ships that use the part, and its prices, which are changed in
  the Systems workspace. A value that reaches new games only says so.
- **A new part**, under the list: type a name, choose a part it is like, whose prices it gets, and press Enter. Below are the ship's bays with
  a box for each socket, ticked as for the part it is like: tick those the new part can go in. With none ticked, the window says that the
  part cannot be fitted. Where the pack has its own trade page, also type what the page says of it. It has the plain picture there unless you
  choose an item whose picture it is to have.
- **See what mentions it**, at the end of the inspector, lists every place in the pack that mentions the part, and has the
  button that removes it.

**Words** (at the top) has [every word the player reads](#the-words-the-player-reads) in one list.

- Type above the list to look for words, for where they are shown or for a file. Beside it, choose to see only those that
  do not fit, those that say a day, those whose day is wrong or those whose copies differ. The files at the left each list
  their own.
- Choose a row, also with the up and down arrow keys. The inspector has where the game shows the words, the place in the
  pack, their copies, the days they say, and the places that say the same and do not change with them; click one of
  these to go there.
- Type in the field and press Enter. A click elsewhere takes what was typed too. **What changed**, below, tells every
  place that has the new words.
- Grey rows are only read. The inspector says why, and where to change them.

**Items** (at the top) has [everything the game trades in](#items): the parts of the ship, the goods and the fuel. Choose one
in the list or with the up and down arrow keys.

- The middle has the item as the trade page shows it, what is left to do for it, and what each people charges and pays.
- The inspector has its name, the words and picture on the trade page, its family, how many a new game has, and whether it is
  the money. For a part, a button opens it in the Parts workspace.
- **A new item**, under the list: type a name, say of what kind it is, and press Enter. An item under **Prices like** gives it
  its prices and family. A part of the ship has the boxes for its sockets here too.
- **See what mentions it**, at the end of the inspector, has the button that removes the item, as for a part.

There is no free view of a scene's stage, and bodies are moved with the mouse only by the paths of their movements.
Conversations are in [the Talk workspace](#conversations). The window brings its own fonts, Noto Sans and DejaVu Sans
Mono ([their licences](../../../app/studio/fonts/README.md)).

### Interface size

The whole window can be shown larger or smaller: text, buttons, rows, the handles that are dragged and how near the
pointer must come to them. **View > Interface size** offers 75, 100, 125, 150, 175 and 200% of the usual size;
Ctrl plus and Ctrl minus go one step, and Ctrl 0 goes back to the display's usual size. That is 100%, or on a display
the system scales by a fifth or more, the nearest step to it. The choice is kept for the next run, in
`interface.json` beside the panel layout. Text is drawn anew at each size, so it stays sharp, and at 75% no text is
drawn smaller than 11 points and nothing has to be pointed at more exactly than usual. The pictures the game draws
(the preview, a room, the composed view, the 3D grid) are not scaled: they fit their panels as ever.

At a new size the side panels grow or shrink with it, though in a narrow window no further than leaves the middle
its room. Rows of buttons and fields wrap onto more lines, and a panel too narrow or too short for what is in it
scrolls.

The command line has no size to set; `window scale=150` shows the window at a size for that run, and keeps nothing.
A picture made with `window shot=` is at 100% unless `scale=` says otherwise.

`window shot=FILE.png` draws the window once into a picture with none shown (also `select=camera:ID`,
`select=body:ID` or `select=clip:NUMBER`, `width=N`, `height=N`, `scale=N`, `language=CODE`), with
`talk=NAME [state=NAME]` the Talk workspace, with `room=NAME [select=ID]` the Room workspace, with
`encounter=NAME [select=ship:N]` the Encounter workspace, with
`system=NAME` the Systems workspace, with `ship=player`, a craft or `PEOPLE/KIND` the Ships workspace,
with `part=NAME` the Parts workspace, with `item=NAME` the Items workspace, with `words=all`, words to look for or a place
the Words workspace, and with `sound=NAME` the Sounds workspace.

### Words

Every word the window shows of its own is in `app/studio/lang/en.json`, and what the commands answer (errors, warnings
and `describe`) in `app/studio/lang/commands/en.json`. The English is built into the program, and the files beside it, in
`studio-data/lang/`, can be changed with no new build. [Changing the programs' words](../words.md) says how, and how to
add a language, which the option `--language CODE` chooses. There is English only.

Not in these files: the names of the script's calls in the playlist, key names, and the names of values and kinds that
the commands answer with, which programs read.
