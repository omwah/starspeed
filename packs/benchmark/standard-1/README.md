# Standard set 1

The scenes the benchmark shows and times, as a pack of its own. It is not a game: there is nothing to win and no story.

| Sequence (`benchmarks/`) | What it shows |
|---|---|
| `ark_approach` | a tug flies in to a great ship before a blue world: large models and lamps |
| `crowd` | 96 ships in layers, with shots and blasts: many models |
| `swarm_flight` | a fight with 40 ships that steer and shoot, from the tug's cockpit and then from outside, played from `recordings/swarm_flight.input` |
| `busy_room` | a market hall with three large speakers, 48 small moving things, and The Long Ebb's people and machines: six pilots and the Warden walking and gesturing, four porters carrying parts and five fitters at work |
| `bursts` | ships blown up close to the eye, with sparks and beams |
| `ladder_one_*`, `ladder_many_*` | 2, 10, 50, 200 and 800 thousand triangles, as one detailed model and as many simple ones, before one camera, drawn without anti-aliasing in every profile (`--antialias` overrides that) |
| `swarm_ticks` | the swarm with nothing drawn; it has no score |

Each lasts 20 seconds (a step of the ladder 10), has a fixed seed and waits for no one. To look at one:

```
starspeed --data packs/benchmark/standard-1 --scene3d ark_approach
starspeed --data packs/benchmark/standard-1 --room hall
starspeed --data packs/benchmark/standard-1 --fight 2:1
```

## How it is made

`python3 tools/derive.py` makes the models, pictures and sprites again from The Long Ebb's (`games/long_ebb`), with
Python's standard library alone; `python3 tools/derive.py ladder` makes one part. The room follows rays in plain Python:
some ten to fifteen minutes on twenty threads. The sprites of the pilots, the Warden and the automatons are The Long
Ebb's own files, copied unchanged. The scripts, the rules, the layouts and the recording are written by hand (the rules
began as The Long Ebb's).

`SET.json` holds the SHA-256 of every file. While it says `"frozen": false` the set may still change, and figures taken with it are not
to be compared; `python3 tools/derive.py books` writes it again after a change. Art that changes what is drawn changes
the sequences' expected values too: `tools/benchmark_expect.py` of the project writes them again from a run (it says
how at its top). `ASSETS.toml` says what made each file,
and where what was not made here is from. Everything is CC0 1.0 (`LICENSE`).

The 2D screens are laid out in 640 by 360 units. The hall's things and those who sell are drawn at four
pixels to a unit and shown at a quarter of their size; those who walk and work are shown at 14 to 26 percent of theirs,
by how near they are. At 2560 x 1440 no picture is enlarged by more than a twentieth. The cockpit's panel is one pixel
to a unit.
