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
See `docs/modding/` for the guide (to come).

## Status

M1 (foundations) is in place:

| Library | Contents |
|---|---|
| `core` | errors (`result<T>`), `wrap`, `fixed`, `angle16`, `rng`, `sim_clock` |
| `ext` | registry with decorator chains, event bus, mod manifests, load order, mod loader (static mods) |
| `vfs` | layered, case-insensitive file system |
| `content` | neutral content model (image, palette, string table) |
| `sim` | EnTT world, named-anchor schedule, exact fixed-step simulation |
| `input`, `settings` | action bindings, TOML preferences |
| `platform` | SDL3 window, input events, gamepads, audio output |

Next: M2 (original file formats and game detection).
