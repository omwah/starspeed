# Wary Fel

A mod for Lightspeed and Hyperspeed that makes the Fel keep their distance: in a fight, a Fel ship that finds your
ship near turns and runs from it at full speed, then comes back to the fight.

As an example, it shows how a script changes how a species' ships fly, with `starspeed.species_maker`: the species' own
rules run first, and the script changes what they decided.

## Try it

The program looks for mods in a directory named `mods` in the directory you start it from. It does not look next to
the program, and the settings file cannot name another directory: only `--mods DIR` can. Each subdirectory there that
holds a `mod.toml` is a mod.

From the top of the source tree, you can load all the examples at once:

    build/linux-debug/app/starspeed --data /path/to/your/Hyperspeed --mods mods/examples

To load this mod alone, copy it into a mods directory of your own and name that directory:

    mkdir -p ~/starspeed-mods
    cp -r mods/examples/wary-fel ~/starspeed-mods/
    build/linux-debug/app/starspeed --data /path/to/your/Hyperspeed --mods ~/starspeed-mods

Either game works: give `/path/to/your/Lightspeed` instead to play Lightspeed.

Without `--mods`, starting from the top of the source tree loads no mod. Its `mods` directory holds only `examples`,
which is not a mod.

If your settings file has a `[mods] enabled` list, only the mods it names load. Add `"wary-fel"` to it. A name in
that list that the mods directory lacks stops the program.

## Check that it works

Start the program from a terminal. It prints a line for each mod it loads:

    mod: wary-fel

From the first menu, choose a practice fight and pick the Fel. Fire to begin the fight, then fly at one of their ships.
As you come close it turns away.

## The files

- `mod.toml`: the mod's id, version, kind (`lua`) and `api`, the mod interface it is written for. It names no game,
  so it loads with both.
- `main.lua`: the script. It lays its `think` over the rules of every species whose data names the `fel` rules.

[Mods written in Lua](../../../docs/modding/README.md#mods-written-in-lua) lists everything a script can use.

## Notes

A build made without Lua loads the mod's files but does not run its script. It prints
`mod wary-fel: this build cannot run code of its kind; it is skipped`.
