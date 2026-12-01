# Pass through

A mod for Lightspeed and Hyperspeed that does nothing you can see: it overrides every rule, hears every event and
flies every species, and leaves each as it was. Use it to start a mod of your own, or to find out whether a difference
comes from running a script at all.

As an example, it shows the shape of every override and handler.

## Try it

The program looks for mods in a directory named `mods` in the directory you start it from. It does not look next to
the program, and the settings file cannot name another directory: only `--mods DIR` can. Each subdirectory there that
holds a `mod.toml` is a mod.

From the top of the source tree, you can load all the examples at once:

    build/linux-debug/app/starspeed --data /path/to/your/Hyperspeed --mods mods/examples

To load this mod alone, copy it into a mods directory of your own and name that directory:

    mkdir -p ~/starspeed-mods
    cp -r mods/examples/pass-through ~/starspeed-mods/
    build/linux-debug/app/starspeed --data /path/to/your/Hyperspeed --mods ~/starspeed-mods

Either game works: give `/path/to/your/Lightspeed` instead to play Lightspeed.

Without `--mods`, starting from the top of the source tree loads no mod. Its `mods` directory holds only `examples`,
which is not a mod.

If your settings file has a `[mods] enabled` list, only the mods it names load. Add `"pass-through"` to it. A name in
that list that the mods directory lacks stops the program.

## Check that it works

Start the program from a terminal. It prints a line for each mod it loads:

    mod: pass-through

Play as usual: the game goes the same with the mod as without it. A saved game names the mod, and nothing else in it
differs.

## The files

- `mod.toml`: the mod's id, version, kind (`lua`) and `api`, the mod interface it is written for. It is marked
  `experimental`, because the conversation events it hears are not settled yet.
- `main.lua`: the script.

[Mods written in Lua](../../../docs/modding/README.md#mods-written-in-lua) and the
[experimental parts](../../../docs/modding/experimental/README.md) list everything a script can use.

## Notes

A build made without Lua loads the mod's files but does not run its script. It prints
`mod pass-through: this build cannot run code of its kind; it is skipped`.
