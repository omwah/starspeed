# Busy space

A mod for Lightspeed that makes space more crowded and more dangerous. Journeys meet ships twice as often, the Fel
may now attack in the first cluster, and the Didin trade at prices of their own.

As an example, it shows how a mod changes the game's rules with data alone. It gives only the parts it changes, and
the program reads them over its own data. It also shows how to make a mod for one game only.

## Try it

The program looks for mods in a directory named `mods` in the directory you start it from. It does not look next to
the program, and the settings file cannot name another directory: only `--mods DIR` can. Each subdirectory there that
holds a `mod.toml` is a mod.

From the top of the source tree, you can load all the examples at once:

    build/linux-debug/app/starspeed --data /path/to/your/Lightspeed --mods mods/examples

To load this mod alone, copy it into a mods directory of your own and name that directory:

    mkdir -p ~/starspeed-mods
    cp -r mods/examples/busy-space ~/starspeed-mods/
    build/linux-debug/app/starspeed --data /path/to/your/Lightspeed --mods ~/starspeed-mods

Without `--mods`, starting from the top of the source tree loads no mod. Its `mods` directory holds only `examples`,
which is not a mod.

If your settings file has a `[mods] enabled` list, only the mods it names load. Add `"busy-space"` to it. A name in
that list that the mods directory lacks stops the program.

## Check that it works

Start the program from a terminal. It prints a line for each mod it loads:

    mod: busy-space

Then start a new game and travel. A leg of a journey meets someone more often than before. When you meet the Fel in the
first cluster, they attack about half the time. When you trade with the Didin, the prices are the ones in
`prices.json`.

## The files

- `mod.toml`: the mod's id, version, kind (`data`) and `api`, the mod interface it is written for. `depends =
  ["starspeed.lightspeed"]` makes it a mod for Lightspeed only. It is marked `experimental`, because the form of
  `species.json` is not settled yet.
- `encounters.json`: who is met on a journey. It gives only what it changes: `meet_one_in` for each cluster, 2 in
  place of 4. A leg now meets someone one time in two, not one in four.
- `species.json`: only the fields it changes. The Fel (species 5) never attack in the first cluster in the game. Here
  they attack when a random number is odd.
- `prices.json`: the Didin's rows of what they sell and buy, by the name the game's `species.json` gives them.

[Modding](../../../docs/modding/README.md) explains `encounters.json` and `prices.json`, and
[its experimental parts](../../../docs/modding/experimental/README.md#game-data) `species.json`.

## Notes

With Hyperspeed the mod is left out, and the program prints `mod left out: busy-space needs starspeed.lightspeed`.

A saved game keeps only the price rows that changed during that game. The Didin's prices in a game saved earlier
therefore follow the mod too, unless a conversation changed them. Remove the mod and they go back to the game's.
