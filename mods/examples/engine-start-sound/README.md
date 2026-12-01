# Engine start sound

A mod for Lightspeed that changes one sound. When your ship's engines start, they sound like those of a missile or
fighter you fly.

As an example, it shows the simplest kind of mod: a file with the same name as one of the game's replaces it. Here
the file is the table of sound effects, copied from the program and changed in one value.

## Try it

The program looks for mods in a directory named `mods` in the directory you start it from. It does not look next to
the program, and the settings file cannot name another directory: only `--mods DIR` can. Each subdirectory there that
holds a `mod.toml` is a mod.

From the top of the source tree, you can load all three examples at once:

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

To hear the change, start a practice fight, for example with `--fight 2` added to the command above. Press `-` until
the ship stops, then `+`. The sound as the engines start is the changed one. Run once without the mod to compare.

The change is heard only with the AdLib sound, the default. With `device = "mt32"` in the settings, the program plays
`mt32.json` instead, which this mod does not change.

## The files

- `mod.toml`: the mod's id, version and kind (`data`). `depends = ["starspeed.lightspeed"]` makes it a mod for
  Lightspeed only.
- `sound.json`: a copy of `games/lightspeed/sound.json`. Effect 7, the ship's engines starting, uses instrument 46
  in the game; here it uses 47, the instrument of effect 14, a flown craft's engines starting. Everything else is as
  in the game.

To make a mod like this, copy the game's file and change only what you need. [Modding](../../../docs/modding/README.md)
explains the format of `sound.json`.

## Notes

With Hyperspeed the mod is left out, and the program prints
`mod left out: engine-start-sound needs starspeed.lightspeed`.
