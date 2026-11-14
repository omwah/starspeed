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
```

Field types: `u8 i8 u16 i16 u32 i32 cstring_ptr`. Every pointer and record is
bounds-checked when read; a manifest that does not match the file is an error
that names the entry. Hyperspeed's manifest (one file, for both releases) holds only what its
opening needs so far.

## Exporting a content pack

    starspeed-import <game-dir> <output-dir>

writes PNG pictures, animation frames and font sheets, TOML text and tables,
and the unchanged bytecode and model data, as a starting point for mods. Files
whose formats are not converted yet are listed in the output.

## Looking inside

    starspeed-inspect <game-dir> summary|strings|dump

prints the overlay table, the strings in the data segment, or a hex dump. It
is meant for writing manifests.
