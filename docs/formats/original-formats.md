# Original file formats

How the engine reads the files of *Lightspeed* (1990) and *Hyperspeed*. All
numbers are little-endian. The decoders are in `engine/formats/original/` (those only the original games read in
`engine/dos16/formats/`);
the code comments there are the precise reference, this page is the overview.

None of the game's data is in this repository. The engine reads the user's
own files at run time, and `starspeed-import` can convert them to modern
formats (see [importing](../importing.md)).

## Picture and animation blocks (`.PIC`, `.PAN`)

Both files are made of **tagged blocks**: a two-character tag, a `u16` length,
then the body. Blocks are padded to an even file offset (the pad byte is
arbitrary).

| Tag | Body |
|---|---|
| `M0` | palette: `first:u8 last:u8` then `last-first+1` RGB triples of 6-bit VGA values |
| `E0`, `C0` | colour remap tables: 2 bytes, then 256 index → index bytes |
| `X0` | 8-bit image: `width:u16 height:u16 max_bits:u8` + compressed pixels |
| `X1` | 4-bit image, same header; two pixels per decoded byte, low nibble first |

Palette index 0 is transparent in sprites. A picture's palette often covers
only half of the 256 colours: scene pictures carry the upper half, animation
files the lower half, and the game combines them.

### Image stream: LZW then RLE (`engine/formats/original/lzw.h`)

* **LZW**: variable-width codes packed least-significant-bit first. Codes
  0–255 are literal bytes; 256 is never used; new strings are numbered from
  257. Codes are 9 bits wide, growing by one bit after 256, 512, 1024, …
  codes, up to `max_bits`. When the dictionary is full it is reset (the width
  returns to 9 and the next code is a literal).
* **RLE**: `0x90` is an escape. `90 00` is a literal `0x90`; `90 n` repeats the
  previous byte so it appears `n` times in total. The first byte of a stream
  is always literal.

### `.PAN` animation file (`engine/formats/original/pan.h`)

`"PANI"`, four version bytes, tagged blocks (palette `M0`, a small `E1`),
an 11-byte info block (`min_x min_y max_x max_y` as `u16`, one unknown word,
background type `u8`), the background, the 500-byte **cel table** (250
words), more tagged blocks (`E0`, `C0`, then the sprites `X0`/`X1` in file
order) and the **control data**: a `u16` count of 16-byte paragraphs and that
many paragraphs of animation bytecode.

Background type 0 keeps what is on screen. Type 1 means an image block
(preceded by remap blocks) sits between the info block and the cel table.
Type 2 stores a fill word. The cel table can end on an odd offset; the next
tag is then word aligned. Running the bytecode is the animation
interpreter's job, not the parser's.

## Fonts (`.FNT`, `engine/dos16/formats/fnt.h`)

A `u16` count, then one `u16` offset per font. Each offset points at the font's
glyph data; the 8 bytes before it are the header (`first_char last_char
bytes_per_row fixed_width height spacing descender unused`), and for
proportional fonts the `last-first+1` glyph widths precede the header. Glyph
rows are stored scanline by scanline (every glyph's row 0, then row 1, …),
most significant bit leftmost. A header of all zeros is an empty slot that
the game fills at run time (`SPACE.FNT` has one, for `ALIENS.FNT` fonts).

## Packed data files (`.ZDT`, `engine/dos16/formats/packed.h`)

`unpacked_size:u16 packed_size:u16 offset:u16` then an LZ77 stream in the style
of LZEXE 0.91 (the same decompressor the program files use). `offset` is where
the original loader placed the packed data in its buffer for in-place
unpacking; zero means the payload is stored uncompressed. The unpacked bytes
are 3D model data, decoded by `model.h` (see [3D](../subsystems/space3d.md)).

## Catalogs (`.CAT`, `engine/dos16/formats/cat.h`)

`count:u16`, then `count` 24-byte entries: `name[12]` (NUL padded), one
unused `u32`, `size:u32`, `offset:u32` from the start of the file.
`PAL3D.CAT` holds one palette block per ship model.

## Program files (`.EXE`, `.OVL`, `engine/dos16/formats/exe.h`)

Standard DOS MZ executables. Hyperspeed's is packed with LZEXE 0.91, which
the parser unpacks (including the relocation table). The Microsoft overlay
manager's table is found through the entry segment (`count` at +0xC24,
16-byte records from +0xC2C). Lightspeed keeps part of its code and its data
segment in a block appended to the EXE after the load module; the parser
places it at the segment its record names. The default data segment starts 8
bytes before the C runtime's copyright banner.

## Clusters (`CLUST1.BIN`, ..., `engine/dos16/formats/cluster.h`)

`count:u16`, then three tables of `count` records each: the systems (50
bytes: `x y z` as `i16`, the species, the name, six trailer bytes), the
per-system game state (36 bytes, kept in saved games) and the eleven resource
deposits (`0xFF` none; low nibble the type, `+0x10` once mined). The file is
exactly `2 + count * 97` bytes. Lightspeed has two clusters, Hyperspeed four.

## Dialogue (`.BIN`, `engine/formats/original/dialog_bin.h`)

A species' dialogue file (`FEL1.BIN`, ...): `count:u16`, `count` nodes of
eleven words (six option texts on the left, two buttons on the right, the
prose, and how many of each are used), then `pool_size:u16` and the pool of
NUL-terminated texts the nodes point into. Line breaks are carriage returns
laid out for the original's text window. Which node follows which is not in
the file: it is the conversation graph's (see
[conversations](../subsystems/conversation.md)). `ENDING.BIN` and
`OPENING.BIN` are not dialogue files but numbered lists of texts
(`engine/dos16/formats/text_list.h`): `count:u16`, `count` offsets,
`size:u16` and the NUL-terminated texts. `find_text_runs` (`bin.h`) lists the
readable strings of any `.BIN`.

## Saved games (`.SAV`, `engine/dos16/formats/sav.h`)

A run of raw blocks, each a size and a count, in a fixed order: a version
(1 for Lightspeed, 3 for Hyperspeed), the number of systems, the cluster's
three tables, then the player's variables and the ship. `parse_sav` keeps
every block's bytes, decoded or not, so `write_sav` writes a file back as it
was; the game reads and writes both versions.

## Ad Lib files (`.BNK`, `.ROL`, `engine/dos16/formats/adlib_files.h`)

Lightspeed ships an instrument bank and a song in the formats of Ad Lib's Visual
Composer; the header comments give their layouts.

## Sound (`ASOUND.LT`)

The AdLib driver file. Its tables are read where `games/<game>/sound.json`
says they are, and `engine/dos16/audio` plays its sequences on an emulated OPL2.
The originals' other sound drivers are not used.

## What the program file contributes

Text and tables that live inside the program (species names, ship component
names, picture file names, ...) are read through a per-build **import
manifest**; see [importing](../importing.md).
