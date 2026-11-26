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
  values as given, then applied (an `init` rule may also name actions); `on_end` rules run once when the
  conversation finishes.
- Conditions can compare a variable with a number or with another variable (`other`), and can test bits
  (`mask`).
- `derived` variables (an integer band of another value), `node_var` / `music_var` (the node or tune
  follows a variable) and `clamp` effects (a standing is kept within its range).
- `world_inputs`: counts the game takes over the cluster's systems (`systems.free.A+B`) and the score
  gained since it was last marked (`score.gain`, marked by the action `mark_score`; the Jot keep their own,
  `score.gain.jot` and `mark_score:jot`). A saved game of the original holds these marks, and the Fel's.

## Hyperspeed

Hyperspeed's 51 conversations are in `games/hyperspeed/dialog/`, named `hs_*.json` and listed by `hs_races.json`; all
but the third cluster's Humans (written by hand) were produced by the same tooling and compared with the
original in the same way.

Leaving a talk brings back the cockpit, which names the system the talk was at. A talk that teleports the
ship ends in empty space by another system, in both games; Hyperspeed then says "TELEPORTATION
COMPLETED" instead.

In Hyperspeed's third and fourth clusters a race, or a world, can have been named as one to keep away
from; opening that talk costs standing, once (`campaign::seek_out`).

## What a conversation does to the game

The actions of a graph act on the world when the conversation reaches them, as the original's do
(`campaign_talk.cpp`): the events `event:N` (the Balathide's broken and mended controls, a race's systems
given up, the ship carried to another system, a new colony...), gifts of components, resources or a part of
the ship, a system left empty or settled, the world the ship is sent to next, trading (at the race's own or special prices), the colony ship that
ends the game, and the race names the text speaks of. What a talk changes in the ship's tank, hold, spares,
missiles and pods reaches the ship. As most talks end, what the ship has done to the race since its counters were
last settled is added to the race's record (`settle:N`). When it is over the race counts as met and its standing is held within its
bounds.

## Deviations and gaps

- Hyperspeed's Zeveult, asked in the fourth cluster for a second order when no race is left to pick, end the
  talk; the original loops for ever there.

## Tunes

Each race's talk has its own tune (`game_profile::talk_tune`): the sound numbered 28 plus the race's number,
except that the later game has races 21 to 26 in another order. Leaving the talk stops it.

