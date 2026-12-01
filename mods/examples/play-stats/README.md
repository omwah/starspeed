# Play statistics

A mod for Lightspeed and Hyperspeed that keeps statistics of your game. For each species, it counts the fights
(and how many you won) and the trades. It also counts the deposits mined. You can read the counts in the game, from the
Pause menu. They are kept with the saved game, and each time you save, the mod writes them to the terminal too.

As an example, it shows a mod written in Lua: how a script hears the game's events, keeps data in the saved game,
sets a variable of the game, reads the species' names, and shows a page of its own from a menu line.

## Try it

The program looks for mods in a directory named `mods` in the directory you start it from. It does not look next to
the program, and the settings file cannot name another directory: only `--mods DIR` can. Each subdirectory there that
holds a `mod.toml` is a mod.

From the top of the source tree, you can load all the examples at once:

    build/linux-debug/app/starspeed --data /path/to/your/Hyperspeed --mods mods/examples

To load this mod alone, copy it into a mods directory of your own and name that directory:

    mkdir -p ~/starspeed-mods
    cp -r mods/examples/play-stats ~/starspeed-mods/
    build/linux-debug/app/starspeed --data /path/to/your/Hyperspeed --mods ~/starspeed-mods

Either game works: give `/path/to/your/Lightspeed` instead to play Lightspeed.

Without `--mods`, starting from the top of the source tree loads no mod. Its `mods` directory holds only `examples`,
which is not a mod.

If your settings file has a `[mods] enabled` list, only the mods it names load. Add `"play-stats"` to it. A name in
that list that the mods directory lacks stops the program.

## Check that it works

Start the program from a terminal, since that is where the statistics appear. It prints a line for each mod it loads:

    mod: play-stats

Start or load a game and fight, trade or mine. Press Escape in the cockpit and choose Statistics: a table shows each
species met with its fights, wins and trades, and under it the deposits mined. (With other mods loaded, the Pause menu
may continue on a second page; keep pressing the down key.) Escape goes back.

To see what is written to the terminal, save: press Escape and choose Save game, or press Alt-G outside a
battle. Each save writes the statistics, one line for each species met, then the deposits:

    mod play-stats: fel: fights 2 (won 1), trades 1 (given 3, received 1)
    mod play-stats: deposits mined: 0

Saving before anything has happened writes only the deposits line.

## The files

- `mod.toml`: the mod's id, version, kind (`lua`) and `api`, the mod interface it is written for. It names no game,
  so it loads with both. It is marked `experimental`, because the page and menu line it uses are not settled yet.
- `main.lua`: the script. It runs once as the mod loads. It asks to hear four events with `starspeed.on`:
  `fight_ended`, `trade_completed`, `deposit_mined` and `before_save`. It keeps the counts in `starspeed.store`,
  which is saved with the game and put back when the game is loaded. It adds each win to its own game variable,
  `mod.play-stats.fights_won`, with `starspeed.vars.add`. It finds a species' name in `starspeed.game.species_list`.
  `print` writes to the log, which is the terminal. `starspeed.page` makes the table's page and
  `starspeed.menu_line` puts the line that opens it in the Pause menu.

[Mods written in Lua](../../../docs/modding/README.md#mods-written-in-lua) and the
[experimental parts](../../../docs/modding/experimental/README.md) list everything a script can use.

## Notes

A game saved under a name ending in `.SAV` is in the original's format. It cannot hold the statistics, and saving it
writes no statistics.

A build made without Lua loads the mod's files but does not run its script. It prints
`mod play-stats: this build cannot run code of its kind; it is skipped`.
