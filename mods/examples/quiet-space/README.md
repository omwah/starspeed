# Quiet space

A mod for Lightspeed and Hyperspeed that makes journeys quieter: half of the meetings out in deep space do not
happen. Meetings near a base are as ever, and so is a species that has set out to find you.

As an example, it shows how a script changes one of the game's rules with `starspeed.override`: it asks the game's own
rule for its answer, then changes that answer.

## Try it

The program looks for mods in a directory named `mods` in the directory you start it from. It does not look next to
the program, and the settings file cannot name another directory: only `--mods DIR` can. Each subdirectory there that
holds a `mod.toml` is a mod.

From the top of the source tree, you can load all the examples at once:

    build/linux-debug/app/starspeed --data /path/to/your/Hyperspeed --mods mods/examples

To load this mod alone, copy it into a mods directory of your own and name that directory:

    mkdir -p ~/starspeed-mods
    cp -r mods/examples/quiet-space ~/starspeed-mods/
    build/linux-debug/app/starspeed --data /path/to/your/Hyperspeed --mods ~/starspeed-mods

Either game works: give `/path/to/your/Lightspeed` instead to play Lightspeed.

Without `--mods`, starting from the top of the source tree loads no mod. Its `mods` directory holds only `examples`,
which is not a mod.

If your settings file has a `[mods] enabled` list, only the mods it names load. Add `"quiet-space"` to it. A name in
that list that the mods directory lacks stops the program.

## Check that it works

Start the program from a terminal. It prints a line for each mod it loads:

    mod: quiet-space

Start a game and make long journeys on the chart. You are stopped about half as often as without the mod. Meetings are
chance, so it takes several journeys to tell.

## The files

- `mod.toml`: the mod's id, version, kind (`lua`) and `api`, the mod interface it is written for. It names no game,
  so it loads with both.
- `main.lua`: the script. Its override of `travel.roll_encounter` calls off meetings; its `fight_ended` handler counts
  won fights in `mod.quiet-space.wins`, which nothing else reads.

[Mods written in Lua](../../../docs/modding/README.md#mods-written-in-lua) lists everything a script can use.

## Notes

The game's dice are also used to decide, so a journey with the mod goes differently from one without it even where no
meeting is called off.

A build made without Lua loads the mod's files but does not run its script. It prints
`mod quiet-space: this build cannot run code of its kind; it is skipped`.
