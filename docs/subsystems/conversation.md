# Conversations

A race conversation in the original is a small state machine over the numbered nodes of that race's
dialogue file (`*.BIN`, see `docs/formats/original-formats.md`). Each node holds prose and a fixed
list of options; the code decides which node to show next from the player's choice and the game state.

## Model (`games/common/dialog`)

A conversation is JSON that holds structure only; the words come from the user's own dialogue file.

- `bin`: the dialogue file the nodes come from.
- `on_start`: actions run before the first state is picked.
- `start`: rules tried in order; the first whose conditions hold names the first state.
- `states`: each one is one of
  - a menu: `node`, `entry`, `music`, `choices` (by option number, each with a `target`, `effects`, `actions`),
  - a branch: `switch` of `when`/`target`, with no node of its own,
  - a reading: `continue` (any option leads on; the node is only read),
  - an end: `end: true`.
- Targets may be a state id, `$previous` (the last state marked `remember`) or `$end`.

`conversation_runner` walks it (switch chains are bounded at 64 hops, so a bad file cannot hang the
game). `conversation_screen` shows the node's prose and options and pushes any screen an action
returns, such as the trade table.

## Lightspeed

`games/lightspeed/dialog/` holds the Fel, Didin, Lutin, Stentor, Cicisbeo (both clusters), Acari, Automata, Balathide, Dacians, Halicot, Jot, Brood (cluster 2) and Vorticella conversations (each compared with the original over 2,500 seeded runs). The Fel one The start state depends on the treaty and
on standing (bands 7-12, 13-18, 19-24); there are two information hubs, a trade action, a fight
(sets `hostile`) and the leave path.

## Deviations and gaps

- Band 0 (standing below 7) starts in `s5`; the original leaves stale state there, so this is a
  documented choice, not a verified rule.
- No score or visit counter is kept, and `race_events` only derives the treaty.
- Copy protection is dropped.
- The entry field is treated as pointer-hotspot metadata, so the menu always starts on option 0.
- Stentor: the three `gift` actions (score, ship and relations updates the original makes when you accept their offer) and the contact counter are not modelled; the trace records that they happen.
- Not converted yet: Brood (cluster 1), Athdalde, Dignee, Monad, Venge and the Hyperspeed races.
  Brood cluster 2 chooses between four sub-menus by a flag byte that takes more than two values;
  Athdalde starts by picking a random system with the game's generator.
- Where the original reads the music variant from a memory byte the graph says `music_var`; where a
  node number or an added amount follows a byte, `node_var` or `add`. `derived` defines a value computed
  from another (an integer band), `world_inputs` lists counts the game takes over the cluster's
  systems, and a condition may compare two variables with `other`.
