# A conversation's graph (experimental)

A conversation is two files and a line in a list. The words are in `words/<speaker>.json` (see
[a conversation's words](dialogue.md)): what the speaker says, and the texts the player can pick. The graph is
`dialog/<graph>.json`: which node of the words is shown, what each choice does, and where it leads. The list is the
game's index of conversations, `dialog/conversations.json` (the name is `[program] conversations` in `game.toml`).
Schemas: [the graph](../schemas/dialog.schema.json), [the index](../schemas/conversations.schema.json) and
[the words](../schemas/dialogue.schema.json). A key the game does not know is ignored, not refused, so a misspelt key
does nothing: the schemas refuse it (a top-level key that begins with `_` is a comment).

A pack copies its first conversations from `packs/examples/small-trade` (`dialog/`, `words/`, `scenes/2d/`).

A talk is shown on the translator's page, or on the plain talk page where the pack has no talk layout. A
[room](rooms.md#talks-in-a-room) may show it instead, its words said over an object of the room and its offers in a
strip at the bottom: the graph is the same, and so is what it does (Settings, Display, Talks as menus keeps the page).

The game reads only this form, the one of `states`. (A file of `nodes` and a `start` that is a name is an older form
that `starspeed-pack check` still reads and the game does not.)

## The index

A list of objects, one for each species that can be talked to, or for each [name](#a-conversation-of-a-name) a
conversation belongs to.

| Key | Meaning |
|---|---|
| `species` | the species spoken to (from 2); needed, or `name` |
| `name` | with no `species`: the name the conversation belongs to (small letters, digits, `-` and `_`, a letter first) |
| `cluster` | the cluster it is spoken to in (default 1) |
| `graph` | the file of this folder that holds the graph: `"wickers"` is `dialog/wickers.json`; needed |
| `bin` | the words file, for example `"words/wickers.json"`; needed |
| `pan` | the scene's animation, `scenes/2d/<pan>.json`; an entry without one shows no translator picture |
| `terrain`, `terrain_number`, `ship_terrain`, `font` | the scene's terrain picture and its number in [the talk layout](layouts-talk.md#the-scene-a-pack-gives), the picture for a call between ships, and the talk font's place (default: the species' number less 2) |

### A conversation of a name

A conversation need not be with a species. An entry with a `name` and no `species` belongs to that name, for a
ferry keeper, a clerk or a door that talks:

```json
{"name": "ferrykeeper", "graph": "ferrykeeper", "bin": "words/ferrykeeper.json"}
```

It is opened by its name, in every cluster and wherever the ship is: in a room with `talk` in place of `species`
([`talks`](rooms.md#talks-in-a-room)), or by a script with `talk.open("ferrykeeper")`. The name shown is the words
file's `speaker`, which may have a [`{name}`](#a-variable-in-the-words) in it, or else the entry's `name`. Its tune is
the cue `talk_ferrykeeper`, where `cues.json` has one, and the plain page's picture `pictures/talk/<name>.png`, by the
name shown or the entry's. As it ends the variable `talk.ferrykeeper.met` is set to 1. Nothing of a species' is done:
no standing, no `species.<N>.met`, no FIGHT button, no flow asked at its end, and the action `trade` opens nothing and
says so (a room's script opens a trade page with `r.trade`). The events tell of it with the `species` 0 and its
`graph`. An entry that has a `species` does not use its `name`.

## The graph

```json
{"bin": "words/wickers.json",
 "start": [{"when": [{"var": "species.3.met", "op": "==", "value": 0}], "state": "first"},
           {"state": "hub"}],
 "states": {
   "first": {"node": 0, "continue": "hub"},
   "hub": {"node": 1, "remember": true,
           "list": [{"text": 0, "target": "lamps"}, {"text": 1, "target": "berth"}],
           "choices": [{"target": "hub", "actions": ["trade"]}, {"target": "$end"}]},
   "lamps": {"node": 2, "continue": "$previous"},
   "berth": {"node": 3,
             "list": [{"text": 2, "target": "$end", "actions": ["signal_colony_ship"]},
                      {"text": 3, "target": "hub"}]}}}
```

| Key | Meaning |
|---|---|
| `bin` | the words file the nodes are in; needed |
| `start` | rules, each `{"when": [...], "state": "<name>"}`: the first rule whose conditions all hold gives the first state. At least one; if none holds the conversation ends at once |
| `states` | the states by name (below); needed |
| `on_start` | actions run first of all, before `start` is looked at |
| `init` | rules `{"when", "effects", "actions"}` applied as the conversation opens: the first state is chosen from the variables as they stand, then the rules whose `when` held then are applied |
| `on_end` | rules of the same form, applied when the conversation ends, whichever way |
| `world_inputs` | variables the game fills in as it opens (see [the variables](#the-variables)) |
| `derived` | variables computed from others: `"name": {"of": "var", "plus": ["var"...], "add": n, "div": n}` is `(of + plus... + add) / div`, truncating toward zero (`div` 0 gives 0); with `table` the value is `table[sum]`, and `sum - tail` past its end. Computed on entering a state |
| `inserts` | what `{name}` stands for in the words: see [a variable in the words](#a-variable-in-the-words) |
| `speakers` | `{"<object id>": "<name>"}`: the names shown for those a state's `speaker` names; a name may be `{pilot}` or have an insert in it |
| `insert_species` | `{"<node>": "<variable>"}`: the `%s` in that node's words is the name of the species whose place in the game's list of names (its number less 2) the variable holds |

A `target` (of a choice, a line or a branch, and `continue`) is the name of a state, `$end` (or empty: the
conversation ends) or `$previous`: the last state entered that had `remember`.

### A state

A state does one of three things. It shows a node of the words (`node`), it branches (`switch`) or it ends the
conversation (`end: true`); a state that is none of these, or that has a `switch` and a `node` or `choices`, is refused.

| Key | Meaning |
|---|---|
| `node` | the node of the words file that is shown, from 0 (`node_var`: plus that variable's value) |
| `choices` | what each option does, by option number: first the node's left-hand choices, then its right-hand buttons. When the state has `list`, they are the buttons only. Each is `{"target", "effects", "actions"}`; taking one applies the effects, runs the actions, then goes to the target |
| `list` | the left-hand lines of the state, in place of the node's own `left`: each `{"text", "when", "target", "effects", "actions"}`. `text` is the number of the text among the words file's texts (its `labels` first, from 0). A line is shown while its `when` holds, and is looked at again as it is chosen. Lines past the places the talk layout has for the left-hand list (6 by default) are not shown. A line with `from` in place of `text` stands for [a script's answers](#answers-a-script-gives) |
| `continue` | any option leads here: the node is only read, and its one button ("Go on") takes the player on |
| `goes_on` | the node goes on to `continue`, which it needs, by itself: `true`, after the time its words take to read (70 ticks and 4 for each letter, at 70 a second), or after a number of ticks. Words of more than one page have their pages turned evenly over the time. A key or a click goes on sooner. In a room no strip is shown for it |
| `speaker` | who says the node's words, by the id of an object or actor of the room the talk is shown in: see [another speaker](#another-speaker) |
| `expression` | the look the node's words are said with, where the one who says them is a 3D model: see [the look of the speaker](#the-look-of-the-speaker) |
| `switch` | a state with no node: `[{"when": [...], "target": "..."}]`, the first branch whose conditions hold; the conversation ends if none does. A target is needed |
| `on_enter` | effects applied on entering, in a state of any of the three kinds |
| `actions` | actions run on entering, after `on_enter`, in a state of any of the three kinds |
| `remember` | entering the state makes it what `$previous` goes back to |
| `end` | entering the state ends the conversation: see [a state that ends it](#a-state-that-ends-it) |
| `entry`, `entry_var` | the option highlighted first (or the variable's value). In a room, on the plain talk page and with a layout's `captions` it is counted from 0 among the options offered (the list, then the buttons); the first is highlighted where there are not so many. On the translator's panel it is a place of the panel: 0 is the animation, 1 the first line on the left, and with 6 lines 7 is the first button |
| `music`, `music_var` | a number (plus the variable's value) given to the scene's animation as its variable 0, for a scene that has variants; leave out otherwise |
| `figures` | variables set into the node's words: each `[` in them is followed by a character, and the two become the next variable's value (`"[0] of them"` is shown as `4 of them`) |

A button (a `choices` entry) has no `when`: it is always offered. To offer something only once a thing is true, make it
a `list` line, or branch to it with a `switch`.

### A state that ends it

A state with `end: true` does its `on_enter` and its `actions` as it is entered, as any other state does; then the
conversation ends, and the `on_end` rules are applied. So several choices may share one ending:

```json
"hub": {"node": 1, "choices": [{"target": "sold"}, {"target": "$end"}]},
"sold": {"end": true, "on_enter": [{"var": "trade.promised", "set": 1}], "actions": ["trade"]}
```

- Its actions are done as a last choice's are: `trade`, `signal_colony_ship` and `room:` open their page in place of the
  conversation, and `scene3d:` plays before it goes. This holds as well where a `start` rule leads straight to such a
  state, and nothing of the conversation is shown.
- A conversation ends in one page at the most, the last one asked for: by the choice, then by the state, then by an
  `on_end` rule. `starspeed-pack check` warns of an action of the state whose page is not opened for another's, of one
  that takes the place of the choice's, and of a `trade` in [a conversation of a name](#a-conversation-of-a-name), which
  opens no trade page.
- Nothing else of it is used: `starspeed-pack check` warns of a `node`, `switch`, `continue`, `list` or `choices` in it.

A game loaded at a state of a conversation does nothing of its opening again, neither effects nor actions.

### A variable in the words

Words and answers may have `{name}` in them, which the graph's `inserts` gives a variable:

```json
"inserts": {"fee": {"var": "quay.fee", "thousands": true}, "port": "ferry.port"}
```

With the prose `The crossing to {port} is {fee} marks.` the player reads `The crossing to Low Harbour is 12,500 marks.`
A name has small letters, digits and `_`. It stands for a variable: the [text](README.md#variables-that-hold-text) it
holds, or else its number (0 where nobody set it). `thousands` is for a number: `true` puts a comma between the
thousands, a text such as `" "` puts that there. A line's `{name}` is filled as the state is entered, after the effects
and actions that led there, and again as a page put over the talk is left. What is put in is not looked through for
more names. `{pilot}` is always the pilot's name. A `{name}` that `inserts` does not have is shown as it is written, and
`starspeed-pack check` warns of it.

The names of speakers have them filled too: the words file's `speaker`, the names in `speakers`, and a state's `speaker`
itself. So one conversation serves several people:

### One conversation for several

Two variables say who a conversation is with while it is open: `talk.with` holds the id of the object of the room that
says its words (empty out of a room), and `talk.with.name` that object's name (or the name the script gave, or else the
name the conversation belongs to). Give them to `inserts`, and a dozen dock hands need one conversation:

```json
{"bin": "words/hand.json",
 "inserts": {"who": "talk.with.name"},
 "start": [{"when": [{"var": "talk.with", "op": "==", "value": "old_hand"}], "state": "tired"},
           {"state": "hello"}],
 "states": {"hello": {"node": 0, "continue": "$end"}, "tired": {"node": 1, "continue": "$end"}}}
```

```json
{"speaker": "{who}", "labels": [],
 "nodes": [{"prose": "{who}, at your service."}, {"prose": "Ask one of the others."}]}
```

A room's script opens it for each with `r.talk("hand", {by = thing})` (see [talks in a room](rooms.md#talks-in-a-room)).
Both are texts of the game's variables, taken away as the conversation ends. `talk.hand.met` is the conversation's, not
each person's: remember who was met with a variable of your own.

### Another speaker

A state's words may be said by another than the one talked to, such as the player's own character:

```json
"speakers": {"captain": "{pilot}"},
"states": {"ask": {"node": 4, "speaker": "captain", "goes_on": true, "continue": "told"}}
```

`speaker` is the id of an object or an actor of the room's set file. In a room the words are then over that object,
which talks, with its name from `speakers` over them (no name where it has none there). Where the room has no such
object the one the talk is with says them, and the error output says so once. `speaker` may have a `{name}` in it,
filled as the state is entered: `"speaker": "{helper}"` is the object whose id that variable holds. On a page the name
is shown in place of the usual speaker's (on the translator's panel, on a line before the words), or the id where
`speakers` has none.

### The look of the speaker

Where the one who speaks is a [3D model](sprites.md#a-speaker-that-is-a-3d-model), a state may say what its face shows:

```json
"states": {
  "chest": {"node": 2, "expression": "worried", "continue": "open"},
  "open": {"node": 3, "expression": "surprised", "continue": "$previous"}
}
```

`expression` is one of the [`expressions`](scenes-3d.md#faces) of the model in its list of `models/`, or one of its shapes. The
face comes to it as the state's words come up. In a state with none the face goes back to its own: on a page the
`expression` of the speaker's scene, in a room how the room's script had it before the talk. In a room the one who says the words shows
it, [another speaker](#another-speaker) too; on a page only the one talked to is seen, and keeps its face while another
speaks. A `{name}` in it is filled, as in `speaker`: `"expression": "{mood}"`. A sprite has no face, and nothing is done for
one. A name the model has not leaves it with its own face, and the error output says so once.

It takes `format = 13` in `game.toml`.

### Answers a script gives

A line of a `list` with `from` stands for answers that a script gives as the list is made, as many as it likes:

```json
"list": [{"from": "mod.my-pack.things", "target": "thanks"}, {"text": 0, "target": "$end"}]
```

```lua
starspeed.answers("mod.my-pack.things", function(ask)
  local out = {}
  for _, thing in ipairs(starspeed.store.carried or {}) do
    out[#out + 1] = { text = "I have your " .. thing .. ".",
                      effects = { { var = "mod.my-pack.brought", add = 1 } } }
  end
  return out
end)
```

- `starspeed.answers(name, fn)` is for the main chunk, and `name` begins with `mod.<id>.`, as an action's does. `from`
  may be `name:argument`.
- `ask` has `name`, `arg`, `state`, `graph`, `species` (0 for [a conversation of a name](#a-conversation-of-a-name)) and
  `talk` (that name, or empty).
- Each answer is a table: `text` (needed; `{name}` in it is filled), `target`, `effects` and `actions`, written as the
  graph's are. The line's own `effects` and `actions` are done first, and its `target` is for the answers that give none.
- The line's `when` is looked at first: the script is asked only while it holds. It is asked each time the lines are
  made: as the state is entered, and as a page put over the talk is left. Have it only read: what it changes may be
  changed more than once.
- An answer whose target is no state is left out, and the error output says so. A function that fails, or gives
  something else, switches its mod off like any other error.
- A room's strip, the plain talk page and a talk layout with `captions` show as many answers as there are. A
  translator's panel shows as many as its layout has places (`choices`, up to 90); the error output tells of more.

Keep a line or a button that is always there, for when the script gives nothing.

A function that answers, and one that handles an action (`starspeed.action`), may use the calls of the room the talk is
shown in, where its own script registered that room: `r.caption`, `r.say_background`, an object's `set_state` and the
like, with the `r` the room was given. It cannot wait: `r.say`, `r.wait`, `r.choice` and `r.talk` raise an error there,
which switches the script off. Start a thread with `r.thread` for what takes time. `r.leave` and `r.go_to` leave the
room at the end of the tick, and a talk shown in it ends with it; a talk on its own page over the room ends first.
A room's script runs such an action itself with [`r.action`](rooms.md#the-game).

```lua
local stall
starspeed.room("stall", { talks = { pell = { by = "pell", talk = "pell" } } }, function(r) stall = r end)
starspeed.action("mod.my-pack.ring", function()
  stall.caption{text = "A bell rings below."}
  return { handled = true, follow_up = "" }
end)
```

### Conditions and effects

A condition is `{"var": "<name>", "op": "<op>", "value": n}`: `var` names the variable, and `op` is one of `==`, `!=`,
`<`, `<=`, `>` and `>=`. `other` (a second variable's name) in place of `value` compares with that variable. `mask` (a
number) ANDs the variable with it first. A `when` holds if all its conditions do. A variable that nobody has set is 0.

An effect is `{"var": "<name>", ...}` with `var` naming the variable and one of `set` (it becomes the number),
`add` (the number is added; a negative number takes away), `copy` (it becomes the value of the variable named) or
`clamp` (`[low, high]`: it is held between them). If more than one is given, the first in that order is used.

A variable holds a whole number or a [text](README.md#variables-that-hold-text), one or the other. A text is
written as a JSON string:

- `{"var": "story.rival", "op": "==", "value": "Corvane"}` holds while the variable's text is `Corvane` (`!=`: while
  it is not). The whole text is compared, letter for letter (`corvane` is another text). A variable that holds no text
  (a number, or nothing) has the empty text `""` here. A text is compared with `==` and `!=` alone: `<`, `<=`, `>`,
  `>=` and a `mask` with a text are refused as the graph is read. `other` compares numbers only, and a condition of
  `other` with a text `value` is refused (the text would be passed over).
- `{"var": "story.rival", "set": "Corvane"}` makes the variable hold the text (its number goes). `"set": "12"` is the
  text `12`, not the number. A variable the program keeps as a number (`species.*`, `system.*`, `room.*`, `score.*`
  and the others [listed](README.md#variables-that-hold-text)) cannot be set to a text: the graph is refused.
- `copy` copies what the other variable holds: a text as a text, a number as a number.
- `add`, `clamp` and a `set` of a number make the variable a number (its text goes).

Where a number is wanted (a condition with a number, `add`, `clamp`, `other`, `node_var`, `entry_var`, `music_var`,
`figures`, `derived`, `insert_species`), a variable that holds text reads 0, as one nobody set: `starspeed-pack check`
tells of such a use (below). A text in a graph is UTF-8 of at most 4000 letters and 16000 bytes; a text an effect
would set past the [ceilings](README.md#variables-that-hold-text) of all the variables' texts together is not set, and
the error output says so.

The words show a variable's text or number through [`inserts`](#a-variable-in-the-words), a species' name through
`insert_species` (its `%s`) and a number through `figures`.

### Actions

An action is a name, or `name:argument`, given in `actions`. It runs when it is listed: as the state is entered, or when
the choice is taken. The ones every pack on the program's own rules has:

| Action | What it does |
|---|---|
| `trade` | opens the trade page at the prices of the speaker's species (its row of `prices.json`); a game without `trade`, or a species that trades nothing, opens none |
| `trade_special:<table>` | the same with the row `<table>` of [`talk_prices.json`](packs.md#the-games-own-data-files) |
| `signal_colony_ship` | opens the ending |
| `scene3d:<name>` | plays the [3D scene](scenes-3d.md) `<name>` over the conversation, with no arguments; the conversation goes on where it was as the scene ends. Run by the opening (`on_start`, `init`, the first state's actions) it plays as the conversation opens; run by the last choice, the conversation ends as the scene does, in what it would have ended in. Several play one after another, in the order asked |
| `scene3d_after:<name>` | plays the 3D scene `<name>` when the conversation has been talked to its end, before what it ends in: a page of its own an action handed it (the trading page, the ending), or else whatever the game's flow opens then (the flow is asked once the scene has ended); the last one asked in a conversation is the one played |
| `room:<name>`, `room:<name>:<entry>` | enters the [room](rooms.md#entering-a-room) `<name>` over the conversation, by its entry `<entry>` where one is given; the conversation goes on where it was as the room is left. From a talk a room shows, it opens [over that room](rooms.md#a-room-over-a-room) |
| `room_state:<what>` | changes the room the conversation is shown in (in it, or on its own page over it): sets a variable of the room's (`room_state:<name>=<n>`, the game's `room.<room>.<name>`), or puts an object in a state, shows or hides it, puts it at a place, walks an actor or turns it: see [a room's state from a talk](rooms.md#a-rooms-state-from-a-talk) |

The original games' own actions are there too (`gift:`, `gift_components:`, `gift_resources`, `event:`, `settle:`,
`species_events`, `ship_renew`, `ship_remove_four`, `ship_restore:`, `ship_take:`, `ship_strip:`, `abandon_system:`,
`mark_system:`, `reshuffle_prices:`, `draw:rand.N`, `clamp_standings` and others): they work on the original
ships, records and story, and a pack does not need them. A script adds actions named `mod.<id>.<name>` (see
[the modding guide](../README.md#overriding-rules)); a game with `own_rules = true` has only what its module and
script give, and `scene3d:`, `scene3d_after:`, `room:` and `room_state:`, which every game has where its module and
script take no action of those names. An action that nothing handles is written once on the error output, and does
nothing.

## The variables

A condition may read any name; an effect may set any name. The variables are the player's, so they are saved with the
game and a conversation sees what an earlier one set. What the program sets itself:

| Variable | What it is |
|---|---|
| `species.<N>.<field>` | a field of species N's record: `met` is set to 1 whenever a conversation with N ends; the others are the game's. A pack with no `rules/species_fields.json` has the original games' (`standing`, `treaty`, `met`, `stage`, `contacts`, `encounters`, `fights_0` to `fights_2`); one with that file has the fields it declares (see [the species' fields](packs.md#species-and-their-fields)). `standing` is held to its range as a talk opens and ends. `treaty` is the flag the translator's FIGHT button reads |
| `talk.<name>.met` | set to 1 whenever [the conversation of a name](#a-conversation-of-a-name) ends |
| `talk.with`, `talk.with.name` | texts: who the conversation is with, while it is open (see [one conversation for several](#one-conversation-for-several)) |
| `trade.deals` | how many deals the player has made on the trade page, with anyone, in the whole game |
| `talk.on_journey` | 1 while the conversation is with a fleet hailed on a journey (the ship is at no system) |
| `panels_broken` | how many places of the engine room are broken |

`world_inputs` asks for more as the conversation opens: `systems.free.A+B` (how many systems of species A or B
have their contact flag clear), `species_color.N`, `ship.away` (1 if the ship is anywhere but the first system),
`rand.M` (a draw from 0 to M less 1, one draw for the conversation), `score.gain`, `system.row`, `ship.parts`,
`ship.kept`, `ship.cleared`, `system.is_named:NAME`, `system.visit_mark` and `systems.met`. A game's own rules may
add names.

A condition on what the player has done is a variable too: let a state's `on_enter` or a choice's `effects`
set `"var": "trade.promised", "set": 1`, and test it later. To make an ending earned by trading, make the last choice a
`list` line that holds only after some deals:

    {"text": 2, "when": [{"var": "trade.deals", "op": ">=", "value": 3}],
     "target": "$end", "actions": ["signal_colony_ship"]}

## The worked example

`packs/examples/small-trade/dialog/wickers.json` above, with the words of `words/wickers.json` (labels 0 to 6: "Why
the lamps?", "Is there room for one more ship?", "Take the berth.", "Not yet.", "Trade", "Leave", "Go on").

- Opening: Ila has not been met (`species.3.met` is 0), so the state is `first`: node 0, one button, "Go on", and any
  option continues to `hub`. After the conversation ends once, `met` is 1 and it opens at `hub`.
- `hub` is node 1 ("Ila keeps the lamp house..."). `remember` makes it what `$previous` returns to. Its `list`
  gives the two left-hand lines, texts 0 and 1, which lead to `lamps` and `berth`. Its `choices` are the node's two
  buttons, "Trade" (runs `trade`, then comes back to `hub`) and "Leave" (`$end`).
- `lamps` is node 2: read, then any option goes `$previous`, back to `hub`.
- `berth` is node 3, with no buttons of its own. Its lines, texts 2 and 3: "Take the berth." runs
  `signal_colony_ship` (the ending) and ends; "Not yet." goes back to `hub`.

## What `check` says

`starspeed-pack check` reads each graph with the game's own reader, so a key of the wrong kind, a missing `bin` or
`start`, a state with nothing to do, or a target that is not a state is told with the file and the state. It also says
which states no start rule, choice, line, branch or `continue` can reach. It does not judge a variable's name: a
misspelt one reads 0. It tells of a variable used as a text in one place and as a number in another, across all the
game's conversations, naming both places: a variable a conversation compares with a text, or sets to one, holds text
everywhere; one the program keeps ([listed](README.md#variables-that-hold-text): `species.*`, `system.*`, `room.*`,
`score.*`, `chart.selected`, `status.congratulated`, ...) holds a number; a `copy` makes its two variables of one
kind. What a script sets is not seen by the check. It warns of a `{name}` in the words or in a speaker's name that
`inserts` does not have, of a `speaker` with no name in `speakers` or that a room showing the talk has no object of,
and of a state that has nothing but a script's answers and lines with conditions. Each graph's `bin` and nodes are
read by the game as it starts, and a word file with a choice the layout has no place for stops it (see [the
words](dialogue.md)).
