# Credits

The outside work Starspeed uses, and who made it. Each game and pack also has its own `LICENSE` and, in
`ASSETS.toml`, a list of its files with their licences and what made each. Those are the record; this page
gathers the names.

## Art

| Maker | What | Used in | Licence |
|---|---|---|---|
| [Kenney](https://kenney.nl) | Furniture Kit, Pirate Kit, Survival Kit, Food Kit, Graveyard Kit, Fantasy Town Kit, Watercraft Pack, Animated Characters Bundle, Retro Textures Fantasy: models and textures, drawn into pictures and sprites (none of Kenney's own files is included) | Small Rooms | CC0 1.0 |
| [Kenney](https://kenney.nl) | Space Kit 2.0, Weapon Pack 1.0, Watercraft Kit 2.1: six models, made into the ships, the missile, the buoy and the dish of the depot, which its title picture shows too (Kenney's own files are included, in `packs/examples/small-flight/tools/kenney/`) | Small Flight | CC0 1.0 |
| [Kenney](https://kenney.nl) | Factory, Food, Furniture, Holiday, Platformer, Space and Survival kits, Planets, Board Game Icons, Game Icons, Fantasy UI Borders: drawn into pictures (`games/common/art/LICENSE`) | the default trade and system pages | CC0 1.0 |
| [Kenney](https://kenney.nl) | Survival Kit 2.0: the hammer (Kenney's own file is included, in `packs/examples/small-outpost/tools/survival-kit/`) | Small Outpost | CC0 1.0 |
| [Dawn to Dusk Games](https://dawn-to-dusk-games.itch.io/3d-anime-female-adventurer) | 3D Anime Female Adventurer 1.2: the watch officer and three clips, with fewer shapes and smaller pictures | Small Outpost | CC0 1.0 |
| [Pocket Hearth](https://pocket-heart.itch.io/space-armada-sampler) | Space Armada Sampler: eight models and their clips (the maker's own files are included, in `packs/examples/small-outpost/tools/space-armada/`) | Small Outpost | CC0 1.0 |

Some pictures of the example packs Small Flight and Small Trade were made with an image-generation tool and then
converted; each is marked so in its pack's `ASSETS.toml`.

## Sound and music

The Long Ebb's sound effects use these recordings, from [Freesound](https://freesound.org) by way of FSD50K
(Fonseca et al., 2022). Their authors dedicated them to the public domain (CC0 1.0). Each is at
`https://freesound.org/s/NUMBER/`, and `games/long_ebb/tools/audio.md` says where each is heard.

| Number | Title | Author |
|---|---|---|
| 48980 | Metal Door Slam_SoundSmith | Lunardrive |
| 204110 | Rocks in a bucket | Hortilux |
| 208718 | Wardrobe_Sliding_Door_close_Slow_metal_004 | tompallant |
| 219488 | Extractor Fan 02 | JarredGibb |
| 234782 | Steam/hiss | wubitog |
| 273466 | Big door creak | jemburyturner |
| 327534 | hissing_gas - zischendes gas | Taberius |
| 369111 | VSH-12-fist-thump-metal pipe-short | newagesoup |
| 369119 | VSH-20-fist-thump-metal pipe-short | newagesoup |
| 386203 | Ratchet - Vlc - Tighten 1 | ldezem |
| 395041 | Turn crank_Squeak_Old_Metal_Machine_Loop | AslakHostaker |
| 406197 | door metal big heavy close kinda slam thud echo offmic | kyles |

Small Outpost's steps, knocks and door are four sounds of [Kenney](https://kenney.nl)'s Impact Sounds 1.0 and Sci-Fi Sounds
1.0 (CC0 1.0), as they were released.

The Long Ebb's General MIDI instruments are cut down from MuseScore's "MS Basic" bank (MuseScore_General, after
FluidR3Mono and FluidR3): FluidR3 by Frank Wen; the mono conversion by Michael Cowgill; the adaptation by
S. Christian Collins; with instruments by Ethan Winer and Michael Schorsch. The recordings of its composed pieces
are played on the same bank. MIT licence; the full notices are in `games/long_ebb/LICENSE-MS-BASIC.md`.

## Fonts

| Font | Makers | Used in | Licence |
|---|---|---|---|
| Noto Sans | Google LLC and the Noto Project Authors | the studio's window | SIL Open Font License 1.1 (`app/studio/fonts/LICENSE-NotoSans.txt`) |
| DejaVu Sans and Sans Mono | the DejaVu fonts project, after Bitstream Vera | the example packs' letters, the studio's window | Bitstream Vera licence; DejaVu's changes are public domain (`LICENSE-DejaVu.txt` beside each use) |

## Code

Kept in `third_party/`, each with its licence:

| Library | Author | Licence |
|---|---|---|
| cgltf | Johannes Kuhlmann | MIT |
| cute_aseprite | Randy Gaul | zlib or public domain |
| Dear ImGui | Omar Cornut | MIT |
| dr_flac, dr_mp3, dr_wav | David Reid | public domain or MIT-0 |
| lodepng | Lode Vandevenne | zlib |
| Lua | Lua.org, PUC-Rio | MIT |
| stb_image | Sean Barrett | public domain or MIT |
| stb_vorbis | Sean Barrett | public domain or MIT |
| TinySoundFont | Bernhard Schelling (after SFZero by Steve Folta) | MIT |
| ymfm | Aaron Giles | BSD 3-Clause |

Found on the system or downloaded by the build, with their licences in `third_party/licences/`:

| Library | Author | Licence |
|---|---|---|
| SDL3 | Sam Lantinga and contributors | zlib |
| EnTT | Michele Caini | MIT |
| toml++ | Mark Gillard | MIT |
| nlohmann/json | Niels Lohmann | MIT |
| libmt32emu (when built in) | the munt project | LGPL 2.1 or later, linked as a shared library |

The tests use GoogleTest (Google, BSD 3-Clause).
