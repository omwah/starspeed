# Importing the original game

## What is supported

| Release | Identified by |
|---|---|
| Lightspeed | SHA-256 of `lightspd.exe` and `lightspd.ovl` |
| Hyperspeed (second release) | SHA-256 of `hyperspd.exe` (or `hyper.exe`) and `hyperspd.ovl` |

Builds are recognised by hash, not by file name. Any other files are refused
with a message that lists what was found and what is supported. (The 1991
floppy release of Hyperspeed has the same program file as the second one but a
different overlay file, and is not supported.)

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
that names the entry. Hyperspeed's manifest is not written yet.

## Exporting a content pack

    starspeed-import <game-dir> <output-dir>

writes PNG pictures, animation frames and font sheets, TOML text and tables,
and the unchanged bytecode and model data, as a starting point for mods. Files
whose formats are not converted yet are listed in the output.

## Looking inside

    starspeed-inspect <game-dir> summary|strings|dump

prints the overlay table, the strings in the data segment, or a hex dump. It
is meant for writing manifests.
