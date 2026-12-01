# Encounter journal

A mod for Lightspeed and Hyperspeed that lets you look back at your conversations, so you can recall who told you what,
and where. It notes each conversation as you have it: when, in which cluster, at which system, with which species, what
they said and what you chose. You read the journal in the game, with the **L** key or from the Pause menu.

As an example, it shows a mod written in Lua that makes pages of its own: how a script hears what is said in a
conversation, keeps it in the saved game, and shows it with lists the player chooses from.

## Try it

The program looks for mods in a directory named `mods` in the directory you start it from. It does not look next to
the program, and the settings file cannot name another directory: only `--mods DIR` can. Each subdirectory there that
holds a `mod.toml` is a mod.

From the top of the source tree, you can load all the examples at once:

    build/linux-debug/app/starspeed --data /path/to/your/Hyperspeed --mods mods/examples

To load this mod alone, copy it into a mods directory of your own and name that directory:

    mkdir -p ~/starspeed-mods
    cp -r mods/examples/encounter-journal ~/starspeed-mods/
    build/linux-debug/app/starspeed --data /path/to/your/Hyperspeed --mods ~/starspeed-mods

Either game works: give `/path/to/your/Lightspeed` instead to play Lightspeed.

If your settings file has a `[mods] enabled` list, only the mods it names load. Add `"encounter-journal"` to it.

## Read the journal

Start the program from a terminal: it prints `mod: encounter-journal` as the mod loads. Start a game and talk to
someone (fly to a system where a species lives, or send a probe). Back at the cockpit or the star chart, press **L**,
or press Escape in the cockpit and choose Journal.

- The first page lists your conversations, the newest first: the expedition's time (years, months and days), the
  cluster, the system and the species.
- Take a conversation to read it. Your own choices are in white, after `>`. One that was not talked to its end says
  `(broken off)`.
- The two lines at the top show only one species, or only one system.

Up and down (and Page Up and Page Down) move, Return or a click takes a line, and Escape goes back. The mouse's wheel
scrolls, and so does a click on the arrow heads at the right of the rows. The game waits
while the journal is open. Alt-L still loads a game. To use another key, choose Settings, then Keys, then
Mods.

## What is kept

The journal is kept with your saved game, so loading an earlier save shows the journal as it was then. It holds the
game's words as your copy of the game showed them, so keep such saved games to yourself.

A game saved under a name ending in `.SAV` is in the original's format. It cannot hold the journal.

The mod changes nothing in the game.

## The files

- `mod.toml`: the mod's id, version, kind (`lua`) and `api`, the mod interface it is written for. It is marked
  `experimental`, because the conversation events, the pages and the menu line it uses are not settled yet.
- `main.lua`: the script. It hears `talk_opened`, `talk_said`, `talk_chose` and `talk_closed`, keeps the visits in
  `starspeed.store`, makes three pages with `starspeed.page`, and opens the first with `starspeed.register_action` and
  `starspeed.menu_line`.

[Mods written in Lua](../../../docs/modding/README.md#mods-written-in-lua) and the
[experimental parts](../../../docs/modding/experimental/README.md) list everything a script can use.

A build made without Lua loads the mod's files but does not run its script.
