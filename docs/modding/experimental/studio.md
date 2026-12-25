# starspeed-studio

The editor of packs' scenes. It works on a pack's own files and has no format of its own. What there is of it so far
is its core and its command line: it looks at a pack, changes the set files of 3D scenes and rooms, takes a change
back, copies a 3D scene, checks the pack and draws a moment of a scene or a room to a picture. It has a first window for
3D scenes, described [below](#the-window).

```
starspeed-studio [--by NAME] [--game FILE] [--history DIR] <pack dir> <command> [name=value ...]
starspeed-studio [options] <pack dir> session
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
| `render` | the picture of a scene or a room after a tick, or after each of several |
| `scene.log` | the calls a 3D scene makes, each with its tick (`--log`) |
| `history`, `undo`, `redo`, `save`, `discard` | the changes made |

The pictures and the log are made by `starspeed` itself (the one beside `starspeed-studio`, or `--game`), with no
window, the random seed 1 and settings of its own, so the same scene gives the same picture.

## What it writes and what it leaves alone

- Only set files (`scenes/3d/*.json`, `rooms/*.json`) and scripts. A change to a set file keeps the rest of the
  file as it was, byte for byte: its layout, its order, its numbers' spelling.
- A set file the game's own reader does not take is left alone, and so is any change that would make one.
- A script a person wrote is only read: the studio never changes it. The set file of its scene is changed as any
  other.
- A script the studio wrote says so in its first line, with a checksum. Changed by hand, it is only read from then on.
- A file something else changed since it was read is not written over.
- The undo history is kept outside the pack: in `starspeed-studio` in the user's state folder
  (`XDG_STATE_HOME`, `~/.local/state`, `%LOCALAPPDATA%`), or `STARSPEED_STUDIO_STATE`, or `--history`.

## A scene of the studio's own

`scene.copy scene=ashgate_hail to=quiet_hail` copies the set file and writes `scripts/studio/quiet_hail.lua`,
which shows each camera of the set in turn; `scene.shots` changes which cameras, in what order and for how long.
The movements, words and sounds of a hand-written script are not copied. The game loads every script of
`scripts/studio/` itself ([packs](packs.md#a-games-own-module-script-and-mods)), so no other file is changed.

## Rooms

| Command | What it does |
|---|---|
| `room.info` | a room's set, its things (objects and actors), what a click on each does, and what is wrong |
| `room.set_thing`, `room.remove_thing` | changes, adds or takes away an object, an actor (it has a `costume`) or, with `entry=true`, an entry |
| `room.set` | the room's own keys: `outline`, `backdrop`, `walkable`, `walk_behinds`, `scale` |
| `room.click` | the steps a click on a thing takes (without `steps`, shows them; an empty list takes them away) |
| `room.triggers` | what happens by itself: as the room is entered, or again and again |
| `room.take_over`, `room.merge`, `room.seen_new` | makes a generated room yours; merges what the generator changed; says you have looked |
| `room.copy`, `room.new` | a room of the studio's own, from another room or on a picture of `pictures/` |
| `room.try` | a picture of the room after a click on a thing, as the game plays it |

```
starspeed-studio my-pack room.set_thing room=bridge id=brass_lamp values='{"name": "A brass lamp", "area": {"box": [1050, 800, 90, 90]}, "walk_to": [1010, 900]}'
starspeed-studio my-pack room.click room=bridge id=brass_lamp steps='[{"do": "say", "text": "Somebody keeps it polished."}]'
starspeed-studio my-pack room.try room=bridge id=brass_lamp out=lamp.png
```

A **step** is one of `say` (`text`, `by`), `face` (`who`, `facing`), `walk` (`who`, `to`), `state` (`of`, `state`),
`play` (`of`, `tag`, `wait`), `show` and `hide` (`of`), `sound` (`cue`), `wait` (`ticks`), `set` (a room variable:
`var`, `to`), `go` (`room`, `entry`), `leave` and `talk` (`with`, `species`). Any step takes `"if": {"var": name,
"is": n}` (or `"not"`, `"at_least"`, `"below"`); a name with a `.` in it is a game variable, any other one of the
room's own. A **trigger** is `{"when": "enter", "entry": name, "first": true, "steps": [...]}` or `{"when": "every",
"ticks": 700, "steps": [...]}`. Nothing happens yet when somebody walks to a place.

The studio keeps a room's steps and triggers in `scripts/studio/room_<name>.lua`: plain Lua, with the same held as
data in its second line. Where a script a person wrote registers the room, the studio's script adds to it with
[`room_add`](rooms.md#registering-a-room): it can answer clicks on things that script does not answer (where both
do, the person's script wins), and it cannot declare talks.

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
starspeed-studio [options] my-pack window [scene=NAME] [tick=N] [room=NAME]
```

The window is built where the game has SDL3. It does everything through the commands above, and shows each one it
runs at the bottom. What there is of it:

- **Browser:** the pack's scenes, the bodies and cameras of the scene chosen, and its files.
- **Preview:** the scene's own cameras, drawn by the game itself at the moment chosen, without sound. The fields
  above the picture hold what the scene's script is given (a scene set where its trigger was is given the first
  system, until told otherwise) and the answers taken at its choices (else the defaults). No key is waited for.
- **Inspector:** the values of the camera or body chosen. A change is held and shown, and written by Save.
- **Playlist:** what the scene does, taken from `scene.log`, on a ruler of bars at the tempo chosen. It is read only.
- **Transport:** play, pause, loop, undo, redo, what the checker says, and Play in the game (with the pack as saved).

Space plays; Home goes to the start; the arrows step a tick, a second with Shift; Ctrl+S saves; Ctrl+Z and Ctrl+Y
undo and redo; F5 reads the pack again. A set file changed by something else is noticed and read again. Panels can
be dragged to dock elsewhere or float in the window, and are found as they were left.

**Room** (at the top) shows a room as the game draws it, with its floor (and holes), its things and what hides the
pilot laid over it. Choose a thing to see its values and the steps a click takes; drag it, the place the pilot stands
to use it, an entry, or a corner of the floor or of what hides. Add a thing draws a new one with a box; Show what a
click does draws the room after the click. With no thing chosen, the inspector has the room's outline setting, what
happens by itself and Copy. What the studio may not change is greyed, with the reason.

There is no free view of a scene's stage and no moving of a scene's things with the mouse, and no conversations or
encounters yet. The window brings its own fonts, Noto Sans and DejaVu Sans Mono
([their licences](../../../app/studio/fonts/README.md)).

`window shot=FILE.png` draws the window once into a picture with none shown (also `select=camera:ID` or
`select=body:ID`, `width=N`, `height=N`, `language=CODE`), and with `room=NAME` the Room workspace (`select=ID`).

### Words

Every word the window shows of its own is in `app/studio/lang/en.json`, one text for each key; `{0}`, `{1}` stand
for what is put in. The English is built into the program. The build also puts the file in `studio-data/lang/`
beside the program, where it can be changed with no new build. Another language is a file of the same form there,
`<code>.json`, chosen with `language=CODE`; a key it has not is shown in English. There is English only.

Not in these files: the names of the script's calls in the playlist, key names, and what the commands answer
(errors and `describe`), which the command line shares.
