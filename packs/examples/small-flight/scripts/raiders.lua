-- The raiders' ships: how a fight with them is set up (`spawn`) and how each ship thinks, once a frame (`think`).
--
-- species.json gives the raiders `"fight": "raider_wing"`; `species_maker` names the same maker and gives it the two
-- functions. The program has no ship rules of its own for that name, so everything the ships do is written here.
local WING = 2          -- the species number of the raiders (species.json)
local SHIP = 5          -- the category of a ship, as against a shot or a spark
local PHASE_FIGHT = 2   -- the fight's phase once shots may be exchanged
local BOLT_MODEL = 3    -- the model of a raider's bolt: number 3 of the player's side (models/ships.json)

-- A raider's numbers. Angles are 65536 to a turn; a speed unit is an eighth of a unit in a frame, so a speed of 160
-- covers twenty units a frame. A ship is gone when it has taken twice its hull (`damage_per_hull`): 240 here. A lance
-- bolt does 150 and 50 more for each working part of the courier's fourth bay, so with the courier as fitted (four
-- coils, 350) one hit destroys a raider, and so does one from a ship with only two coils (250).
local RAIDER = { hull = 120, radius = 160, speed = 160, turn = 1400, model = 0x100 }
-- How near a raider comes to the courier before it stops, and how far off it fires from. Both are gaps: the distance
-- between the two ships less their two radii (`fight.aim_at` tells it), so a stand-off of 250 is 666 units centre to centre.
local STAND_OFF, RANGE = 250, 2400

-- Sets up one raider at a place, facing the courier unless told otherwise. Returns its index, or nil when the table of objects is full.
local function raider_at(x, y, z, heading, pitch)
  local n = fight.allocate()
  if n < 0 then return nil end
  local s = fight.object(n)
  s.category, s.owner, s.model = SHIP, WING, RAIDER.model
  s.hull, s.radius = RAIDER.hull, RAIDER.radius
  s.top_speed, s.turn_rate = RAIDER.speed, RAIDER.turn
  s.x, s.y, s.z = x, y, z
  s.previous_x, s.previous_y, s.previous_z = x, y, z
  s.heading, s.pitch, s.roll = heading or 0x8000, pitch or 0, 0
  s.speed = RAIDER.speed
  s.target, s.cooldown, s.mode = 0, 0, 0
  return n
end

starspeed.species_maker("raider_wing", {
  -- What an encounter (encounters/*.json) may place: each kind of ship by name, with its radius. `placed` is called
  -- with the encounter's raiders in place of `spawn`, each where its file puts it.
  kinds = { raider = { size = RAIDER.radius } },
  placed = function(list)
    for _, p in ipairs(list) do raider_at(p.x, p.y, p.z, p.heading, p.pitch) end
  end,

  -- `level` is 0 to 3: how big a fleet. A small fleet is two raiders, a larger one three. They start ahead of the
  -- courier on lines that run a few units off its nose (the courier's lance goes straight ahead and the raiders hold
  -- their stand-off on those lines, so that a pilot who does no more than fire hits them: see the README).
  spawn = function(_, level)
    raider_at(-60, 2800, 20)
    raider_at(70, 3200, -20)
    if level >= 1 then raider_at(0, 3600, 0) end
  end,

  think = function(_, i, _)
    local s = fight.object(i)
    if s.category ~= SHIP then return end
    local look = fight.aim_at(i, 0)            -- how this ship sees the courier (object 0)
    s.want_yaw, s.want_pitch = look.yaw_error, look.pitch_error
    -- Close in until the courier is near, then hold off.
    s.speed = look.gap > STAND_OFF and RAIDER.speed or 0
    if s.cooldown > 0 then s.cooldown = s.cooldown - 1 end
    if fight.phase == PHASE_FIGHT and s.cooldown == 0 and look.gap < RANGE
        and math.abs(look.yaw_error) < 0x0500 and math.abs(look.pitch_error) < 0x0500 then
      -- The bolt is aimed to cross the nose line this far ahead. A raider touching the courier has a gap below nothing,
      -- which is no distance to aim at: its own size is taken then.
      local n = fight.fire_bolt(i, 0, look.gap >= 0 and look.gap or RAIDER.radius, 20, 40)
      if n >= 0 then
        local bolt = fight.object(n)
        bolt.category, bolt.owner, bolt.model = 1, WING, BOLT_MODEL
      end
      s.cooldown = 30
    end
  end,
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
