# Conversations

A species conversation in the original is a small state machine over the numbered nodes of that species'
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
  - an end: `end: true`. Its `on_enter` and `actions` are done as it is entered, before the `on_end` rules; the
    originals' have none.
- Targets may be a state id, `$previous` (the last state marked `remember`) or `$end`.

`conversation_runner` walks it (switch chains are bounded at 64 hops, so a bad file cannot hang the
game). `conversation_screen` shows the node's prose and options and pushes any screen an action
returns, such as the trade table.

## Lightspeed

Lightspeed's 19 conversations are in `games/lightspeed/dialog/` (`species.json` lists them by cluster and
species). Each follows the original's: the same node for the same choices and the same state of the game.

Besides states and choices, a graph can use:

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

Hyperspeed's 51 conversations are in `games/hyperspeed/dialog/`, named `hs_*.json` and listed by `hs_species.json`.

Leaving a talk brings back the cockpit, which names the system the talk was at. A talk that teleports the
ship ends in empty space by another system, in both games; Hyperspeed then says that the teleportation is
done instead.

In Hyperspeed's third and fourth clusters a species, or a world, can have been named as one to keep away
from; opening that talk costs standing, once (the second game's layer of `talk_actions::opened`).

## What a conversation does to the game

The actions of a graph act on the world when the conversation reaches them, as the original's do
(the `talk_actions` service; the originals' answers are in `campaign_talk.cpp`): the events `event:N` (the Balathide's broken and mended controls, a species' systems
given up, the ship carried to another system, a new colony...), gifts of components, resources or a part of
the ship, a system left empty or settled, the world the ship is sent to next, trading (at the species' own or special prices), the colony ship that
ends the game, and the species names the text speaks of. What a talk changes in the ship's tank, hold, spares,
missiles and pods reaches the ship. As most talks end, what the ship has done to the species since its counters were
last settled is added to the species' record (`settle:N`). When it is over the species counts as met and its standing is held within its
bounds.

## Differences from the original

- Hyperspeed's Zeveult, asked in the fourth cluster for a second order when no species is left to pick, end the
  talk; the original loops for ever there.

## Tunes

Each species' talk has its own tune: the sound numbered 28 plus the species' number, unless the species' data gives
another (`talk_tune`), as the later game's does for species 21 to 26. Leaving the talk stops it.

