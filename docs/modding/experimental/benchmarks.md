# Benchmarks

`starspeed --benchmark` measures how fast the machine draws and runs a pack game. What it plays are the pack's
**sequences**, one file each in `benchmarks/`: a 3D scene, a room or a recording, and how many frames of it to
measure. Experimental.

    starspeed --benchmark                                   # the standard set, where it is found
    starspeed --benchmark --data path/to/pack               # a pack's own sequences

| Option | What it does |
|---|---|
| `--benchmark-resolution` | the picture's size: `1280x720`, `1920x1080` (the default), `2560x1440` or `3840x2160` |
| `--benchmark-paths` | `software`, `readback` (the GPU draws, the picture is read back), or both (the default) |
| `--benchmark-scenes a,b` | only these sequences, by their files' names; there is no score then |
| `--benchmark-quick` | one timed pass each, to see that everything runs; there is no score |
| `--benchmark-out FILE.json` | where the results go (default: `benchmarks/` in the folder of saved games) |
| `--benchmark-set DIR` | the folder of the standard set |
| `--antialias`, `--interpolation` | custom settings; there is no score |

Nothing is shown on the screen, no sound is played, and the player's settings and mods are not used. Each sequence
on each path is run by a process of its own.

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
| `expect` | what is to be found at a tick: see below |

The schema is [`benchmark.schema.json`](../schemas/benchmark.schema.json). A sequence waits for no one: what
asks for a choice needs `answers`, and a scene that ends before its frames are measured fails.

A recording keeps the pointer's places in pixels of the size the game names for itself (`[display]` in
`game.toml`); they are moved to the size measured.

## What is expected

A run is only worth comparing if it showed what it was made to show. `expect` names ticks, counted from 0 with
those skipped, and what is to be found there:

    "expect": [{"tick": 700, "picture": "7dbebc3b1666d14d", "state": "470841aafdca87dd"}]

`state` is a hash of the game's state. `picture` is a hash of the picture on the software path without
anti-aliasing at the size the game names, and is compared only there. To write them, give sixteen zeros, run once
and copy what the results file says it found (`seen`, in each result). Each result's `content` is then `ok`,
`differs` or, where nothing was compared, `unchecked`. There is no score where something differs, between the
passes, from what is expected or in the state at the end of the paths.

## The score

The score of a path is 100 times the harmonic mean of the scenes' average frame rates, and another of their 1% lows.
There is none for a quick run, custom settings, a sequence that was left out or failed, content that differs or a
build with assertions; the results say why.

## A set that lists its files

A folder with a `SET.json` is a set whose figures are of those files alone: there is no score when a file has
changed, is missing or is not listed. The standard set (`packs/benchmark/standard-1`) is one; its
`tools/derive.py books` writes the list.

    {"format": 1, "set": "standard", "version": 1, "frozen": false, "files": {"game.toml": "<SHA-256>"}}

## The checker

`starspeed-pack check` reads the sequences and reports, without playing any:

- a problem for a key that is unknown, missing, of another kind or out of range; a scene or room no script
  registers; an entry the room does not have; a recording that is missing, does not read or ends before the
  measured part does; a fight against a species the game does not have;
- a warning for a scored sequence under 600 frames, one with no `expect`, and two with one title.

A scene that waits for a choice with no `answers` is found only by running it.
