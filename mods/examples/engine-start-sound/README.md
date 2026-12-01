# Engine start sound

A mod that changes one sound, for Lightspeed or Hyperspeed. When your ship's engines start, they sound like those of
a missile or fighter you fly.

As an example, it shows how a mod changes a single sound: it gives only the effect it changes, and the game's other
sounds stay as they are.

## Try it

The program looks for mods in a directory named `mods` in the directory you start it from. It does not look next to
the program, and the settings file cannot name another directory: only `--mods DIR` can. Each subdirectory there that
holds a `mod.toml` is a mod.

From the top of the source tree, you can load all the examples at once:

    build/linux-debug/app/starspeed --data /path/to/your/Lightspeed --mods mods/examples

To load this mod alone, copy it into a mods directory of your own and name that directory:

    mkdir -p ~/starspeed-mods
    cp -r mods/examples/engine-start-sound ~/starspeed-mods/
    build/linux-debug/app/starspeed --data /path/to/your/Lightspeed --mods ~/starspeed-mods

Without `--mods`, starting from the top of the source tree loads no mod. Its `mods` directory holds only `examples`,
which is not a mod.

If your settings file has a `[mods] enabled` list, only the mods it names load. Add `"engine-start-sound"` to it. A
name in that list that the mods directory lacks stops the program.

## Check that it works

Start the program from a terminal. It prints a line for each mod it loads:

    mod: engine-start-sound

To hear the change, start a practice fight, for example with `--fight 2` added to the command above. Your ship begins
at a standstill: press `=` to give it throttle. The sound as the engines start is the changed one. Run once without
the mod to compare. The engines are quieter than the guns.

## The files

- `mod.toml`: the mod's id, version, kind (`data`) and `api`, the mod interface it is written for.
- `sound.json`: the change for the AdLib sound, the default. Effect 7, the ship's engines starting, uses instrument
  46 in the game; here it uses 47, the instrument of effect 14, a flown craft's engines starting.
- `mt32.json`: the same change for the MT-32, where the instruments are 18 and 45.

A file without a `"layout"` gives only what it changes, by the effect's number.
[Modding](../../../docs/modding/README.md) explains the format.
