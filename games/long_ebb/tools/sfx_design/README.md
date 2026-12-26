# The effects' design

The game's sound effects (`audio/*.wav`, all but the tune's `ebb.wav`) are made with the sound-effects skill
(owoevan-dev/sfx-skill, version 0.5.0) from the design in this folder:

| File | What it is |
|---|---|
| `build.py` | the design, as a script: each sound's layers (synthesis and CC0 field recordings), chain, variants and trim, with a line on what it is and how it is built; it writes `project.json` and `current.json` |
| `project.json` | the skill's project file the script writes: what is rendered |
| `current.json` | the earlier effects (made by `tools/sfx.py`), each played whole under the new sound's name, so that an audition page can play each earlier sound beside its new one |
| `ship.py` | writes the game's files from a render: 48,000 Hz, mono, 16 bit, the first variant of each sound; joins the drive's four files (see its docstring) |

## Re-rendering

You need the skill (its `scripts/sfx.py` and `scripts/sfxkit.py`; Python 3.10 or later with numpy) and, for the
recordings, its library of FSD50K's CC0 recordings (`sfx.py samples --download-fsd50k DATA`: a 2.9 GB download,
about 4.3 GB once imported). Work in a folder outside the game, since a render holds a few hundred files:

    SFX=path/to/sound-effects/scripts/sfx.py
    SFX_SKILL_SCRIPTS=path/to/sound-effects/scripts python3 build.py      # only after changing build.py
    python3 $SFX validate project.json
    python3 $SFX render project.json --output render_1                    # masters, check.json, audition.html
    python3 $SFX check render_1 --traits                                  # the measurements
    python3 tools/sfx_design/ship.py path/to/render_1                     # from the game's directory
    python3 tools/check_levels.py                                         # form, lengths, levels, joins
    python3 tools/check_ledger_audio.py --update && python3 tools/assets_ledger.py

Render each change into a new folder (`render_2`, ...). A render of the same `project.json` with the same skill
and library gives the same masters, and `ship.py` the same bytes (its dither is drawn from a fixed seed).
`check_levels.py` reads the trims from `project.json`: the effects must stay one set in loudness after them.

To hear the earlier effects beside the new ones, import the earlier files (`python3 tools/sfx.py --out DIR`) into the
skill's library as a pack of their own (`sfx.py samples --add DIR --licence own --pack long-ebb-current`; they are this
game's own work, CC0), render `current.json` into `render_0` and render the project with `--previous render_0`.

## Choosing a variant

Sounds heard often have two to four variants on the audition page. The game's mixer plays a cue's first source and
has no random choice among several, so one variant ships: the first, unless `VARIANTS` in `ship.py` names another.

## Not shipped

`drive_journey` (the drive's whole journey in one file, for listening), `ship_hum_loop` and `craft_hum_loop` (held
engine notes) are in the design but not in the game: no cue plays them yet (see *What the game would need* in
`tools/audio.md`). The three ambience loops are shipped, as FLAC (see *The background sounds of places* there).
