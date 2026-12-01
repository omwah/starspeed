# Packs: a game made of files

*Experimental.* A pack is a directory that holds a whole game: its words, its places, its pictures and its sounds, with no
copy of an original game. `starspeed --data <pack>` starts it. This page says what a pack's files may hold and which
formats they are in.

A directory is a pack when it has a `game.toml`:

    id = "my-game"          # for saves and files: lower-case letters, digits, '-' and '_'
    name = "My game"        # shown in the window's title
    api = 1                 # the version of this page's contract
    module = "starspeed.common"   # optional, and the only module a pack may name

    [program]               # the game's options, named as the tables of a game's own game.json are
    save_layout = 0

Anything else in the file stops the launcher, which says what it did not understand. A saved game of a pack names the
pack (`pack:my-game`), and another pack, or a game of an original, refuses it. A pack keeps its saved games in a
folder of its own (`packs/<id>` in the saves directory).

## What a pack's files hold

| Path | What it is | Schema |
|---|---|---|
| `content/fight_words.json`, `content/world_names.json`, `content/screen_words.json` | the game's words, in the forms [mods change them](README.md#changing-a-games-words) | [schemas](../schemas) |
| `clusters/<n>.json` | the systems of cluster `n`: name, position, species, kind (`home`, `colony`, `empty`), `surveyed`, `visited`, `taken`, and 11 `deposits` (null or a `type` from 0 to 4 and `mined`) | [cluster](../schemas/cluster.schema.json) |
| `fonts/<name>.json` and the PNGs it names | the fonts kept under one name: a list, each with an `atlas` (a PNG in `fonts/`), cell sizes, `height`, `descender`, `spacing` and `fixed_width` or `widths`. A pixel is ink when its index (or grey value) is not 0, or its alpha is not 0 (so draw the glyphs on a clear
  background in a colour picture) | [fonts](../schemas/fonts.schema.json) |
| `pictures/<name>.png` | a picture | |
| `cues.json` | the game's sounds by name: which recording, MIDI file or SoundFont each plays, looping, priority and volume | [sounds by name](sound.md) |
| any path `cues.json` names | the recordings (WAV, OGG, FLAC, MP3), MIDI files and SoundFont it plays (`audio/` and `music/` are good places) | |

What a pack does not give is left out, and so are the screens that need it: see
[what a game's content gives the screens](README.md#what-a-games-content-gives-the-screens). The smallest pack that
starts is a cluster and a `body` font, which gives a plain chart. Mods' `content/*.json` files go over a pack's, as they
go over an original game's.

## Formats the game reads

The readers are vendored (no build downloads them), and each takes a file's bytes and refuses what is cut short, of a
kind it does not know, or larger than it will read.

- **PNG** (`lodepng`). A picture with a palette and at most 8 bits to a pixel is read as its **indices and palette**:
  a colour given twice stays two entries, so a game that changes one palette entry changes only the pixels that name it.
  A grey picture of at most 8 bits is its values; anything else (a 16-bit grey included) is 8-bit colour with alpha.
  Pictures up to 16384 pixels either way and 64 million in all.
- **Recordings** (`dr_wav`, `stb_vorbis`, `dr_flac`, `dr_mp3`): WAV, Ogg Vorbis, FLAC and MP3, told apart by their
  first bytes and read, a piece at a time, as 16-bit samples at the file's own rate, up to ten minutes at 48000 frames a second.
- **Models** (`cgltf`): glTF as a binary `.glb` (or a text file with its data inside it): the triangles of the meshes
  with their nodes' places applied, normals, texture coordinates, base colours and pictures. A file whose data is in
  another file is refused. At most a million triangles and four million points; accessors must have data behind them.
- **Music** (Standard MIDI Files, format 0 or 1): the tracks' events as the game's own writer keeps them, played on
  a SoundFont 2 bank (`.sf2`) by TinySoundFont.

The recordings and MIDI files a pack's `cues.json` names are played, mixed, as [sounds by name](sound.md) says.
Nothing draws the models yet; what a pack gives of them is read and checked when the screens that use them arrive.
