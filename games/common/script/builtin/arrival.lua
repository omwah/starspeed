-- The arrival at home as a 3D scene: the ship comes out of the drive near its home's docking place,
-- slows, flies in to it and docks, and the bay's doors slide apart over its cockpit. It is the
-- program's own docking movie told again with a game's own system, ship and cockpit, for a game
-- whose fights are in the wide world. A game's script takes it with
--
--   require("starspeed.arrival").use()
--
-- in its main chunk: that registers the scene (`home_arrival`) and places it at each arrival at a
-- system of the player's own people: instead of the docking movie where there is one (the event's
-- `replaceable`), and otherwise before the screen the arrival leads to. `use` takes a table:
--   name   the scene's name                                        "home_arrival"
--   model  the ship's model, "<set>:<mesh>"                         "ships:1"
--   once   played once a game only                                  false
--   skip   what skips it: "escape", "any" or "none"                 "any"
--   place  where it goes when no movie is replaced: "before", "after"  "before"
--   play   false: the scene is registered and placed by nothing (the game's script plays it)
-- and answers the scene's name. The scene's arguments: `system`, the system arrived at (without
-- one, the ship comes out of the drive in empty space). Where the game has not the ship's model,
-- it is placed at no arrival (and played, it shows the drive's rush alone); a sound the game has
-- not is left out, unsaid.
local ss = starspeed

local arrival = {}

-- The bodies of a star system that may have a docking place, in the order looked for.
local docking_bodies = { "sys.second", "sys.world_still", "sys.world" }

-- A body of the system the ship docks at (and its docking place), or nil where none has one.
local function dock_of(s)
  for _, body in ipairs(docking_bodies) do
    if s.has(body .. ".dock") then return body, body .. ".dock" end
  end
  return nil
end

-- Plays the sound where the game has it.
local function sound(s, cue)
  if ss.has_sound(cue) then s.sound(cue) end
end

-- The first body of the system the scene shows of those given, or nil.
local function first_of(s, ids)
  for _, id in ipairs(ids) do
    if s.has(id) then return id end
  end
  return nil
end

-- The bay's two doors over the picture, apart by `open` per mille of the space's width, for a
-- tick: a panel each, and the edge where they meet.
local function doors(s, open, width, height)
  local half = width // 2
  local gone = half * open // 1000
  local each = half - gone
  if each <= 0 then return end
  s.rect({ x = 0, y = 0, w = each, h = height, colour = 242, ticks = 1 })
  s.rect({ x = width - each, y = 0, w = each, h = height, colour = 242, ticks = 1 })
  s.rect({ x = each - 2, y = 0, w = 2, h = height, colour = 246, ticks = 1 })
  s.rect({ x = width - each, y = 0, w = 2, h = height, colour = 246, ticks = 1 })
end

-- The view out of the ship's cockpit: the game's own where it has one, else the view alone.
local function seat_of(s, ship)
  local made, seat = pcall(s.new_cockpit, { id = "seat", of = ship, layout = "ship" })
  if made then return seat end
  return s.new_cockpit({ id = "bare", of = ship, hud = "none" })
end

-- Out of the drive: the rush falls off and the ship slows to `to` over `ticks`, seen from behind.
local function out_of_drive(s, ship, to, ticks)
  s.view(s.new_camera({ id = "behind", of = ship, at = { 0, -1920, 432 }, look_at = { 0, 720, 0 },
                        motion = { kind = "chase", place_lag = 120, turn_lag = 60 } }))
  s.drive(100, { along = ship })
  ship:glow(100)
  sound(s, "effect.cockpit.drive_slowing")
  s.drive(0, { ticks = 105, ease = "out" })
  ship:move({ to = to, ticks = ticks, ease = "out" })
  s.wait(70)
  ship:glow(20)
  s.wait(ticks - 70)
end

local function play(s, args, model)
  local in_system = type(args.system) == "number" and args.system >= 0
  if in_system then s.system({ at = "trigger" }) end
  s.sky({ stars = true, dust = true })
  if not ss.has_model(model) then
    -- (No ship to show: the rush of the drive falls off, and the picture fades.)
    s.drive(100)
    s.drive(0, { ticks = 105, ease = "out" })
    s.wait(140)
    s.fade({ to = "black", ticks = 70 })
    s.wait(70)
    return
  end
  local station, dock = dock_of(s)
  if not dock then
    -- (No docking place: the ship comes in and makes for the second body or the world, and the
    -- picture fades.)
    local ship = s.spawn({ id = "ship", model = model, owner = "player",
                           at = in_system and "sys.arrival" or { 0, 0, 0 } })
    local toward = first_of(s, { "sys.second", "sys.world", "sys.world_still" })
    local to = toward and { toward = toward, distance = 9000 } or { 0, 9000, 0 }
    out_of_drive(s, ship, to, 210)
    s.fade({ to = "black", ticks = 70 })
    s.wait(70)
    return
  end
  local ship = s.spawn({ id = "ship", model = model, owner = "player",
                         at = { dock = dock, offset = { 0, -30000, 1500 }, turn = "dock" } })
  -- Out of the drive, short of the station.
  out_of_drive(s, ship, { dock = dock, offset = { 0, -12000, 600 }, turn = "dock" }, 210)
  -- In toward the docking place, the ship and the station both in the picture.
  s.view(s.new_camera({ id = "both", of = ship, target = station, frame = "ship_and_target",
                        at = { -900, -2400, 700 } }), { blend = 35 })
  sound(s, "effect.bay.arrival")
  ship:move({ to = { dock = dock, offset = { 0, -1500, 0 }, turn = "dock" }, ticks = 280,
              ease = "in_out" })
  s.wait_for(ship)
  -- Docked: seen from the side as it comes to the mark.
  s.view(s.new_camera({ id = "side", of = ship, target = station, frame = "ship_and_target",
                        at = { -2600, 900, 700 } }))
  ship:move({ to = { dock = dock, turn = "dock" }, ticks = 140, ease = "out" })
  ship:glow(0)
  s.wait_for(ship)
  -- The cockpit, behind the bay's doors, which slide apart.
  local width, height = s.space()
  s.view(seat_of(s, ship))
  for _ = 1, 35 do
    doors(s, 0, width, height)
    s.wait(1)
  end
  sound(s, "effect.bay.doors_open")
  for tick = 1, 105 do
    doors(s, tick * 1000 // 105, width, height)
    s.wait(1)
  end
  s.wait(35)
end

function arrival.use(opts)
  opts = opts or {}
  local name = opts.name or "home_arrival"
  local model = opts.model or "ships:1"
  local place = opts.place or "before"
  ss.scene3d(name, { set = false, skip = opts.skip or "any", music = "keep", music_after = "keep" },
    function(s, args) play(s, args, model) end)
  if opts.play ~= false then
    ss.on("arrived", function(e)
      if e.home and e.system >= 0 and ss.has_model(model) then
        ss.play_scene3d(name, { system = e.system },
                        { place = e.replaceable and "instead" or place, once = opts.once == true })
      end
    end)
  end
  return name
end

return arrival
