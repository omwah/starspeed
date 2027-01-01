---@meta
-- Annotations of the 3D scene and room calls and the variables of the `starspeed` table, for an editor's completion
-- and its checks of argument types (the comments of the Lua language server, LuaLS). Nothing here runs: the program
-- gives the calls.
-- Put this folder in the editor's library (LuaLS: "Lua.workspace.library") to have them.
--
-- What each call does is told in docs/modding/experimental/scenes-3d.md and rooms.md; the rest of the table in
-- docs/modding/experimental/README.md. Experimental: a later version may change any of it.

---@alias starspeed.ease "linear"|"in"|"out"|"in_out"

---A place: three whole numbers (x right, y ahead, z up, in whole units of the wide world), "sys.arrival", or a
---place found from a body.
---@alias starspeed.place integer[]|"sys.arrival"|starspeed.place_of|starspeed.place_dock|starspeed.place_toward

---@class starspeed.place_of
---@field of starspeed.body|string the body (of the scene or of its star system) the place is measured from
---@field at? integer[] {x, y, z} in the body's own axes (right, ahead, up), from its middle
---@field optional? boolean where the scene has not the body, the call does nothing

---@class starspeed.place_dock
---@field dock string "sys.<body>.dock": the docking place of a star system's body
---@field offset? integer[] {x, y, z} along the docking place's axes, from its mark
---@field turn? "dock" a body put or moved there takes the mark's attitude
---@field optional? boolean

---@class starspeed.place_toward
---@field toward starspeed.body|string a body (one of the sky too)
---@field distance integer whole units from the origin toward it
---@field optional? boolean

---A colour: a palette entry (0 to 255), {red, green, blue} (0 to 255 each) or a name of the pack's colours.json.
---@alias starspeed.colour integer|integer[]|string

---@alias starspeed.box string|starspeed.box_keys

---A box's keys, over the scene's box of its kind (docs/modding/experimental/layouts-boxes.md).
---@class starspeed.box_keys
---@field kind? "words"|"answers"|"menu"
---@field x? integer
---@field y? integer
---@field w? integer
---@field h? integer
---@field width? integer
---@field step? integer
---@field rows? integer
---@field padding? integer
---@field font? string a font of the game's (fonts/<name>.json)
---@field colour? starspeed.colour
---@field panel? starspeed.colour (-1: not drawn)
---@field frame? starspeed.colour (-1: not drawn)
---@field speaker? boolean
---@field align? "left"|"centre"|"right"

---@class starspeed.scene_options
---@field skip? "escape"|"any"|"none" what skips the scene (default "escape")
---@field music? string "keep" (the default), "silence" or a cue of cues.json: the tune at the scene's start
---@field music_after? "keep"|"stop" the tune as the scene ends (default "keep")
---@field on_skip? fun(s: starspeed.scene, args: table) run once as the player skips the scene; it cannot wait
---@field on_end? fun(s: starspeed.scene, args: table) run once as the scene ends by itself; it cannot wait
---@field seed? integer the scene's own random numbers' seed, 0 to 2147483647 (default 1)
---@field set? string|false its set file's name in scenes/3d/ (default: the scene's name), or false: none
---@field walk_args? table[] the argument tables `starspeed --walk` plays it with (default: one empty table)

---@class starspeed.play_options
---@field once? boolean a scene the game has seen begin is not played again in that game (default true)
---@field place? "before"|"after"|"instead" where the scene goes at the moment whose handler asks for it

---A body of the scene (its handle): good in its own scene only.
---@class starspeed.body
---@field id string
local body = {}

---Moves it to `to`, or through the places of `path`, in `ticks` ticks.
---With `arrive` (units a second), a curve that leaves at `leave` (default: as it goes now) and arrives so.
---@param how {to?: starspeed.place, path?: starspeed.place[]|string, curve?: "line"|"smooth", ticks?: integer, ease?: starspeed.ease, nose?: boolean, arrive?: integer[], leave?: integer[]}
function body:move(how) end

---Where it was last drawn.
---@return integer[]
function body:where() end

---Its velocity, whole units a second.
---@return integer[]
function body:going() end

---Puts it at a place, turned as given, at once.
---@param how {at?: starspeed.place, turn?: integer[]}
function body:place(how) end

---Sets it going at so many whole units a second ({x, y, z}), until another motion.
---@param way integer[]
function body:velocity(way) end

---Turns it (whole degrees: heading, pitch, roll) the short way in `ticks`.
---@param how {to: integer[], ticks?: integer, ease?: starspeed.ease}
function body:turn(how) end

---Turns its heading, pitch and roll by so many degrees a second, until another turn.
---@param how {dps: integer[]}
function body:spin(how) end

---Its model plays a clip of its own from now, in place of the one it played; with false it stands as its file leaves
---it. `speed` is in per cent of the clip's own (below 0: backwards, from its end); `start` is where in it it begins, in
---ticks; `blend` is how many ticks it takes to go over to it from how the model stood. Without `loop` it stays at its
---end. With false only `blend` is taken.
---@param clip string|false
---@param how? {loop?: boolean, speed?: integer, start?: integer, blend?: integer}
---@return integer? ticks how long it lasts (nil: a loop)
function body:animate(clip, how) end

---Turns a named part of its model about the part's own origin: to whole degrees (heading, pitch, roll) from where the
---file or the clip has it, in `ticks`, or on at so many degrees a second.
---@param part string
---@param how {to?: integer[], ticks?: integer, ease?: starspeed.ease, dps?: integer[]}
function body:turn_part(part, how) end

---Slides a named part of its model {right, ahead, up} units from where the file or the clip has it, in `ticks`.
---@param part string
---@param how {to: number[], ticks?: integer, ease?: starspeed.ease}
function body:slide_part(part, how) end

---The face of its model comes to an expression of the model's list, or to a shape of the model as one by itself, in
---`ticks`; with false to none. `level` is how much of it, in per cent (100). What `body:shape` gave goes.
---@param name string|false
---@param how? {level?: integer, ticks?: integer, ease?: starspeed.ease}
function body:express(name, how) end

---One shape (morph target) of its model's face comes to `level` per cent in `ticks`, and the others stay as they are.
---@param name string
---@param level integer
---@param how? {ticks?: integer, ease?: starspeed.ease}
function body:shape(name, level, how) end

---Turns it to face a body (following it as it moves) or a place, in `ticks`.
---@param how {toward: starspeed.body|string|starspeed.place, ticks?: integer}
function body:face(how) end

---Keeps it `offset` from another body, in that body's own axes, until another motion. With `part`, a named part of the
---other's model holds it: it goes and turns with the part, `offset` from it in the part's axes and turned by `turn`.
---@param how {of: starspeed.body|string, offset?: number[], part?: string, turn?: number[]}
function body:follow(how) end

function body:show() end
function body:hide() end
---Takes it out of the scene: its id may be given again.
function body:remove() end

---Its drive's burn at the glows of layouts/cinematic.json, per cent (0: none): a flame back from each.
---@param level integer
function body:glow(level) end

---How brightly the lamp `id` of its model (content/model_looks.json) shines, per cent (0: off); its glass dims with it.
---@param id string
---@param level integer
function body:light(id, level) end

---How strongly the emitter `id` of its model (content/model_looks.json) gives off particles, per cent.
---@param id string
---@param level integer
function body:emit(id, level) end

---Which of its eight optional surfaces show (0 to 255).
---@param bits integer
function body:lights(bits) end

---A camera of the scene.
---@class starspeed.camera
---@field id string

---A cockpit of the scene: a view out of a body.
---@class starspeed.cockpit
---@field id string

---What a cockpit's instruments show (each call keeps what it does not give).
---@class starspeed.readings
---@field speed? integer
---@field throttle? integer
---@field hull? integer per cent
---@field shields? integer[] {before, behind}, per cent
---@field fuel? integer 500 a full tank
---@field missiles? integer
---@field gun_wait? integer
---@field target? starspeed.body|string|false
---@field target_hull? integer per cent
---@field message? string
---@field lamps? boolean[]|false
---@field flight_path? integer[]|false
---@field compass? {bearing: integer, elevation: integer, name?: string, in_sight?: boolean}|false
---@field label? string|false
---@field label_dim? boolean
---@field charge? integer per cent

---An answer of a choice: its words, or its words and whether it is offered.
---@alias starspeed.answer string|{text: string, shown?: boolean}

---The scene, as its function is given it.
---@class starspeed.scene
local s = {}

-- Time -------------------------------------------------------------------------------------------------------------

---Waits `ticks` ticks of the game's clock (70 a second).
---@param ticks integer
function s.wait(ticks) end

---Waits until the body's timed motions have ended.
---@param b starspeed.body|string
function s.wait_for(b) end

---Waits until the clip the body's model plays has come to its end (an error for one that loops).
---@param b starspeed.body|string
function s.wait_clip(b) end

---Waits until the clip the body's model plays comes to its mark of that name (any mark, without one). The marks are
---named in the list of the models, `models/<set>.json`.
---@param b starspeed.body|string
---@param mark? string
---@return string? mark the mark come to (nil: the clip ended, or the body went, before)
function s.wait_mark(b, mark) end

---Has the function called at every mark a clip of a body comes to, until another is given (nil: none). It cannot wait.
---@param handler fun(body: starspeed.body, mark: string, clip: string)|nil
function s.on_mark(handler) end

---Waits until the turn and the slide of a named part of the body's model have ended.
---@param b starspeed.body|string
---@param part string
function s.wait_part(b, part) end

---The scene's tick, from 0.
---@return integer
function s.tick() end

---Ends the scene now (its on_end runs).
function s.done() end

---The width and the height of the space the scene's words and pictures are placed in (the set's `space`, or the
---cockpit layout's).
---@return integer width
---@return integer height
function s.space() end

---A whole number from 0 to n - 1, from the scene's own numbers.
---@param n integer 1 to 32767
---@return integer
function s.random(n) end

-- The set ----------------------------------------------------------------------------------------------------------

---The body called `id` (of the set, made by the script, or of the star system).
---@param id string
---@return starspeed.body
function s.body(id) end

---Makes a body with the keys of a body of the set file.
---@param keys {id: string, model: string, kind?: "ship"|"craft"|"missile"|"shot", owner?: string, radius?: integer, at?: starspeed.place, turn?: integer[], shown?: boolean, lights?: integer, eye?: integer[], animate?: {clip: string, loop?: boolean, speed?: integer, start?: integer, blend?: integer}, expression?: string, held?: {by: string, part: string, offset?: number[], turn?: number[]}}
---@return starspeed.body
function s.spawn(keys) end

---Whether the scene has the body `id` (its own, or its star system's, of the sky too). For "<body>.dock"
---("sys.second.dock"), whether it has that body and the body has a docking place.
---@param id string
---@return boolean
function s.has(id) end

---Sets the scene in a star system, before its first wait.
---@param keys {at: string|{cluster: integer, index: integer}, hide?: string[], turned?: table<string, integer>, frozen?: boolean, lamps?: boolean}
function s.system(keys) end

---The starfield and the dust.
---@param keys {stars?: boolean, dust?: boolean}
function s.sky(keys) end

-- Views ------------------------------------------------------------------------------------------------------------

---The camera of the set called `id`.
---@param id string
---@return starspeed.camera
function s.camera(id) end

---Makes a camera with the keys of a camera of the set file.
---@param keys table `id` and a camera's keys; `of`, `target` and `look` may be body handles
---@return starspeed.camera
function s.new_camera(keys) end

---The cockpit of the set called `id`.
---@param id string
---@return starspeed.cockpit
function s.cockpit(id) end

---Makes a cockpit with the keys of a cockpit of the set file.
---@param keys table `id` and a cockpit's keys; `of` may be a body handle
---@return starspeed.cockpit
function s.new_cockpit(keys) end

---Cuts to a camera or a cockpit, or blends to a camera over `blend` ticks.
---@param view starspeed.camera|starspeed.cockpit
---@param how? {blend?: integer, ease?: starspeed.ease, hud?: "layout"|"plain"|"none"}
function s.view(view, how) end

---Shakes the picture as a blow of `amount` (0 to 256) dying away over `ticks`.
---@param amount integer
---@param ticks integer
function s.shake(amount, ticks) end

---What a cockpit's instruments show from now on.
---@param cockpit starspeed.cockpit
---@param readings starspeed.readings
function s.readings(cockpit, readings) end

-- Effects ----------------------------------------------------------------------------------------------------------

---A blast of a body, or at a place.
---@param keys {body?: starspeed.body|string, at?: starspeed.place, radius?: integer, keep_velocity?: boolean, sound?: string|false}
function s.blast(keys) end

---A blow on a body.
---@param keys {body: starspeed.body|string, weapon?: "bolt"|"missile"|"ram"|"beam"|"ray", result?: "hull"|"shield"|"turned", from?: starspeed.body|string|starspeed.place, offset?: integer[], damage?: integer, flash?: integer, sound?: string}
function s.hit(keys) end

---A burst of particles of a kind of content/particles.json, off a body or at a place.
---@param keys {effect: string, body?: starspeed.body|string, at?: starspeed.place, offset?: integer[], facing?: integer[], level?: integer}
function s.burst(keys) end

---Lights a body up, or shows its shield, for `ticks`.
---@param keys {body: starspeed.body|string, ticks?: integer, shield?: boolean}
function s.flash(keys) end

---A beam from one body to another for `ticks`.
---@param keys {from: starspeed.body|string, to: starspeed.body|string, ticks: integer}
function s.beam(keys) end

---A shot flown from a body or a place to a body or a place, which then strikes, blows up or does nothing. Gives back
---the ticks it takes and one more.
---@param keys {from: starspeed.body|string|starspeed.place, to: starspeed.body|string|starspeed.place, speed?: integer, model?: string, effect?: "hit"|"blast"|"none", weapon?: string, result?: string, damage?: integer, flash?: integer, radius?: integer, sound?: string|false}
---@return integer
function s.shoot(keys) end

-- The drive --------------------------------------------------------------------------------------------------------

---The drive's rush, 0 (the stars still) to 100 (the cockpit's own in the drive), at once or over `ticks`.
---@overload fun(keys: {to: integer, ticks?: integer, ease?: starspeed.ease, along?: starspeed.body|string|false})
---@param rush integer
---@param how? {ticks?: integer, ease?: starspeed.ease, along?: starspeed.body|string|false}
function s.drive(rush, how) end

-- Over the picture -------------------------------------------------------------------------------------------------

---Words over the picture. Gives back their number.
---@param keys {text: string, x?: integer, y?: integer, colour?: starspeed.colour, align?: "left"|"centre"|"right", font?: "body"|"small", ticks?: integer, layer?: integer}
---@return integer
function s.caption(keys) end

---A picture of pictures/ over the picture. Gives back its number.
---@param keys {name: string, x?: integer, y?: integer, ticks?: integer, layer?: integer}
---@return integer
function s.picture(keys) end

---A filled rectangle over the picture. Gives back its number.
---@param keys {x: integer, y: integer, w: integer, h: integer, colour?: starspeed.colour, ticks?: integer, layer?: integer}
---@return integer
function s.rect(keys) end

---Takes away what is over the picture by its number (none: all of it).
---@param id? integer
function s.clear(id) end

---Fades the picture to (or, with `out = false`, from) black, white or another colour.
---@param keys {to?: "black"|"white"|starspeed.colour, ticks?: integer, out?: boolean}
function s.fade(keys) end

-- Sounds -----------------------------------------------------------------------------------------------------------

---Starts a sound of cues.json; gives back its number.
---@param cue string
---@param keys? {fade_in?: integer}
---@return integer
function s.sound(cue, keys) end

---Stops a sound, fading over `ticks`.
---@param number integer
---@param ticks? integer
function s.stop_sound(number, ticks) end

---Plays a tune ("stop": ends the tune playing).
---@param cue string
---@param keys? {fade?: integer}
function s.music(cue, keys) end

---The {x, y, z} of a place (nil: an optional one the scene has not).
---@param place starspeed.place
---@return integer[]?
function s.where(place) end

---The {x, y, z} of `length` units toward a heading and a pitch (whole degrees).
---@param heading integer
---@param pitch integer
---@param length integer
---@return integer[]
function s.offset(heading, pitch, length) end

---Adds a movement for timeline scenes (require("starspeed.movements") first).
---@param def {name: string, version: integer, title?: string, params?: table[], run: function}
function starspeed.register_movement(def) end

-- Words and choices ------------------------------------------------------------------------------------------------

---Words in a box. With `key`, waits for a key and gives back whether one came.
---@param keys {text: string, speaker?: string, box?: starspeed.box, ticks?: integer, key?: boolean, body?: starspeed.body|string, letters_per_second?: integer}
---@return boolean?
function s.say(keys) end

---Takes away what a box says ("words" by default).
---@param box? string
function s.unsay(box) end

---Puts up a choice and waits for its answer: gives back the answer's number in the list (from 1).
---@param keys {answers: starspeed.answer[], default: integer, words?: string, speaker?: string, box?: starspeed.box, timeout?: integer, name?: string, body?: starspeed.body|string, letters_per_second?: integer}
---@return integer
function s.choice(keys) end

---Waits for a key, `ticks` at most; gives back whether one came.
---@param keys? {ticks?: integer}
---@return boolean
function s.wait_key(keys) end

-- The starspeed table's calls for scenes ----------------------------------------------------------------------------

---@class starspeed.game
local game = {}

---Whether a game is in hand (a scene played from a menu has none).
---@return boolean
function game.playing() end

-- The game's variables: each a whole number or a text (docs/modding/experimental/README.md, "Variables that hold text").
---@class starspeed.vars
local vars = {}

---A variable of the game being played: a text as a string, a number as an integer, 0 for one that holds neither.
---@param name string
---@return integer|string
function vars.get(name) end

---Sets one of the mod's own variables (`mod.<id>.<name>`) to a whole number (a string Lua reads as one is taken as
---the number); the name's text, if it held one, goes.
---@param name string
---@param value integer
function vars.set(name, value) end

---Adds to one of the mod's own variables, and gives back the new value; refused for one that holds text.
---@param name string
---@param amount integer
---@return integer
function vars.add(name, amount) end

---The game's own script only: sets any of the game's variables by its whole name. An integer (or a float with no
---fraction) sets a number; a string sets a text, whatever it looks like ("12" is the text 12): UTF-8 of at most 4000
---letters and 16000 bytes.
---@param name string
---@param value integer|string
function vars.set_any(name, value) end

---The game's own script only: adds a whole number (a Lua number) to any of the game's variables that holds one, and
---gives back the new value; refused for one that holds text.
---@param name string
---@param amount integer
---@return integer
function vars.add_any(name, amount) end

---@class starspeed
---@field game starspeed.game
---@field vars starspeed.vars
starspeed = {}

---Registers a 3D scene (in the main chunk only).
---@overload fun(name: string, fn: fun(s: starspeed.scene, args: table))
---@param name string 1 to 24 lower case letters, digits and '_', starting with a letter
---@param opts starspeed.scene_options
---@param fn fun(s: starspeed.scene, args: table)
function starspeed.scene3d(name, opts, fn) end

---Asks for a 3D scene to be played (a request; not in the main chunk). Gives back whether it asked.
---@param name string
---@param args? table its arguments (`system`: the system it is played for)
---@param opts? starspeed.play_options
---@return boolean
function starspeed.play_scene3d(name, args, opts) end

---The number of the system the pack's files call `name` (its `id`, or its name where it has none; capital letters do
---not count), as the events give a system. Nil where only a cluster not being played has it; an error where none has.
---@param name string
---@return integer?
function starspeed.system(name) end

---One weapon of a kind of ship, as `rules/fleet_ships.json` gives it (`speed` 0: the fight's `bolt_speed`).
---@class starspeed.fleet_weapon
---@field damage integer
---@field reach integer
---@field cooldown integer
---@field speed integer
---@field life integer
---@field model integer

---One kind of ship, as `rules/fleet_ships.json` gives it.
---@class starspeed.fleet_ship
---@field hull integer
---@field radius integer
---@field top_speed integer
---@field accel integer
---@field turn_rate integer
---@field model integer
---@field mass integer
---@field hold_mass integer
---@field weapons table<string, starspeed.fleet_weapon>
---@field behaviour? {name: string, version: integer, values: table<string, integer|boolean|string>}

---One ship of a fleet and where it starts (`place`: across, ahead and up from the player's ship).
---@class starspeed.fleet_start
---@field kind string
---@field place integer[]
---@field heading integer
---@field pitch integer

---The ships the pack's `rules/fleet_ships.json` gives a people, by its name in `species.json`: its kinds of ship by name,
---its fleets (the smallest first), and whether the numbers are for the pace of the fights. An error where there are none.
---@param people string
---@return table<string, starspeed.fleet_ship> ships
---@return starspeed.fleet_start[][] fleets
---@return boolean paced
---@return table? built the behaviours the file makes of phases, for `starspeed.behaviours`; nil where it has none
function starspeed.fleet_ships(people) end

---Adds a behaviour that `rules/fleet_ships.json` can give a kind of ship (require("starspeed.behaviours") first).
---`think(i, v, group, ship)` is called for each ship that has it, once a frame.
---@param def {name: string, version: integer, title: string, about?: string, needs?: string[], params?: table[], think: function, notes?: function}
function starspeed.register_behaviour(def) end

---The name of the system at `index` (from 0) of the cluster being played, or nil.
---@param index integer
---@return string?
function starspeed.system_name(index) end

---@class starspeed.answer an answer of a conversation that a script gives
---@field text string what the player reads; `{name}` in it is filled as in the conversation's words
---@field target? string a state of the conversation, "$previous" or "$end" (default: the line's own target)
---@field effects? table[] as a graph's: each {var = name, set = n|text} (or add, copy, clamp)
---@field actions? string[] as a graph's: "name" or "name:argument"

---@class starspeed.answers_asked
---@field name string the name asked for, before any ":"
---@field arg string what follows the ":" (or "")
---@field state string the conversation's state
---@field graph string the conversation's name in the game's list
---@field species integer the species spoken to (0: the conversation belongs to a name)
---@field talk string that name (or "")

---Gives the answers that stand in a conversation's list where a line has `from = name`. For the main chunk.
---@param name string "mod.<id>.<name>"
---@param fn fun(ask: starspeed.answers_asked): starspeed.answer[]|nil asked each time the lines are made; have it only read. It may use the calls of the room that shows the talk, where the same script registered that room, but none that waits
function starspeed.answers(name, fn) end

---Whether the ship has been to the system at `index` (from 0), or nil where there is none or no game is being played.
---@param index integer
---@return boolean?
function starspeed.system_visited(index) end

---The place of the system the ship is at (from 0; -1 where it is at none), or nil with no game being played.
---@return integer?
function starspeed.ship_system() end

---Puts the ship in a docking port of the system it is at that holds a ship (`"capture": "clamp"`), in the cockpit
---shown or else in the next one there; no docking is told. False, and a sentence saying why, where it cannot.
---@param port string the port's name, "<system>.<port id>", for example "harbour.dock"
---@return boolean docked
---@return string? why
function starspeed.dock_ship(port) end

---What a script has the models of the cockpit's world do, for the eye alone. `body` is "ship", the id of a body of the
---system ("sys.second"), or a number in the cockpit's world. Each answers true, or false and why where there is no such
---body now. A clip, a part or an id the model does not have is an error. Nothing of it is saved.
starspeed.flight = {}

---Plays a clip over all else the model does, or with false ends what scripts play. Times are in ticks, 70 a second.
---@param body string|integer
---@param clip string|false
---@param how? {loop?: boolean, speed?: integer, start?: integer, blend?: integer}
---@return boolean done
---@return integer|string? ticks_or_why how long a clip that ends lasts, or why it is not played
function starspeed.flight.animate(body, clip, how) end

---Turns a named part of the model to a heading, a pitch and a roll in degrees, or keeps it turning (`dps`).
---@param body string|integer
---@param part string
---@param how {to?: integer[], ticks?: integer, ease?: "linear"|"in"|"out"|"in_out", dps?: integer[]}
---@return boolean done
---@return string? why
function starspeed.flight.turn_part(body, part, how) end

---Slides a named part of the model: units to the right, ahead and up from where it rests.
---@param body string|integer
---@param part string
---@param how {to: number[], ticks?: integer, ease?: "linear"|"in"|"out"|"in_out"}
---@return boolean done
---@return string? why
function starspeed.flight.slide_part(body, part, how) end

---Begins or ends a movement the model's set leaves to scripts (`"while": "script"` or `"on": "script"` in `moves`).
---@param body string|integer
---@param id string
---@param on? boolean false to end it
---@return boolean done
---@return string? why
function starspeed.flight.move(body, id, on) end

---@class starspeed.call_options
---@field story? boolean it rings during a fight too, and once more when not answered
---@field system? integer the place of the only system it rings at (from 0; none: any)
---@field ring? integer how long it rings, in ticks (default 2100)
---@field again? integer how long after an unanswered story call it rings again, in ticks (default 4200)

---Asks for the mod's page `name`, opened at the next moment a screen may be; its function is given `value`.
---@param name string
---@param value? any
function starspeed.page_open(name, value) end

---Asks for the ship to be put at a system, as if a journey had just ended there; no time passes, no fuel is burnt.
---@param system integer
function starspeed.ship_move(system) end

---Asks to leave the game for its main menu: the player is asked first, unless `ask` is false.
---@param opts? {ask?: boolean}
function starspeed.main_menu(opts) end

---Marks a system on the star chart (a map or a view of space), or with nil takes the mod's mark there away. False with
---no game, no such system, or no room left for the game's texts.
---@param system integer
---@param mark? {text?: string, colour?: starspeed.colour, ring?: integer, name_colour?: starspeed.colour, dim?: boolean}
---@return boolean
function starspeed.chart_mark(system, mark) end

starspeed.timer = {}

---Starts the mod's timer `name`, or starts it again: the event `timer_ended` {mod, name} is told once a cockpit has
---flown for `ticks` ticks (70 a second).
---@param name string
---@param ticks integer
function starspeed.timer.start(name, ticks) end

---Stops the timer; whether there was one.
---@param name string
---@return boolean
function starspeed.timer.stop(name) end

---The ticks the timer has left, or nil where none of that name runs.
---@param name string
---@return integer?
function starspeed.timer.left(name) end

---Asks for the game's automatic save ("autosave" in the load dialog), made at the next moment the game may be saved.
---True, or false with no game being played. Not in the main chunk.
---@return boolean asked
function starspeed.autosave() end

---Has a call from a species ring in the cockpit when it can: the player answers it with the hail key. One is offered
---at a time. True, or false and a sentence saying why not. Events: `call_missed` {species, story}, `call_hung_up`
---{species, how = "key"|"dropped"|"drive"}.
---@param species integer
---@param opts? starspeed.call_options
---@return boolean offered
---@return string? why
function starspeed.offer_call(species, opts) end

---The number of the species whose call is offered, or nil.
---@return integer?
function starspeed.offered_call() end

---Takes the offered call back.
function starspeed.cancel_call() end

---Shows a line on the cockpit's message bar (1 to 200 bytes): when it is free, or with `now` at once, over what it
---shows. False where it was not kept or shown.
---@param line string
---@param opts? {now?: boolean}
---@return boolean
function starspeed.notice(line, opts) end

---The name of the docking port that holds the ship now ("<system>.<port id>"), nil where none does.
---@return string?
function starspeed.docked_port() end

---What the pack's own data file `data/<name>.json` holds, as new tables each time: a change to them changes neither the
---file nor what another call gives. A null is nil. An error where the file is not there or is not JSON.
---@param name string
---@return table
function starspeed.data(name) end

---Whether the game has the model `name`, "<set>:<mesh>" (a mesh by its name, or its number from 0), as a scene's
---bodies find theirs; false where no game is loaded.
---@param name string
---@return boolean
function starspeed.has_model(name) end

---Whether the game has the sound `cue` of its cues.json.
---@param cue string
---@return boolean
function starspeed.has_sound(cue) end

-- Forms ------------------------------------------------------------------------------------------------------------

---How something that is on or off is drawn: a check box (the default), a small switch with On or
---Off beside it, or Off and On side by side.
---@alias starspeed.toggle_style "check"|"switch"|"pair"

---@alias starspeed.scheme "midnight"|"ember"|"lagoon"|"forest"|"orchid"|"slate"|"brass"|"rose"|"phosphor"|"paper"|"glacier"|"contrast"

---What an item's function returns: nothing (the page is made anew), "close", or another page to open over this one.
---@alias starspeed.form_answer nil|"close"|{open: string, arg?: any}

---A cell of a row: words, or words in a colour of their own.
---@alias starspeed.form_cell string|integer|{text: string|integer, colour?: starspeed.colour}

---A row of a list: words, a list of words (one for each column), or a table that also says whether it can be taken.
---@alias starspeed.form_row string|integer|starspeed.form_cell[]|{cells: string|integer|starspeed.form_cell[], enabled?: boolean, why?: string, tip?: string, colour?: starspeed.colour}

---An item of a form. One of `words` to `panel` says what it is.
---@class starspeed.form_item
---@field words? string|integer
---@field button? string its words; `choose` runs as it is taken
---@field toggle? string its label; `value` and `change` have true or false
---@field style? starspeed.toggle_style a toggle's own drawing, over the page's and the skin's
---@field slider? string its label; needs `min` and `max`
---@field choice? string its label; `choices` are the names, `value` and `change` have which, from 1
---@field text_field? string its label; `value` and `change` have the text
---@field list? starspeed.form_row[] `choose` has the row taken, from 1; `value` is the row marked as chosen (0: none)
---@field tabs? {text: string, items: (starspeed.form_item|false)[], colour?: starspeed.colour}[] `value` and `change` have which is on show, from 1
---@field picture? string a picture of pictures/ (with a palette, or in full colour), or its `cut`
---@field row? (starspeed.form_item|false)[] side by side
---@field column? (starspeed.form_item|false)[] one under another
---@field grid? (starspeed.form_item|false)[] in `columns` columns, items of one line each
---@field panel? string its title, over its `items`
---@field items? (starspeed.form_item|false)[] a panel's
---@field id? string what the page knows it by where its words repeat or change: 1 to 24 lower case letters, digits, '_'
---@field value? boolean|integer|string always shown as given; left out, the page keeps the player's while it is up
---@field change? fun(value: any): starspeed.form_answer
---@field choose? fun(row?: integer): starspeed.form_answer
---@field min? integer
---@field max? integer
---@field step? integer (default 1)
---@field choices? string[]
---@field letters? integer the most a text field takes (default 24)
---@field lines? integer how many rows of a list show at once (default 6)
---@field columns? integer|{text: string, share?: integer, colour?: starspeed.colour}[] a grid's number (default 2), or a table's headings
---@field cut? integer[] {x, y, width, height} of the part of the picture shown
---@field enabled? boolean false greys it; a row, column, grid or panel greys all in it
---@field why? string why it is greyed
---@field tip? string shown as it is pointed at
---@field look? "danger" of a button
---@field colour? starspeed.colour of its words, label or title, in place of the look's
---@field value_colour? starspeed.colour of the value of a toggle, slider, choice or text field (default: as `colour`; what is typed, the look's)
---@field width? integer|"fit" directly in a row
---@field at? integer[] {x, y, width, height}: an exact place on the page

---What the function of a page of the kind "form" returns.
---@class starspeed.form
---@field kind "form"
---@field title? string
---@field items (starspeed.form_item|false)[] from the top; false is no item
---@field hold? boolean true: Escape opens the Pause menu over the page and does not leave it (default false)
---@field layout? string a file of layouts/controls/ with any of the keys below, which go over the file's
---@field palette? string the picture of pictures/ whose palette the page is drawn in
---@field skin? string|table a file of layouts/control_skins/, or the skin itself; its `full_colour` is an RGB or RGBA picture over its `backdrop`
---@field scheme? starspeed.scheme the colour scheme (default "midnight")
---@field theme? table<string, starspeed.colour> single colours by name, over the scheme's
---@field toggles? starspeed.toggle_style how on and off are drawn, over the skin's (default "check")
---@field space? integer[] the units it is laid out in, {across, down}
---@field shape? "square"|"tall"
---@field area? integer[] {x, y, width, height} of the part the items fill

---The ready-made colour schemes a form can have, in order; `label` is what a player reads.
---@return {name: starspeed.scheme, label: string}[]
function starspeed.control_schemes() end

-- Rooms ------------------------------------------------------------------------------------------------------------

---@class starspeed.room_options
---@field set? string|false its set file's name in rooms/ (named as a room is; default: the room's name), or false: none
---@field music? string "keep" (the default), "silence" or a cue of cues.json: the tune as it is entered
---@field music_after? "keep"|"stop" the tune as it is left (default "keep")
---@field seed? integer|"game" its own random numbers' seed, 0 to 2147483647 (default 1), or taken from the game's numbers as it is entered
---@field leave? "key"|"script" "key" (the default): the leave key leaves it; "script": only r.leave does
---@field skip? fun(r: starspeed.room, args: table) called when the player presses the leave or act key, or clicks, which then do nothing else; it cannot wait
---@field skip_hint? string for a room with a `skip`: a small line at the foot of the picture, "%s" in it being the control that skips
---@field leave_hint? string the same for a room without a `skip`, "%s" being the control that leaves it
---@field on_leave? fun(r: starspeed.room, args: table) run once as it is left (not by an error); it cannot wait
---@field talks? table<string, {by?: string, species?: integer, talk?: string}> the game's talks it shows (`r.talk`), by name: the id of the object that says each one's words (none: each `r.talk` gives it), and the species (0 to 255) whose conversation it is, or the name (`talk`) it belongs to

---Where a pointer finds an object, from its `at`: a box or a polygon (3 to 256 corners).
---@alias starspeed.area {box: integer[]}|{poly: integer[][]}

---The part of another 3D model of the room that holds one.
---@class starspeed.room_hold
---@field by starspeed.room_object|string the one that holds it (in `r.object{...}` and a set file its id)
---@field part string the part's name in its model
---@field offset? number[] {right, ahead, up} from the part, in units of the models (default {0, 0, 0})
---@field turn? number[] {heading, pitch, roll} in whole degrees (default {0, 0, 0})

---An object of a room, as a set file gives it or `r.object{...}` makes it.
---@class starspeed.object_keys
---@field id string 1 to 24 lower case letters, digits and '_', starting with a letter
---@field name? string the words a pointer over it shows (none: it is not pointed at)
---@field sprite? string a sprite of sprites/, or a 3D model ("ships:crate") (none: a hotspot, which needs `area` and `name`)
---@field height? integer of a 3D model: how tall it is in the room's units (default: by the camera's scale)
---@field origin? "feet"|"model" of a 3D model: what of it is at `at` (default "feet")
---@field turn? integer of a 3D model: degrees it is turned, 0 to the viewer, 90 to the right (default 0)
---@field held? starspeed.room_hold of a 3D model: what holds it
---@field at? integer[] where its sprite's origin is put, {x, y} in the room's units (default {0, 0})
---@field layer? integer drawn in the order of the layers, then of its baseline (default 0)
---@field baseline? integer the down it is drawn in the order of (default: `at`'s down)
---@field walk_to? integer[] {x, y} of the room: where the player's actor walks before it is acted on
---@field facing? starspeed.facing the way the player's actor then faces (default: toward it)
---@field shown? boolean false: hidden until shown
---@field states? table<string, {tag: string, next?: string}> its states by name
---@field state? string with `states`: the one it starts in (default "idle")
---@field tag? string without `states`: the tag its one state plays (default "idle")
---@field area? starspeed.area where a pointer finds it (default: its sprite's frame, as the sprite's `hit` says)
---@field exit? "leave"|{room: string, entry?: string} where acting on it takes the player, in place of its on_click

---A way an actor faces (south is down the picture).
---@alias starspeed.facing "s"|"sw"|"w"|"nw"|"n"|"ne"|"e"|"se"

---An actor of a room, as a set file's `actors` gives it or `r.actor{...}` makes it.
---@class starspeed.actor_keys
---@field id string 1 to 24 lower case letters, digits and '_', starting with a letter
---@field costume string a sprite of sprites/ with the tags stand_<way> and walk_<way> (s, n, e, w), or a 3D model ("ships:marine")
---@field height? integer of a 3D model: how tall it is in the room's units (default: by the camera's scale)
---@field origin? "feet"|"model" of a 3D model: what of it is at `at` (default "feet")
---@field held? starspeed.room_hold of a 3D model: what holds it
---@field name? string the words a pointer over it shows (none: it is not pointed at)
---@field at? integer[] where its feet are, {x, y} (default {0, 0})
---@field facing? starspeed.facing (default "s")
---@field speed? integer units a second, 1 to 65536 (default 100): on the picture, or for a 3D model on the floor, where the room's camera has "walk": "floor"
---@field player? boolean the player's actor (at most one a room)
---@field layer? integer (default 0)
---@field shown? boolean
---@field scaled? boolean false: drawn at 100 percent whatever the room's scale (default true)
---@field scale_speed? boolean false: as fast at any scale (default true)

---An object of a room (its handle): the same table each time `r.object` gives it, good in its own room only.
---Put its handlers on it: `function o:on_click() ... end` (a thread that blocks; it may wait) and
---`function o:on_frame(name) ... end` (a plain call, as a frame of its sprite fires `name`; it cannot wait).
---@class starspeed.room_object
---@field id string
---@field on_click? fun(self: starspeed.room_object)
---@field on_frame? fun(self: starspeed.room_object, name: string)
---As the trade page `r.trade` asked for with it as the trader opens ("open", 0) and closes ("close", the deals made
---on it): a plain call, it cannot wait.
---@field on_trade? fun(self: starspeed.room_object, what: "open"|"close", deals: integer)
local object = {}

---Puts it in a state: its tag from the start.
---@param name string
function object:set_state(name) end

---The state it is in.
---@return string?
function object:state() end

---Plays a tag of its sprite from the start; its state stays as it is.
---@param tag string
function object:play(tag) end

---Waits until the tag it plays now ends (or another is played over it).
function object:wait_tag() end

function object:show() end
function object:hide() end
---@return boolean
function object:shown() end

---Puts it at a place, in whole units of the room.
---@param x integer
---@param y integer
function object:place(x, y) end

---@return integer x, integer y
function object:at() end

---The words a pointer over it shows; nil: none, and it is not pointed at.
---@param words string?
function object:set_name(words) end

---@return string?
function object:name() end

---The calls of an object or an actor that is a 3D model (one that is a sprite raises an error naming the call).

---Its face comes to an expression of the model's list, or to one of its shapes, in `ticks`; with false to none.
---@param name string|false
---@param how? {level?: integer, ticks?: integer, ease?: starspeed.ease}
function object:express(name, how) end

---One shape of its face comes to `level` per cent in `ticks`, and the others stay as they are.
---@param name string
---@param level integer
---@param how? {ticks?: integer, ease?: starspeed.ease}
function object:shape(name, level, how) end

---Turns it: 0 to the viewer, 90 to the right of the picture.
---@param degrees integer from -360 to 360
function object:turn(degrees) end

---A part of another model holds it from now on; false lets go of it. With nothing it answers the id of the one that
---holds it (nil: none).
---@param by? starspeed.room_hold|false
---@return string?
function object:held(by) end

---An actor's calls (an object that is no actor raises an error naming the call).

---Walks by the shortest way in its walkable area to a place, or to an object (its handle or id: its walk_to, else
---its place), and waits until it ends: true where it arrived at the place asked, false where it ended short of it or
---was stopped. With {wait = false} it returns at once. Where the room's camera has "walk": "floor", a 3D model takes longer
---for a way up or down the picture than for one as long across it, as the floor is deeper there than it looks.
---@overload fun(self: starspeed.room_object, object: starspeed.room_object|string, opts?: {wait?: boolean}): boolean?
---@param x integer
---@param y integer
---@param opts? {wait?: boolean}
---@return boolean?
function object:walk_to(x, y, opts) end

---Stops it where it is.
function object:stop() end

---Whether it walks.
---@return boolean
function object:moving() end

---Turns it at once: to a way, or toward a place or an object.
---@overload fun(self: starspeed.room_object, x: integer, y: integer)
---@param way_or_object starspeed.facing|starspeed.room_object|string
function object:face(way_or_object) end

---The way it faces.
---@return starspeed.facing
function object:facing() end

---Puts an actor in another costume, a sprite of `sprites/` with the tags every costume has or a 3D model. A save does not keep it:
---dress the actor again as the room's function runs.
---@param costume string
function object:dress(costume) end

---Other actors' walks go round the ground about an actor's feet: so far to each side across and down, at its scale of
---100 percent (0, 0: none, as it is made). A save does not keep it.
---@param across integer
---@param down integer
function object:keep_ground(across, down) end

---Draws an actor so far above its place (below it: less than 0), as large as it is at its place: for one who rides an
---elevator. 0: on the floor. A save does not keep it.
---@param up integer from -4096 to 4096
function object:raise(up) end

---A room being played: the calls its function and its handlers are given (call them with a dot: `r.wait(10)`).
---@class starspeed.room
local r = {}

---The handle of the object of that id, or a new object made from an object's keys.
---@param id_or_keys string|starspeed.object_keys
---@return starspeed.room_object
function r.object(id_or_keys) end

---The handle of the actor of that id, or a new actor made from an actor's keys.
---@param id_or_keys string|starspeed.actor_keys
---@return starspeed.room_object
function r.actor(id_or_keys) end

---The handle of the player's actor, or nil.
---@return starspeed.room_object?
function r.player() end

---Waits `ticks` ticks of the game's clock (70 a second; 1 to 2147483647).
---@param ticks integer
function r.wait(ticks) end

---The room's tick, from 0 as it is entered.
---@return integer
function r.tick() end

---The room's space: across and down.
---@return integer, integer
function r.space() end

---A whole number from 0 to `n` - 1 (`n` from 1 to 32767), from the room's own numbers.
---@param n integer
---@return integer
function r.random(n) end

---Starts a thread that blocks nothing; it runs in this tick, after the one that starts it.
---@param fn fun(r: starspeed.room)
function r.thread(fn) end

---Has `fn` run, as an on_click does (a thread that blocks; it may wait), as the player presses the key of an action
---this script registered with `starspeed.register_action(name, codes, "room")`, while the room takes clicks. Given
---again, `fn` takes the place of the one before; nil: the key does nothing any more. It holds until the room is left.
---@param action string the action's name, whole (`mod.<id>.inventory`) or without its `mod.<id>.`
---@param fn fun(r: starspeed.room)|nil
function r.on_key(action, fn) end

---Whether a key of `action` is held now, or went down within this tick (`r.wait(1)` in a thread asks at each tick).
---The keys are those the player has given the action, a pad's buttons among them. False while a choice or a talk is up,
---and, for the script's own actions, while Alt is held.
---@param action "ui.left"|"ui.right"|"ui.up"|"ui.down"|"room.act"|"room.next"|"room.previous"|string one of these, or an action this script registered for rooms, whole or without its `mod.<id>.`
---@return boolean
function r.down(action) end

---Whose the arrows are: with "script" the room does nothing with them (what is pointed at stays so, and the act key acts
---on it), and the script reads them with `r.down`; with "room" they do what the room's set file says. It holds until the
---room is left; the room's function calls it again where a saved game is loaded.
---@param whose "script"|"room"
function r.arrows(whose) end

---Points at an object as the keys do, so that the act key acts on it at once; nil: at nothing.
---@param object starspeed.room_object|string|nil its handle or its id
function r.point(object) end

---Leaves the room at the end of this tick (its on_leave runs); the thread that asks goes no further.
function r.leave() end

---Leaves the room at the end of this tick for another, which takes its place over the same screen (its on_leave
---runs); the thread that asks goes no further. `opts.entry`: an entry of the other room's set file; `opts.args`: what
---its function is given (copied).
---@param room string
---@param opts? {entry?: string, args?: table}
function r.go_to(room, opts) end

---The entry the room was entered by (nil: none).
---@return string?
function r.entry() end

---Holds the player in the room: the leave key does not leave it. With words, there is something to skip: the leave key
---and the act key skip it (r.skipped), and the words are at the foot of the picture. With nothing, the leave key opens
---the Pause menu. With false, the player is let go. The room's function holds again where a saved game is loaded.
---@param hint? string|false the skip hint, %s in it being the name of the leave key, for example "%s to skip."
function r.hold(hint) end

---Whether the player has skipped since the last r.hold with a hint.
---@return boolean
function r.skipped() end

---Whether the room was entered by a saved game's load, standing as it was saved (its function runs again).
---@return boolean
function r.loaded() end

---A variable of the room's own: the game's variable room.<room>.<name>, saved with the game (0 where none is set).
---@param name string 1 to 24 lower case letters, digits and '_', starting with a letter
---@return integer
function r.var(name) end

---Sets a variable of the room's own (a whole number from -2147483647 to 2147483647); not `entered`, which the
---program keeps (how many times the room has been entered).
---@param name string
---@param value integer
function r.set_var(name, value) end

---Opens the pilot page (pilot.json) over the room to change the suit and the colours, not the name, and waits until it
---closes: whether the player kept a choice. The pilot in the room then wears it. For the room's function or an on_click
---only.
---@return boolean
function r.pilot_looks() end

---Opens the trade page with a species over the room and waits until it closes: the deals made on it. The trader `by`
---(an object, its handle or id) is told as it opens and closes (its on_trade). For the room's function or an
---on_click only.
---@param keys {species: integer, by?: starspeed.room_object|string} `species` from 2 to 255
---@return integer
function r.trade(keys) end

---Words over the room; gives back their number.
---@param keys {text: string, x?: integer, y?: integer, colour?: starspeed.colour, align?: "left"|"centre"|"right", ticks?: integer}
---@return integer
function r.caption(keys) end

---Turns a lamp of the set file's `lamps` to so much of its light, in per cent (0: off; 100: as the file has it): how
---strongly it lights the people near it. A save does not keep it.
---@param id string
---@param level integer from 0 to 100
function r.lamp(id, level) end

---Takes a caption away, or all of them.
---@param number? integer
function r.clear(number) end

---Starts a sound of cues.json; gives back its number.
---@param cue string
---@return integer
function r.sound(cue) end

---Stops a sound, fading over `ticks`.
---@param number integer
---@param ticks? integer
function r.stop_sound(number, ticks) end

---Plays a tune ("stop": ends the tune playing).
---@param cue string
function r.music(cue) end

---The keys of a box (a words box, or an answers box), as layouts/boxes.json gives them.
---@alias starspeed.box_keys table<string, integer|string|boolean>

---@class starspeed.say_keys
---@field text string the words (1 to 4000 letters and 16000 bytes)
---@field by? starspeed.room_object|string the object that says them (its handle or its id); or `at`
---@field at? integer[] {x, y}: the place of the room the box stands over; or `by`
---@field speaker? string a name over the words
---@field ticks? integer how long they stay (default: 70, and 4 a letter, at most 1400)
---@field tag? string|false r.say only: the tag the object plays as it talks (default "talk" where its sprite has one, and an actor's talk_<way> as it faces; false: none)
---@field colour? starspeed.colour the words' colour
---@field box? starspeed.box_keys|string keys of a words box over the room's (`speech` of layouts/boxes.json), or a words box of that file by name

---Says words over an object (or a place) and waits for them to go: true where the player skipped them (the act key),
---false where they ran their time. The object plays its talk tag as long as their letters take.
---@param keys starspeed.say_keys
---@return boolean skipped
function r.say(keys) end

---Says words over an object (or a place) and goes on at once; the object does not talk. Gives back their number.
---@param keys starspeed.say_keys
---@return integer
function r.say_background(keys) end

---Takes words away (by their number), or all of them.
---@param number? integer
function r.unsay(number) end

---@class starspeed.room_choice_keys
---@field answers (string|{text: string, shown?: boolean})[] one or more answers; one not shown is not offered
---@field default integer the number of an answer that is shown: chosen first, taken by the timeout (and by the leave key of a room it does not leave)
---@field timeout? integer ticks after which the default is taken (0, the default: never)
---@field name? string the choice's name in room_choice: 1 to 24 lower case letters, digits and '_', starting with a letter
---@field words? string a question said while the choice is up (with `by`, `at` and `speaker`)
---@field by? starspeed.room_object|string
---@field at? integer[]
---@field speaker? string
---@field box? starspeed.box_keys|string keys of an answers box over the strip (`strip` of layouts/boxes.json)

---Puts answers up in the strip at the bottom of the room and waits for one: its number in the list (from 1). For the
---room's function or an on_click only.
---@param keys starspeed.room_choice_keys
---@return integer
function r.choice(keys) end

---Shows a talk the room was registered with (`talks`): the conversation's words over its object, its offers in the
---strip (or, with Talks as menus, its own page over the room); waits until it has ended. For the room's function or
---an on_click only, and not in a room entered from a talk. A 3D model that speaks has the look the talk's states give
---(`expression` in dialog/<name>.json); its face is its own again as the talk ends.
---@param name string
---@param with? {by?: starspeed.room_object|string, name?: string} the object it is with this time, its handle or id, in place of the talk's own `by`; and the name to call it by (default: the object's). The conversation has them in `talk.with` and `talk.with.name`
function r.talk(name, with) end

---Runs an action that the same script registered with starspeed.action, as a conversation shown in the room does: its
---function is given `species` 0 and may use the room's calls that do not wait. Gives back whether it was handled. An
---action that asks for a page raises an error. May be called where a room's script cannot wait.
---@param name string "mod.<id>.<name>", or with an argument "mod.<id>.<name>:<argument>"
---@return boolean handled
function r.action(name) end

---Registers a room (in the main chunk only).
---@overload fun(name: string, fn: fun(r: starspeed.room, args: table))
---@param name string 1 to 24 lower case letters, digits and '_', starting with a letter
---@param opts starspeed.room_options
---@param fn fun(r: starspeed.room, args: table)
function starspeed.room(name, opts, fn) end

---Adds to a room that a script of the same mod or pack registers (in the main chunk only): `fn` runs as the room is
---entered, before the room's own function, which has the last word on an object's handlers.
---@param name string
---@param fn fun(r: starspeed.room, args: table)
function starspeed.room_add(name, fn) end

---Asks for a room to be entered (a request; not in the main chunk).
---@param name string
---@param args? table what its function is given (copied)
---@param opts? {entry?: string, here?: boolean} `entry`: the entry of its set file it is entered by; `here`: the
--- request is dropped once a fight is on or the ship has left the system it was asked at
function starspeed.room_open(name, args, opts) end

-- The program's arrival at home ------------------------------------------------------------------------------------

---What `use` of the program's arrival at home takes (each may be left out).
---@class starspeed.arrival_options
---@field name? string the scene's name (default "home_arrival")
---@field model? string the ship's model, "<set>:<mesh>" (default "ships:1")
---@field once? boolean played once a game only (default false)
---@field skip? "escape"|"any"|"none" what skips it (default "any")
---@field place? "before"|"after" where it goes where there is no docking movie to replace (default "before")
---@field play? boolean false: registered and placed at nothing; the script plays it, with the argument `system`

---The program's arrival at home, a script the program carries: `require("starspeed.arrival")` (in the main chunk)
---gives it. starspeed/arrival.lua beside this file lets an editor find it by that name.
---@class starspeed.arrival
local arrival = {}

---Registers the scene of the arrival at home and, unless `opts.play` is false, places it at each arrival at a system
---of the player's own people. Gives back the scene's name.
---@param opts? starspeed.arrival_options
---@return string
function arrival.use(opts) end
