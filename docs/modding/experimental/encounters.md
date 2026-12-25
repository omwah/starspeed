# Encounters: what an arrival at a system finds

Experimental. An encounter is a meeting a pack places at a system: an arrival there finds it in place of the usual
fleet. Which one happens depends on the place, on conditions over the game's variables and on chance. A pack without
encounters plays exactly as before. (`encounters.json` is something else: the chance of meeting a fleet on the way.)

Each encounter is a file of its own, `encounters/<name>.json`, with the schema
[`encounter.schema.json`](../schemas/encounter.schema.json). This is The Long Ebb's `encounters/last_copies.json`:

```json
{
  "at": "Margin",
  "when": [
    {"var": "mod.long-ebb.day", "op": ">=", "value": 12},
    {"var": "mod.long-ebb.day", "op": "<=", "value": 28},
    {"var": "species.2.standing", "op": "<", "value": 18},
    {"var": "ebb.showed_chart", "op": "==", "value": 0}
  ],
  "chance": 100,
  "repeat": "once",
  "species": "vellid",
  "level": 0,
  "begins": "waiting",
  "notice": "Two Vellid kites hold off your bow. Press O to hail them."
}
```

| Field | What it says | If left out |
|---|---|---|
| `at` | the system's name, or a list of them | required |
| `species` | whose ships are there, by name | required |
| `level` | the size of their fleet (0 to 3), as their script sets it up | 0 |
| `begins` | `"waiting"`: they are as an arrival finds a fleet, and can be hailed. `"fight"`: they open fire | `"waiting"` |
| `when` | conditions on the game's variables, written as a [conversation's](dialogue-graph.md) | always |
| `chance` | percent, 1 to 100, for each arrival | 100 |
| `repeat` | `"once"`, `"always"` or a number of times | `"once"` |
| `priority` | where several could happen, the higher goes first, then by name | 0 |
| `notice` | what the cockpit says as the ship arrives | the usual greeting is not said |
| `keeps` | what stays once it is over: `damage`, `cargo`, `losses` | all stay |

## Whether one happens

On each arrival the encounters of the place are looked at by `priority` and then by name. The first that has not
happened `repeat` times, whose `when` holds and whose chance passes, happens. It is counted as it begins, so leaving
a `"once"` encounter uses it up. A game whose flow takes an arrival elsewhere than to a cockpit (as to an ending)
has no encounter there.

The chance does not draw from the game's random numbers. It is worked out from a number of this game, the count of
arrivals and the encounter's name, so a game loaded again and flown the same way meets the same.

The game's variables tell of it:

| Variable | What it holds |
|---|---|
| `encounter.<name>.seen` | how often it has happened |
| `encounter.<name>.on` | 1 while it is on: a conversation can start from it |

## While it is on, and how it ends

The cockpit at that system has the encounter's ships, and a hail is answered by its species. (At the player's own
system the encounter takes the place of the arrival's film.) The game cannot be
saved: the save keys, the menus and the talk say what a place not to be saved at says.

| It ends when | `outcome` |
|---|---|
| a talk with its species ends without a fight | `peace` |
| all its ships are destroyed or gone | `won` |
| they are paid off | `paid` |
| the ship sets out from the system | `left` |
| the ship is lost, or left by the escape pod | `lost` |

Winning is no victory over the place: nothing is taken over, no tank is filled, and the usual fleet is there on the
next arrival. Standing changes as after any fight with that species.

Scripts hear `encounter_started` (`name`, `system`) and `encounter_ended` (`name`, `system`, `outcome`).

## What stays

Each of `keeps` is true unless the file says otherwise.

| Switched off | What is put back as the encounter ends |
|---|---|
| `damage` | the hull, the plating, and the parts a hit knocked out (a spare spent on mending stays spent) |
| `cargo` | the hold, the fuel and the mined pods |
| `losses` | missiles and launched craft used up; a lost ship is back at the system as it was, and the game goes on |

## The pilot's name in a conversation

A conversation's words and choices may write `{pilot}`: the game's text variable `pilot.name`, or "Pilot" where the
game holds none.

## Not yet

Each enemy ship placed by hand, several species in one encounter, changes to the ship's numbers and the bodies, a
script's own yes or no, and a command that starts an encounter at once.
