# Importing the original game

## What is supported

| Release | Program file | Overlay file |
|---|---|---|
| Lightspeed | `lightspd.exe` | `lightspd.ovl` |
| Hyperspeed | `hyper.exe` (or `hyperspd.exe`) | `hyperspd.ovl` |
| Hyperspeed (second release) | `hyperspd.exe` (or `hyper.exe`) | `hyperspd.ovl` |

Builds are recognised by the SHA-256 of both files, not by file name. The two
Hyperspeed releases have the same program file and different overlay files, so
the overlay tells them apart. Anything else is refused with a message that
lists what was found and what is supported. (The second release ships a
zero-byte `BLEAK5.PIC`; the 1991 release has the full file. The engine treats
empty files as missing.)

## Import manifests

The program files contain tables and strings the game needs. A **manifest**
(`games/<game>/manifest.toml`) says where they are; it contains offsets and
layouts only, never the data, so it can be shipped with the engine. The data
is read from the user's own files at run time.

```toml
build = "lightspeed-1990"

[[string_array]]          # an array of near pointers to NUL-terminated strings
id = "race.name"          # entry i becomes the string  race.name.<i>
offset = 0x2EA            # offset in the program's default data segment
count = 17

[[table]]                 # an array of fixed-size records
id = "race.record"
offset = 0x1234
count = 17
stride = 12
fields = [
  { name = "standing", type = "i16", offset = 0 },
  { name = "title", type = "cstring_ptr", offset = 2 },
]

[[blob_table]]            # records kept as raw bytes (price rows, grids, ...)
id = "trade.price"        # row i is blobs["trade.price"][i]
offset = 0x6950
count = 17
stride = 46
# segment = 0x1AC5        # optional: a far data segment (a paragraph counted from
                          # the start of the program image) instead of the default one
```

Field types: `u8 i8 u16 i16 u32 i32 cstring_ptr`. Every pointer and record is
bounds-checked when read; a manifest that does not match the file is an error
that names the entry. Hyperspeed's manifest is one file for both releases.

## Exporting a content pack

    starspeed-import <game-dir> <output-dir>

writes a content pack from your own copy of the game, as a starting point for mods. The pack holds the
game's own material, so it is yours to keep and not to pass on. Files that are not converted are
listed in the output, each with the reason.

| In the pack | From | What it is |
|---|---|---|
| `images/*.png` | `.PIC` | pictures, with their own palettes |
| `animations/<name>/` | `.PAN` | sprites and background as PNG, `pan.toml`, the animation bytecode unchanged |
| `fonts/*.png`, `*.toml` | `.FNT` | glyph sheets and metrics |
| `models/<name>/*.obj`, `.mtl`, `model.toml` | `.ZDT` | 3D models (below) |
| `models/<name>.zdt`, `<name>.bin` | `.ZDT` | the model catalog, unchanged and unpacked |
| `palettes/*.toml` | `.CAT` | the colours of each catalog member |
| `palettes/*.cat`, `*.bin` | `.CAT` | the catalog and its members, unchanged |
| `text/strings.toml`, `tables/*.toml` | program file | text and tables, found by the manifest |
| `text/dialogue/<name>.toml` | `.BIN` | a race's dialogue (below) |
| `text/<name>.toml` | `.BIN` | numbered lists of texts (the ending's words, a briefing) |
| `clusters/<name>.toml` | `.BIN` | a cluster's star systems; per-system state and deposits as raw bytes |
| `sound/adlib/` | `ASOUND.LT` | the AdLib driver's tables as text and its effects as WAV (below) |
| `sound/<name>_bank.toml` | `.BNK` | an Ad Lib instrument bank |
| `sound/<name>_song.toml` | `.ROL` | an Ad Lib Visual Composer song |
| `sound/asound.lt`, `*.bnk`, `*.rol` | | those files, unchanged |
| `dialog/*.json` | the engine | the conversation graphs (below) |
| `sound.json` | the engine | the description of the AdLib driver (see [modding](modding/README.md)) |
| `pack.toml` | | what was exported and from which build |

The three kinds of `.BIN` file are told apart by their layouts, not their names.

### Models

Each model catalog becomes a folder of Wavefront OBJ files, `object_NN.obj` for the nearest level of
detail of object `NN` and `object_NN_level_K.obj` for the others, with one material file and
`model.toml`, which lists the objects, the viewing distance up to which each level is drawn, and the
moving parts (the animation value that turns each, its axis and pivot).

* Units and axes are the game's (right handed, y up). Moving parts are at rest.
* Groups are named for the part (`part0`, ...). A surface drawn only while an animation value has a
  certain value is in a group such as `part0_if_3_is_1` (value number 3 is 1). All of them are in the
  file, so alternatives overlap; hide the groups you do not want.
* Surfaces keep the original's order, in which later ones are drawn over earlier ones, so a viewer may
  show flickering where two lie in the same plane. Lines and points are `l` and `p` elements.
* Materials are named for the palette colour the model asks for. A surface of colour 64 or higher is
  shaded by the light in the game; its material has the middle shade. The colours are those of
  `US3D.PAL` under the catalog's own palette member where it has one (`<name>.PAL`). Some scenes
  show models under other colours.

The engine reads models from the `.ZDT` files; it does not load OBJ.

### Sound

`ASOUND.LT` is a program that holds the game's music and sound effects for the AdLib card. Using the
engine's description of it (`sound.json`: where its tables are and what each numbered effect does),
`sound/adlib/` holds:

* `instruments.toml`: the instruments (the two operators of the chip) and the note frequencies;
* `sequences.toml`: the sequences the effects start, as notes (`note <number> <ticks>`; note 0 is a
  rest, 0 ticks stops the voice) and the driver's commands;
* `effects.toml` and `effect_NN.wav`: each effect started on its own and rendered by the engine's
  synthesiser (mono, at the chip's rate of about 49716 Hz). Music that goes on is cut off after 60
  seconds, other effects after 10. An effect that only changes what is already playing makes no sound
  and has no file; so the later parts a tune moves to when the game asks are not rendered.

Rendering takes a minute or so, and the WAV files are the bulk of the pack (100 to 200 MB). The engine
does not read any of these files back.

The other drivers (`ISOUND.LT` for the PC speaker, `RSOUND.LT` for the Roland MT-32, `TSOUND.LT` for
Tandy sound) are not converted: how their music is laid out is not decoded, and the engine does not
play them. `NSOUND.LT`, for playing without sound, holds none. Lightspeed also ships an instrument bank
and a song in Ad Lib's own formats, which are converted to text; they are not rendered, since the engine
does not play them.

### Dialogue and conversations

A conversation is in two halves, and the pack holds both:

* `text/dialogue/<name>.toml` is the original's file, from your copy: its numbered **nodes**, each with
  what is said (`says`) and the `options` offered, in the order the game numbers them (the first
  `list_options` are the left list, the rest the buttons). The original's line breaks are kept.
  `says_text` and `option_texts` are the places of those texts among all the file's texts, counted
  from 0; texts that no node shows are under `other_text`.
* `dialog/<graph>.json` is the engine's: which node is shown when, and where each option leads. It holds
  no text. Its `bin` names the dialogue file, a state's `node` is a node's `number`, a choice's place in
  `choices` is the option's number, and the `text` of a line in a state's `list` is a text's number.
  `dialog/races.json` (`hs_races.json` for Hyperspeed) says which graph and file each race uses.

A data mod can replace the graphs: copy `dialog/` into the mod (see [modding](modding/README.md)). The
TOML text is for reading and editing; the engine does not load it, and reads the texts from the `.BIN`
file, which a mod can also replace.

## Looking inside

    starspeed-inspect <game-dir> summary
    starspeed-inspect <game-dir> strings [min-length]
    starspeed-inspect <game-dir> dump <hex-offset> <length>
    starspeed-inspect <game-dir> pic <file.pic> <out.ppm>

prints the overlay table, the strings in the data segment or a hex dump of
it, or writes a picture as a PPM. It is meant for writing manifests.
