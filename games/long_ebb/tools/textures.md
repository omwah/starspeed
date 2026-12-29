# Surfaces

The ships, the ark and the stations wear patterns and markings (`textures/`): riveted plate on the tug, hammered iron and
hammered plate with rivets on the Orrow's hammer, battened cloth on the Sesh's skiff, creased paper on the Vellid's kite,
large hull plates on the ark and the stations of Lectern and Shepherd, sooted iron plates and works with slots and lit
windows on Anvil's station (`forge_iron`, `forge_works`: pictures in place of its colours). The other colours of the models are as they were; a pattern makes them lighter
here and darker there. The worlds wear `ground` (craters, ridges and stains) and the suns `sun_grain` (cells that boil,
dark lanes between them). The keys are described in [textures and markings](../../../docs/modding/experimental/textures.md).

| Marking | Where |
| --- | --- |
| `tug_number` | the hull number 07 on both bows of the tug |
| `ark_emblem` | an open hand in a ring, on top of the ark |
| `orrow_emblem` | a hammer over an anvil's foot in a broken ring, twice on the hammer's head and once on each side of Anvil's station |
| `sesh_emblem` | three crescents, on the outside of each sail |
| `vellid_emblem` | a folded sheet with an eye, on two wings |
| `dock_sign` | an arrow into a ring, on Anvil's station, over its bay (the other two have no flat side to paint) |

No ship has its name painted on it.

`content/model_looks.json` says which part wears what, how large and how strongly; it is written by hand. The craft the
ships let go of wear nothing. A strength is per cent of the way to the next colour of a run, and the runs differ: Harbour's
world and the far one have eight tones, so 190 there looks as 130 does on the other worlds, which have five; a sun's
picture has eight close ones, and takes 400.

## Making them again

From the game's directory (some builds of Blender want the script and the folder as whole paths):

    blender --background --factory-startup --python tools/plates.py -- tools/build/plates
    python3 tools/textures.py tools/build/plates .
    python3 tools/round_textures.py .
    python3 tools/forge_textures.py .
    python3 tools/textures_ledger.py
    python3 tools/assets_ledger.py

`plates.py` models the relief of each surface as a height field (rows of plates and their rivets, hammer blows, woven cloth
over battens, folded paper) and renders it from above in greys. `textures.py` adds wear, stains and scratches from seeded
noise, and draws the markings from simple shapes and, for the number, the stroke letters of `font.py`. `round_textures.py` works out the two round ones from
noise through space, so that they have no seams on a ball. `forge_textures.py` draws the two of Anvil's station from cut
rectangles and seeded noise. Nothing in them
comes from anywhere else.
