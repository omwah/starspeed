# Small Outpost

A small example pack of 3D models that move: a scene of about fifteen seconds, made of data files and one short Lua
script. It is experimental, as the
[3D scenes](../../../docs/modding/experimental/scenes-3d.md#models-that-move) page tells.

```
starspeed --data packs/examples/small-outpost
starspeed --data packs/examples/small-outpost --scene3d outpost --video wave.png --shot-tick 600
starspeed-pack check packs/examples/small-outpost
```

An airlock opens, an astronaut walks out, looks aside and waves, a mate hammers at a chest, a robot mends a crate, and a
gun turns.

| Part | Where |
|---|---|
| Two characters bent by joints (a skin) who share their clips: to stand, walk, run, work and wave | `clips` in `models/ships.json`; `models/astronaut.glb`, `models/marine.glb` and the clips, `models/crew_moves.glb` |
| A machine of stiff parts that move, with clips | `models/repair_bot.glb`, `models/base_airlock.glb` |
| A model with no clip, one part of which the script turns | `models/base_turret_gun.glb`, the part `base_turret_gun_head` |
| A clip that a body plays from the start | `animate` in `scenes/3d/outpost.json` |
| Clips played, waited for and played backwards; parts turned | `animate`, `s.wait_clip`, `turn_part`, `s.wait_part` in `scripts/outpost.lua` |
| One clip that goes over into the next | `blend` in `scripts/outpost.lua` |
| Moments of a clip with names: steps and doors that are heard, a blow that the script gives sparks | `marks` in `models/ships.json`, `cues.json`; `s.wait_mark` and `s.on_mark` in `scripts/outpost.lua` |
| A hammer in a hand | `held` in `scenes/3d/outpost.json` |
| A lamp and sparks on a part, which go where the part goes | `node` in `content/model_looks.json`: the astronaut's head, the robot's arm |

## Files

- `game.toml` asks for pack format 13, the first with models that move.
- `models/ships.json` names the models. A set that a game's scenes use may have any name; a game with no ships of its own
  still needs one called `ships`, an (empty) `content/hit_boxes.json` and a `content/cockpit.json` whose picture gives
  the colours, before a 3D scene can be drawn.
- `tools/space-armada/` and `tools/survival-kit/` have the models as their makers released them. `tools/models.py`
  writes `models/` from them: it gives each face the plain colour its picture has there, leaves out the clips the pack
  does not want, and puts the crew's in a file of their own, as free packs of characters often come. The marine's rifle
  is left out, for the hand holds the hammer.
- `tools/ledger.py` writes `ASSETS.toml`, the list of every file with its licence and what made it. Run it last.

## Credits

The models and their clips are from the
[Space Armada Sampler](https://pocket-heart.itch.io/space-armada-sampler) by Pocket Hearth, released under CC0 1.0. Its
maker says they were made with scripts written with the help of AI. The hammer is from the
[Survival Kit](https://kenney.nl/assets/survival-kit), and the sounds are from the
[Impact Sounds](https://kenney.nl/assets/impact-sounds) and the
[Sci-Fi Sounds](https://kenney.nl/assets/sci-fi-sounds), all by Kenney and under CC0 1.0. The letters are
drawn from the DejaVu fonts. The rest is dedicated to the public domain under CC0 1.0 too: see [LICENSE](LICENSE).
