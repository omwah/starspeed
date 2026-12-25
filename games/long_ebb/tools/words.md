# The words: the four conversations and the lines of the other screens

Everything here is written by hand and dedicated to CC0 1.0. Nothing is made by a script, so there is nothing to
rebuild; the tools only check and measure. From this game's directory:

    python3 tools/check_words.py            # the form, the fit, the reach and the reading time; exits 1 on a failure
    python3 tools/words_walk.py             # every path: counts, shortest, longest, each way a talk can end
    python3 tools/words_walk.py --show      # each state as the player sees it, with what every choice does
    python3 tools/words_walk.py --paths sesh    # the shortest and the longest path, choice by choice
    python3 tools/check_ledger.py words     # the hashes in ledger/words.toml

After changing a file, run `check_words.py`, then put the new `sha256sum` of the file into `ledger/words.toml`.
`check_ledger.py` now takes a `generator` of `"hand-written"` (with an `author`) for files no script makes.

## The files

| File | What it is |
|---|---|
| `dialog/warden.json`, `vellid.json`, `orrow.json`, `sesh.json` | the conversation graphs, in the form the engine's reader of a conversation takes |
| `words/warden.json`, `vellid.json`, `orrow.json`, `sesh.json` | what each graph's nodes say and what its choices are called; a graph names its file in `bin` |
| `words/screens.json` | the words of the title, the cockpit's bar, the journey, the trade page, the Log and the three endings |
| `tools/words_scenarios.json` | the starting situations the walk and the check start each conversation from |

The species' numbers are 2 Vellid, 3 Orrow, 4 Sesh, 5 Warden. The talk face of a speaker is its number less 2.

## The form of a words file

The engine has no reader for a game's own dialogue text yet (a conversation's words are asked for as numbered nodes
and a numbered pool of texts), so this form is the game's own, made to be turned into that:

    {"speaker": "Sesh", "species": 4, "face": 2,
     "labels": ["One ice.", "A part, then.", ...],
     "nodes": [{"name": "toll", "prose": ["Toll or tumble, little tug! ...", "..."], "right": ["Leave"]}, ...]}

- `labels` is the pool of what the player can say. A line of a graph's `list` names one by its place here, from 0
  (its `text`). The pool the game builds holds the labels first, in this order, so the numbers agree.
- `nodes` are numbered from 0; a state's `node` is that number. Every state has a node of its own, with the state's
  name as its `name` (the check holds them to that).
- `prose` is the node's lines, already broken to fit the window: join them with a carriage return.
- `right` is the node's right-hand buttons (none, one or two), each one of the labels.
- A node has no left-hand list of its own. Every left-hand choice is a line of the state's `list`, so that one form
  serves the choices that are always there and those that depend on a value. A state's `choices` are its buttons,
  in the order of `right`.

Limits the check holds every file to: printable ASCII only; no `%` and no square bracket in the text, but the mark
`[0` where a figure is set in; a line of prose no wider than 1016 pixels in the speaker's face; no more lines than
the window shows without scrolling (7, and 6 in the Sesh face); a left-hand label no wider than 568 pixels and a
button's no wider than 272, in the second size of the body font; at most five choices on the left and two on the
right at once, whatever the values; at most 60 words in a node.

## How the graphs are built

- `on_start` is `ebb:where` alone, and the last `on_end` rule runs `ebb:settle`, in every graph.
- A reading (`continue`) shows one button, `Go on` (or `Leave` where it ends the talk).
- `Leave` always ends the talk. A state inside a matter has a left-hand line `Another matter.` to go back.
- `hub`, `friend`, `hall`, `tent`, `brief` and `status` are remembered, and readings return with `$previous`.
- Grievance is changed by effects on `species.<n>.standing`; `ebb:settle` keeps it in 0 to 24 afterwards.
- A meeting in space ends in peace or in a fight by the variable `ebb.parley` (below): the graphs set it as the
  talk goes, and their `on_end` rules run `ebb:attack` or `ebb:peace` from it when `ebb.place` is 0.

## Variables

The engine's: `species.<n>.standing` (grievance), `species.<n>.treaty` (read as 1 or more for a treaty; the graphs
never write it), `species.<n>.met` (read only).

What the tug has, set by the game's code as a talk opens and after each of its actions (read only in the graphs):
`have.<item>` for the items `tide_chart`, `keel_weld`, `wake_line`, `ballast_ice`, `seed_case`, `plating` and
`star_compass` (the fitted ones and the spares together), `have.working.<item>` for the same (only the fitted parts that
work, as the console's dials count them), `have.giveable.<item>` (how many of it can be given and still leave one that
works: the loose ones and the working ones but one; 0 where none works), and `have.spares`, the count of all spare parts. Item names
are those of `words/screens.json` `names.items`, which are also the icon names of the trade sheet.

Set by the game's code (the graphs only read them):

| Variable | What it holds |
|---|---|
| `ebb.place` | set by `ebb:where`: 0 for a fleet met on a journey, else the system's number plus one (1 Harbour, 2 Margin, 3 Lectern, 4 Anvil, 5 Slag, 6 Shepherd, 7 Lowwater) |
| `ebb.drowned` | set by `ebb:where`: 1 when the system the talk is at has drowned |
| `ebb.day` | the day, 0 to 40, a copy of the game's own variable `mod.long-ebb.day` (the one source, which the scripts add to as legs are flown and the pod rule sets to 40), made as a talk opens and by `ebb:where` (the Warden's figures are taken from it by `derived` tables) |
| `ebb.skiffs_beaten` | 1 once the gauntlet's two skiffs are beaten |
| `ebb.skiffs_broken` | set as a talk opens: 1 once the skiffs of the gauntlet or of the wager for the Wingman are beaten (the Orrow's bounty) |

Set by the graphs (the game's code may read them; `ebb.oath_broken` and `ebb.respect` it may also set):

| Variable | Set when |
|---|---|
| `ebb.saw_brief` | the Warden has said what there is to pay with |
| `ebb.knows_days` | the Vellid have told when each system drowns (the Log then shows it) |
| `ebb.knows_debt`, `ebb.knows_name` | the Vellid have told how to answer the Orrow, and whose name the Sesh honour |
| `ebb.archive_aboard` | a seed case was left with the Vellid, whose archive was carried |
| `ebb.case_copies`, `ebb.copies_delivered`, `ebb.copies_late` | the last case of Margin's copies was taken aboard; it was brought to Lectern; the Vellid have entered that it was not (after day 30) |
| `ebb.vellid_name` | the pilot has given the Vellid their name (at Margin with the case, or asked for at Lectern); their words may then write `{pilot}`, the pilot's name |
| `ebb.saw_herd`, `ebb.sold_herd` | the Sesh said where the herd is; the player told the Vellid |
| `ebb.showed_chart`, `ebb.betrayal_told` | the Sesh read a tide chart; the Vellid have since said what they think of it |
| `ebb.oath`, `ebb.oath_broken` | the Oath of Cold Barrels is sworn; it is broken |
| `ebb.bounty`, `ebb.bounty_paid` | the Orrow bounty is taken; the weld for it has been given |
| `ebb.toll_paid`, `ebb.toll_now` | a toll has ever been paid; one was paid in this talk (cleared as a Sesh talk opens) |
| `ebb.gauntlet`, `ebb.even`, `ebb.respect` | the gauntlet is agreed; the Sesh have called it even; their respect (0 or more) |
| `ebb.wing_wager` | the wager for the Wingman is agreed and waits (the game's code clears it when it is won) |
| `ebb.sheltered_by` | the species asked to take the ark in (2, 3 or 4), set just before `ending` |
| `ebb.parley` | how a meeting stands: 0 nothing said, 1 peace, 2 they attack (cleared as an Orrow or Sesh talk opens) |

Kept by the game's code and script (the ending reads them; the graphs do not): `ebb.ended` (1 once the run has ended),
`ebb.ended_by` (1 the loans were handed to the Warden, 2 the day came, 3 a people was asked to take the ark in, 4 the
tug was lost), `ebb.handed_over`, `ebb.wronged` (1 when the run ended with a wrong against a people: a chart read to the
Sesh, a broken oath, a fight won against a people whose loan is held, a weld bought from the Sesh), `ebb.slag_answered`
(the deposits of Slag already added to the Orrow's grievance), and under `mod.long-ebb.`: `day`, `slag_mined`,
`oath_breaches`, `loan_vellid`, `loan_orrow`, `loan_sesh` (the loan has come aboard), `stolen_weld`, `fought_orrow`,
`fought_sesh`, `wagers_won` and `wagers_lost`.

Of the calls (`scripts/calls.lua`): `mod.long-ebb.hail` (the Warden has news to tell, the number of the call: 1 or 2 for
a loan or two aboard, 3 when all three are; cleared once the graph has told it) and `mod.long-ebb.cut_warden`,
`mod.long-ebb.cut_vellid`, `mod.long-ebb.cut_orrow`, `mod.long-ebb.cut_sesh` (the captain hung up on them, or let their call drop; cleared by the greeting that
says so). The script keeps `mod.long-ebb.hails` (the calls the Warden has made, at most 3) and
`mod.long-ebb.hailed_<loan>` (the loans a call has been made for).

Set by the engine while an encounter of `encounters/` is on (the graphs only read it): `encounter.<name>.on`.

Derived in the Warden's graph from `ebb.day`: `ebb.day_tens`, `ebb.day_ones`, `ebb.left_tens`, `ebb.left_ones`.

## Actions

The engine's own: `trade`, `trade_special:<table>` and `ending`. The tables are `vellid_chart`, `orrow_weld` and
`sesh_wake`, and one more this file adds, `vellid_second` (a friend's second chart at 6). Their titles are in
`words/screens.json` `trade.talk_tables`.

The game's, each to be answered by its code. The engine cuts an action at its first colon, so the code is asked for
the name `ebb` with the rest as the argument (`give:plating:2`); the Lua action has no colon in its name.

| Action | Arguments used | What it must do |
|---|---|---|
| `ebb:where` | none | set `ebb.place`, `ebb.drowned`, `ebb.day` and the `have.` variables before the start rules are read |
| `ebb:settle` | none | mark the species spoken to as met, keep its grievance in 0 to 24 |
| `ebb:give:<item>:<count>` | `seed_case:1`, `star_compass:1`, `plating:2`, `plating:3`, `ballast_ice:1` | take them from the tug (a fitted Ebb clock if there is no spare). The line is offered only when `have.<item>` is enough |
| `ebb:gift:<item>:<count>` | `tide_chart:1`, `keel_weld:1`, `wake_line:1` | put them in the hold |
| `ebb:treaty:<species>:<1 or 0>` | `2:1`, `2:0`, `3:1`, `3:0`, `4:1` | make or end the treaty with that species (`3:0` is run from the Sesh talk when a toll breaks the oath) |
| `ebb:toll_part` | none | take one spare of the lowest-priced kind. Offered only when `have.spares` is 1 or more |
| `ebb:refuel` | none | fill the tank |
| `ebb:attack`, `ebb:peace` | none | run as a talk in space ends: the fleet attacks, or stands down. Added here: the design names the results and no action for them |
| `ending` | none | the engine's action. With a people named in `ebb.sheltered_by` it ends the run so; else it takes one of each loan from the tug and ends the run (`ebb.handed_over`); the page that follows is the ending's |
| `mod.long-ebb.wager:<won or lost>` | `won`, `lost` | the Lua action. The graph has already decided the wager (won with respect of 1 or more, or a wake line aboard) and changed the values; the action is told the result |

Breaking the oath by a toll is done in the Sesh graph's `on_end`: `ebb.oath_broken` 1, Orrow grievance 20,
`ebb:treaty:3:0`. Breaking it by selling the Sesh a lance part is the code's, as the design says.

## Choices made where the design left room

- The Vellid start at `first_margin` or `first` (a greeting), then `hub`, which holds the choices the design gives
  `first`. `closed` is said at drowned Margin; `betrayed` is said once, the first talk after a chart was shown.
- A loan is asked for at its home only. Elsewhere the same line leads to `not_here` ("Ask at Lectern.", "Ask at
  Anvil.").
- Asking a species to shelter the ark is offered at its home (`Shelter the ark.`) and at the Warden's, each behind
  a question that can be refused.
- `hand_over`'s `Not yet.` goes to `status`, so fuel and shelter can still be asked for.
- `The bounty is done.` gives one weld only (`ebb.bounty_paid`); `I will swear.` is gone once the oath is sworn or
  broken; the gauntlet cannot be asked for twice, nor the wager for the Wingman while it waits.
- The Warden's day is two figures with a leading nought ("day 07 of forty").
- `words/screens.json` holds lines the screens need, under plain names; nothing reads it yet. `fight` uses the keys
  of `content/fight_words.json` and can be copied there. Its `%d` and `%s` are places for a number and a name. The
  ending's page for "Cast off" is meant to show its `page`, the first two `wronged` lines that apply, and what one
  people `remembers`; "Fair wind" its `page` and one line for each people (`treaty` or `plain`); "Wintering" the
  page of the species in `ebb.sheltered_by`, or `alone`, with `pod` first when the tug was lost.

## What the engine does not do yet for these files

- Nothing gives a conversation's words from a game's own file: the code must build the numbered nodes and the pool
  from `words/<name>.json`.
- A figure's mark `[` stays in the words and is drawn, so "day [0[0" would show its brackets. The four talk faces
  need a blank `[` of no width, or the reader must drop the mark.
- A choice cannot be greyed out; a line whose condition fails is simply not there.
- Nothing in a graph says that a talk ends in a fight or in peace (`ebb:attack`, `ebb:peace` above).
- The panel has ten places (two scroll buttons, six on the left, two on the right); the game uses five of the six.
