# Ledger

A mod written in Lua, for either game. It counts the fights and trades with each species met and the deposits mined,
keeps the counts with the saved game, and writes them to the log at each save. The fights won are also in the variable
`mod.lua-ledger.fights_won`.

To try it, copy this directory to `mods/`, start the program from a terminal, then fight or trade and save the game.
`main.lua` shows how a mod hears events (`starspeed.on`), keeps data (`starspeed.store`, `starspeed.vars`) and reads
the species' names (`starspeed.game`). See [modding](../../../docs/modding/README.md#mods-written-in-lua).

An original saved game (`.SAV`) cannot hold the ledger.
