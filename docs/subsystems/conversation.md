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

All 19 Lightspeed conversations are in `games/lightspeed/dialog/` (`races.json` lists them by cluster and
race): Fel, Didin, Lutin and Stentor were transcribed by hand; the rest were produced by tooling that runs
the original on a test harness. Each was compared with the original over about 2,500 seeded runs.

The model grew a few features for them, all described in the JSON:

- `start`, `init` and `on_end` rules. The first state and the start-up assignments are decided from the
  values as given, then applied; `on_end` rules run once when the conversation finishes.
- Conditions can compare a variable with a number or with another variable (`other`), and can test bits
  (`mask`).
- `derived` variables (an integer band of another value), `node_var` / `music_var` (the node or tune
  follows a variable) and `clamp` effects (a standing is kept within its range).
- `world_inputs`: counts the game takes over the cluster's systems (`systems.free.A+B`) and the score
  gained since the last conversation (`score.gain`).

## Deviations and gaps

- The game-system updates a conversation triggers (colony and relations events, the end-of-conversation
  update) are not modelled. The graphs name them as actions `event:N`, `undecoded:...` and `gift:N`, which the
  game ignores for now. What each does is decoded in the relations and colonies work, not here.
- Which system or race name the original inserts into the text (a random pick) is not reproduced; it never
  affects which node comes next.
- Where a standing is clamped before the first state is chosen, only the clamp itself is modelled, not the
  clamped value inside the start-state test.
- Stentor's three `gift` actions, the contact counter and Didin's second start menu (`didin.known`) are
  also not wired to anything yet.
- The Hyperspeed conversations (about fifty) are not converted.
