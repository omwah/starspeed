# The parts of a game: subsystems

This is [experimental](README.md): it may change, and it is for a game's `game.toml`.

The campaign is made of eight named parts, each of which owns its state, its screens and its part of the saved game.
A game has all eight unless its `game.toml` lists the ones it has:

```toml
id = "tales"
name = "Tales"
api = 1
subsystems = ["chart", "travel", "talks"]
```

| Subsystem | Present means | The screens it owns |
|---|---|---|
| `chart` | the star chart and its information page, and the page of a system | `chart`, `system_page`, `system_view` |
| `travel` | journeys in legs, fuel and the time they take | none |
| `ship` | the player's ship, the engine room and the ship viewer | `engine_room`, `ship_view`, `view_clusters` |
| `fights` | the cockpit, fleets, practice fights and docking (a game without them has no docking movie, whatever ship, cockpit picture and `title` models it gives: its arrival at home is as an arrival elsewhere) | `cockpit`, `practice_fight`, `docking`, `alien_menu`, `practice_clusters` |
| `trade` | the items, the hold, the prices and the trade page | `trade` |
| `mining` | deposits on systems and the mine action | none |
| `talks` | conversations and the translator | `talk` |
| `ending` | the ending and the status page | `ending`, `status_page` |

The screens of no subsystem (the intro, the main menu, the credits) are the core's and are always there. A list may
be empty. Without the key a game has all eight, as the original games do.

## What a game without a part does

* **Dependencies.** `fights` needs `ship` (a fight damages something) and `mining` needs `trade` (what is mined is an
  item). A list that leaves out what one of its parts needs is refused when `game.toml` is read, naming both:
  `game.toml: the subsystem 'fights' needs 'ship', which 'subsystems' leaves out`. A game started from parts in code is
  refused the same way.
* **Screens.** A screen of a part the game lacks is not listed by the catalogue and is not made. The catalogue also
  answers why, apart from missing content (`campaign::screen_left_out_by`). A flow that names such a screen is told
  "the game has no trade, which the screen "trade" belongs to", once, and the campaign goes on as if the flow had not
  answered.
* **Talks in rooms.** Without `talks`, `r.talk` closes the [room](rooms.md#talks-in-a-room) with an error that says so,
  and `starspeed-pack check` refuses a room registered with `talks`. `r.say` and `r.choice` need no part.
* **A new game without a chart** begins, and its first screen is the place that
  [`rules/new_game.json`](packs.md#where-a-new-game-starts-rulesnew_gamejson) names, or without the file whatever the game's [flow](game-flow.md) answers to
  `game_started`; with no flow `begin_new_game` answers no screen at all. A game without `fights` has no opening
  fight.
* **Services.** A part that is left out is kept as an empty record: asking it gives the answer of nothing there. A
  trade that is left out has no price rows and no starting goods, a travel that is left out has no journey, a fights
  that is left out has no cockpit shown. Nothing ever changes the record.
* **The saved game.** It lists the parts the game has (see [the saved game](saves.md)) and has no part of one it
  lacks: no hold or prices without `trade`, no stock of ore without `mining`, no ship without `ship`, no place
  between systems without `travel`. Reading a saved game of another set: what it holds of a part this game lacks is
  dropped with a warning on the error stream, and a part this game has that the saved game lacks begins as it does in
  a new game (also with a warning). Everything else of the description must match.

## What is not checked yet

* A flow or a conversation that names a screen of a left out part is found when it runs, not when the game loads.
* A menu line that opens such a screen is refused at load (the screen is not one the game can show); a menu action
  that belongs to a part (`practice_fight`, `--fight`) is refused the same way because its screen is not listed.
* Lua rules and events of a part that is left out are not told of at load; they are never called.
