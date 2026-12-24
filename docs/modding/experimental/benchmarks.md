# Benchmarks

`starspeed --benchmark` measures how fast the machine draws and runs a pack game. What it plays are the pack's
**sequences**, one file each in `benchmarks/`: a 3D scene, a room or a recording, and how many frames of it to
measure. Experimental.

    starspeed --benchmark                                   # the standard set, where it is found
    starspeed --benchmark --data path/to/pack               # a pack's own sequences

| Option | What it does |
|---|---|
| `--benchmark-resolution` | the picture's size: `1280x720`, `1920x1080` (the default), `2560x1440` or `3840x2160` |
| `--benchmark-paths` | `software`, `readback` (the GPU draws the meshes, the picture is read back), `executor` (the GPU puts the whole picture together, off screen); all three by default |
| `--benchmark-profiles` | `standard` (no anti-aliasing), `medium` (4x), `high` (8x); all three by default, with smooth motion in each |
| `--benchmark-scenes a,b` | only these sequences, by their files' names; there is no score then |
| `--benchmark-quick` | one timed pass each, of every fourth frame, to see that everything runs; there is no score |
| `--benchmark-out FILE.json` | where the results go (default: `benchmarks/` in the folder of saved games) |
| `--benchmark-set DIR` | the folder of the standard set |
| `--antialias`, `--interpolation` | custom settings; there is no score. `--antialias` also applies to a sequence that says `"antialias": false` |

Nothing is shown on the screen, no sound is played, and the player's settings and mods are not used. Each sequence
on each path is run by a process of its own; one that shows no sign of life for five minutes is stopped.

A sequence is played once to check what it shows, then timed, then once more with timers in each stage of a frame.
The ticks of every frame are run every time. In software, where drawing takes the run its time, the pass that checks
draws the first frame, the last, one in 20 and each tick `expect` names, and the pass with timers one in 10; the timed
passes of a full run draw every frame. A GPU is given every frame, and draws the first one over and over for a second
before a timed pass, untimed, so that everything is loaded. That does not hold its clocks up: a GPU that has time to
spare between frames lowers them again, so the figures of the read-back path depend on how busy it was. They are
marked "clocks not held"; what anti-aliasing adds there can come out far off, or below nothing.

## Profiles and paths

Each path has a score for each profile. A sequence that Medium or High does not touch (nothing it draws has edges to
smooth: a room, the 2D screens, the ticks alone) is not run again for them: it takes the Standard result, marked
`"reused_from": "standard"`. 3D scenes are touched. Running `--benchmark-profiles standard` alone is much the shorter,
in software above all.

The `executor` path is as the window draws with a GPU, one frame in flight, but the picture is not sent to a window.

The summary gives, for the headline path, what each profile's anti-aliasing adds to each scene's frame and what smooth
motion adds where a sequence asks for that, in milliseconds. Smooth motion is measured right after Standard, in as many
passes, and reads "within noise" when it is under what the passes of either differ by. On the `executor` path a cost
of anti-aliasing with no wait for the GPU is marked as the processor's. A quick run has Standard alone and no such
figures.

Each result of a GPU path also says the bytes copied back from the GPU a frame (`read_back_bytes_mean`) and the layers
of meshes a frame with a part the processor drew (`cpu_layers_per_frame`).

## A sequence

`benchmarks/crowd.json`:

    {
      "format": 1,
      "title": "Crowd",
      "kind": "scene3d",
      "scene3d": "crowd",
      "seed": 1,
      "frames": 1200,
      "order": 2
    }

| Key | What it is |
|---|---|
| `format` | 1 |
| `title` | the name the summary shows |
| `kind` | `scene3d`, `room` or `replay` |
| `scene3d`, `args`, `answers` | (`scene3d`) the [3D scene](scenes-3d.md), its arguments, its choices |
| `room`, `entry`, `args`, `answers` | (`room`) the [room](rooms.md), how it is come into, its arguments, its choices |
| `recording`, `fight` | (`replay`) a file of `recordings/` ([testing](testing.md)), and a practice fight it starts in: `{"species": 2, "level": 1}` |
| `seed` | the random stream's start (default: the recording's, else 1) |
| `skip_ticks` | ticks played before anything is measured (default 0) |
| `frames` | frames measured, 60 to 36000; frame `i` shows the game at `i`/60 of a second, so the same ticks run on any machine |
| `draw` | `false`: the ticks alone, with no picture and no score |
| `scored` | counts toward the score (default true); under 600 frames a sequence is not scored whatever this says |
| `group` | sequences of one group count as one scene in the score |
| `order` | its place in the summary, then by file name |
| `antialias` | `false`: drawn without anti-aliasing whatever the profile asks, so Medium and High take its Standard result (default true); `--antialias` overrides it |
| `cost_of_interpolation` | `true`: measured once more with smooth motion off, to tell what it costs (not scored; default false) |
| `expect` | what is to be found at a tick: see below |

The schema is [`benchmark.schema.json`](../schemas/benchmark.schema.json). A sequence waits for no one: a scene or
room that asks for a choice or waits for a key fails the run unless the sequence has `answers` (`[]` takes each
choice's default), and a scene that ends before its frames are measured fails.

A recording keeps the pointer's places in pixels of the size the game names for itself (`[display]` in
`game.toml`); they are moved to the size measured.

## What is expected

A run is only worth comparing if it showed what it was made to show. `expect` names ticks, counted from 0 with
those skipped, and what is to be found there:

    "expect": [{"tick": 700, "picture": "7dbebc3b1666d14d", "state": "470841aafdca87dd"}]

`state` is a hash of the game's state. `picture` is a hash of the picture on the software path without
anti-aliasing at the size the game names, and is compared only there. `bodies`, `draws` and `triangles` are what the
picture at the tick is given to draw: the bodies with a model, their parts and their triangles, counted before any is
left out as turned away or outside the picture. They are compared on every path, so that a picture that lost a model
on the GPU, which is not hashed, does not pass for a quicker one.

To write them, give sixteen zeros, run once and copy what the results file says it found (`seen`, in each result), or
let `tools/benchmark_expect.py` of the project do it for every sequence of a folder:

    starspeed --benchmark --data path/to/pack --benchmark-quick --benchmark-paths software --benchmark-out found.json
    python3 tools/benchmark_expect.py found.json path/to/pack

Each result also has `triangles`, as `expect` states them and as drawn, and `bodies` and `draws`. Each result's `content` is then `ok`,
`differs` or, where nothing was compared, `unchecked`. There is no score where something differs, between the
passes, from what is expected or in the state at the end of the paths.

On the read-back path a frame's time is the whole frame's: the ticks, the processor's work, the GPU's drawing and
copying the picture back. A table by triangle count, as the standard set's ladder makes, is therefore of what the
whole frame costs at that count, not of the GPU's triangle rate; the wait for the GPU stands beside it (`GPU ms`).

## The score

The score of a path is 100 times the harmonic mean of the scenes' average frame rates, and another of their 1% lows.
There is none for a quick run, custom settings, a sequence that was left out or failed, content that differs or a
build with assertions; the results say why.

The summary tells how steady each scene's passes were. A score is marked where a scored scene's first and last timed
pass are more than 5% apart (a machine that warmed up, or had other work): it is given, and worth taking again.

## A set that lists its files

A folder with a `SET.json` is a set whose figures are of those files alone: there is no score when a file has
changed, is missing or is not listed. The standard set (`packs/benchmark/standard-1`) is one; its
`tools/derive.py books` writes the list. Only a folder whose list says `"set": "standard"` is called the standard set;
`version` is shown with its name, and a set that does not say `"frozen": true` is named as not frozen: its files may
change, and its figures are not those of the next.

    {"format": 1, "set": "standard", "version": 1, "frozen": false, "files": {"game.toml": "<SHA-256>"}}

## The checker

`starspeed-pack check` reads the sequences and reports, without playing any:

- a problem for a key that is unknown, missing, of another kind or out of range; a scene or room no script
  registers; an entry the room does not have; a recording that is missing, does not read or ends before the
  measured part does; a fight against a species the game does not have; a tick of `expect` past the run's end; a
  pack with sequences that is not truecolour;
- a warning for a scored sequence under 600 frames, one with no `expect`, two with one title, and one with no
  `answers` whose scene's or room's script holds a call that asks the player.

A call the checker cannot see, under a name a script puts together, is found by running it.
