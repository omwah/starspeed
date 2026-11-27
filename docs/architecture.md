# Architecture

starspeed recreates MicroProse's *Lightspeed* (1990) and *Hyperspeed* (1991)
from the player's own game files. No game data is in this repository.

## Layers

Each layer depends only on the layers above it in this list.

1. `engine/core`: errors, IDs, fixed-point and wrap types, RNG, `sim_clock`.
2. `engine/ext`: service registry, decorator chains, event bus, mod manifests.
3. `engine/vfs`, `engine/content`: layered file system and the neutral content model.
4. `engine/formats`: decoders for original and modern file formats.
5. `engine/import`: game detection, per-version manifests, EXE table extraction.
6. `engine/sim`: ECS registry, system schedule, fixed-step loop, saves.
7. `engine/render`, `audio`, `input`, `ui`: presentation, behind interfaces.
8. `engine/platform`: SDL3 (the only layer that includes SDL).
9. `games/*`: game rules, built only from registered services and policies.
10. `app/starspeed`: the launcher.

## Extension model

Behaviour is changed by substitution or decoration, never by editing the core.
What works today is data mods (files layered over the game's) and flight control layers; see
`docs/modding/README.md` and [flight](subsystems/flight.md#control-layers).

## Status

Both games are playable through. The libraries:

| Library | Contents |
|---|---|
| `core` | errors (`result<T>`), byte reader, `wrap`, `fixed`, `angle16`, `rng` (one stream per game, as the original had; screens hold a handle on it), `sim_clock`, SHA-256 |
| `ext` | registry with decorator chains, event bus, mod manifests, load order, mod loader (static mods), data mods layered on the file system |
| `vfs` | layered, case-insensitive file system |
| `content` | neutral content model: image, palette, font, string table, data tables, clusters |
| `formats` | decoders for the original formats (`original/`: pictures, animations, fonts, packed files, 3D models, clusters, dialogue files, saved games, program files) and a PNG writer (`modern/`) |
| `import` | release detection by hash, import manifests, content extraction, content-pack exporter |
| `sim` | EnTT world, named-anchor schedule, exact fixed-step simulation |
| `input`, `settings` | action bindings, TOML preferences |
| `render` | `renderer` interface and the indexed 320x200 implementation |
| `audio` | OPL2 synth on vendored ymfm, the AdLib sequencer, `sound_driver` interface |
| `save` | versioned JSON saves with per-component serializers |
| `platform` | SDL3 window, input events, gamepads, audio output |
| `games/common/controls` | flight control layers: input to what the pilot wants |
| `games/common/campaign` | the game both titles share: the world and its rules, journeys, talks, fights, saves, the ending |
| `games/common` | animation interpreter, world components, trade model, survey, 3D arithmetic and renderer, flight, combat (every race), opening scenes, UI toolkit, screens, dialog engine, sound data, session |
| `games/lightspeed` | Lightspeed's manifest, sound description and conversation graphs |
| `games/hyperspeed` | Hyperspeed's manifest, sound description and conversation graphs, and what differs in it: its opening and briefing, menus, events, rating and ending |
| `app/starspeed` | the launcher |

Tools: `starspeed-import` (export a content pack), `starspeed-inspect` (look inside a game directory).

Not done yet: Lua scripts and plugins (a mod of those kinds is skipped), and data mods for what is still
code (per-race ship statistics, the rules).
