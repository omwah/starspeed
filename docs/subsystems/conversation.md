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

`games/lightspeed/dialog/` holds the Fel, Didin, Lutin, Stentor, Cicisbeo (both clusters), Acari and Balathide conversations (each compared with the original over 2,500 seeded runs). The Fel one The start state depends on the treaty and
on standing (bands 7-12, 13-18, 19-24); there are two information hubs, a trade action, a fight
(sets `hostile`) and the leave path.

## Deviations and gaps

- Band 0 (standing below 7) starts in `s5`; the original leaves stale state there, so this is a
  documented choice, not a verified rule.
- No score or visit counter is kept, and `race_events` only derives the treaty.
- Copy protection is dropped.
- The entry field is treated as pointer-hotspot metadata, so the menu always starts on option 0.
- Stentor: the three `gift` actions (score, ship and relations updates the original makes when you accept their offer) and the contact counter are not modelled; the trace records that they happen.
- The other races (Brood, Athdalde, Automata, Dacians, Halicot, Vorticella, Dignee, Jot, Monad, Venge and the Hyperspeed ones) and the Hyperspeed races are not converted yet. Races with a `*1.BIN` file have the full conversation (Brood, Cicis, Didin, Fel, Lutin, Stentor); the rest only have `*2.BIN`.
- Didin: it starts in its second menu once a contact flag is set on a system in view (variable `didin.known`); the game does not set that flag yet, so it always starts in the first menu. Two states run effects that are not decoded (they write to a race record); the graph marks them as `undecoded` actions.
