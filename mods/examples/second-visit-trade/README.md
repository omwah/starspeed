# Trade from the second asking

A mod for Lightspeed and Hyperspeed that makes each species wary of a stranger: the first time you ask a species to
trade, no trade table opens. From the next time on, it trades as usual.

As an example, it shows how a script changes what a conversation does, with `starspeed.override` on `talk.action`, and
how it remembers something in the saved game.

## Try it

The program looks for mods in a directory named `mods` in the directory you start it from. It does not look next to
the program, and the settings file cannot name another directory: only `--mods DIR` can. Each subdirectory there that
holds a `mod.toml` is a mod.

From the top of the source tree, you can load all the examples at once:

    build/linux-debug/app/starspeed --data /path/to/your/Hyperspeed --mods mods/examples

To load this mod alone, copy it into a mods directory of your own and name that directory:

    mkdir -p ~/starspeed-mods
    cp -r mods/examples/second-visit-trade ~/starspeed-mods/
    build/linux-debug/app/starspeed --data /path/to/your/Hyperspeed --mods ~/starspeed-mods

Either game works: give `/path/to/your/Lightspeed` instead to play Lightspeed.

Without `--mods`, starting from the top of the source tree loads no mod. Its `mods` directory holds only `examples`,
which is not a mod.

If your settings file has a `[mods] enabled` list, only the mods it names load. Add `"second-visit-trade"` to it. A name in
that list that the mods directory lacks stops the program.

## Check that it works

Start the program from a terminal. It prints a line for each mod it loads:

    mod: second-visit-trade

Start a game, talk to a species that trades and choose to trade. The conversation ends and no table opens. Talk to them
again and choose to trade: the table opens.

## The files

- `mod.toml`: the mod's id, version, kind (`lua`) and `api`, the mod interface it is written for. It names no game,
  so it loads with both.
- `main.lua`: the script. Its override of `talk.action` holds back the first trade of each species.

[Mods written in Lua](../../../docs/modding/README.md#mods-written-in-lua) lists everything a script can use.

## Notes

The species' words are the game's own, so they do not mention that no table followed. A table of special goods is not
held back.

A build made without Lua loads the mod's files but does not run its script. It prints
`mod second-visit-trade: this build cannot run code of its kind; it is skipped`.
