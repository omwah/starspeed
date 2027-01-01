# Starspeed

**An open-source engine for space adventures and simulation-driven narrative games.**

Starspeed is a C++23 game engine for building games that combine real-time 3D flight, interactive 2D environments, conversations, trading, exploration and scripted gameplay. Games can be authored as standalone content packs using ordinary asset files, JSON, TOML and Lua, without modifying or recompiling the engine for most game-specific changes.

Starspeed grew out of a project to reimplement the DOS games *Lightspeed* (1990) and *Hyperspeed* (1991). It retains support for those games while providing an independent runtime, authoring tools and a modern rendering path for new games.

## Screenshots

<table>
<tr>
<td width="50%" align="center"><img src="docs/images/long-ebb.png" alt="The Long Ebb, the game in this repository"><br><sub>The Long Ebb, the game in this repository</sub></td>
<td width="50%" align="center"><img src="docs/images/small-flight.png" alt="small-flight example pack: flight outside the ship"><br><sub>small-flight example pack: flight outside the ship</sub></td>
</tr>
<tr>
<td width="50%" align="center"><img src="docs/images/small-rooms.png" alt="small-rooms example pack: a room to walk and talk in"><br><sub>small-rooms example pack: a room to walk and talk in</sub></td>
<td width="50%" align="center"><img src="docs/images/deep-space-gamble.png" alt="Deep Space Gamble"><br><sub>Deep Space Gamble</sub></td>
</tr>
<tr>
<td width="50%" align="center"><img src="docs/images/lightspeed.png" alt="Lightspeed (1990), run from the original files"><br><sub>Lightspeed (1990), run from the original files</sub></td>
<td width="50%" align="center"><img src="docs/images/hyperspeed.png" alt="Hyperspeed (1991), run from the original files"><br><sub>Hyperspeed (1991), run from the original files</sub></td>
</tr>
</table>

## Design philosophy

Starspeed brings together several forms of gameplay that are often treated as separate genres: flying a ship, exploring a star system, managing resources, negotiating with characters and walking through interactive environments. A game can use all of them, or only the parts it needs.

- **Data before code.** Define the world, rules, presentation and content in files. Use Lua for behaviour and game-specific mechanics; extend the C++ engine where genuinely new capabilities are needed.
- **Composable gameplay.** A game may be a spaceflight adventure, a trading simulation, a room-based adventure, or a combination. Flight and combat are not mandatory.
- **Retro-inspired, not retro-constrained.** Keep the clarity and immediacy of classic computer games while supporting high-resolution artwork, modern rendering and more expressive simulation.
- **Authoring and iteration.** Make content easy to inspect, edit, validate, replay and test. The same file-based workflow works for hand-authored content, traditional tools and automated development.
- **Reproducibility.** A fixed-step simulation, seeded random number generation, recorded inputs and headless tools make gameplay and rendering changes easier to verify.

Starspeed is not intended to be a general-purpose replacement for a large commercial 3D engine. Its focus is a cohesive framework for building these kinds of games with less game-specific infrastructure.

## What you can build

| System | Capabilities |
|---|---|
| Campaign and world | Configurable subsystems, star systems, journeys, encounters, conversations, trading, surveying, mining and persistent game state |
| Flight and simulation | Real-time 3D flight, configurable ship systems, combat and enemy behaviours, docking, cockpit instruments and cinematic viewpoints |
| 3D presentation | GPU and software rendering, mesh assets, textures, markings, lighting, particles, glass, star maps, interpolation and scene anti-aliasing |
| Interactive 2D | Rooms, hotspots, walking actors, animated sprites, costumes, depth and occlusion, environmental lighting, shadows, exits between rooms and dialogue |
| Interface and storytelling | Custom layouts, menus, forms and controls, scripted choices, animated sequences, 3D cutscenes and configurable endings |
| Game rules | Data-defined items, resources, prices, fleets and encounters; sandboxed Lua hooks, events, rules, scenes and custom interactions |
| Audio | Recorded sound and music, MIDI with SoundFonts, optional MT-32 synthesis and named audio cues |
| Development tools | Visual authoring, asset conversion and validation, standalone scene and room previews, input recording, replay, screenshots, video capture and benchmarks |

Packs are drawn in true colour, with full-colour pictures on their screens and at display dimensions of their own, unless they ask for an indexed-palette presentation of 256 colours. Some newer asset and scripting capabilities require a recent pack format; consult the [pack reference](docs/modding/experimental/packs.md) and the checker.

## Try Starspeed

### Build from source

Starspeed needs CMake 3.25 or later, a C++23 compiler, Git and SDL3 development files for windowed play, sound and input. Other dependencies are used from the system or downloaded at pinned versions during configuration. The first configuration may require a network connection. SDL3 is not downloaded: if CMake does not find it, the build still succeeds but the game can only run without a window.

On Linux:

```sh
git clone https://github.com/omwah/starspeed.git
cd starspeed
cmake --preset linux-release
cmake --build --preset linux-release
build/linux-release/app/starspeed --data packs/examples/small-flight
```

Ninja users can substitute the `ninja-release` preset. For a smaller, optimised build without tests and development tools, use the `play` preset (requires Ninja).

Each preset builds into `build/<preset>/`, so adjust the paths below if you use another. `play` builds only the game and the importer; use a full build for the authoring tools. See [building](docs/building.md) for the other presets and options.

On Windows, with Visual Studio 2022, vcpkg and `VCPKG_ROOT` set:

```bat
cmake --preset windows
cmake --build --preset windows-release
build\windows\app\Release\starspeed.exe --data packs\examples\small-flight
```

Linux is the primary development platform. Windows builds are supported, but do not receive the same regular testing. Headless builds are also possible without SDL3.

The optional MT-32 backend uses libmt32emu from [Munt](https://github.com/munt/munt); use `-DSTARSPEED_MT32=OFF` to omit it. Playback requires your own compatible ROMs. The GPU shaders are supplied as compiled SPIR-V; a shader compiler is only needed when modifying them.

### Games and examples

Run a game with `starspeed --data <path-to-pack>`. The repository contains original example packs that require no external game data.

| Game | Description |
|---|---|
| [Small Trade](packs/examples/small-trade/README.md) | Star chart, travel, trade, conversations, interactive rooms and scripted forms |
| [Small Flight](packs/examples/small-flight/README.md) | A courier adventure demonstrating 3D flight, encounters, combat, docking and scripted scenes |
| [Small Rooms](packs/examples/small-rooms/README.md) | A room-based adventure with walkable environments, conversation and interactive objects, without spaceflight or combat |
| [Small Outpost](packs/examples/small-outpost/README.md) | A short 3D scene with animated models: a character, machines and a turning gun; a 2D room with sprites made from them, one with the models themselves, and a talk whose speaker is one |
| [The Long Ebb](games/long_ebb/README.md) | An original game in development combining diplomacy, resource management, exploration, flight and a time-limited campaign |

```sh
build/linux-release/app/starspeed --data packs/examples/small-trade
build/linux-release/app/starspeed --data packs/examples/small-rooms
build/linux-release/app/starspeed --data games/long_ebb
```

The Long Ebb uses a game-specific built-in C++ module as well as pack files. The smaller examples demonstrate what the common module and Lua can accomplish without a new C++ module.

## Make a game

A pack is a directory containing a `game.toml` manifest, the game's assets, rules, layouts and optional scripts. The game is loaded by the same Starspeed executable used for the supplied examples.

There are three levels of customisation:

1. **Data files** — define an original world, assets, rules and screens, selecting the supplied campaign subsystems.
2. **Data and Lua** — add custom mechanics, event handlers, rooms, scenes, UI actions and flight behaviours. Packs with enemy flight and combat need the appropriate scripted species behaviours.
3. **A C++ module** — extend the engine or supply game-specific behaviour where existing data and scripting interfaces are insufficient.

Start from an example or generate a minimal pack:

```sh
build/linux-release/tools/starspeed-pack new my-game
build/linux-release/tools/starspeed-pack check my-game
build/linux-release/app/starspeed --data my-game
```

See the [pack quickstart](docs/modding/experimental/pack-quickstart.md), [pack format](docs/modding/experimental/packs.md) and [campaign subsystems](docs/modding/experimental/subsystems.md).

### Authoring tools

- **starspeed-studio** (`build/linux-release/app/studio/`): visual and command-line authoring for 3D scenes, timelines, conversations, rooms and encounters.
- **starspeed-pack**: pack scaffolding, validation, asset provenance checking, palette tools, sprite import, Tiled room import and previews.
- **starspeed-import** and **starspeed-inspect**: convert your own copy of *Lightspeed* or *Hyperspeed* into a pack of ordinary files, and look inside its program files. A converted pack contains the game's own material: it is yours to use, not to pass on.
- **starspeed-mt32-render**: render a MIDI file to WAV using the optional MT-32 emulator and user-supplied ROMs.

Use Aseprite assets for sprites and Tiled maps for room construction. Text-based pack files can also be edited directly, versioned and generated using external tools.

See the [Studio guide](docs/modding/experimental/studio-guide.md) and [pack tool reference](docs/modding/experimental/pack-tool.md).

A folder holding the programs, example packs, documentation and licences can be put together to give to others; see [a folder to give to others](docs/building.md#a-folder-to-give-to-others).

## Development and testing

Starspeed is designed to support short development loops without having to play through an entire campaign to test a single change.

Using the built example pack:

```sh
build/linux-release/tools/starspeed-pack check packs/examples/small-flight
build/linux-release/app/starspeed --data packs/examples/small-flight --walk
build/linux-release/app/starspeed --data packs/examples/small-flight --walk --walk-shots screenshots
```

The engine also supports:

- Headless Lua rule tests via `--script`.
- Recording and replaying inputs, including state and picture hashes.
- Opening individual rooms, 3D scenes, practice encounters and station approaches.
- Rendering screenshots, and videos of recordings and 3D scenes (which needs the FFmpeg program), without opening a game window.
- Tracing file reads and restricting a run to explicitly permitted files.

See [testing and capture](docs/modding/experimental/testing.md).

### Performance

A built-in benchmark measures rendering and simulation speed with a standard set or a pack's own sequences:

```sh
build/linux-release/app/starspeed --benchmark
```

See the [benchmark reference](docs/modding/experimental/benchmarks.md).

### Engine tests

```sh
cmake --preset linux-debug
cmake --build --preset linux-debug
ctest --preset linux-debug
```

Tests that need original game data or MT-32 ROMs are skipped unless you provide them. See [building and testing](docs/building.md) for that, and for the fuller check run before a change is pushed.

## Architecture

The shared runtime provides a fixed-step simulation, content and filesystem services, input, audio, rendering interfaces, save support and a Lua runtime.

The code that runs *Lightspeed* and *Hyperspeed* is the **dos16** layer. Standalone pack games use the independent **wide** layer for their flight world, presentation, rooms and 3D scenes. Both use the shared core; build-time and test-time dependency checks enforce the separation between the two implementations.

See [architecture](docs/architecture.md) for the source layout and dependency rules.

## Legacy game support

Starspeed also runs the DOS games *Lightspeed* and *Hyperspeed* from the player's own supported installation. It supports their campaigns, VGA graphics and AdLib audio, optional MT-32 audio, and import and export of their save files.

```sh
build/linux-release/app/starspeed --data /path/to/Lightspeed
build/linux-release/app/starspeed --data /path/to/Hyperspeed
```

You must supply the original game files yourself for this mode. Those files are not required for standalone packs and are not distributed with Starspeed. The CGA, EGA and Tandy display modes are not reproduced. See [playing](docs/playing.md) for launch options, controls, settings, MT-32 sound and saved games.

Mods layer changes over a game; examples are in [mods/examples](mods/examples). For details see [importing](docs/importing.md), [differences from the originals](docs/differences.md), [controls](docs/controls.md) and the [modding guide](docs/modding/README.md).

Starspeed is independent of and is not affiliated with or endorsed by the original developers, publishers or rights holders; the games and their names belong to their owners.

## Project status

The engine is under active development. *Lightspeed* and *Hyperspeed* can be played from opening to ending. The independent pack runtime and authoring tools are functional and support increasingly varied new games, but their formats and scripting interfaces are still evolving.

The priority is to expand what games can express using reusable systems, improve the content creation and testing workflow, and maintain reliable performance on different hardware. New capabilities should make original game design easier rather than tie the engine to the conventions of a particular legacy game.

## Documentation

| Topic | Reference |
|---|---|
| Create a game | [Pack quickstart](docs/modding/experimental/pack-quickstart.md) |
| Pack files and formats | [Pack reference](docs/modding/experimental/packs.md) |
| Lua and modifications | [Modding guide](docs/modding/README.md) |
| 3D scenes and cinematics | [3D scenes](docs/modding/experimental/scenes-3d.md) |
| Sprites and rooms | [Sprites and rooms](docs/modding/experimental/sprites-and-rooms.md) |
| Sound and music | [Audio cues](docs/modding/experimental/sound.md) |
| Authoring tools | [Studio guide](docs/modding/experimental/studio-guide.md), [pack tool](docs/modding/experimental/pack-tool.md) |
| Testing and performance | [Testing](docs/modding/experimental/testing.md), [benchmarks](docs/modding/experimental/benchmarks.md) |
| Engine development | [Architecture](docs/architecture.md), [subsystems](docs/subsystems) |
| Controls | [Controls](docs/controls.md) |
| Playing the DOS games: options, settings, saves | [Playing](docs/playing.md) |
| Building, tests and checks | [Building](docs/building.md) |

## Licence

Starspeed's source code is distributed under the [MIT licence](LICENSE). Third-party libraries, fonts, artwork and other materials retain their respective licences; see [credits](docs/credits.md) and the licences alongside those materials. MT-32 support uses libmt32emu (LGPL 2.1 or later), linked as a shared library; a copy of the program passed on with it must include that licence and say where its source is.

The original DOS game data and Roland ROMs are not included, and the Starspeed licence does not grant rights to them. The example packs and The Long Ebb have their own `LICENSE` files and, in `ASSETS.toml`, a licence for each asset.
