# starspeed-studio

The editor of packs' scenes. It works on a pack's own files and has no format of its own. What there is of it so far
is its core and its command line: it looks at a pack, changes the set files of 3D scenes and rooms, takes a change
back, copies a 3D scene, checks the pack and draws a moment of a scene or a room to a picture. It has no window.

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
| `scene.copy`, `scene.shots`, `script.link` | a new scene of the studio's own (below) |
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
- A script a person wrote is only read. `script.link` adds two lines at the end of the pack's main script, so that
  it takes the studio's scenes; `undo` takes them away.
- A script the studio wrote says so in its first line, with a checksum. Changed by hand, it is only read from then on.
- A file something else changed since it was read is not written over.
- The undo history is kept outside the pack: in `starspeed-studio` in the user's state folder
  (`XDG_STATE_HOME`, `~/.local/state`, `%LOCALAPPDATA%`), or `STARSPEED_STUDIO_STATE`, or `--history`.

## A scene of the studio's own

`scene.copy scene=ashgate_hail to=quiet_hail` copies the set file and writes `scripts/studio/quiet_hail.lua`,
which shows each camera of the set in turn; `scene.shots` changes which cameras, in what order and for how long.
The movements, words and sounds of a hand-written script are not copied. `script.link` makes the game take the
studio's scenes (`scripts/studio/scenes.lua`); a preview of one works before that.
