# The pack tool: `starspeed-pack`

*Experimental.* A command line program that checks a [pack](packs.md), checks where its files came from, and writes the
smallest pack that starts. It is built with the game (`starspeed-pack` next to `starspeed-import`) and uses the readers the
game itself loads a pack with, so a pack it passes is a pack the game reads, and a file it refuses is refused for the
reason the game would give.

    starspeed-pack check <dir> [--provenance <ledger.toml>]
    starspeed-pack new <dir>

| Exit status | Meaning |
|---|---|
| 0 | nothing is wrong (`new`: the pack was written) |
| 1 | problems were found (printed, one to a line), or `new` could not write the pack |
| 2 | the command line is not understood (the usage is printed) |

## `check`

Prints one line for each problem, in the form `file: place: what`: the file as a path in the pack, the place in it (a
key, a page, a step, a node, or `(file)` for the whole of it) and what is wrong. It reads and judges:

- **`game.toml`**: the keys, their kinds and ranges, the `module` named, the `script` and the bundled `mods` (each with a
  readable `mod.toml`, ids not repeated).
- **Every data file the pack readers know** ([the table of a pack's files](packs.md#what-a-packs-files-hold)): the
  clusters, the words in `content/`, the fonts and the pictures they name, `cues.json`, `menus.json`, the sequences and the
  layouts, each by the reader the game uses (so its schema and its bounds apply). A reader stops at the first fault in the
  file it reads, so a pack with several faults in one file shows them one run after another. The files of the words and
  the layouts are read together as the game reads them: the first fault in any of them is shown, naming its file. The
  exceptions are the lists of the trading page that need one entry for each item of the game (`items.pictures`,
  `words.items`, `words.about`) and the trading page's items that are on the wrong table or on none: each kind is
  reported together, with the number found and the number the game has.
- **The game's own data files** (`species.json`, `clusters.json`, `encounters.json`, `prices.json`, `talk_prices.json` and
  `game.json`, for a pack that names the common module or none; see [the game's own data
  files](packs.md#the-games-own-data-files)): read by the readers the launcher uses, in its order and after the numbers,
  the items, the species' fields and the systems, with the game's modules loaded over them, so a fault is told with the
  file and the key as the game would tell it, and a name the data gives that the program does not know is told as well.
  Every species a system of `clusters/<n>.json` names must be one of `species.json` (0 is no one, 1 the player's
  people), and a price names an item of the pack's list. A pack that names a module of the program has its data from
  that module, and these files are not judged. The data files of the mods the game bundles (`mods` in `game.toml`) are
  judged as well, laid over the pack's as the launcher does, and a fault is told with the mod's file
  (`mods/extra/species.json`), even when the pack gives none of these files itself.
- **Screens the game cannot make**: the talk, the trading page, the ending, the engine room, the cockpit and the system
  view are each made from files of the pack (the talk from `layouts/talk.json`, `fonts/talk.json` and its buttons'
  picture; the ending from `layouts/ending.json`, `scenes/ending.json` and `pictures/ending.png`). A screen is
  reported, as `screen '<name>'`, when its subsystem is one the game has and the pack gives some of its files but not
  all it needs, or when `subsystems` lists its subsystem and the pack still lacks what the screen needs. The problem
  names what is missing, for example `the game will have no ending: there is no scenes/ending.json, the ending's scene;
  give what is missing, or leave 'ending' out of 'subsystems'`. The talk and the trading page are not reported for
  having none of their files: the game has a plain page of its own for each, which a system's page opens. A pack
  that gives some of their files must give all they need. Nothing is reported for a subsystem the game leaves out,
  or when the pack's numbers or content could not be read (that is told on its own).
- **System pictures**: where `layouts/system_view.json` gives a `picture` area, the system page looks for
  `pictures/<folder>/<the system's name in lower case>.png`. Each system of each cluster whose picture the pack lacks
  is one problem, naming the cluster's file, the system and the path. A game that leaves the system view out, or whose
  layout gives no `picture`, is told nothing.
- **Which chart draws**: where `layouts/chart.json` gives a `mode` (`plain`, `map` or `cockpit`) that can never draw (a
  `map` mode whose picture is not there, a `cockpit` mode in a game with no cockpit or with fewer than four
  `chart.labels`), or a `plain` mode that gives no `plain` in a space other than 320 by 200; and, with no `mode`,
  where the layout's keys suggest a chart other than the one that draws (a `plain` the cockpit's chart makes useless, a
  `map` whose picture is missing, a `cockpit` place for a chart that is a list). See
  [the chart's layout](layouts-chart.md).
- **Names that lead nowhere**: a picture a menu page, a sequence or a layout names must be in `pictures/`; a font a
  layout names must be in `fonts/`; a line that starts a game in a cluster must name a cluster the pack has; a sound a
  sequence plays must be a cue of `cues.json`; a recording, MIDI file or SoundFont a cue names must be a file of the
  pack; where `content/world_names.json` lists the species' `symbols` (one entry for each species, from 0), a species a
  cluster's system names needs an entry there, and the problem tells how many entries it needs and how many there are
  (leave `symbols` out and no species is checked); a sequence a line plays and a page a line opens must exist.
- **Pictures and fonts that decode**: every `pictures/*.png` is decoded and every `fonts/*.json` is read with its
  picture. The `body` font is needed, and lists two fonts (the first for messages, the second for the game's words),
  as the game requires.
  A glyph with ink below the font's `height` rows (the tail of a g drawn below them) is a
  problem: the game does not draw it. The message lists the glyphs and their rows and says what
  `height` and `descender` to set ([a font's measures](drawing.md#a-fonts-measures)).
- **Conversations** in `dialog/*.json`, in either form (a graph of `nodes` and a `start`, or a conversation of `states`):
  each file reads, every node or state can be reached from the start, a link to a node that does not exist is
  refused, and in a graph a choice must have a `target` (a node with no choices is how a talk ends). The index a
  game's `[program] conversations` names (`dialog/<name>.json`) must exist, be JSON and be a list of conversations;
  each is told under that file, with what to do.
- **Strings that fit**: the text of a menu line must be no wider than the page's `lines.width` in the `body` font,
  and any words put on a menu page or in a sequence must lie inside the page's space, by the place they are put
  against (left, centre or right).
- **The game starts**: when nothing above is wrong, the pack is loaded as the launcher loads it (its saved games go to
  a folder made for the purpose and removed), which finds what no check looks for.
- **Git LFS pointers**: a file whose first line is `version https://git-lfs.github.com/spec/v1` is a pointer left where
  the large file should be, and is told as `LFS pointer, not the file` (and nothing else is said of that file).

### `--provenance`

Also checks the pack's files against a ledger: a TOML file that lists **every file the pack ships** (every file under
the directory, the ledger itself excepted) with its hash, its licence and what made it. A problem is printed for:

- a file of the pack that is not listed;
- a listed file that is not there;
- a hash that is not the file's SHA-256 (the line shows both);
- a licence that is not in the ledger's own `allowed` list;
- a `generator` that is empty.

The ledger's form ([schema](../schemas/provenance_ledger.schema.json)):

    [ledger]
    version = 1                     # must be 1
    allowed = ["CC0-1.0", "OFL-1.1"]   # the licences (SPDX names) the pack may ship; a file under another one is refused

    [[file]]
    path = "audio/lance.wav"        # inside the pack, written with '/'
    sha256 = "bd3420633dbeb1c11a7a866960af5dbd90df62fa45d93d4253056887d0903c2c"   # 64 lower-case hex digits
    licence = "CC0-1.0"
    generator = "tools/sfx.py"      # what made the file: a script, a program, or "by hand"
    command = "python3 tools/sfx.py lance"   # optional: how to make it again
    inputs = []                     # optional: the files the generator reads
    seed = 11                       # optional

Any other key, a `version` that is not 1, a path that leaves the pack or is listed twice, and a ledger larger than 8 MiB
or with more than 200000 files are refused, each naming the ledger and the place in it.

## `new`

`starspeed-pack new <dir>` writes the smallest game that starts into an empty (or not yet made) directory, and refuses
a directory that has anything in it. It writes a `game.toml` (its `id` made from the directory's name, and `format`, the pack format the program
writes packs for), the first
cluster, a `body` font whose letters are placeholder boxes (`fonts/body.json` and `fonts/body.png`) and a `README.md`
that says what to fill in. The new pack passes `starspeed-pack check`, and `starspeed --data <dir>` shows its chart.
