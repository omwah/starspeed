# Rooms

Experimental: a later version may change any of this. A mod that uses it says `experimental = true` in its
`mod.toml` (a pack's own script always does). A pack with rooms says `format = 4` in its `game.toml`
([pack formats](packs.md#which-starspeed-a-pack-needs)); the words, choices and talks of rooms came later under the same
format: they are a script's calls, options and an event, and the names of two boxes. A starspeed from before them
switches the script off as it loads where its main chunk uses them (a room's `talks` in `starspeed.room`'s options,
`on("room_choice", ...)`), saying so in its log; otherwise it refuses the calls as they are made (an error that ends
the room); it leaves the boxes alone.

A room is a picture the player points into: a backdrop, and objects over it that a script runs. An object is a
[sprite](sprites.md) at a place, played in named states (a lamp wheel idle, spinning, paying out), or a hotspot, an
area drawn as nothing (a door, a plate of words). The pointer over an object shows its name; a click on it runs its
handler, a function of the script's that may wait (a wheel spun for two seconds, then stopped). The keys and a pad go
from one object to the next and act on it, so a room is played without a mouse too. Objects speak: their words stand
in a box over them while they talk, a choice's answers come up in a strip at the bottom of the room, and a talk of the
game's is shown the same way, said by an object of the room.

A room is

- a **function** of a script's, registered with `starspeed.room`, which runs as a [thread](README.md#threads) as the
  room is entered, and the **handlers** it gives the room's objects (`on_click`), which run as threads as the player
  clicks them;
- and, as it likes, a **set file**, `rooms/<name>.json`, with the room's space, its backdrop and the objects it starts
  with, which can be read and judged without running anything.

It is shown on a screen of its own, `room.<name>`, over the screen it was entered from, which waits under it as under
a page and comes back as the room is left. There is no one walking in a room: the player points (a room with a captain
who walks, and saving in a room, are to come).

This page goes from an example to the reference: [a first room](#a-first-room), [registering](#registering-a-room)
and [entering](#entering-a-room) one, [the set file](#the-set-file), [the room's function](#the-rooms-function),
[words and choices](#words-and-choices), [talks in a room](#talks-in-a-room), [pointing, keys and a
pad](#pointing-keys-and-a-pad), [leaving and errors](#leaving-and-errors), [time, numbers and
saving](#time-numbers-and-saving), [drawing](#drawing), [checking](#checking-rooms) and the [technical
ceilings](#technical-ceilings).

## A first room

The example pack [`packs/examples/small-trade`](../../../packs/examples/small-trade/README.md) has one, `lamp_wheel`:
the lamp wheel, a wager machine in the back room of Pell's stall at Quay. Pell's talk offers it ("Try the lamp
wheel."), the line's action `room:lamp_wheel` enters it, and its door (or Escape) leads back to the talk.

The set, `rooms/lamp_wheel.json`: the room's space (the game's screens are laid out in 640 by 360), its backdrop, two
hotspots and the wheel, a sprite of four states:

```json
{
  "format": 1,
  "space": [640, 360],
  "backdrop": "lamp_hall",
  "seed": 7,
  "objects": [
    {"id": "door", "name": "The door to the quay", "area": {"box": [36, 92, 104, 190]}},
    {"id": "rules", "name": "The wheel's rules", "area": {"box": [186, 106, 98, 58]}},
    {"id": "wheel", "name": "The lamp wheel", "sprite": "lamp_wheel", "at": [320, 296],
     "states": {
       "idle": {"tag": "idle"},
       "spin": {"tag": "spin"},
       "win": {"tag": "win", "next": "idle"},
       "lose": {"tag": "lose", "next": "idle"}
     },
     "state": "idle"}
  ]
}
```

The sprite, `sprites/lamp_wheel.json` and its sheet, has the tags `idle` (its lamps chase, for ever), `spin` (the
reels turn, the lever down, for ever), `win` (three lamps, its lights flashing six times, firing `chime`) and `lose`
(the reels stopped on no match, once). The script, `scripts/wheel.lua` (the pack's `script`), shortened:

```lua
local ss = starspeed

ss.room("lamp_wheel", function(r, args)
  local wheel, rules, door = r.object("wheel"), r.object("rules"), r.object("door")

  function wheel:on_click()
    repeat
      -- (The pull is settled, and kept, before the reels are shown turning: leaving in the middle
      -- of the spin changes nothing.)
      local win = r.random(100) < 30
      ss.vars.add("wheel_pulls", 1)
      if win then ss.vars.add("wheel_wins", 1) end
      self:set_state("spin")
      r.wait(105)                      -- a second and a half of the reels turning
      self:set_state(win and "win" or "lose")
      r.say({ by = self, text = win and "Three lamps!" or "No match." })  -- over the wheel
      if self:state() ~= "idle" then self:wait_tag() end                -- until its lights are done
      local again = r.choice({ by = self, words = "Another pull?", default = 2,
                               answers = { "Pull again.", "Leave the wheel be." } }) == 1
    until not again
  end

  function wheel:on_frame(name)
    if name == "chime" then r.sound("effect.trade.deal") end
  end

  function rules:on_click()
    r.caption({ text = "A token a pull; three lamps pay three.", x = 320, y = 322, align = "centre", ticks = 280 })
  end

  function door:on_click() r.leave() end
end)
```

The whole file also counts the tokens left (five to start, kept in the game's variables `mod.small-trade.wheel_pulls`
and `mod.small-trade.wheel_wins`), shows them, and offers another pull only while there are tokens. To check it, and
to play the recording that enters the room, pulls the wheel, skips its first words, pulls again from its offer, leaves
it be and reads its rules with the keys:

```
starspeed-pack check packs/examples/small-trade
starspeed --data packs/examples/small-trade --replay packs/examples/small-trade/recordings/wheel.input --shot room.png
```

## Registering a room

A room is registered in the main chunk of a script (or a file it requires as it loads), with its options and its
function:

```lua
starspeed.room("lamp_wheel", { music = "keep", leave = "key", on_leave = function(r, args) end },
  function(r, args) ... end)
```

`room(name, opts, fn)` is called in the main script only (`opts` may be left out: `room(name, fn)`). `name` is 1 to 24
lower case letters, digits and `_`, starting with a letter; no two rooms of the game's scripts share one.

| Option | Meaning | Default |
|---|---|---|
| `set` | the name of its set file in `rooms/`, or `false`: it has none, and makes its objects itself (`r.object{...}`) | the room's name |
| `music` | the tune as it is entered: `"keep"` (what plays goes on), `"silence"`, or a cue of `cues.json` | `"keep"` |
| `music_after` | the tune as it is left, however it is left: `"keep"` or `"stop"` | `"keep"` |
| `seed` | the room's own random numbers' seed, 0 to 2147483647 (with the set file's `seed`) | 1 |
| `leave` | `"key"`: the leave key (Escape, a pad's East) leaves the room, at any time; `"script"`: only `r.leave` does. With `"script"`, a room that never calls `r.leave` (or whose script stops before it does) gives the player no way out but closing the program: give such a room a door, an object whose `on_click` calls `r.leave`, as small-trade's has, and leave it reachable at every moment | `"key"` |
| `on_leave` | `function(r, args)`, run once as the room is left (by the player or by `r.leave`; not where an error ended it). It cannot wait | none |
| `talks` | the talks of the game's the room shows, by name (as `id`s are named): each `{by = id, species = n}`, the object of the room that says the talk's words and the species whose conversation it is (0 to 255): see [talks in a room](#talks-in-a-room) | none |

A room whose set file is missing (and that does not say `set = false`) is not entered: the error stream says why.

## Entering a room

- A conversation's action `room:<name>` (in a [graph](dialogue-graph.md#actions)'s `actions`, as small-trade's Pell has
  it) enters the room over the talk; the talk goes on where it was as the room is left. Where a layer of the game's
  takes the action itself (a script's `talk.action` rule), it is not taken for a room.
- `starspeed.room_open(name, args)` asks for it as a [request](README.md#what-a-handler-may-ask-for): at the next safe
  point (over the star chart, the page of a system or a cockpit with no fight on), never over a fight.

Either way the room's function is given `args`, a copy of a table of plain values (none: an empty table). A room takes
no request itself: what its script asks to be opened waits until it is left. The events `room_entered{name}` (as its
screen first runs, before its function), `room_clicked{room, object}` (as the player clicks an object or acts on it
with the keys, before its `on_click`), `room_choice{room, choice, answer}` (as an answer of `r.choice` is taken, before
the script goes on with it) and `room_left{name}` (however it is left) are [told](README.md#rooms).

## The set file

`rooms/<name>.json`:

| Key | Meaning | Default |
|---|---|---|
| `format` | 1 | needed |
| `space`, `shape` | the space the room is laid out in, two whole numbers across and down (16 to 4096), and its pixels' shape (`"tall"` or `"square"`), as a [sequence's](../schemas/sequence.schema.json); the pointer is told in it, and the game fits it to the window | the backdrop's size, or else 320 by 200 |
| `backdrop` | a picture of `pictures/` drawn behind everything, from the top left corner | none |
| `colour` | the palette entry under everything | 0 |
| `seed` | the room's own random numbers' seed, with the script's | 1 |
| `objects` | the objects the room starts with, below | none |

An object:

| Key | Meaning | Default |
|---|---|---|
| `id` | its name, which the script finds it by (`r.object("wheel")`): 1 to 24 lower case letters, digits and `_`, starting with a letter; no two of a room's share one | needed |
| `name` | the words a pointer over it shows. An object without a name is not pointed at: it is scenery | none |
| `sprite` | a sprite of `sprites/` it is drawn as (its `.json`, or its `.ase`: see [sprites](sprites.md)). Without one, the object is a **hotspot**: an area drawn as nothing, which needs `area` and `name` | none |
| `at` | where the sprite's origin is put, in the room's units; an `area` is measured from it | `[0, 0]` |
| `layer` | objects are drawn in the order of their layers, then of their places' down (`at`'s second number, so that what stands lower is drawn over what stands higher), then as listed; a pointer finds the one drawn last first | 0 |
| `shown` | `false`: hidden, drawn as nothing and not pointed at, until the script shows it | `true` |
| `states` | the object's states by name (as `id`s are named; at most 256): each `{"tag": t, "next": s}`, the tag its sprite plays in it and the state it goes to as that tag ends (a tag that plays for ever never ends; without `next` the object stays, holding the tag's last frame) | one state, `idle`, playing `tag` |
| `state` | with `states`: the one it starts in | `"idle"` |
| `tag` | without `states`: the tag its one state plays | `"idle"` |
| `area` | where a pointer finds it, from `at`: `{"box": [x, y, width, height]}`, or `{"poly": [[x, y], ...]}` (3 to 256 corners, in order; a point is in it by the crossings of a line from it, so a polygon may be concave) | the frame its sprite shows, as the sprite's `hit` says: the frame's whole cut (`"box"`), or its pixels that are not clear (`"pixels"`) |

The file is refused, naming the place, for anything it does not know or that is out of range, two objects of one id, a
hotspot without an area or a name, `states` and `tag` both, a state's `next` that is no state of the object's, and a
`state` that is none. As the room is entered, each object's sprite is read and must have the tags its states play: one
that cannot be had stops the room from being entered, and the error stream says why. The schema is
[`room.schema.json`](../schemas/room.schema.json).

## The room's function

`fn(r, args)` runs as the room is entered, on its first tick, and is run on each time what it waits for has come. Each
call of `r` takes effect at the tick it is made in, in the order made; time goes by only at a wait. It blocks while it
runs: the player's pointer and keys do nothing but leave until it returns, so a room's function sets its objects up
and gives them their handlers, and returns (it may wait first, for a short opening).

### The objects

| Call | What it does |
|---|---|
| `r.object(id)` | the handle of the object of that id: the same table each time, which the script's handlers are put on |
| `r.object{id = ..., ...}` | makes an object, with the keys of an object of the set file, and answers its handle |
| `o:set_state(name)` | puts it in a state: its tag from its first frame (an error where it has no such state) |
| `o:state()` | the state it is in |
| `o:play(tag)` | plays a tag of its sprite from its first frame, the state staying as it is |
| `o:wait_tag()` | waits until the tag it plays now ends (or another is played over it): a tag that plays for ever is waited on for ever |
| `o:show()`, `o:hide()`, `o:shown()` | a hidden object is drawn as nothing and not pointed at |
| `o:place(x, y)`, `o:at()` | puts it at a place (whole units); gives its place |
| `o:set_name(words)`, `o:name()` | the words a pointer over it shows; `nil`: none, and it is not pointed at |
| `o.id` | its id |

The handlers are functions the script puts on a handle:

| Handler | When it runs |
|---|---|
| `function o:on_click()` | as the player clicks the object, or chooses it with the keys and acts on it. It runs as a thread that blocks: the room takes no other click, key or pad button but the leave key until it has returned (only one handler that blocks runs at a time) |
| `function o:on_frame(name)` | as a frame of its sprite comes up that fires `name` (the sprite's [`events`](sprites.md#tags)): as a tag begins on it, and each time it comes round again. A plain call: it cannot wait |

An object with no handle made (`r.object`) has no handlers: a click on it is told (`room_clicked`) and does nothing
else.

### Time and threads

| Call | What it does |
|---|---|
| `r.wait(ticks)` | waits `ticks` ticks of the game's clock (70 a second; 1 or more): the thread goes on at exactly the tick it was called in plus `ticks` |
| `r.tick()` | the room's tick, from 0 as it is entered |
| `r.thread(fn)` | starts `fn(r)` as a thread that blocks nothing (a lamp that flickers now and then, a clock): it runs in this tick, after the thread that started it, and waits as any does. It is dropped as the room is left |
| `r.leave()` | leaves the room at the end of this tick (its `on_leave` runs); the thread that asks goes no further |
| `r.random(n)` | a whole number from 0 to `n - 1` (`n` from 1 to 32767), from the room's own numbers |
| `r.space()` | the room's space, across and down |

A wait inside `pcall` or `xpcall` works. `starspeed.random` and `random15` raise an error inside a room: the game's
numbers are never drawn by a room.

### Over the picture, and sounds

| Call | What it does |
|---|---|
| `r.caption{text, x, y, colour, align, ticks}` | words at (`x`, `y`) of the room's space (the top of their letters), in the game's font; `colour` a palette entry (255 by default; 240 to 255 are the toolkit's colours); `align` `"left"`, `"centre"` or `"right"` of `x`; `ticks` how long they stay (0, the default: until cleared). It answers its number, which no other caption of the room is given |
| `r.clear(number)`, `r.clear()` | takes one caption away, or all of them |
| `r.sound(cue)` | starts a sound of `cues.json`, and answers its number, which no other sound of the room is given (a name the game has no sound of plays nothing, and the log says so once) |
| `r.stop_sound(number, ticks)` | stops it, fading over `ticks` (0: at once) |
| `r.music(cue)` | plays a tune; `"stop"` ends the tune playing |

Every sound the room started and has not stopped is stopped as it is left, however it is left. The tune follows
`music_after`.

### The game

`starspeed.vars` and `starspeed.store` work in a room as in a handler: what they write is the game's at once, saved with
it and the same in a replay. Requests (`screen.open`, `talk.open`, `play_scene3d`, `room_open`...) wait until the room
is left. Every call checks what it is given and raises an error naming the call where something is wrong (an object the
room has not, a state or a tag its sprite has not, a key a call does not take); `r:wait(5)` (with a colon) is refused
with words that say to write `r.wait`.

## Words and choices

| Call | What it does |
|---|---|
| `r.say{text, by, at, speaker, ticks, tag, colour, box}` | puts `text` in a box over the object `by` (its handle or its id), or over the place `at = {x, y}` of the room: one of the two is needed. The words stay `ticks` ticks (by default 70, and 4 for each letter that is not a space, at most 1400), and the function waits for them to go: it gives back `true` where the player skipped them with the speech-skip key, `false` where they ran their time. Meanwhile the object plays its sprite's tag `tag` (by default `talk`, where its sprite has one; `false`: none) for as long as its letters take (the same count), and then its state's tag again, from its start (where the script has put it in a state or played a tag meanwhile, it is left as it is). `speaker`, a name over the words; `colour`, the words' palette entry; `box`, a box's keys over the room's (below) |
| `r.say_background{text, by, at, speaker, ticks, colour, box}` | the same, and the function goes on at once: the words stay their time (the speech-skip key does not end them) and the object does not talk. It gives back their number. An `on_frame` or an `on_leave` may say words so |
| `r.unsay(number)`, `r.unsay()` | takes those words away (a function waiting on them goes on, as if they had run their time), or all of them |
| `r.choice{answers, default, timeout, name, words, by, at, speaker, box}` | puts the answers up in the strip at the bottom of the room and waits for one: it gives back the answer's number in the list (from 1). `answers`, a list of words, or of `{text = ..., shown = true or false}` (an answer not shown is not offered: the numbers are still the list's); `default`, needed, the number of an answer that is shown: chosen as the choice comes up, taken by its `timeout` (ticks; 0, the default: none) and, in a room registered with `leave = "script"`, by the leave key; `name`, the choice's name in `room_choice` (as `id`s are named; none: its number among the choices the room's script has put up, from 1; a talk's offers are not counted); `words`, a question said while the choice is up (with `by`, `at` and `speaker` as for `r.say`, the object talking as its letters take), taken away with it; `box`, the keys of an answers box over the strip |

New words of an object take the place of the words it says. The words, the answers and the question are text the
script builds as it likes: `("%d tokens left"):format(n)`, of 1 to 4000 letters and 16000 bytes each (an empty one,
or a longer one, is refused before it is copied, with an error naming the call and the ceiling); all the words said
up at once come to 1 MiB at the most, and so do a choice's answers. `r.say` and `r.choice` wait, so they are for a thread (the
room's function, an `on_click` or what `r.thread` starts), not for an `on_frame` or an `on_leave`; `r.choice` and
`r.talk` are for a thread that blocks (the room's function or an `on_click`): a thread that blocks nothing cannot put
up a choice the player must answer.

**The speech-skip key** is the act key (a click, Return, Space or a pad's South, `room.act`): while a handler that
blocks runs, it ends the words that the thread blocking waits on (`r.say`'s), and only those. Words a thread that
blocks nothing waits on, words in the background and a question run their time. While words have more than one page
(more than four lines), Left and Right turn their pages while a handler blocks; while none does, Left and Right go
through the room's objects, and words in the background show their first page only: keep such words to four lines,
or say them from a handler that blocks.

**At a choice** the strip takes the keys: the pointer over an answer chooses it and a click takes it, the wheel goes
three answers a notch, Up and Down, Tab (with Shift: back) and a pad's shoulders go through them (Tab and the
shoulders round from the last to the first), and Return, Space or a pad's South takes the one chosen. The leave key
leaves the room as at any time (in a room that it does not leave, it takes the default). Nothing else of the room is
pointed at meanwhile.

**The boxes.** The words are in the default talk page's words box: a panel with a frame, the speaker's name on its
first line where there is one, as wide as the longest line needs and at most two fifths of the room (or its `w`), and
as tall as four lines at most (more are paged). It stands over the place the object says its words from, its foot a
little above it, and is kept inside the room: the point `head` of the frame its sprite shows, where its sprite has
one; else the middle of the top of its area (or of its frame). The answers are the talk page's answer buttons, one to
a row, along the bottom of the room less its margins, four rows at most (more scroll). Both are laid out from the
default talk page's measures for the game's body font, in the toolkit's colours. A pack lays them out otherwise in
[`layouts/boxes.json`](layouts-boxes.md): a box called `speech` (of the kind `words`) lies over the words' box, key by
key, and one called `strip` (of the kind `answers`) over the strip; a call's `box` (a table of a box's keys, or the
name of a box of that file of its kind) lies over those. A words box's `x` and `y` put the box there rather than over
its speaker, and its `w` is the widest it grows.

## Talks in a room

A talk of the game's (a [conversation](dialogue-graph.md): its states, its words and its actions) can be shown in a
room, said by an object of it. The room names its talks as it is registered, and its script asks for one with
`r.talk`:

```lua
ss.room("stall", { talks = { pell = { by = "pell", species = 2 } } }, function(r, args)
  local pell = r.object("pell")
  function pell:on_click()
    r.talk("pell")        -- waits until the talk has ended
    r.say({ by = pell, text = "Come again." })
  end
end)
```

`r.talk(name)` runs the conversation of that species at the system the ship is at, as a script's `talk.open` would,
and waits until it has ended. The talk goes on as on its own page: its states, conditions, effects and actions are the
same, and so are the events it tells (`talk_opened`, `talk_said`, `talk_chose`, `talk_action`, `talk_closed`). What
differs is where it is shown:

- each node's words are said over the object `by`, the speaker's name over them, the object talking (its `talk` tag)
  as long as their letters take; they stay until an offer is taken;
- the node's offers (its list, then its buttons; one CONTINUE where it has none) are in the strip, taken as a choice's
  answers are (no default: the leave key leaves the room, or does nothing where the room is left by its script alone);
- a page an action opens (the trade page, a 3D scene) opens over the room, and the talk goes on as it is left; a talk
  that ends in a page of its own ends, and its page opens over the room;
- the room's tune goes on: the talk plays none of its own.

The player may ask for **talks as menus** (Settings, Display, Talks as menus: `talks_as_menus = true` under `[video]`
in the settings file, off by default, the line offered only by a game with rooms): a room's talk is then shown on its
own page (the translator, or the plain talk page) over the room, with the speaker its conversation gives, and the
room's script goes on as the room comes back.

A room opens no talk over another: `r.talk` in a room entered from a talk (as small-trade's lamp wheel is, by Pell's
action `room:lamp_wheel`) ends the room with an error that says so; enter such a room by `starspeed.room_open` instead.
Likewise a talk a room shows, in the room or on its own page, enters no room (the error stream says so, and the talk
goes on): rooms do not nest. Nothing is saved while a room is in the stack, from the room, its talk or a page either
opens over it (the trade page): the save key is answered as on any screen that is no place to save. `r.talk` raises an error for a talk the room was not registered with or an
object it has not; a species with no conversation in the cluster ends the room with an error.

## Pointing, keys and a pad

| Input | What it does |
|---|---|
| the pointer | points at the object under it (the topmost, by its area or its sprite's pixels): its name shows over it. What is under it is found again at every tick, so an object that moves under a still pointer, shows, hides or changes its frame is pointed at or let go as it does, and as a handler that blocks ends |
| a click (`room.act`, `mouse:left`) | acts on the object under the pointer: its `on_click` runs. A click on nothing does nothing |
| Tab, the arrows, a pad's shoulders (`room.next`, `room.previous`, `ui.*`) | point at the next object, or the one before (Shift-Tab, Left, Up, the left shoulder), in the order of their middles from left to right, then from top to bottom, round from the last to the first; a frame of the toolkit's highlight colour is drawn about it |
| Return, Space, a pad's South (`room.act`) | acts on the object pointed at; with none, points at the first |
| Escape, a pad's East (`room.leave`) | leaves the room, whatever runs (unless it was registered with `leave = "script"`) |

While a handler that blocks runs (the room's function, or an `on_click`), nothing is pointed at, no name is shown and
no click, key or button but the leave key, the speech-skip key and a choice's keys ([above](#words-and-choices)) does
anything. The actions can be changed in the settings file
([controls](../../controls.md#actions)); the Keys pages of the Settings have no page of them yet.

## Leaving and errors

The room is left by the leave key, by `r.leave`, or by an error. Left by the player or by `r.leave`, every thread of
the room's is dropped where it waits, a talk shown in it ends where it is (it tells `talk_left`, then ends as a talk
does: the species met, its standings held, `talk_closed`), and `on_leave` runs once. What a handler wrote before was written to the game at
once: a handler that writes what it decides in one go, before it shows it (as the lamp wheel settles a pull before the
reels turn), leaves nothing half done where the player leaves in the middle of it.

An error in the room's function, a handler or `on_leave`, or a technical ceiling one reaches (ten million instructions
run by all of the room's threads and handlers together in one tick, the mod's 64 MiB, the sounds asked for or the
names its frames fire in one tick: see [below](#technical-ceilings)), ends the room: the log says why, with the file and
the line; `on_leave` does not run; the mod stays on. The instructions of a tick are counted for the room as a whole, so
that however many threads it runs a tick always ends, and the leave key is always read at the next.

## Time, numbers and saving

Everything in a room goes by the game's clock, 70 ticks a second: the sprites' frames, the waits, the captions, the
words said and a choice's timeout. The
pointer is told in the room's units, never in the window's pixels, so a recording plays the same at any window size,
and nothing reads the wall clock. A room's own numbers (`r.random`) are seeded, as it is entered, from its script's
`seed`, its set file's and the number of times the game has entered it (the game's variable `room.<name>.entered`,
kept with the game): the same in a replay, and others at each entry. Nothing of the game's own numbers is drawn.

A room is never saved: the game's save keys are those of the star chart and a system's page, and a room is neither
(nor is a page over a room: no save is taken while a room is in the stack). A
game begun or loaded drops a room that is up, with its threads. What its script wrote to the game's variables and
store is in any save made after. (Saving inside a room, where no handler blocks, is to come.)

## Drawing

A room is drawn as every page is, through the renderer's calls: the colour under everything, the backdrop, the objects
in their order (their sprites' frames, with their layers; see [sprites](sprites.md#drawing)), the captions, the words
said in their boxes (in the order said), the strip of a choice, and over the object pointed at its name in a panel of
the toolkit's colours (and a frame about it where the keys chose it). The
software and the GPU pictures are the same. The palette is the backdrop's (or, with none, that of the first object's
sprite that has one), with the toolkit's colours in entries 240 to 255: draw a room's pictures in entries below 240.

## Checking rooms

`starspeed-pack check` reads every set file of `rooms/` (the pack's and its bundled mods') as the game reads it and
judges it against the pack: its backdrop is a picture the pack has (a warning where the room says a space of another
size), each object's sprite is one it has, with every tag its states play, and an object wholly off the room's space is
a warning. With the game's scripts loaded as the launcher loads them, it refuses a room registered with a set file that
is not there and a conversation action that names a room no script registers, and warns of a set file no room is
entered with. A pack with rooms (a set file, or a room its scripts register) that does not say `format = 4` is a fault.
A sprite that only a room's set file names is not one "no one shows". A room's `talks` are judged: a talk of a species
the game's list of conversations has none of is a fault, and one said by an object its set file has not is a warning
(its script may make it with `r.object` first). A box `speech` of `layouts/boxes.json` that is not a words box, or
`strip` that is not an answers box, is a fault: the game would leave it out. What a call is given (an object, a tag,
an answer, a default) is checked as it is called, and raises an error naming the call.

The walk (`--walk`) does not enter rooms yet, and there is no `--room` to try one alone yet (nor its `--answers`,
which a 3D scene's choices have): play a recording that enters one and answers its choices with the keys or the
pointer, as small-trade's `recordings/wheel.input` does, and write its picture with `--shot`.

For an editor, [`docs/modding/lua/starspeed.lua`](../lua/starspeed.lua) gives the room calls' arguments as annotations
of the Lua language server (LuaLS).

## Technical ceilings

There is no limit to how long a room is played, how many times it is entered, or how many objects, states or captions
it has but these, kept only so that a damaged or hostile file or script cannot run the program out of memory or out of
its numbers' range; each is said as such where it is met:

| Technical ceiling | Value |
|---|---|
| a set file's size | 16 MiB |
| objects and lists inside each other in a set file | 256 deep |
| objects of a room at once | 4096 (those of its set file, and those its script makes) |
| states of one object | 256 |
| corners of one area | 256 |
| a place, each way | 65536 units either way |
| the letters of an object's name, of a caption, of words said and of an answer (characters of UTF-8, not bytes) | 4000, and 16000 bytes (four a letter): a longer text is refused before it is copied |
| words said up at once | 4096 |
| the bytes of all the words said up at once (their texts and speakers' names) | 1 MiB |
| answers of one choice | 4096 |
| the bytes of one choice's answers all together | 1 MiB |
| captions up at once | 4096 |
| sounds that loop playing at once | 4096 |
| sounds started or stopped and tunes asked for in one tick (`r.sound`, `r.stop_sound`, `r.music`) | 4096: the call past it raises an error |
| names the objects' frames fire in one tick | 65536: a tag played past it (`o:set_state`, `o:play`) raises an error, and names fired by the frames as the sprites play on are dropped and end the room |
| threads of a room at once | 4096 |
| the ticks of one wait or one caption | 2147483647 |
| the instructions run in one tick of the room, by all its threads, handlers and `on_leave` together | ten million (the sandbox's limit of one call) |
| the memory of the script | 64 MiB (the sandbox's, shared with its handlers) |
