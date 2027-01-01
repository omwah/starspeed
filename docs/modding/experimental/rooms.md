# Rooms

Experimental: a later version may change any of this. A mod that uses it says `experimental = true` in its `mod.toml`
(a pack's own script always does). A pack with rooms says `format = 4` in its `game.toml`, one whose rooms walk (a set
file of format 2: [walking](#walking)) says `format = 5`, and one with entries and exits (a set file of format 3), a
menu line or a sequence step that enters a room, a talk's `room:<name>:<entry>` or `room_state:`, or saving in rooms
says `format = 6`, one with [windows](#windows) (a set file of format 4) `format = 7`, and one with
[particles](#particles) (a set file of format 5) `format = 8`, and one with a set file of format 6 (the arrows that
walk) `format = 11`, and one with a set file of format 7 ([3D models](#3d-models-in-a-room)) `format = 13` ([pack formats](packs.md#which-starspeed-a-pack-needs)).
The words, choices and talks of rooms came later under format 4 too: they are a script's calls, options and an event,
and the names of two boxes. A starspeed from before them switches the script off as it loads where its main chunk uses
them (a room's `talks` in `starspeed.room`'s options, `on("room_choice", ...)`), saying so in its log; otherwise it
refuses the calls as they are made (an error that ends the room); it leaves the boxes alone.

A room is a picture the player points into: a backdrop, and objects over it that a script runs. An object is a
[sprite](sprites.md) at a place, played in named states (a lamp wheel idle, spinning, paying out), or a hotspot, an
area drawn as nothing (a door, a plate of words). The pointer over an object shows its name (a name of only spaces and invisible characters shows no tip box, and the object is still pointed at: the spaces are the space, a tab, a line break, a carriage return, the no-break space U+00A0, U+2000 to U+200A, the narrow no-break space U+202F and the ideographic space U+3000; the invisible characters are the zero-width space U+200B, non-joiner U+200C and joiner U+200D, the word joiner U+2060, the byte-order mark U+FEFF and the soft hyphen U+00AD); a click on it runs its
handler, a function of the script's that may wait (a wheel spun for two seconds, then stopped). The keys and a pad go
from one object to the next and act on it, so a room is played without a mouse too. Objects speak: their words stand
in a box over them while they talk, a choice's answers come up in a strip at the bottom of the room, and a talk of the
game's is shown the same way, said by an object of the room.

A room is

- a **function** of a script's, registered with `starspeed.room`, which runs as a [thread](README.md#threads) as the
  room is entered, and the **handlers** it gives the room's objects (`on_click`), which run as threads as the player
  clicks them;
- and, as it likes, a **set file**, `rooms/<name>.json`, with the room's space, its backdrop and the objects it starts
  with, which can be read and judged without running anything. It is written by hand, or drawn in the Tiled editor and
  made from the map by the pack tool ([rooms drawn in Tiled](tiled-rooms.md)).

It is shown on a screen of its own, `room.<name>`, over the screen it was entered from, which waits under it as under
a page and comes back as the room is left. A room may have **actors**, objects that walk: the player's actor (the
captain) walks where the player clicks the floor, and to an object before it is acted on. A room is entered by an
**entry** (a named place the captain stands at) and left by an **exit** (an object that goes back, or on to another
room), the trade page opens over it, a talk may change it, and the game may be saved in it and loaded back into it.

This page goes from an example to the reference: [a first room](#a-first-room), [registering](#registering-a-room)
and [entering](#entering-a-room) one, [the set file](#the-set-file), [the room's function](#the-rooms-function),
[words and choices](#words-and-choices), [talks in a room](#talks-in-a-room), [walking](#walking), [entries and
exits](#entries-and-exits), [3D models](#3d-models-in-a-room), [trade over a room](#trade-over-a-room), [a room's state from a
talk](#a-rooms-state-from-a-talk), [pointing, keys and a pad](#pointing-keys-and-a-pad), [leaving and
errors](#leaving-and-errors), [time, numbers and saving](#time-numbers-and-saving), [drawing](#drawing),
[checking](#checking-rooms), [trying a room](#trying-a-room) and the [technical ceilings](#technical-ceilings).

## A first room

The example pack [`packs/examples/small-trade`](../../../packs/examples/small-trade/README.md) has one, `lamp_wheel`:
the lamp wheel, a wager machine in the back room of Pell's stall at Quay. Pell's talk offers it ("Try the lamp
wheel."), the line's action `room:lamp_wheel` enters it, and its door (or Escape) leads back to the talk.

The set, `rooms/lamp_wheel.json`: the room's space (the game's screens are laid out in 640 by 360), its backdrop,
three hotspots (the door, the rules and the window), the wheel, a sprite of four states, and the captain, who walks
the floor ([walking](#walking)):

```json
{
  "format": 2,
  "space": [640, 360],
  "backdrop": "lamp_hall",
  "seed": 7,
  "objects": [
    {"id": "door", "name": "The door to the quay", "area": {"box": [36, 92, 104, 190]}},
    {"id": "rules", "name": "The wheel's rules", "area": {"box": [186, 106, 98, 58]}},
    {"id": "wheel", "name": "The lamp wheel", "sprite": "lamp_wheel", "at": [320, 296],
     "walk_to": [404, 312], "facing": "w",
     "states": {
       "idle": {"tag": "idle"},
       "spin": {"tag": "spin"},
       "win": {"tag": "win", "next": "idle"},
       "lose": {"tag": "lose", "next": "idle"}
     },
     "state": "idle"},
    {"id": "window", "name": "The window on the night", "area": {"box": [470, 80, 134, 104]},
     "walk_to": [537, 294], "facing": "n"}
  ],
  "walkable": [
    {"outline": [[16, 290], [254, 290], [254, 306], [386, 306], [386, 290], [624, 290], [636, 354], [4, 354]]}
  ],
  "scale": {"far": [290, 92], "near": [354, 108]},
  "actors": [
    {"id": "captain", "costume": "captain", "at": [404, 312], "facing": "w", "speed": 100, "player": true}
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

(The file in the pack is of format 3: it adds the way at the room's right edge, an [exit](#entries-and-exits) to
Pell's store room, and the entry `store` by which the store room's doorway comes back.)

The whole file also counts the tokens left (five to start, kept in the game's variables `mod.small-trade.wheel_pulls`
and `mod.small-trade.wheel_wins`), shows them, and offers another pull only while there are tokens; at the window the
captain turns and says what is out there. A click on the wheel walks the captain to its `walk_to` first, so the wheel
is pulled with the captain at its lever. To check it, and to play the recordings that enter the room (`wheel.input`
pulls the wheel, skips its first words, pulls again from its offer, leaves it be and reads its rules with the keys;
`walk.input` walks the captain about the floor, to the wheel and to the window):

```
starspeed-pack check packs/examples/small-trade
starspeed --data packs/examples/small-trade --replay packs/examples/small-trade/recordings/wheel.input --shot room.png
starspeed --data packs/examples/small-trade --replay packs/examples/small-trade/recordings/walk.input --shot walk.png
```

The second room, `store_room` (`rooms/store_room.json`, at the end of the same script), is Pell's store room behind
the lamp hall: the way at the hall's right edge goes there by its entry `hall`, and its doorway goes back by the hall's
entry `store`. Dobb, its keeper (an actor behind the counter, drawn behind it by a walk-behind), trades: a click on him
walks the captain to the counter, he asks, and the trade page opens [over the room](#trade-over-a-room). The room
counts the captain's visits in a variable of its own, and the game may be [saved](#saving-in-a-room) in it:
`recordings/store.input` goes there, trades, saves the game in the room, loads it, and reads Dobb's ledger after the
load.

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
| `set` | the name of its set file in `rooms/` (named as a room is: 1 to 24 lower case letters, digits and `_`, starting with a letter), or `false`: it has none, and makes its objects itself (`r.object{...}`) | the room's name |
| `music` | the tune as it is entered: `"keep"` (what plays goes on), `"silence"`, or a cue of `cues.json` | `"keep"` |
| `music_after` | the tune as it is left, however it is left: `"keep"` or `"stop"`, and nothing else (it takes no cue) | `"keep"` |
| `seed` | the room's own random numbers' seed, 0 to 2147483647 (with the set file's `seed`), or `"game"`: taken from the game's random numbers as the room is entered (see [time and numbers](#time-numbers-and-saving)) | 1 |
| `leave` | `"key"`: the leave key (Escape, a pad's East) leaves the room, at any time; `"script"`: only `r.leave` does. With `"script"`, a room that never calls `r.leave` (or whose script stops before it does) gives the player no way out but closing the program: give such a room a door, an object whose `on_click` calls `r.leave`, as small-trade's has, and leave it reachable at every moment | `"key"` |
| `skip` | `function(r, args)`, for a room that is watched: called when the player presses the leave key, the act key or clicks, which then do nothing else. It cannot wait; it may call `r.go_to` or `r.leave`, and what the room plays goes on if it calls neither | none |
| `skip_hint` | words, for a room with a `skip`: a small line at the foot of the picture, `%s` in it being the name of the leave key, or of the pad's control where a pad was used last, for example `"%s to skip."` | none |
| `leave_hint` | a line at the foot of the picture in the same way, as large as the names of things, for a room without a `skip` that the leave key leaves, for example `"%s to return to the helm."` | none |
| `on_leave` | `function(r, args)`, run once as the room is left (by the player or by `r.leave`; not where an error ended it). It cannot wait | none |
| `talks` | the talks of the game's the room shows, by name (as `id`s are named): each `{by = id, species = n}` (or `{by = id, talk = "<name>"}`, for a conversation of a name), the object of the room that says the talk's words and the species whose conversation it is (0 to 255). Without `by`, each `r.talk` says which object: see [talks in a room](#talks-in-a-room) | none |

A room whose set file is missing (and that does not say `set = false`) is not entered: the error stream says why.

`starspeed.room_add(name, fn)` adds to a room that another script of the same mod or pack registers, without changing
that script: `fn(r, args)` runs as the room is entered, before the room's own function, with the same `r` and `args`.
It may give handlers to objects the room's script does not know, make objects (`r.object{...}`) and start threads;
where both give an object a handler, the room's own function has the last word. It is how
[starspeed-studio](studio.md#rooms) adds a thing to a room a person wrote. It adds nothing to a room of another mod,
or to one no script registers.

## Entering a room

- A conversation's action `room:<name>` (in a [graph](dialogue-graph.md#actions)'s `actions`, as small-trade's Pell has
  it) enters the room over the talk; the talk goes on where it was as the room is left. `room:<name>:<entry>` enters it
  by an [entry](#entries-and-exits) of its set file. Where a layer of the game's takes the action itself (a script's
  `talk.action` rule), it is not taken for a room.
- A line of the menus (`"action": "room", "room": "<name>"`, and `"entry": "<entry>"` as it likes) and a step of a
  sequence (`{"room": "<name>", "entry": "<entry>"}`; the sequence goes on as the room is left), both in [the front
  end](packs.md#the-front-end-a-title-menus-and-sequences), enter it at once, with no arguments. From a menu or a title
  sequence there is no game in hand: `starspeed.vars`, `r.var` and `r.talk` raise an error there
  (`starspeed.game.playing()` says whether there is a game), and the room is not counted as entered.
- `starspeed.room_open(name, args, opts)` asks for it as a [request](README.md#what-a-handler-may-ask-for): at the next
  safe point (over the star chart, the page of a system or a cockpit with no fight on), never over a fight. `opts.entry`
  names the entry it is entered by. With `opts.here = true` the request is dropped, and not kept waiting, once a fight
  is on or the ship has left the system it was asked at.
- `r.go_to(name, opts)` and an object's `exit` go from one room to another: see [entries and
  exits](#entries-and-exits).

Each way the room's function is given `args`, a copy of a table of plain values (none: an empty table). A room takes
no request itself: what its script asks to be opened waits until it is left. The events `room_entered{name}` (as its
screen first runs, before its function), `room_clicked{room, object}` (as the player clicks an object or acts on it
with the keys, before its `on_click`), `room_choice{room, choice, answer}` (as an answer of `r.choice` is taken, before
the script goes on with it) and `room_left{name}` (however it is left) are [told](README.md#rooms).

## The set file

`rooms/<name>.json`:

| Key | Meaning | Default |
|---|---|---|
| `format` | 1; 2 for a room with walking (`walkable`, `walk_behinds`, `scale`, `actors`, and an object's `baseline`, `walk_to` and `facing`); 3 for one with entries or exits (`entries`, and an object's `exit`); 4 for one with `windows`; 5 for one with `emitters`; 6 for one with `arrows`, a `font`, `people`, `lamps`, a `shadow` or `light` of one person, or an object that is `scaled`; 7 for one with [3D models](#3d-models-in-a-room), a `camera` or a `light` for them, or with `"arrows": "play"`. A starspeed from before walking refuses a set file of format 2 as its room is entered, one from before entries a set file of format 3, one from before windows a set file of format 4, one from before emitters a set file of format 5, one from before those a set file of format 6, and one from before 3D models in rooms a set file of format 7 | needed |
| `space`, `shape` | the space the room is laid out in, two whole numbers across and down (16 to 4096), and its pixels' shape (`"tall"` or `"square"`), as a [sequence's](../schemas/sequence.schema.json); the pointer is told in it, and the game fits it to the window | the backdrop's size, or else 320 by 200 |
| `backdrop` | a picture of `pictures/` drawn behind everything, from the top left corner: a palette picture, or one in [full colour](#a-backdrop-in-full-colour) | none |
| `colour` | [a colour](packs.md#how-a-colour-is-given) under everything | 0 |
| `outline` | `true` or `false`, and nothing else (it takes no colour). `false`: no frame is drawn about what the keys or a pad chose, nor about what [E would act on](#playing-the-actor-with-the-keys). Its name still shows, so give each object they reach one that can be read | `true` |
| `arrows` | (format 6) `"walk"`: the arrow keys and a pad's directions [walk the player's actor](#walking-with-the-arrow-keys); `"play"` (format 7): so they do, and [keys jump and act on what is nearest](#playing-the-actor-with-the-keys); `"things"`: they go from one thing to the next | `"things"` |
| `font` | (format 6) the font of `fonts/` its words are in (`"talk"` for `fonts/talk.json`): its captions, the names over its things, the line at its foot, and what is said and answered in a box that names no `font`. It is drawn as cut, as a box's is. A font the game has not stops the room from being entered, and the check tells of it | the game's own |
| `people` | (format 6) how the room's people are drawn: `{"shadow": 60, "light": 80}`. See [the light on people](#the-light-on-people) | each as `content/lighting.json` says, else 100 |
| `lamps` | (format 6) the lamps whose light falls on the people near them: see [the light of lamps](#the-light-of-lamps) | none |
| `seed` | the room's own random numbers' seed, with the script's | 1 |
| `made_by` | the script or tool that writes the file, such as `"tools/bridge_room.py"`. The game does nothing with it; [starspeed-studio](studio.md#rooms) then leaves the file alone until [the room is improved](studio.md#rooms) | none |
| `made_print` | the generator's fingerprint of what it wrote, by which a change by hand is seen | none |
| `improved_from`, `base_print` | in place of `made_by` for a person's improved version: what wrote the first one, and which version that was | none |
| `objects` | the objects the room starts with, below | none |
| `walkable`, `walk_behinds`, `scale`, `actors` | (format 2) where actors walk, the backdrop's parts drawn over them, how big they are drawn by where they stand, and the actors the room starts with: see [walking](#walking) | none |
| `entries` | (format 3) where the room may be entered: see [entries and exits](#entries-and-exits) | none |
| `windows` | (format 4) the panes of the backdrop through which what is truly outside is seen: see [windows](#windows) | none |
| `emitters` | (format 5) where dust, steam or drips leave from: see [particles](#particles) | none |

An object:

| Key | Meaning | Default |
|---|---|---|
| `id` | its name, which the script finds it by (`r.object("wheel")`): 1 to 24 lower case letters, digits and `_`, starting with a letter; no two of a room's share one | needed |
| `name` | the words a pointer over it shows. An object without a name is not pointed at: it is scenery | none |
| `sprite` | a sprite of `sprites/` it is drawn as (its `.json`, or its `.ase`: see [sprites](sprites.md)). Without one, the object is a **hotspot**: an area drawn as nothing, which needs `area` and `name` | none |
| `at` | where the sprite's origin is put, in the room's units; an `area` is measured from it | `[0, 0]` |
| `layer` | objects are drawn in the order of their layers, then of their baselines (their places' down, `at`'s second number, where they give no `baseline`: what stands lower is drawn over what stands higher), then as listed; a pointer finds the one drawn last first | 0 |
| `baseline` | (format 2) the down it is drawn in the order of, among those of its layer, in place of its place's: a table whose baseline is its front edge is drawn over an actor whose feet are behind that edge (a walk-behind made of an object) | its place's down |
| `walk_to` | (format 2) `[x, y]` of the room (not from `at`): where the player's actor walks to before the object is acted on (see [walking](#walking)) | none: acted on where the actor stands |
| `facing` | (format 2) the way the player's actor then faces: `"s"`, `"sw"`, `"w"`, `"nw"`, `"n"`, `"ne"`, `"e"` or `"se"` (south is down the picture) | toward the middle of its area |
| `scaled` | (format 6) `true`: drawn at the room's `scale` for where it stands, about its `at`, smaller far off and larger near, as an [actor](#walking) is: a crate carried down a corridor, a drone, a cart. It is pointed at as it is drawn, and it changes as the script moves it; an `area` of its own stays the size it is given. The scale is in whole percents, stretched nearest-neighbour | `false`: at 100 percent |
| `shadow` | (format 6) how strong the soft shadow drawn on the floor at its `at` is, 0 to 200 percent: for a person who is an object and not an actor. See [the light on people](#the-light-on-people) | 0: none |
| `light` | (format 6) how strongly the light of the room's [lamps](#the-light-of-lamps) falls on it, 0 to 200 percent | 0: not at all |
| `shown` | `false`: hidden, drawn as nothing and not pointed at, until the script shows it | `true` |
| `exit` | (format 3) where acting on it takes the player, in place of its `on_click`: `"leave"`, or `{"room": name, "entry": name}`: see [entries and exits](#entries-and-exits) | none: its `on_click` runs |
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
| `o:place(x, y)`, `o:at()` | puts it at a place (whole units; an actor that walks stops there); gives its place (an actor's, as it walks: the nearest whole unit) |
| `o:set_name(words)`, `o:name()` | the words a pointer over it shows (UTF-8 text; bytes that are no UTF-8 raise an error); `nil`: none, and it is not pointed at |
| `o.id` | its id |

The handlers are functions the script puts on a handle:

| Handler | When it runs |
|---|---|
| `function o:on_click()` | as the player clicks the object, or chooses it with the keys and acts on it. It runs as a thread that blocks: the room takes no other click, key or pad button but the leave key until it has returned (only one handler that blocks runs at a time) |
| `function o:on_frame(name)` | as a frame of its sprite comes up that fires `name` (the sprite's [`events`](sprites.md#tags)): as a tag begins on it, and each time it comes round again. A plain call: it cannot wait |
| `function o:on_trade(what, deals)` | as the trade page `r.trade` asked for with the object as its trader opens (`"open"`, 0) and closes (`"close"`, the deals made on it): see [trade over a room](#trade-over-a-room). A plain call: it cannot wait |

An object with no handle made (`r.object`) has no handlers: a click on it is told (`room_clicked`) and does nothing
else.

### Time and threads

| Call | What it does |
|---|---|
| `r.wait(ticks)` | waits `ticks` ticks of the game's clock (70 a second; 1 or more): the thread goes on at exactly the tick it was called in plus `ticks` |
| `r.tick()` | the room's tick, from 0 as it is entered |
| `r.thread(fn)` | starts `fn(r)` as a thread that blocks nothing (a lamp that flickers now and then, a clock): it runs in this tick, after the thread that started it, and waits as any does. It is dropped as the room is left |
| `r.on_key(action, fn)` | has `fn(r)` run as the player presses a key of the script's own: see [keys of the script's own](#keys-of-the-scripts-own) |
| `r.down(action)` | whether a key of the action is held now: see [keys held down](#keys-held-down) |
| `r.arrows(whose)` | `"script"`: the room does nothing with the arrows, which the script reads itself; `"room"`: they do what the set file says: see [keys held down](#keys-held-down) |
| `r.point(object)` | points at an object (its handle or its id) as the keys do, so that the act key acts on it at once; `r.point(nil)` points at nothing. What is asked while a handler that blocks runs is pointed at as it ends |
| `r.leave()` | leaves the room at the end of this tick (its `on_leave` runs); the thread that asks goes no further |
| `r.hold(hint)`, `r.skipped()` | holds the player in the room for a time, as for a briefing they are not to miss: the leave key does not leave it. With words (`r.hold("%s to skip.")`) there is something to skip: the leave key and the act key end the words a handler waits on, and `r.skipped()` is true from then until the next `r.hold`; the words are at the foot of the picture, `%s` being the name of the key, as in `skip_hint`. With nothing (`r.hold()`) the leave key opens the Pause menu over the room, and over a talk's own page in it (Settings and Load game work there; Save game only where the room is [at rest](#saving-in-a-room)). `r.hold(false)` lets the player go. An exit, `r.leave` and `r.go_to` still leave the room. It is not kept in a saved game: the room's function holds again as it runs |
| `r.visit(name, opts)` | opens another room over this one, and waits until it is left: see [a room over a room](#a-room-over-a-room) |
| `r.go_to(name, opts)` | leaves the room at the end of this tick for another, which takes its place: see [entries and exits](#entries-and-exits) |
| `r.entry()`, `r.loaded()` | the entry the room was entered by (`nil`: none), and whether it was entered by a saved game's load ([saving](#saving-in-a-room)) |
| `r.var(name)`, `r.set_var(name, n)` | a variable of the room's own: the game's variable `room.<room>.<name>` (`name` as `id`s are named; 0 where none is set), a whole number from -2147483647 to 2147483647, saved with the game and read by a conversation's conditions as any of its variables; with no game in hand both raise an error. `entered` (how many times the game has entered the room, which seeds its numbers) is the program's: `r.var` reads it, and `r.set_var` (or a talk's `room_state:entered=...`) setting it raises an error |
| `r.random(n)` | a whole number from 0 to `n - 1` (`n` from 1 to 32767), from the room's own numbers |
| `r.space()` | the room's space, across and down |

A wait inside `pcall` or `xpcall` works. `starspeed.random` and `random15` raise an error inside a room: its
script never draws the game's numbers, as how often it asks would then change what the game meets after it. `r.random`
is for that, with `seed = "game"` where each game is to have its own.

### Over the picture, and sounds

| Call | What it does |
|---|---|
| `r.caption{text, x, y, colour, align, ticks, font}` | words at (`x`, `y`) of the room's space (the top of their letters), in `font`, one of the pack's `fonts/` by its name (`"closing"` for `fonts/closing.json`; the first font its file lists; drawn as cut; one the game has not is an error), or else in the room's `font`, or else the game's; `colour` [a colour](packs.md#how-a-colour-is-given) (entry 255 by default; 240 to 255 are the toolkit's colours); `align` `"left"`, `"centre"` or `"right"` of `x`; `ticks` how long they stay (0, the default: until cleared). It answers its number, which no other caption of the room is given |
| `r.clear(number)`, `r.clear()` | takes one caption away, or all of them |
| `r.lamp(id, level)` | turns a [lamp](#the-light-of-lamps) of the set file to `level` percent of its light, 0 (off) to 100: how strongly it lights the people near it |
| `r.sound(cue)` | starts a sound of `cues.json`, and answers its number, which no other sound of the room is given (a name the game has no sound of plays nothing, and the log says so once) |
| `r.stop_sound(number, ticks)` | stops it, fading over `ticks` (0: at once) |
| `r.music(cue)` | plays a tune; `"stop"` ends the tune playing |

Every sound the room started and has not stopped is stopped as it is left, however it is left. The tune follows
`music_after`.

### The game

`starspeed.vars` and `starspeed.store` work in a room as in a handler: what they write is the game's at once, saved with
it and the same in a replay. Requests (`screen.open`, `talk.open`, `play_scene3d`, `room_open`...) wait until the room
is left. `r.action("mod.my-pack.ring")` (or `"mod.my-pack.ring:twice"`, with an argument) runs an
[action](dialogue-graph.md#answers-a-script-gives) that the same script registered for its conversations with
`starspeed.action`, with no conversation, and gives back whether the action was `handled`. Its function is given
`species` 0, and may use the room's calls that do not wait, as in a talk the room shows. An action that asks for a page
(a `follow_up`, or `open`) ends the room with an error: open the trade page with [`r.trade`](#trade-over-a-room). A pack
whose script has the call says `format = 13` in `game.toml`, or `starspeed-pack check` reports it: a starspeed from
before ends the room with an error there. Every call checks what it is given and raises an error naming the call where something is wrong (an object the
room has not, a state or a tag its sprite has not, a key a call does not take); `r:wait(5)` (with a colon) is refused
with words that say to write `r.wait`.

## Words and choices

| Call | What it does |
|---|---|
| `r.say{text, by, at, speaker, ticks, tag, colour, box}` | puts `text` in a box over the object `by` (its handle or its id), or over the place `at = {x, y}` of the room: one of the two is needed. The words stay `ticks` ticks (by default 70, and 4 for each byte of their UTF-8 that is not a space: a letter of plain ASCII is one, an accented letter two or more; at most 1400), and the function waits for them to go: it gives back `true` where the player skipped them with the speech-skip key, `false` where they ran their time. Meanwhile the object plays its sprite's tag `tag` (by default `talk`, where its sprite has one; `false`: none) for as long as its letters take (the same count), and then its state's tag again, from its start (where the script has put it in a state or played a tag meanwhile, it is left as it is). `speaker`, a name over the words; `colour`, [a colour](packs.md#how-a-colour-is-given) for the words; `box`, a box's keys over the room's (below) |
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
(more than four lines) and a handler blocks, Left and Right (on a pad too), Page Up and Page Down and the wheel turn
their pages, a click in their box shows the next, and the box says so beside its page count; the speech-skip key goes
through the pages that are left before it ends the words. While no handler blocks, Left and Right go through the
room's objects, and words in the background show their first page only: keep such words to four lines, or say them
from a handler that blocks.

**At a choice** the strip takes the keys: the pointer over an answer chooses it and a click takes it, the wheel goes
three answers a notch (while the words have more than one page it turns those, but over answers that scroll), Up and
Down, Tab (with Shift: back) and a pad's shoulders go through them (Tab and the shoulders round from the last to the
first), and Return, Space or a pad's South takes the one chosen. A choice of one answer ("Go on") shows the pages of
the words that are left before it is taken. The leave key leaves the room as at any time (in a room that it does not
leave, it takes the default). Nothing else of the room is pointed at meanwhile.

**The size of the words.** What a room says, its answers, its captions, the names over its things and the line at its foot
are as large as the words on the game's [default pages](packs.md#the-pages-a-pack-gets-by-default), however fine the room's
units are (to the nearest quarter of the font's size): in a 1280 by 720 game a room of 1280 by 720 units has letters as many pixels high as one of 640 by 360. So a room
finer than the pages has its letters take more of its units: count on that for a caption's place and a box's `w`. A room as coarse as
the pages, or coarser, has them as the font is cut. So have a game with `truecolour = false` or with no `[display]`,
a game that runs on a module of its own, which has no default pages, and words in a `font` that the room's set file, a box or a caption names: it is drawn as cut, its measures in the room's units.

**The boxes.** The words are in the default talk page's words box: a panel with a frame, the speaker's name on its
first line where there is one, as wide as the longest line needs and at most two fifths of the room's width, or 160
units where that is less (within the room's margins), or its `w`, and
as tall as four lines at most (more are paged). It stands over the place the object says its words from, its foot a
little above it, and is kept inside the room: the point `head` of the frame its sprite shows, where its sprite has
one; else the middle of the top of its area (or of its frame). The answers are the talk page's menu of answers, one to
a row, at the foot of the room: as wide as the longest needs and at most two thirds of the room (a longer one goes on in
a second line), four rows at most (more scroll). It stands in the middle, or to the left or the right where it would
hide the face or the words of who speaks (and is then no wider than half the room, where a wider one would hide them
still). Both are laid out from the default talk page's measures for the game's body
font, the words in the toolkit's colours and the menu in those of the pack's Settings menu
([`menu_controls`](layouts-window-pages.md#the-colours-of-the-new-menus)). A pack lays them out otherwise in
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

A talk may be [a conversation of a name](dialogue-graph.md#a-conversation-of-a-name) instead: `{ by = "keeper",
talk = "ferrykeeper" }`, with no `species`. It needs no system for the ship to be at.

One talk may be had with several objects. `r.talk(name, { by = thing, name = "..." })` says which one this time, by its
handle or its id, in place of the talk's own `by` (which can then be left out as the room is registered), and the name
to call it by, where that is not the object's own:

```lua
ss.room("quay", { talks = { hand = { talk = "hand" } } }, function(r)
  for _, id in ipairs({ "hand_1", "hand_2", "old_hand" }) do
    r.object(id).on_click = function() r.talk("hand", { by = id }) end
  end
end)
```

The conversation finds who it is with in the variables `talk.with` and `talk.with.name`, which can stand in its words
and in the speaker's name: see [one conversation for several](dialogue-graph.md#one-conversation-for-several).

`r.talk` runs the conversation of that species at the system the ship is at, as a script's `talk.open` would,
and waits until it has ended. The talk goes on as on its own page: its states, conditions, effects and actions are the
same, and so are the events it tells (`talk_opened`, `talk_said`, `talk_chose`, `talk_action`, `talk_closed`). What
differs is where it is shown:

- each node's words are said over the object `by`, the speaker's name over them, the object talking (its `talk` tag)
  as long as their letters take; they stay until an offer is taken. A state with a
  [`speaker`](dialogue-graph.md#another-speaker) has them over that object or actor of the room;
- a state that [`goes_on`](dialogue-graph.md#a-state) by itself has no offers: its words go after their time, or as the
  speech-skip key is pressed;
- the node's offers (its list, then its buttons; one CONTINUE where it has none) are in the strip, taken as a choice's
  answers are (no default: the leave key leaves the room, or does nothing where the room is left by its script alone);
- the offer highlighted first is the one the state's [`entry`](dialogue-graph.md#a-state) names;
- an action of the room's own script, and a script's answers, [may use the room's
  calls](dialogue-graph.md#answers-a-script-gives) that do not wait;
- a page an action opens (the trade page, a 3D scene) opens over the room, and the talk goes on as it is left; a talk
  that ends in a page of its own ends, and its page opens over the room;
- the room's tune goes on: the talk plays none of its own.

The player may ask for **talks as menus** (Settings, Display, Talks as menus: `talks_as_menus = true` under `[video]`
in the settings file, off by default, the line offered only by a game with rooms): a room's talk is then shown on its
own page (the translator, or the plain talk page) over the room, with the speaker its conversation gives, and the
room's script goes on as the room comes back. Where the translator page has captions (its layout's `captions`), a page
over a room draws no bezel, name or signal light, which are a call's: the talk is in person.

A room opens no talk over another: `r.talk` in a room entered from a talk (as small-trade's lamp wheel is, by Pell's
action `room:lamp_wheel`) ends the room with an error that says so; enter such a room by `starspeed.room_open` instead.
A talk a room shows, in the room or on its own page, may enter a room (its action `room:<name>`): that one opens over
the first, and the talk goes on as it is left ([a room over a room](#a-room-over-a-room)). Nothing is saved from a talk a
room shows or from a page over a room (the trade page): the
save key is answered as on any screen that is no place to save; the room itself may be saved in where the game says
([saving in a room](#saving-in-a-room)). `r.talk` raises an error for a talk the room was not registered with or an
object it has not; a species with no conversation in the cluster ends the room with an error. So does any talk in a game
whose `subsystems` in `game.toml` leaves out `talks` ([the parts of a game](subsystems.md)): add `"talks"` to that list.
What ended the room is told on the error output.

## Walking

A room's **actors** are objects that walk: each a sprite used as a **costume**, whose tags are named by action and
facing, in **walkable areas** the room's set file gives. One of them may be the **player's actor** (the captain): a click
on the floor walks it there, and acting on an object that has a `walk_to` walks it there first. Walking needs the set
file's format 2, and the pack's format 5.

### Costumes and facings

An actor faces one of eight ways: `s` (down the picture, toward the player), `sw`, `w`, `nw`, `n`, `ne`, `e`, `se`. Its
costume, a [sprite](sprites.md) of `sprites/`, has its tags named `<action>_<way>`:

| Tag | When it plays | Needed |
|---|---|---|
| `stand_s`, `stand_n`, `stand_e`, `stand_w` | standing still | yes |
| `walk_s`, `walk_n`, `walk_e`, `walk_w` | walking | yes |
| `talk_s`, `talk_n`, `talk_e`, `talk_w` | saying words (`r.say`, a talk's node) | no: without the way's, it stands |
| `walk_se`, `walk_sw`, `walk_ne`, `walk_nw` and the same of `stand_` and `talk_` | the ways between | no |

**Turning.** With tags named `turn_<from>_<to>` (`turn_s_e`, `turn_e_n`, `turn_n_e`, `turn_e_s`, and the same of `w`) a
costume turns through the views between: as the actor comes to face another straight way (it starts to walk, its way
bends, it is turned by a script or to what it acts on), the tag is played once through, by its frames' own ticks, and
then it walks, stands or talks. It stays where it is as it turns. Half round is two quarter turns, by the side it is
to walk to, or by the front. Draw only the views between, and keep them short: some 10 ticks for a quarter turn. The
east's are mirrored for the west's (`turn_s_e` with `mirror_as` `turn_s_w`), and `turn_e_s` may take the pictures of
`turn_s_e` the other way round. Without the tags of a turn, the actor faces the other way at once. `a:facing()` tells
the way it turns to, from the start of the turn; an actor does not turn so as the room is entered or loaded, hidden, or
between two costumes.

Three facings drawn are enough: draw `s`, `n` and `e`, and give each `_e` tag a `mirror_as` of its `_w` (the frames drawn
flipped about each frame's origin), as small-trade's `sprites/captain.json` does. A costume with all four `walk_` tags
of the ways between walks eight ways; one without walks four, and its walks face only the straight ways (the way across
where going as much across as up or down). Where a way between has no tag of an action, the actor shows the one across
(`e` or `w`), then the one up or down. Put the frame's origin between the feet and a point `head` over the head, where
its words stand ([words and choices](#words-and-choices)). A costume that lacks a tag it needs stops the room from
being entered (the error stream says which), and `starspeed-pack check` says so first.

### The set file

| Key | Meaning |
|---|---|
| `walkable` | a list of one or more areas: `{"outline": [[x, y], ...], "holes": [[[x, y], ...], ...]}`, each an outline of 3 or more corners in order (either way round) and the holes cut out of it (at most 85), in the room's units. A hole lies inside its outline and touches neither it nor another hole: where two would meet, draw one hole round both, or the outline round the hole. A point on an edge is in the area (an actor may walk along a wall or a hole's edge). Areas are not joined: an actor walks only in the area it stands in, so where two floors meet, draw one outline round both |
| `walk_behinds` | a list of `{"poly": [[x, y], ...], "baseline": y}`: the backdrop's pixels inside the polygon (a pixel by its middle; the backdrop's clear colour, entry 0 or an alpha of 0, stays clear) drawn again over what stands behind: among the objects and actors of layer 0, in the order of `baseline`, and over one whose baseline is the same. An actor whose feet are above the baseline is drawn behind the part of the backdrop (a counter, a pillar). What is past the backdrop's edges is not drawn, and `starspeed-pack check` warns of a shape that goes there |
| `scale` | `{"far": [y, percent], "near": [y, percent]}`, the far `y` above the near: an actor standing at or above `far`'s `y` is drawn at its percent, at or below `near`'s at its, and in between in a straight line, rounded down to a whole percent (1 to 400) |
| `actors` | the actors the room starts with, below; drawn and pointed at among the objects, after them where all else is even |

An actor:

| Key | Meaning | Default |
|---|---|---|
| `id`, `name`, `at`, `layer`, `shown` | as an object's (an actor without a `name` is not pointed at: the captain usually has none). `at` is where its feet are; no object or actor of the room shares its `id` | `id` needed |
| `costume` | the sprite it is drawn as | needed |
| `facing` | the way it faces as the room is entered | `"s"` |
| `speed` | how fast it walks, in units a second (1 to 65536), at a scale of 100 percent: on the picture, or for a 3D model [on the floor](#walking-on-the-floor-as-it-is-seen) where the room's camera says so | 100 |
| `player` | `true`: the player's actor, at most one a room | `false` |
| `pilot` | `true`: it wears the chosen pilot's costume and colours in place of `costume` ([the pilot of a new game](pilot.md#the-pilot-in-a-room)); a game without a pilot wears `costume` | `false` |
| `scaled` | `false`: always drawn at 100 percent, whatever the room's `scale` | `true` |
| `shadow` | (format 6) how strong the soft shadow under its feet is, 0 to 200 percent; 0: none. See [the light on people](#the-light-on-people) | as the room has it |
| `light` | (format 6) how strongly the light of the room's [lamps](#the-light-of-lamps) falls on it, 0 to 200 percent; 0: not at all | as the room has it |
| `scale_speed` | `false`: walks as fast at any scale | `true`: as much slower or faster as it is drawn smaller or bigger |

The file is refused, naming the place, for an outline or a hole with fewer than 3 corners, a corner given twice in a
row, no area (its corners on one line), edges that cross or touch (other than neighbours at their corner) or fold back
along each other; a hole that goes out of its outline or touches it, and holes that touch or overlap each other; a
walk-behind's polygon so; more corners or holes than the ceilings; areas whose corners would take more than the
ceiling of work to join (all the room's areas together, below: many corners on one straight line are what make it
so); a far `y` of the scale not
above its near; two player's actors; and the walking keys in a file of format 1.

### Walks

A walk goes by the shortest way inside the area the actor stands in: straight where the straight line stays in it,
else bending at corners of the area (the corners of its outline that point in, and those of its holes that point
out). Whole numbers only: the length of a line is counted in sixteenths of a unit (the whole square root of its squared
length, rounded down), so the way is the shortest as lengths are so counted: within a sixteenth of a unit a line of
the truly shortest. Of ways as short, the one through the corner settled first: the corners are settled nearest first
by the way to them from the start, and of corners as near, in the order the file lists them (the outline's, then each
hole's), so the same walk is the same on every machine. The work of finding ways is counted in edge tests (an edge or
a corner looked at once, the same count on every machine) and held to two ceilings: joining the corners of all the
room's areas together as the room is entered, and all the ways asked for in one tick ([ceilings](#technical-ceilings)).

- **A place outside the area** (off the floor, in a hole, in another area) is taken as the whole point in the area
  nearest to it (of points as near, the higher up, then the further left), found row by row from the edges that cross
  each row, outward from the place's row. The walk ends there, **short** of the place asked.
- **A place out of reach** (holes that cut the area in two) is walked toward: the walk goes to the corner it can reach
  nearest to the place in a straight line (of corners as near, the one with the shorter way, then the one listed
  first), and ends short of it.
- **An actor standing outside every area** walks first straight to the nearest point of the nearest area.
- **Movement.** Each tick an actor goes its speed: units a second times 256 over 70, in 256ths of a unit, rounded down
  (times its scale over 100 where it `scale_speed`s; one 256th at the least), along the lines of its way, the rest of
  a tick's step going on past a corner. Its place is kept in 256ths; the place it is drawn and pointed at is the
  nearest whole unit (a half rounded up). A walk of 100 units a second goes 365 256ths a tick. These are lengths on the
  picture, or for a 3D model in a room with `"walk": "floor"` [on the floor](#walking-on-the-floor-as-it-is-seen). A step cut to nothing
  both ways (a step of a 256th, on a line not straight across or down) goes a 256th along the longer way, so every
  walk ends.
- **Facing.** As it starts and at each corner it faces the way of its next line (of four ways, or of eight for a
  costume that walks them: a way between where the line is more than 22.5 degrees from a straight one, as 414
  thousandths, in whole numbers), plays `walk_<way>` and, as it arrives, `stand_<way>`.
- **Ending.** A walk ends as the actor arrives (at the place, or short of it), as another walk of it starts, as
  `a:stop()` is called, or as it is put at a place (`o:place`). While it walks, its words (`r.say`) play its
  `talk_<way>`; as they end it walks or stands again.

### The player's actor

In a room with a player's actor and walkable areas:

- **A click on the floor** (on nothing pointed at) walks it there.
- **Acting on an object that has a `walk_to`** (a click, or the keys: Tab and Return, a pad's shoulders and South)
  walks it to that place first. Nothing blocks meanwhile: the pointer still points, and a click on the floor or on
  another object goes there instead, and the first is never acted on. As it arrives (or ends short of the place), it
  faces the object's `facing` (or toward the middle of its area) and the object is acted on: `room_clicked` is told and
  its `on_click` runs. Where it stands there already, the object is acted on at once.
- **An object without a `walk_to`** is acted on at once, wherever the actor is (small-trade's door and rules).
- **The keys and a pad** walk the actor only to things: they go through the objects and act on them, walking the
  actor to each one's `walk_to`. To walk to a place of the floor, point at it, or have the room give the arrows to
  walking (next).

While a handler that blocks runs, no click walks the player's actor; a script may walk it (`r.player():walk_to(...)`).
A hidden player's actor (`o:hide`) is walked by no click: a click on the floor does nothing, and an object with a
`walk_to` is acted on at once, where the actor is. Where the walk a click asks for is refused (past a ceiling of the
walks in a tick, below), the click does nothing at all: the actor does not walk, and the object is not acted on.

#### Walking with the arrow keys

`"arrows": "walk"` in the set file (format 6) gives the arrow keys and a pad's directions (`ui.left`, `ui.right`, `ui.up`
and `ui.down`) to walking, in a room with a player's actor and walkable areas:

- While one is held the actor walks that way, two together walk it aslant, and it stops as they are let go. It goes its
  own speed, at its scale. At a wall that is not square to its way it goes along it; where there is no way on it
  stands, facing the wall. It goes round the ground another actor keeps only as far as it is a small step aside.
- Tab (with Shift: back) and a pad's shoulders go through the things. The act key with nothing pointed at points at
  the thing nearest to the actor (by its `walk_to`, else its middle), and pressed again acts on it.
- An arrow pressed on the way to a thing lets that thing go: it is not acted on.
- The mouse works as in any room. While a handler that blocks runs or a choice is up, the arrows walk nobody.
- With the player's actor hidden, or none in the room, the arrows go through the things as in any room.
- A script may take them for itself for a time, with [`r.arrows("script")`](#keys-held-down).

Without the key, or with `"things"`, a room is played as before.

#### Playing the actor with the keys

`"arrows": "play"` (format 7, and so `format = 13` in `game.toml`) is `"walk"` with two keys more, for a room that is played
with one hand on the arrows:

- **E** (`room.act_near`, a pad's West button) does what a click on the nearest thing would do: the actor walks to its `walk_to`
  first where it has one, and its `on_click` runs. The thing it would act on is always shown, by its name over it as if it
  were pointed at, and with the frame of a thing the keys chose, unless the set file says `"outline": false`. Where Tab or a
  pad's shoulders chose another thing both names show, and the letters of the chosen one's are in the toolkit's highlight
  colour: Return acts on that one. The thing E acts on is the one pointed at whose `walk_to`, or whose
  place where it is drawn as something, is nearest to the actor's feet, no farther than twice the actor's height (on the floor,
  where the actor [walks on it as it is seen](#walking-on-the-floor-as-it-is-seen)). With nothing so near nothing is shown, and the
  key does nothing. An arrow held as the key is pressed walks nobody until it is pressed anew, so that the actor gets there.
- **The space bar** (`room.jump`, a pad's North button) has the actor jump, standing or walking. It is drawn in the air for about
  half a second, a fifth of its height at the top, in its costume's `jump_<way>` (of a model, the clip or the action `jump`),
  or without one as it stands. Its shadow stays on the floor. Only the picture jumps: where the actor is, its walk, and what it
  is drawn before and behind are as if it had not.
- **Return, a pad's South button and a click** act on what is pointed at, as in any room, and Tab goes through the things.
- **While a handler that blocks runs, or words or a choice are up,** the two keys do nothing of their own. The space bar is
  the act key there as in any room: it ends the words, or takes the answer. The arrows go through the answers. Under the
  Pause menu and any other page the room stands still, and the keys are that page's.
- Where the arrows are not the actor's (`r.arrows("script")`, a hidden player's actor, a room without a walkable area) the two
  keys do nothing either, and the space bar acts.

Both are actions like the others: the player may give them other keys (the Settings' Keys page **Rooms** has them in a game
with such a room), a recording holds the keys pressed, and a saved game keeps nothing of a jump. A script's
own key that shares E or the space bar is heard as [beside the room's other keys](#keys-of-the-scripts-own).

### Calls

| Call | What it does |
|---|---|
| `r.actor{id = ..., costume = ..., ...}` | makes an actor, with the keys of an actor of the set file, and answers its handle (an object's handle, with the calls below) |
| `r.actor(id)` | the handle of the actor of that id (an error where the room has no such actor; `r.object(id)` gives it too) |
| `r.player()` | the handle of the player's actor, or `nil` |
| `a:walk_to(x, y)`, `a:walk_to(object)` | walks to a place, or to an object (its handle or its id): to its `walk_to`, else to its place; and waits until the walk ends: it gives back `true` where the actor arrived at the place asked, `false` where it ended short of it or was stopped. `a:walk_to(x, y, {wait = false})` returns at once (an `on_frame` or an `on_leave` may call it so) |
| `a:stop()` | stops it where it is |
| `a:moving()` | whether it walks |
| `a:face(way)`, `a:face(x, y)`, `a:face(object)` | turns it at once: to a way (`"s"`, ..., `"se"`), or toward a place or an object's middle (a string that is a way is taken as one, not as an id) |
| `a:facing()` | the way it faces |
| `a:dress(costume)` | puts it in another costume, a sprite with the tags every costume has or a [3D model](#3d-models-in-a-room): it goes on standing, walking or talking where it is. An error where there is no such sprite or it lacks a tag; the costume is then as it was. A save does not keep it: the room's function dresses the actor again as a loaded game enters the room (the Long Ebb's bridge dresses its porter so, as it takes a part up and sets it down; the pilot's chosen costume comes from the actor's `pilot` key, not from this call) |
| `a:keep_ground(across, down)` | the other actors' walks go round the ground about its feet, `across` units to each side and `down` units up and down the picture (0 to 4096, at a scale of 100 percent; `0, 0`: none, as an actor is made): see below. A save does not keep it: the room's function gives it again |

**Riding.** `a:raise(up)` draws the actor `up` units above its place (-4096 to 4096; below it where less than 0), as
large as it is at its place and in the same order among what stands in the room: for one who rides an elevator, whose
floor is an object the script moves with `o:place`. Its words, its walks and where a pointer finds it stay at its place.
A save does not keep it.

**Actors in each other's way.** Actors walk through one another unless one keeps its ground (`a:keep_ground`). The
ground is a ring of eight corners about its feet. A walk goes round the ground of every actor that stands still, as it
does round a hole; where one comes to stand on the way of a walk that goes on, or one that walks is about to be met, the
way is found again from there. A place inside another's ground is walked toward, as a place out of reach is, and an
object whose `walk_to` it is is acted on from there. An actor already inside another's ground walks out of it. A hidden
actor keeps none.

An actor has no states: `o:set_state` raises an error; `o:play(tag)` plays a tag of its costume until it walks, turns or
talks. Every other object call works on an actor. A call of an actor's on an object that is none raises an error
naming the call. Walking needs walkable areas: `a:walk_to` in a room whose set file has none (or that has no set file)
raises an error.

## Entries and exits

A set file of format 3 names the places a room may be entered at, and its objects may be **exits** that leave it:

```json
"objects": [
  {"id": "back", "name": "The way to Pell's store room", "area": {"box": [612, 196, 28, 158]},
   "walk_to": [610, 322], "facing": "e", "exit": {"room": "store_room", "entry": "hall"}}
],
"entries": [
  {"id": "store", "at": [596, 322], "facing": "w"}
]
```

| Key | Meaning |
|---|---|
| `entries` | a list of 1 to 256 entries, each `{"id": name, "at": [x, y], "facing": way}`: as the room is entered by one, its player's actor (where it has one) is put at `at`, facing `facing` (left out: as the set file has it), before its function runs. No two share an `id` |
| an object's `exit` | `"leave"`: acting on the object leaves the room, as `r.leave` does; `{"room": name, "entry": name}`: it goes on to that room (a room a script registers) by that entry (left out: none, its actors as its set file has them). The object is acted on as any is (the player's actor walks to its `walk_to` first, `room_clicked` is told), and its `on_click` is not run |

A room is entered by an entry where what enters it names one: a talk's `room:<name>:<entry>`, a menu line's or a
sequence step's `entry`, `starspeed.room_open`'s `{entry = ...}`, an exit, or `r.go_to`. Without one, its actors stand
as its set file has them. An entry its set file has not stops the room from being entered (the error stream says
why), and `starspeed-pack check` says so first.

**Going on to another room.** `r.go_to(name, {entry = ..., args = {...}})` (or an exit naming a room) leaves the room at
the end of the tick, as `r.leave` does (its threads dropped, its `on_leave` run, `room_left` told), and enters the
other in its place, over the same screen, with the copy of `args` (none: an empty table): leaving that one goes back to
what the first was entered from (small-trade's store room, gone to from the lamp hall, goes back to Pell's talk on
Escape). The thread that calls it goes no further. A room that cannot be entered (no such room, an entry it has not,
its set file wrong) is not, and the error stream says why: the first room is left all the same. Rooms that go on at
once, each at its first tick (a room whose function calls `r.go_to` before it waits), are held to a [technical
ceiling](#technical-ceilings): past it the room is left, not gone on from.

## A room over a room

`r.visit(name, {entry = ..., args = {...}})` opens another room **over** this one, and waits until the player has left
it: a cupboard looked into, a close view of a machine, a shop off a corridor. The room under it is held as it was (its
objects, its words, its threads, its time), and the thread that asked goes on as it comes back:

```lua
function panel:on_click()
  r.visit("panel_close")          -- a room of its own: its set file, its objects, its handlers
  if starspeed.vars.get("opened") == 1 then panel:state("open") end
end
```

- Leaving the room on top (the leave key, `r.leave`, an exit with `leave`) comes back to the one under it. A room it goes
  on to (`r.go_to`, an exit that names one) takes its place, over the same room.
- What the visited room has to tell goes by the script's variables (`starspeed.vars`), which both rooms read.
- The first room's sounds that loop go on under the other. Where a room on top played a tune, the first room's own last
  tune plays again as it comes back; a room that never asked for one (`music = "keep"`) leaves what is playing.
- Like `r.talk` it is for a thread that blocks (the room's function or an `on_click`), and not while a choice is up. A
  choice, a talk (`r.talk`) and the trade page can be asked for in the room on top as in any.
- A talk a room shows enters a room the same way, by its action `room:<name>`. In that room `r.talk` is an error, as in
  any room entered from a talk: two talks are never open at once.
- The game is not saved while a room is over a room: the save key is refused with the game's own words, and so is Save
  game, which the Pause menu shows greyed,
  and an automatic save waits, as in a page over a room. Loading a game works.
- A room that cannot be entered ends the first with an error that says why. At most 8 rooms are open one over another.

## Trade over a room

`r.trade{species = n, by = object}` opens the game's trade page with the species `n` (2 to 255) over the room, at the
prices a talk's `trade` action gives it, and waits until the player closes it: it gives back the number of deals made
on it. The page is the game's whole trade page (its layout's picture), the room under it as it was; its words and its
strip go on as the room comes back. `by` (an object, its handle or its id) is the **trader**: its `on_trade` is called
with `"open"` as the page opens and with `"close"` and the deals as it closes, before the thread that asked goes on, so
that the trader reacts where the player sees it: small-trade's Dobb turns to his shelves as the page opens, and after a
deal goes along the counter to put the goods away while he says so. A species with no prices, or a game without trade,
ends the room with an error that says so; with no game in hand it raises one. Like `r.talk`, it is for a thread that
blocks (the room's function or an `on_click`). A talk shown in the room opens the trade page over it too (its `trade`
action), and goes on as it closes. Trade that happens in the room itself (goods handed over on a table) is not offered:
the trade page keeps the game's prices, refusals and hold.

## A room's state from a talk

A [conversation](dialogue-graph.md#actions)'s action `room_state:<what>` changes the room the talk is shown in (in the
room, or on its own page over it), so that a graph needs no script to move the room on:

| Action | What it does |
|---|---|
| `room_state:<name>=<n>` | sets the room's variable `name` (the game's `room.<room>.<name>`, which `r.var` reads) to the whole number `n`; not `entered`, which the program keeps (refused, and by the check) |
| `room_state:state:<object>:<state>` | puts the object in a state |
| `room_state:show:<object>`, `room_state:hide:<object>` | shows it, hides it |
| `room_state:place:<object>:<x>,<y>` | puts it at a place (an actor that walks stops there) |
| `room_state:walk:<actor>:<x>,<y>`, `room_state:walk:<actor>:<object>` | walks an actor to a place, or to an object's `walk_to` (else its place); nothing waits |
| `room_state:face:<actor>:<way>` | turns an actor a way (`s`, `sw` ... `se`) |

A graph's conditions read the room's variables as any of the game's (`{"var": "room.store_room.asked", "op": ">=",
"value": 1}`). Where no room is shown, or the room has not the object, the state, or the walkable area asked for, the
action does nothing and the error stream says why; `starspeed-pack check` refuses an action it cannot read. A starspeed
from before format 6 says the action is one nothing knows, and does nothing.

## Pointing, keys and a pad

| Input | What it does |
|---|---|
| the pointer | points at the object under it (the topmost, by its area or its sprite's pixels): its name shows over it. What is under it is found again at every tick, so an object that moves under a still pointer, shows, hides or changes its frame is pointed at or let go as it does, and as a handler that blocks ends |
| a click (`room.act`, `mouse:left`) | acts on the object under the pointer: its `on_click` runs (where the room has a player's actor and the object a `walk_to`, as the actor arrives there: [walking](#the-players-actor)). A click on nothing walks the player's actor there, in a room with one; otherwise it does nothing |
| Tab, the arrows (but where they [walk the player's actor](#walking-with-the-arrow-keys)), a pad's shoulders (`room.next`, `room.previous`, `ui.*`) | point at the next object, or the one before (Shift-Tab, Left, Up, the left shoulder), in the order of their middles from left to right, then from top to bottom, round from the last to the first; a frame of the toolkit's highlight colour is drawn about it, unless the set file says `"outline": false` |
| Return, Space, a pad's South (`room.act`) | acts on the object pointed at; with none, points at the first |
| E, a pad's West (`room.act_near`); Space, a pad's North (`room.jump`) | only where [the keys play the actor](#playing-the-actor-with-the-keys): acts on the thing nearest to it; has it jump |
| Escape, a pad's East (`room.leave`) | leaves the room, whatever runs (unless it was registered with `leave = "script"`) |

While a handler that blocks runs (the room's function, or an `on_click`), nothing is pointed at, no name is shown and
no click, key or button but the leave key, the speech-skip key and a choice's keys ([above](#words-and-choices)) does
anything. The actions can be changed in the settings file
([controls](../../controls.md#actions)), and on the Settings' Keys page **Rooms**, which a game that registers rooms
offers (a game without rooms does not, as it does not offer Talks as menus).

### Keys of the script's own

A script can have keys of its own in its rooms: an inventory on I, say. It registers an action for rooms as it loads,
and gives it a function in each room that hears it:

```lua
local ss = starspeed
ss.register_action("mod.my-pack.inventory", { "key:i", "pad:north" }, "room")

ss.room("cabin", function(r)
  r.on_key("inventory", function(r) r.visit("inventory") end)   -- opens another room over this one
end)
```

- `r.on_key(action, fn)` takes the action's name, whole or without its `mod.<id>.`. It must be one the same script
  registered with `"room"`; any other raises an error. Given again, the new function takes the place of the old one, and
  `r.on_key(action, nil)` stops listening. It holds until the room is left: call it in the room's function.
- `fn(r)` runs as an `on_click` does, as a thread that blocks: it may wait, say words, put up a choice, visit another
  room or leave.
- It runs only while the room would take a click. A key pressed while a handler that blocks runs, at a choice, in a talk
  or while a page is over the room is not kept for later. Where the player's actor is on its way to act on something,
  it walks on and does not act.
- The room's own keys go first. Where one of them shares a key with the script's, both are heard, unless what the
  room's key did started a handler, sent the player's actor to act on something or left the room. The key does nothing with Alt held.
- The game warns as it starts of a key that two actions of a room share, and so does `starspeed-pack check`, unless the pack
  says it is [meant](packs.md#keys-that-are-shared-on-purpose-shared_keys). Free in every
  room are the letters and the digits; Tab, Return, Space, Escape, the arrows and F2 are taken.
- The action is on the Settings' Keys page **Mods**, where the player may give it other keys.
- An action opens a page over the chart and a cockpit, or is heard in rooms, not both. For one key that does both,
  register two actions with the same key: they are used on different screens and do not clash.

### Keys held down

`r.down(action)` says whether a key of an action is held now: true for as long as one is, and in the tick it goes down
in, however short the press. Asked in each tick, it steers something:

```lua
ss.register_action("mod.my-pack.fast", { "key:z", "pad:west" }, "room")

ss.room("bat_and_ball", { leave_hint = "%s to stop playing." }, function(r)
  local bat = r.object("bat")
  r.arrows("script")            -- the arrows are this script's
  r.point("ball")               -- and the act key acts on the ball
  r.thread(function()
    while true do
      local x, y = bat:at()
      local step = r.down("fast") and 8 or 4
      if r.down("ui.left") then x = math.max(x - step, 80) end
      if r.down("ui.right") then x = math.min(x + step, 1200) end
      bat:place(x, y)
      r.wait(1)
    end
  end)
end)
```

- The action is one the same script registered with `"room"`, by its name whole or without its `mod.<id>.`, or one of
  the program's: `ui.left`, `ui.right`, `ui.up`, `ui.down` (the arrows and a pad's directions), `room.act`, `room.next`
  and `room.previous`. Any other raises an error. The keys are those the player has given the action, a pad's buttons
  among them, and several may be down at once. (`room.act` has the left mouse button too.)
- It may be asked anywhere in the room's script: in a thread, a handler, an `on_frame`. A handler that blocks does not
  stop it.
- It is false while a choice or a talk is up, which have the keys then, and, for the script's own actions, while Alt is
  held. A key held as the room is entered, or as a page over it closes, counts once it is pressed again.
- What is held is part of a recording, as every key is: a replay is told the same.

`r.arrows("script")` takes the arrows from the room: they neither go through the things nor walk the player's actor.
What is pointed at then stays so, whatever the arrows do and wherever the pointer lies that is not over a thing, and the
act key acts on it. Tab and a pad's shoulders go on to the next thing, and the pointer points at what it is moved over.
`r.arrows("room")` gives them back. It holds until the room is left and is not kept in a saved game: the room's function
calls it again as it runs. An arrow at a choice, in a talk or in words of several pages does what it does in any room.

## Leaving and errors

The room is left by the leave key (unless `r.hold` holds the player there), by `r.leave`, or by an error. Left by the player or by `r.leave`, every thread of
the room's is dropped where it waits, a talk shown in it ends where it is (it tells `talk_left`, then ends as a talk
does: the species met, its standings held, `talk_closed`), and `on_leave` runs once. What a handler wrote before was written to the game at
once: a handler that writes what it decides in one go, before it shows it (as the lamp wheel settles a pull before the
reels turn), leaves nothing half done where the player leaves in the middle of it.

An error in the room's function, a handler or `on_leave`, or a technical ceiling one reaches (the mod's 64 MiB, the sounds asked for or the
names its frames fire in one tick: see [below](#technical-ceilings)), ends the room: the log says why, with the file and
the line; `on_leave` does not run; the mod stays on. So does a limit the pack sets on its scripts
([`script_instructions`](packs.md#a-limit-on-the-scripts-script_instructions)), which counts the instructions of a tick
for the room as a whole, however many threads it runs. Without one a tick lasts as long as the scripts do, and the
leave key is read at the next.

## Time, numbers and saving

Everything in a room goes by the game's clock, 70 ticks a second: the sprites' frames, the waits, the captions, the
words said and a choice's timeout. The
pointer is told in the room's units, never in the window's pixels, so a recording plays the same at any window size,
and nothing reads the wall clock. A room's own numbers (`r.random`) are seeded, as it is entered, from its script's
`seed`, its set file's and the number of times the game has entered it (the game's variable `room.<name>.entered`,
kept with the game): the same in a replay, and others at each entry. Nothing of the game's own numbers is
drawn, but for a room with `seed = "game"`.

So the first entry of a room plays the same numbers in every game, and the second its own same ones: enough for sparks,
and not for a game of chance. A room with `seed = "game"` has two of the game's random numbers drawn as it is entered,
and seeds its own with them: it plays others in every game, and still the same in a replay of the same one. A save made
in the room keeps where its numbers stand, so loading it does not deal again.

A game begun or loaded drops a room that is up, with its threads. What its script wrote to the game's variables and
store is in any save made after.

### A room with nothing under it

A new game may start in a room ([`rules/new_game.json`](packs.md#where-a-new-game-starts-rulesnew_gamejson)), and a game
saved where `room` is a checkpoint resumes in one. No page lies under such a room, so the player is never put out of the
game by it: the leave key and an exit `"leave"` open the Pause menu (go on, load, save, the Settings, end the game), and
the hint of the leave key is not shown. The rooms gone on to from it (an exit to a room, `r.go_to`) are the same.
`r.leave()` in its script still leaves the room, and the game goes back to its title.

### Saving in a room

A game may be saved in a room where its [`rules/saving.json`](saves.md#where-a-game-may-be-saved-rulessavingjson)
names a room inside a checkpoint, or a checkpoint itself:

```json
{"checkpoints": ["chart", "system_view"], "inside": {"room": "system_view"}}
```

```json
{"checkpoints": ["room"]}
```

The second (pack format 11) is for a game whose places are its rooms: the game resumes in the room itself, with nothing
under it, as [a new game that starts in a room](#a-room-with-nothing-under-it) begins. The rest of this section holds
for both; "its checkpoint" is then the room.

The checkpoint is the one the game resumes at under the room: `chart`, `system_page`, `system_view` or `cockpit`, made
at the system the ship is at. There, the save key (Alt with the guided missile's key, G) opens the save dialog over a
room **at rest**: entered, no handler that blocks running (the room's function, an `on_click`), no choice up, no talk
and no trade page up, and the player's actor not on its way to something it is to act on. Pressed while the room is
not at rest, the save is held, and the dialog opens as the room comes to rest. A held save is let go, and nothing
saved, where the room is left before it comes to rest (by the leave key, an exit or its script) or the load key is
pressed meanwhile: press the save key again where the game may be saved. The load key (Alt with L) opens the load
dialog there as anywhere. Nothing is saved from a page over a room (the trade page, a talk on its own page), and a 3D
scene is still never saved.

**Nothing pending is left behind.** A save in a room resumes at its checkpoint, made with the system the ship is at
alone: it could not bring back what is under way. So a room is not saved in, and the save key says why over the room
in the game's own words (its `rules/saving.json` `refusal`, else its line for a place it may not be saved at), for
three seconds:

- while a journey is under way (the drive, a meeting on the way, a fleet's warning), as the chart is not;
- while the cockpit under it holds a fight, a fleet that may fight (one near, closing or met), or the drive's rush, as
  the cockpit is not;
- in a room entered from a talk between ships met on a journey (and the rooms gone on to from it), as that talk is not.

A save made and loaded there would come back without the fight or the meeting: it is refused instead.

The saved game's `resume` names the checkpoint, and holds the room: its name, the arguments it was entered with, and its
state:

- its tick, where its own random numbers stand (so the next `r.random` is the same after a load), and the entry it was
  entered by;
- each object's state, whether it shows, its place, the words a pointer over it shows, and an actor's facing (an actor
  that walks is kept where it stands, in whole units: its walk is not kept).

Every text it keeps is judged on saving as on loading, so a save made is one that loads: the names of the room, its
entry, its objects and their states are names (as `id`s are named), an object's name is UTF-8 text of 1 to 4000
letters (`o:set_name` refuses bytes that are no UTF-8), and the arguments are a script's table of plain values (UTF-8
words), 64 tables deep at the most; what a load would refuse refuses the save, naming it.

Words said, captions, sounds, a choice up and the threads are not kept. Loaded, the game resumes at the checkpoint with
the room entered over it again: its objects are made as its set file has them, then stand as they were kept (an object
the script makes later takes what was kept of it as it is made), and its function runs again from its start, with
`r.loaded()` true, to give its objects their handlers again (a function that counts its entries, or says something as
it is entered, does so only where `r.loaded()` is false). Leaving it goes on at the checkpoint. The room's variables
(`r.var`) and everything its script wrote to the game are in the saved game as all of the game's variables are; a room
loaded is not counted as entered again (`room.<name>.entered`).

The saved room is read as a damaged or hostile file would be: every key and range is checked, and a wrong one refuses
the load, naming the place (the game stays as it was); a room no script registers now is not entered, and the game
loads at its checkpoint with a warning (where the room is the checkpoint, at the place a new game starts). A saved game made in a room by a game whose `rules/saving.json` no longer names
a room inside its checkpoint is refused. A saved game made before rooms could be saved loads as it did. What a room
keeps comes to 1 MiB at the most, a technical ceiling: past it the save is refused, naming it.

## Windows

A room on a ship or a station may have windows that show what is truly outside: the system's world, sun and stations
where they are, the ships about and the stars, on black. A window is a pane of the backdrop, named in the set file
(format 4); no script is needed:

```json
"windows": [
  {"id": "ahead", "corners": [[420, 285], [1500, 285], [1500, 415], [420, 415]], "glass": "tug_glass_ahead",
   "on": "ship", "eye": [0, 458, 151], "faces": [0, 0], "wide": 98, "high": 22}
]
```

| Key | Meaning | Default |
|---|---|---|
| `id` | its name, as an object's `id` is; no two windows share one | needed |
| `corners` | the pane's four corners in the room's picture, in the room's units: top left, top right, bottom right and bottom left, as one who looks out of it has them. A pane in a side wall, whose corners are no rectangle, has the view slanted as the wall is | needed |
| `glass` | the mask of the glass: a grey picture of `pictures/` (a PNG with no palette) as large as the box about the corners, white where the glass is and black where something is before it (a bar, a plant, a seat); a grey between shows the view partly | the whole pane is glass |
| `on` | what the room is on: `"ship"`, the player's ship, or a body of the system as scripts name it, such as `"sys.second"` | `"ship"` |
| `system` | the system that body is at, by its name: the window then looks out there wherever the ship is | the one the ship is at |
| `eye` | where the one who looks out stands: `[right, ahead, up]` in whole units from the middle of what the room is on | `[0, 0, 0]` |
| `faces` | the way the window looks from the nose of what the room is on, in whole degrees: `[right, up]`. `[-90, 0]` is a window in the left side | `[0, 0]` |
| `wide` | how many degrees are seen across the pane, 1 to 160 | needed |
| `high` | how many are seen from its top to its bottom, 1 to 160. Give it for a pane that the picture shows slanted: its corners then do not tell its shape | as the corners' shape has it |

The view is a picture, taken once as the room is first drawn and kept until the room is left: nothing in it moves, and
the room costs no more to draw than one more sprite. Entered again, the room looks out again. A room loaded with a
saved game looks out as it is entered. Nothing of the flight is changed by it, and nothing is saved.

What is seen:

- Where a flight waits under the room (the room was opened from the cockpit), it is that flight as it stands: the ship
  where it lies and turned as it is, and every other ship where it is. What lasts a moment (a blast, a beam) is left
  out.
- With no flight, it is the system with no ships about: the player's ship is at the port that holds it, or else where
  a ship arrives. Between the stars there are the stars alone.
- What the window is on is not seen in it, so no part of its own hull hides the view. Put the `eye` where the room is.
- The stars, and the colours, are those of the cockpit's window (`layouts/cockpit.json`).

The backdrop's own painting is what shows where the game cannot look out: a window on `"sys.second"` at a system that
has none, or a game whose flights are not in the wide world. Paint there what may stand for the view, with a black sky.
A window lies over the backdrop and under everything else: the objects, the actors and the walk-behinds. What a
walk-behind has of the glass is not drawn again.

## Particles

A little dust in a beam of light, a wisp of steam from a valve, a drip from a pipe. The kinds of particles are the
pack's, in `content/particles.json` (see [lighting](lighting.md#particles)), and `emitters` of the set file (format 5)
says where in the room they leave. No script is needed:

```json
"emitters": [
  {"id": "valve", "effect": "steam", "at": [440, 570], "facing": [1, -3], "baseline": 760},
  {"id": "beam", "effect": "dust", "at": [900, 380], "area": {"poly": [[0, 0], [240, 0], [500, 600], [150, 600]]}}
]
```

| Key | Meaning | Default |
|---|---|---|
| `id` | its name, as an object's `id` is; no two emitters share one | needed |
| `effect` | the kind of particles, by its name in `content/particles.json`; the kind must have a `rate` | needed |
| `at` | where the particles leave, in the room's units | needed |
| `area` | a `box` or a `poly`, given from `at` as an object's is: the particles leave from anywhere in it | they leave from `at` |
| `facing` | the way they leave, `[across, down]`, of any length | `[0, -1]`, up |
| `baseline` | the depth line: the particles are drawn among the objects, actors and walk-behinds of layer 0 in the order of this `y`, over one of the same `y`. An actor who stands nearer hides them, and one who stands farther is behind them | in front of everything but words |

In a room, a kind's `size`, `length` and `speed` are in the room's units, and a room has air. Three keys of a kind are
for that, and do nothing in a 3D scene, which is in space:

| Key | Meaning | Default |
|---|---|---|
| `fall` | how much faster a particle falls each second, in units a second; below 0 it rises | 0 |
| `drag` | how quickly the air slows it, 0 (not at all) to 20 (at once) | 0 |
| `sway` | how many units it wanders to each side | 0 |

Dust that hangs in the air should come up as well as thin out: `"fade": [30, 40]`. A drip that ends at the floor does
not thin out: `"fade": [0, 0]`, with a `life` as long as its fall. (One that falls `h` units with a `fall` of `g` takes
the square root of `2 h / g` seconds.)

```json
{"dust": {"shape": "dot", "colours": [[190, 200, 215]], "size": [1.5, 1.5], "life": 8, "speed": [2, 8], "spread": 180,
          "rate": 4, "sway": 14, "fade": [30, 40], "strength": 50},
 "steam": {"shape": "puff", "colours": [[190, 200, 212]], "size": [3, 26], "life": 2.4, "speed": [50, 80], "spread": 10,
           "rate": 9, "fall": -20, "drag": 0.8, "sway": 5, "fade": [10, 80], "strength": 12},
 "drip": {"shape": "streak", "colours": [[150, 190, 220]], "size": [1, 1], "length": 9, "life": 0.7, "rate": 0.4,
          "fall": 900, "fade": [0, 0], "strength": 70}}
```

Particles are drawn where the pack has `content/lighting.json` (`{}` is enough) and the player has
[lights and particles](lighting.md#the-players-choice) at Medium or High: from the start with a graphics card, and
without one where the player chose it. They stand still in photo mode. Nothing of the room reads them and nothing of
them is saved, so a recording plays the same at every setting. An emitter runs as long as the room is shown, as if it
always had. One picture has as many particles as [a 3D scene's](lighting.md#particles) at most; past that every emitter
of the room gives off fewer. `particles` in `content/lighting.json` turns all of them up and down.

A graphics card draws those in front by itself. Those at a depth line with others in front of them are drawn by the
processor, which costs more: one depth line, or none, is best for slow machines. The emitters of a room may have 4
different depth lines at most, besides those in front of everything.

## 3D models in a room

Where a room names a sprite it may name a 3D model: `"ships:marine"` is the mesh `marine` of
[`models/ships.json`](ship-content.md). The model is then drawn anew as it moves, so a person turns to any side, goes
from one movement over into the next, has a face that changes and a mouth that speaks, and holds things. Everything else
of a room is the same for both: states, walking, pointing, words, walk-behinds, shadows, lamps and saving. So a pack can
put a model in a sprite's place, or a sprite in a model's, and its script stays as it is.

```json
{
  "format": 7,
  "backdrop": "bay",
  "camera": {"down": 20, "scale": 480},
  "objects": [
    {"id": "crate", "name": "A crate", "sprite": "ships:crate", "height": 90, "turn": 25, "at": [900, 560]},
    {"id": "hammer", "sprite": "ships:hammer", "held": {"by": "mate", "part": "item_r"}}
  ],
  "actors": [
    {"id": "crew", "costume": "ships:astronaut", "at": [420, 560], "player": true},
    {"id": "mate", "name": "A mate", "costume": "ships:marine", "at": [820, 600]}
  ],
  "walkable": [{"outline": [[40, 460], [1240, 460], [1240, 690], [40, 690]]}]
}
```

This takes a set file of format 7 and `format = 13` in `game.toml`. The bay of the example pack
`packs/examples/small-outpost` is such a room, and its hangar is the same kind of room with sprites drawn from the same
models.

An object or an actor that is a model may have these keys too:

| Key | Meaning | Default |
|---|---|---|
| `height` | how tall the model is, in the room's units, at a scale of 100 percent | by the camera's `scale` |
| `origin` | `"feet"`: the middle of the model's foot is at its `at`; `"model"`: the model's own origin is | `"feet"` |
| `turn` | of an object: how far it is turned, in whole degrees, -360 to 360. 0 has its front to the viewer, 90 to the right of the picture. An actor has its `facing` | 0 |
| `held` | `{"by": id, "part": name, "offset": [right, ahead, up], "turn": [heading, pitch, roll]}`: a part of another model of the room holds it, as [in a 3D scene](scenes-3d.md#held-by-a-part-of-a-model). `offset` is in the units of the models | not held |

### What a model plays

The tags of a model are its clips, by their names: `mate:play("Wave")`, or `"tag": "Work"` for an object. A clip's name in
small letters does as well. A name may end in a way (`wave_e`), and the model then turns that way as it plays.

- **An actor** stands, walks and talks by the names `stand`, `walk` and `talk`, and an object without `states` plays `idle`. They
  are the clips `Stand` or `Idle`, `Walk` and `Talk`, in any case. The model needs no clip for each way, because it turns.
- **Where the clips have other names**, the list of the models says which are meant, and how they are played:

  ```json
  {"meshes": [{"name": "marine", "file": "marine.glb", "scale": 24, "radius": 54,
               "actions": {"walk": "Stroll", "hammer": {"clip": "Work", "loop": true},
                           "back_off": {"clip": "Stroll", "speed": -60, "loop": true}}}]}
  ```

  An action is a clip's name, or an object with the `clip`, its `speed` in per cent (below 0: backwards), `loop`, and
  `blend`, the ticks the model takes to come to it from what it did before (12 if left out, 0: at once).
- **What goes round.** `idle`, `stand`, `walk` and `talk` go round until something else is played. Any other clip plays
  once and then stays on its last moment, unless its action says `"loop": true`.
- **Without a clip** to stand in, the model stands as its file has it. Without one to walk in it slides over the floor,
  and `starspeed-pack check` warns of it.
- **[Marks](scenes-3d.md#marks-in-a-clip)** in a clip are what a sprite's events are: the object's `on_frame` is called
  with the mark's name. A mark's `sound` is heard by itself while the object is shown.
- **Turning.** A model turns by the shorter way, a half turn in a third of a second. An actor faces exactly along its walk, as the
  floor lies in the picture, and toward the middle of what it is to face. `a:facing()` still answers the nearest
  of the eight ways. How fast it walks and where it can go are as for any actor.

### Calls of a model

| Call | What it does |
|---|---|
| `o:express(name, {level, ticks, ease})` | its face comes to an [expression](scenes-3d.md#faces) of the model's list, or to one of its shapes, `level` per cent of it (100), in `ticks` (0), by `ease` (`"linear"`, `"in"`, `"out"`, `"in_out"`). `o:express(false)` takes it away |
| `o:shape(name, level, {ticks, ease})` | one shape of its face comes to `level` per cent, and the others stay as they are |
| `o:turn(degrees)` | turns it to an angle, -360 to 360: 0 to the viewer, 90 to the right of the picture |
| `o:held{by, part, offset, turn}` | another model of the room holds it from now on: `by` is a handle or an id, and the rest is as in the key `held`. `o:held(false)` lets go of it, and it then stands where the other did. `o:held()` answers the id of the one that holds it, or nil |

**The mouth** moves by itself while the object says a line (`r.say{by = ...}`, and a talk in the room), as
[in a 3D scene](scenes-3d.md#faces), whether it has a clip to talk in or not. The states of a talk may say
[how the face looks](dialogue-graph.md#the-look-of-the-speaker). `tag = false` in `r.say` keeps the clip it
plays.

**What is held** goes with the hand that holds it: it is drawn with its holder, in front of it or behind it as it lies, and the
pointer finds the holder there. It may hold something itself. It is not drawn while either of the two is hidden.

A call for a sprite says so in an error, and so does a name that the model has not.

### The camera and the light

The room's `camera` says how all its models are seen. The keys `down` and `light` mean what they do for
[`starspeed-pack sprite render`](sprites.md#sprites-from-3d-models), so a model can stand beside sprites made with the same numbers:

| Key of `camera` | Meaning | Default |
|---|---|---|
| `down` | how far it looks down on them, in whole degrees, -90 to 90 | 0 |
| `scale` | how many of the room's units a unit of the models is, in per cent, 1 to 10000000. A sprite drawn with `--scale S` from a model whose list says `"scale": L` is as large at 100 × S / L | 100 |
| `wide` | how many degrees the room's whole width takes in, 0 to 160, where the backdrop has a perspective. A person at the side is then seen a little from the side, and one far off from less far above. 0: none | 0 |
| `pixels` | `"room"`: a model's pixels are as large as the room's units, like a sprite's. `"window"`: as small as the window's | `"room"` |
| `colours` | `"palette"`: the palette's colours alone, with hard edges. `"full"`: all colours, with soft edges | as the backdrop is |
| `walk` | `"picture"`: an actor walks as fast on the picture whichever way it goes, like a sprite. `"floor"`: one that is a model walks [as fast on the floor](#walking-on-the-floor-as-it-is-seen) | `"picture"` |

| Key of `light` | Meaning | Default |
|---|---|---|
| `round` | where the light comes from, in degrees round from the viewer: -90 from the left, 90 from the right | -45 |
| `up` | how far above it is, in degrees, -90 to 90 | 35 |
| `strength` | how much of its colour a face has from it, in per cent, 0 to 1000 | 65 |
| `everywhere` | how much every face has without it, in per cent, 0 to 100 | 35 |

**How large they are where they stand** is the room's `scale`, as for sprites; the camera's `wide` bends how a model
looks and does not change where it is.

**To match a picture made in 3D** (in Blender, say), give the room the picture's own camera. With the picture's
width `W`, its field of view across `wide` and the camera `H` above the floor, one unit of the floor at the row `y` is as
large as

```
focal = W / 2 / tan(wide / 2)
pixels(y) = focal / H * (sin(down) + (y - middle) / focal * cos(down))
```

This is a straight line in `y`, which is what the room's `scale` is: give `camera.scale` the pixels of one row (times 100, over
the `scale` of the models' list), and the `far` and `near` of `scale` the share of two other rows. `tools/bay.py` of small-outpost
draws its backdrop and prints these numbers.

### Walking on the floor as it is seen

A floor seen at a slant has its far side near its near one on the picture: at 20 degrees, a step toward the viewer is
about a third as long there as a step to the side. An actor that goes as fast both ways on the picture then crosses three
times as much floor with each step toward the viewer, and its feet glide. With `"walk": "floor"` in the room's `camera`

```json
"camera": {"down": 20, "wide": 44, "scale": 484, "walk": "floor"}
```

- **its speed is even on the floor.** An actor's `speed` is what it goes straight across the picture. Up, down and aslant it
  goes as much slower on the picture as the camera (`down`, and `wide` where it is given) has the floor look shorter there. The
  room's `scale` slows it farther off as before (`scale_speed`), which is right for a floor too.
- **it is turned the way it goes on the floor.** With a perspective, one at the side of the room that walks straight up the picture
  goes a little aside on the floor, and is turned so.
- **Everything else is as it was:** the way it takes (the shortest on the picture), where a walk ends and what waits for it, corners,
  walk-behinds, the arrow keys. A walk into the room only takes longer. Sprites walk as they do in any room.
- It is counted in whole numbers, and a saved game and a replay need nothing more.

The camera has to look down on the floor. Where it sees the floor nearly along itself (under about 4 degrees), or above the
horizon, the floor is taken as 16 times as deep as it looks, and `starspeed-pack check` warns where the walkable area goes there.

**The steps have to fit the speed.** The clip walks on its spot, so its feet stay where they are put down only at one
speed:

```
speed = two steps of the clip, in the model's own units × the scale of the models' list × camera.scale / 100
        × the action's speed / 100 / the clip's length in seconds
```

(With a `height` in place of the camera's `scale`, the room's units to one of the model's are the `height` over the model's own.)
Choose the one and work out the other: the actor's `speed` in the set file, or the `speed` of the action `walk` in the models'
list. With `"walk": "floor"` it then fits whichever way the actor goes.

### How a model is drawn

The processor paints each model into a small picture of its own, which is then drawn where a sprite's frame would be.
It looks at each pixel in four places, so the edges are smooth. The picture is the same with a graphics card and without.

- **In a room in full colour** the model has its own colours and pictures, and soft edges.
- **In a room on a palette**, at a low resolution for instance, each pixel takes the nearest entry of the palette (entries
  240 to 255, the toolkit's, are left out), and a pixel is there or not: the model looks like a sprite drawn on that palette.
  A game that draws in 256 colours alone has it so in every room. `"colours"` chooses otherwise for one room.
- **The pixels** are the room's. In a room of 320 by 200 a person is made of as few pixels as a sprite there.
  `"pixels": "window"` draws them as fine as the window can show, which suits a picture that is itself finer than
  the room's units and costs a slow machine more.
- **Patterns, markings and glass** of [`content/model_looks.json`](ship-content.md) are not painted on them, as they are not
  on a sprite made from a model, and neither are the lamps and particles on a model's parts.
- **What it costs** goes by the pixels they cover and by their triangles. One that stands still and plays nothing is painted
  once. Those that move are painted each time the picture is drawn, on up to four processor cores at once. Where more than four of them move, each
  is painted every second tick, 35 times a second, in turns; where it stands still changes at every tick. A model of a
  few hundred triangles costs about a third of what one of 20 thousand does, so a crowd does well with simple models.

### What is saved

A saved game keeps what it keeps of any object, and of a model also how it is turned, the look of its face, and who
holds it. As with sprites, what it was playing is not kept. Everything a model does goes by the room's ticks, so a
replay shows it the same. What is drawn never changes where anybody can walk or what a click finds: that goes by a box about
the model as it stands.

## The light on people

### Shadows

Each actor has a soft shadow on the floor under its feet. It needs no key: it goes where the actor walks and stands, as
wide as its feet are apart in its costume's `stand_s`, and it is smaller and larger with the actor by the room's `scale`. Other
people, walk-behinds and objects nearer than the actor cover it, and it lies under the feet of a person who stands just
behind. One who rides a lift (`a:raise`) has it on the lift's floor.

- **A costume with a shadow of its own** painted in it ([sprites in full colour](sprites.md#a-sprite-in-full-colour) often
  have one) is given no second one. The game sees it by the dark, half-clear pixels at the feet. A palette costume whose
  shadow is a blot of solid pixels cannot be told so: give its actor `"shadow": 0`.
- **An actor that hangs over the floor**, its picture ending well above its origin (a part someone carries, a lamp), is given
  none, unless it asks with a `shadow` of its own.
- **How strong** it is, 0 (none) to 200 percent, is said by the first of these that says anything: the actor's own `shadow`
  (which draws one even where the costume has one painted), the room's `"people": {"shadow": 60}`, and `people_shadow` in
  [`content/lighting.json`](lighting.md) for the whole game. Else it is 100.
- **An object** has none, unless it asks with a `shadow` of its own: a person who stands behind a counter as an object, a crate, a
  drone.

The player's choice **Off** under [lights and particles](lighting.md#the-players-choice) leaves them out. They cost a slow
machine next to nothing, so every other choice has them, with a graphics card and without one. A picture made of 256 colours alone
(a test's) has none.

### The light of lamps

A room says where its lamps are and what colour they shine (format 6), and the actors near them take on that colour:

```json
"lamps": [
  {"id": "red", "at": [300, 180], "colour": [255, 60, 40], "reach": 260},
  {"id": "blue", "at": [900, 180], "colour": [60, 110, 255], "reach": 320, "strength": 80},
  {"id": "fire", "at": [620, 520], "colour": [255, 150, 60], "reach": 240, "flicker": 40}
]
```

| Key | Meaning | Default |
|---|---|---|
| `id` | its name, as an object's `id` is; no two lamps share one | needed |
| `at` | where it is in the picture, in the room's units | needed |
| `colour` | the colour of its light: red, green and blue, 0 to 255 each. A dark colour is a weak light | needed |
| `reach` | how far its light goes, in the room's units, 1 to 65536: it is strongest at the lamp and thins out to nothing there | needed |
| `strength` | how strong its light is, 0 to 200 percent | 100 |
| `flicker` | how much of its light comes and goes as a flame's does, 0 to 100 percent | 0: it burns evenly |

- **Only people are lit.** The lamp itself, and its light on the walls and the floor, are painted in the backdrop: a room says
  here where they are. There may be as many lamps as the room needs.
- **Walking from one lamp to another** goes smoothly from the one's colour to the other's, and between two lamps they mix. The distance is
  counted from the lamp to the nearest point of the person, from the feet to the head, so a lamp that hangs overhead
  lights whoever walks under it.
- **It is a tint.** A person keeps some of each of their own colours however many lamps shine, what is dark on them stays darker
  than what is light, and out of every lamp's reach they are as they were drawn. A white lamp makes them a little lighter.
- **A colour acts by how bright it looks.** At the same `strength` a green lamp does more than a red one and a red one more
  than a blue one, and a strong colour tints a person without making them red or green all over: see
  [the colour of a light](lighting.md#the-colour-of-a-light).
- **How strongly** it falls on them, 0 (not at all) to 200 percent, is said by the first of these that says anything: the
  actor's own `light`, the room's `"people": {"light": 80}`, and `people_light` in [`content/lighting.json`](lighting.md).
  Else it is 100. An object is lit only where it has a `light` of its own.
- **A script** turns a lamp up and down: `r.lamp("red", 50)` sets it to half of its light and `r.lamp("red", 0)` puts it out, at once.
  A save does not keep it: the room's function sets it again. The lamp in the picture is an object of the room's or the backdrop's, and
  the script changes that itself (`o:set_state`).

Costumes on a palette are lit as those in full colour are, with a graphics card and without one. The player's choice **Off** under
[lights and particles](lighting.md#the-players-choice) leaves the light out. A person is drawn anew only as the light on them
changes, so one who stands by a lamp that burns evenly costs nothing more; `flicker` has those near the lamp drawn anew most ticks.

## Drawing

A room is drawn as every page is, through the renderer's calls: the colour under everything, the backdrop, what its
[windows](#windows) show, the objects
and actors in their order with the walk-behinds and the [particles](#particles) that have a depth line among them (their sprites' frames, with their layers; see
[sprites](sprites.md#drawing); an actor, or an object that is `scaled`, at its scale, stretched nearest-neighbour about its feet from where its frame's
top left corner scales to where its bottom right one does, each rounded down, and its hit test and the place of its
words scaled the same), the particles in front of everything, the captions, the words
said in their boxes (in the order said), the strip of a choice, and over the object pointed at its name in a panel of
the toolkit's colours (and a frame about it where the keys chose it, unless the set file says `"outline": false`). The
software and the GPU pictures are the same (but for the edges of particles, which may differ by a little). The palette is the backdrop's (of a backdrop in full colour, the game's; with neither, that of the first object's
sprite that has one), with the toolkit's colours in entries 240 to 255: draw a room's pictures in entries below 240.

### A backdrop in full colour

A backdrop may be an RGB or RGBA PNG in place of a palette picture: painted wood, a sunset and soft shadows keep every
colour they have. Nothing is said in the set file: the picture `pictures/<backdrop>.png` is simply in full colour. Each
pixel is shown in its own colour, by a graphics card and without one, and everything of the room is drawn over it as
over any other backdrop: windows, actors, walk-behinds, particles, words and photo mode.

- **A game may say `truecolour = false`** (under `[display]` in `game.toml`, see [the
  display](packs.md#the-window-and-the-picture-display)). It shows the backdrop in its own colours all the
  same, a pixel to a unit, and is drawn as before everywhere else: its pages, its letters and its rooms on the palette
  do not change. It has none of what true colour brings, such as [particles](#particles).
- **The palette of the rest** is the game's (that of [the colours file](packs.md#the-colours-file-coloursjson) and of the picture behind the menus): the sprites, the room's `colour` and
  the words are drawn in it. Where the colours file is all there is, the entries it does not give are those of the first
  object's sprite that has a palette. A sprite may be [in full colour](sprites.md#a-sprite-in-full-colour) too, with a soft shadow of
  its own.
- **Clear pixels** (alpha 0) show the room's `colour`. A half-clear pixel is laid on that colour as the room is entered, and a
  walk-behind has it so.
- **Its size** is the room's, a pixel to a unit, as a palette picture's is. In memory it takes four times as much (a
  picture of 1280 by 720 is 3.5 MiB).

[A map of the Tiled editor](tiled-rooms.md#full-colour) can be drawn into such a picture.

## Checking rooms

`starspeed-pack check` reads every set file of `rooms/` (the pack's and its bundled mods') as the game reads it and
judges it against the pack: its backdrop is a picture the pack has (a warning where the room says a space of another
size), each object's sprite is one it has, with every tag its states play, and an object wholly off the room's space is
a warning. With the game's scripts loaded as the launcher loads them, it refuses a room registered with a set file that
is not there and a conversation action that names a room no script registers, and warns of a set file no room is
entered with. A pack with rooms (a set file, or a room its scripts register) that does not say `format = 4` is a fault.
A sprite that only a room's set file names is not one "no one shows". A room's `talks` are judged: a talk of a species
the game's list of conversations has none of is a fault, as is any talk where `subsystems` in `game.toml` leaves out
`talks`, and one said by an object or actor its set file has not is a warning
(its script may make it with `r.object` first). A box `speech` of `layouts/boxes.json` that is not a words box, or
`strip` that is not an answers box, is a fault: the game would leave it out. What a call is given (an object, a tag,
an answer, a default) is checked as it is called, and raises an error naming the call.

A room's walking is judged too. Faults: an actor's costume that cannot be had, or that lacks a tag an actor stands or
walks by (naming them); a walkable area or a walk-behind the reader refuses (above); a set file of format 2 in a pack
that does not say `format = 5`. Warnings: an actor standing outside every walkable area (its first walk goes straight
to the nearest one), a player's actor in a room with no walkable areas, an object's `walk_to` outside every walkable
area or that the player's actor cannot reach from where it stands (from outside every area, from the nearest one, as
the game walks it; it walks to the nearest point it can reach), a
`walk_to` in a room with no player's actor (the object is acted on where it is), and walk-behinds in a room with no
backdrop. A sprite that only an actor's `costume` names is not one "no one shows".

A map of the Tiled editor beside a set file (`rooms/<name>.tmj`, which the set file is imported from) is imported
again as the check runs: a set file that is no longer what the map imports to is a warning, as are a map that cannot
be imported, a map with no set file beside it, and a backdrop that is not what the map's tiles are drawn as ([rooms drawn in Tiled](tiled-rooms.md#room-import)).

Of a room's [3D models](#3d-models-in-a-room) these are faults: a model the pack's lists have not or whose file cannot be read,
a state that plays a clip it has not, one held by something that is no model of the room, by a part that one has not
or by what it holds itself, and a set file of format 7 in a pack that does not say `format = 13`. An actor whose model has no
clip to walk in is a warning.

Entries and exits are judged too. Faults: a room named by an entry its set file has not (a talk's
`room:<name>:<entry>`, a menu line's or a sequence step's `entry`, an exit's `entry`), an exit, a menu line or a sequence
step that names a room no script registers, a `room_state:` action that cannot be read, and a pack with a set file of
format 3, a menu line or a sequence step that enters a room, `room:<name>:<entry>`, `room_state:` or a room inside a
checkpoint of `rules/saving.json` that does not say `format = 6`.

[Windows](#windows) are judged too. Faults: a `glass` that is no picture of the pack's, that is not a grey picture or
that is not the size of the box about the corners (naming both sizes), a `system` the pack has not, a body the
system it names has not, and a set file of format 4 in a pack that does not say `format = 7`. Warnings: a pane wholly
off the room's space, windows in a room with no backdrop or in a game whose flights are not in the wide world, and a
`system` for a window on the player's ship.

[Emitters](#particles) are judged too. Faults: an `effect` that is no kind of particles of the pack's or has no `rate`,
and a set file of format 5 in a pack that does not say `format = 8`. Warnings: an emitter none of whose particles come
into the room, and emitters in a pack with no `content/lighting.json`, which draws none.

What a room's script does is known only by playing it. `starspeed --data <game> --walk`
([testing](testing.md#walking-every-screen)) enters each room a script registers, in the walk's new game, as its set
file puts its actors and then by each of its entries, and from each acts on each object pointed at as it first waits for
the player, as the keys act on it (the player's actor walking to its `walk_to` first): each choice met is answered at
once (its default first, then each other answer shown, as a [3D scene's branches](scenes-3d.md#checking-scenes) are; a
talk's offers the first first, and each in turn where the talk comes back to them), words a handler waits on are skipped
at once, and a page opened over the room (the trade page, a talk's own page) is closed at once. A room is `not made`,
naming the entry, the object and the answers given, where it cannot be entered, its script fails, its picture is all one
colour as it first waits for the player, the player's actor ends short of an object's `walk_to` (it cannot reach it), or
its function or a handler has not returned after 36,000 ticks (`--walk-ticks N`: N), waiting for nothing the player
does:

    walk: room (store_room): made (10 clicks)
    walk: room (store_room): not made: acting on 'ledger': the player's actor ends short of the walk_to of 'ledger' (it cannot reach it)

**What the walk covers, and what it does not.** From each entry (and as the set file puts its actors) the walk first
acts on every object once, each choice at its default, so that whatever a handler does from that entry is met for
every object; then it plays the branches, the other answers of the choices met, object by object, for each object
whose branches no earlier entry has walked: a talk whose answers loop is the same tree from every entry, and is walked
once, from the first entry that meets it. Each entry has its own playings, 1024 at the most, and the room 16384 in all
([technical ceilings](#technical-ceilings)): past an entry's, the walk goes on to the next entry, and says so (`from
the entry 'workshop', stopped at the walk's technical ceiling of 1024 playings`); past the room's, it stops. Not
covered: a branch of a later entry where it differs from the first's, sequences of objects (each playing enters the
room afresh and acts on one object; what one object leaves the game's variables at is kept for the next, so the
order of the room's objects decides what each sees), places of the floor clicked, and an answer of a choice beyond the
ceilings. Recordings cover what the walk does not.

## Trying a room

```
starspeed --data <game> --room <name> [--entry <entry>] [--args JSON] [--clicks "x,y;x,y;..."] [--answers N,N,...] [--ticks N] [--shot FILE.png [--shot-tick N]]
```

enters the room alone in a new game (thrown away; the cluster the walk begins in; what the game's scripts ask to have
opened as it begins, an opening scene, is not opened), by `--entry` where one is given, with `--args` as its arguments,
in a window or, with `--shot` or `--ticks`, with none. `--clicks` are clicks at places of the room (in its units, not
the window's pixels), each made as the room next takes the player's clicks (at rest, the player's actor not on its way
to something). `--answers` plays it with no player, as the walk does: its choices answered at once, in order (past their
end, or for an answer not shown, the default; a talk's first offer, and each in turn where the talk comes back to the
same offers), words a handler waits on skipped at once, and a page opened over it closed at once; without it the room
waits for the player's keys, which a window has and a run without one has not. `--shot` writes the picture after the
room's tick `--shot-tick` (0 by default); without `--ticks` the run ends as the picture is written, where the room then
waits for the player, else as the room is left. It prints how it ended (`room store_room: left at tick N`, or `in the
room after N ticks`, the ticks it played). Without `--ticks`, a run with no window stops after 360,000 ticks, a
technical ceiling.

To see what a set file says without starting the game, `starspeed-pack room preview rooms/<name>.json` draws its
walkable areas, holes, objects' areas, exits, entries, windows, emitters, walk-behinds and scale line over its backdrop
([the preview](tiled-rooms.md#the-preview)).

For an editor, [`docs/modding/lua/starspeed.lua`](../lua/starspeed.lua) gives the room calls' arguments as annotations
of the Lua language server (LuaLS).

## Technical ceilings

There is no limit to how long a room is played, how many times it is entered, or how many objects, actors, states,
captions or walks it has but these, kept only so that a damaged or hostile file or script cannot run the program out of memory or out of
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
| corners of a room's walkable areas, their holes' counted | 256 |
| holes of one walkable area | 85 |
| the work of joining the corners of a room's walkable areas, all of them together (which see which), as the room is entered and as its set file is read | 16000000 edge tests: past it the set file is refused |
| walks asked for in one tick of a room (each finds a way: `a:walk_to`, a click) | 16: the call past it raises an error, and a click past it does nothing (neither walks nor acts) |
| the work of the ways found in one tick of a room, all together | 4000000 edge tests: the walk past it is refused as the 17th walk is (the walk the actor was on goes on) |
| walk-behinds of a room | 256 (each of 3 to 256 corners) |
| the boxes about a room's walk-behinds (each cut from the backdrop once, as the room is entered) | 16777216 units all told |
| windows of a room | 64 |
| the box about a window's corners, and the view drawn for it (its height follows `high`) | 4096 units either way, and 16777216 units for all of a room's windows, each counted by the larger of the two |
| emitters of a room, and the depth lines (`baseline`) they have between them | 64, 4 |
| a window's `eye` | 1048576 units either way |
| an actor's speed | 65536 units a second |
| entries of a room's set file | 256 |
| rooms open one over another (`r.visit`, a talk's `room:`) | 8: the next is not entered, and the room that asked for it ends with an error |
| rooms gone through one after another, each left for the next at its first tick (`r.go_to`, an exit) | 16: the room past it is left, not gone on from |
| what a saved game keeps of a room (its name, arguments and state, as JSON) | 1 MiB: past it the save is refused |
| a saved room's tick | 9223372036854775807 |
| tables inside tables in the arguments a saved game keeps of a room | 64 deep |
| a room's variable (`r.set_var`, `room_state:<name>=<n>`) | -2147483647 to 2147483647 |
| the walk's playings from one entry of a room (entering it, its objects and the branches of their choices) | 1024: no more branches are kept to play than that leaves, and the walk goes on to the next entry |
| the walk's playings of one room, all its entries' together | 16384: the walk of the room stops |
| the objects and lists inside each other in a saved game's text | 256 (see [saves](saves.md#the-saved-game-of-a-game-of-its-own)) |
| the walk's ticks of one playing of a room | 36,000 (`--walk-ticks` sets another) |
| a scale | 400 percent |
| the ticks of one wait or one caption | 2147483647 |
| the instructions run in one tick of the room, by all its threads, handlers and `on_leave` together | no limit, or the one the pack sets on a call ([`script_instructions`](packs.md#a-limit-on-the-scripts-script_instructions)) |
| the memory of the script | 64 MiB (the sandbox's, shared with its handlers) |
