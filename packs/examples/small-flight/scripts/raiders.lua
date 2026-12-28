-- The raiders' ships: how a fight with them is set up (`spawn`), and that each ship thinks as its behaviour says (`think`).
--
-- species.json gives the raiders `"fight": "raider_wing"`; `species_maker` names the same maker and gives it the two
-- functions. The program has no ship rules of its own for that name, so everything the ships do is the pack's: how they
-- fly and fight is a behaviour, in scripts/behaviours/close_and_hold.lua. What the ships are (hull, size, speed, weapon),
-- which behaviour they have with what values, and how many come from where is in rules/fleet_ships.json.
local behaviours = require("starspeed.behaviours")
require("scripts.behaviours.close_and_hold")

local WING = 2          -- the species number of the raiders (species.json)
local SHIP = 5          -- the category of a ship, as against a shot or a spark

-- What rules/fleet_ships.json gives the raiders: `ships`, the numbers of each kind of ship by its name, and `fleets`, by
-- size. Reading them checks that each ship can do what its behaviour needs, and stops with a sentence where it cannot.
-- Angles are 65536 to a turn; a speed unit is an eighth of a unit in a frame, so a speed of 160 covers twenty units a
-- frame. A ship is gone when it has taken twice its hull (`damage_per_hull`): 240 here. A lance bolt does 150 and 50 more
-- for each working part of the courier's fourth bay, so with the courier as fitted (four coils, 350) one hit destroys a
-- raider, and so does one from a ship with only two coils (250).
local wing = behaviours.fleet("raiders")

-- Sets up one ship of a kind at a place, facing the courier unless told otherwise. Does nothing when the table of objects
-- is full.
local function raider_at(kind, x, y, z, heading, pitch)
  local n = fight.allocate()
  if n < 0 then return end
  local numbers = wing.ships[kind]
  local s = fight.object(n)
  s.category, s.owner, s.model = SHIP, WING, numbers.model
  s.hull, s.radius = numbers.hull, numbers.radius
  s.top_speed, s.turn_rate = numbers.top_speed, numbers.turn_rate
  s.x, s.y, s.z = x, y, z
  s.previous_x, s.previous_y, s.previous_z = x, y, z
  s.heading, s.pitch, s.roll = heading or 0x8000, pitch or 0, 0
  s.speed = numbers.top_speed
  s.target, s.cooldown, s.mode = 0, 0, 0
  wing:add(n, kind)
end

-- What an encounter may place: each kind of ship by name, with its radius.
local kinds = {}
for kind, numbers in pairs(wing.ships) do kinds[kind] = { size = numbers.radius } end

starspeed.species_maker("raider_wing", {
  -- For an encounter (encounters/*.json), `placed` is called with its raiders in place of `spawn`, each where its file
  -- puts it.
  kinds = kinds,
  placed = function(list)
    wing:begin()
    for _, p in ipairs(list) do raider_at(p.kind, p.x, p.y, p.z, p.heading, p.pitch) end
  end,

  -- `level` is 0 to 3: how big a fleet. The file has two fleets, a small one of two raiders and a larger one of three,
  -- a level past the last takes the last, and one below 0 the first. They start ahead of the
  -- courier on lines that run a few units off its nose (the courier's lance goes straight ahead and the raiders hold
  -- their stand-off on those lines, so that a pilot who does no more than fire hits them: see the README).
  spawn = function(_, level)
    wing:begin()
    for _, ship in ipairs(wing.fleets[math.max(1, math.min(level + 1, #wing.fleets))]) do
      raider_at(ship.kind, ship.place[1], ship.place[2], ship.place[3], ship.heading, ship.pitch)
    end
  end,

  think = function(_, i, _) wing:think(i) end,
})

-- Says in the log when a fight is won, which is when the last raider has gone: the pack's test reads the line. It
-- also counts the fights won, in the game's variable `mod.small-flight.fights_won` (the scene at Ashgate reads it).
starspeed.on("fight_ended", function(e)
  if e.won then
    print("fight won: the raiders are gone")
    if starspeed.game.playing() then starspeed.vars.add("fights_won", 1) end
  end
end)

-- The 3D scene at Ashgate, the wardens' post: scripts/ashgate.lua.
require("scripts.ashgate")

-- Haven's depot, where the courier docks: scripts/depot.lua.
require("scripts.depot")
