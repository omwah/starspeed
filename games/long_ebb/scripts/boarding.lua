-- Going aboard the Patient Hand on foot, where the tug lies docked at her: three rooms the pilot is watched walking
-- through, each by itself, there and back.
--
--   tug_bridge   the tug's bridge: to the hoist in its floor, and down
--   tug_lock     the tug's airlock room under it: off the hoist, and out by the crew's hatch into the tube between the
--                two ships
--   ark_lock     the ark's airlock, where the fitter and the porter are at work: in from the tube, and up by her elevator
--                to her bridge (scripts/bridge.lua), which is far forward: the picture cuts there
--
-- rules/ports.json has the board key open the first (its entry `out`) over the cockpit. The bridge's hatch leads back
-- by the entry `back` of each, and the last is left for the cockpit, still docked. Any key that acts or leaves, or a
-- click, goes straight to the end: the ark's bridge, or on the way back the cockpit. Their pictures, their set files and
-- the places walked by are made by tools/boarding_sheets.py. A game saved on the way is loaded at the start of the room
-- it was saved in, going the same way.
--
-- And two the pilot goes about in as the player likes, docked or not, up from the helm (layouts/cockpit.json, `hoist`):
--
--   tug_cockpit  the tug's bridge again: its seat and console go back to the helm, and its hoist down
--   tug_below    the airlock room under it: the suit locker, where the pilot's looks are changed, and the hoist back up
local ss = starspeed
local places = require("scripts.boarding_places")
local automatons = require("scripts.automatons")

local GROUND = { 95, 32 }
local HATCH, ELEVATOR = "effect.bay.doors", "effect.engine_room.open"
local HOIST = "effect.bay.turn"
local SHADOW = 48 -- the ticks the hoist's shadow on the deck takes to come

local function skip(r)
  if r.entry() == "back" then r.leave() else r.go_to("bridge", { entry = "walked" }) end
end

-- A door goes to a state: what is under who walks through it, and what is over them.
local function door(r, id, state)
  r.object(id):set_state(state)
  r.object(id .. "_over"):set_state(state)
end

-- A door opens or shuts, and it is waited for.
local function swing(r, id, state, sound)
  r.sound(sound)
  door(r, id, state)
  r.object(id):wait_tag()
end

-- The pilot goes along the places of the walk from the one numbered `from` to the one numbered `to`.
local function walk(r, pilot, way, from, to)
  local step = from < to and 1 or -1
  for i = from + step, to, step do pilot:walk_to(way.walk[i][1], way.walk[i][2]) end
end

-- The pilot rides the hoist, for so many ticks: from the deck to out of sight, or from there to the deck, where it goes
-- gently. Its shadow on the deck goes as it leaves, and comes as it arrives.
local function ride(r, pilot, way, at, ticks, arrives)
  local hoist, shadow = r.object("hoist"), r.object("hoist_floor")
  local x, y = way.walk[at][1], way.walk[at][2]
  pilot:face("s")
  r.sound(HOIST)
  shadow:set_state(arrives and "away" or "going")
  for tick = 0, ticks do
    if arrives and tick == ticks - SHADOW then shadow:set_state("coming") end
    local left = arrives and ticks - tick or tick
    local part = left * left -- (of ticks * ticks: how far it is from the deck)
    local across, up = way.ride[1] * part // (ticks * ticks), way.ride[2] * part // (ticks * ticks)
    hoist:place(x + across, y - up)
    pilot:place(x + across, y)
    pilot:raise(up + way.stands)
    r.wait(1)
  end
end

local function put(pilot, way, at, facing)
  pilot:place(way.walk[at][1], way.walk[at][2])
  pilot:raise(0)
  pilot:face(facing)
end

-- A room of the walk: `out` and `back` play it, each as a thread that blocks nothing, so that the game may be saved.
local function room(name, out, back)
  ss.room(name, { skip = skip, skip_hint = "%s to skip." }, function(r)
    local pilot, way = r.actor("pilot"), places[name]
    r.thread(function() (r.entry() == "back" and back or out)(r, pilot, way) end)
  end)
end

room("tug_bridge", function(r, pilot, way)
  put(pilot, way, 1, "s")
  r.object("hoist"):place(way.walk[3][1], way.walk[3][2])
  r.wait(56)
  walk(r, pilot, way, 1, 3)
  pilot:face("s")
  r.wait(28)
  ride(r, pilot, way, 3, 182, false)
  r.go_to("tug_lock", { entry = "out" })
end, function(r, pilot, way)
  put(pilot, way, 3, "s")
  ride(r, pilot, way, 3, 182, true)
  pilot:raise(0)
  walk(r, pilot, way, 3, 1)
  pilot:face("s")
  r.wait(70)
  r.leave()
end)

room("tug_lock", function(r, pilot, way)
  door(r, "tug_hatch", "shut")
  put(pilot, way, 1, "s")
  ride(r, pilot, way, 1, 196, true)
  pilot:raise(0)
  r.wait(21)
  walk(r, pilot, way, 1, 4)
  pilot:face("n")
  r.wait(28)
  swing(r, "tug_hatch", "opening", HATCH)
  r.wait(35)
  walk(r, pilot, way, 4, 5)
  pilot:face("n")
  r.wait(14)
  r.go_to("ark_lock", { entry = "out" })
end, function(r, pilot, way)
  door(r, "tug_hatch", "shut")
  put(pilot, way, 5, "s")
  r.object("hoist"):place(way.walk[1][1], way.walk[1][2])
  r.wait(28)
  swing(r, "tug_hatch", "opening", HATCH)
  walk(r, pilot, way, 5, 4)
  pilot:face("n")
  swing(r, "tug_hatch", "shutting", HATCH)
  walk(r, pilot, way, 4, 1)
  pilot:face("s")
  r.wait(28)
  ride(r, pilot, way, 1, 196, false)
  r.go_to("tug_bridge", { entry = "back" })
end)

local function crew(r, way)
  automatons(r, { spares = { at = way.porter[1], face = "e" }, panel = { at = way.porter[2], face = "e" } }, GROUND)
end

room("ark_lock", function(r, pilot, way)
  crew(r, way)
  door(r, "ark_hatch", "shut")
  door(r, "ark_elevator", "shut")
  put(pilot, way, 1, "s")
  r.wait(70)
  swing(r, "ark_hatch", "opening", HATCH)
  walk(r, pilot, way, 1, 4)
  pilot:face("n")
  r.wait(21)
  swing(r, "ark_elevator", "opening", ELEVATOR)
  walk(r, pilot, way, 4, 5)
  pilot:face("s")
  r.wait(28)
  swing(r, "ark_elevator", "shutting", ELEVATOR)
  r.wait(70)
  r.go_to("bridge", { entry = "walked" })
end, function(r, pilot, way)
  crew(r, way)
  door(r, "ark_hatch", "open")
  door(r, "ark_elevator", "shut")
  put(pilot, way, 5, "s")
  r.wait(42)
  swing(r, "ark_elevator", "opening", ELEVATOR)
  walk(r, pilot, way, 5, 4)
  swing(r, "ark_elevator", "shutting", ELEVATOR)
  walk(r, pilot, way, 4, 1)
  pilot:face("n")
  swing(r, "ark_hatch", "shutting", HATCH)
  r.wait(14)
  r.go_to("tug_lock", { entry = "back" })
end)

-- The rooms the pilot goes about in, over the cockpit: the leave key goes back to it from either.
local ABOUT = { leave_hint = "%s to return to the helm." }

ss.room("tug_cockpit", ABOUT, function(r)
  local pilot, way = r.player(), places.tug_bridge
  -- (What is outside its windows is the flight as it stood: `windows` of its set file.)
  r.object("controls").on_click = function() r.leave() end
  r.object("hoist").on_click = function()
    ride(r, pilot, way, 3, 182, false)
    r.go_to("tug_below", { entry = "down" })
  end
  if r.entry() == "hoist" and not r.loaded() then
    ride(r, pilot, way, 3, 182, true)
    pilot:raise(0)
  end
end)

ss.room("tug_below", ABOUT, function(r)
  local pilot, way = r.player(), places.tug_lock
  -- (The pilot turns round in what was chosen.)
  r.object("locker").on_click = function()
    if r.pilot_looks() then pilot:face("s") end
  end
  r.object("hoist").on_click = function()
    ride(r, pilot, way, 1, 196, false)
    r.go_to("tug_cockpit", { entry = "hoist" })
  end
  if r.entry() and not r.loaded() then
    ride(r, pilot, way, 1, 196, true)
    pilot:raise(0)
  end
end)
