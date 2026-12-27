-- The raiders' ships: how a fight with them is set up (`spawn`) and how each ship thinks, once a frame (`think`).
--
-- species.json gives the raiders `"fight": "raider_wing"`; `species_maker` names the same maker and gives it the two
-- functions. The program has no ship rules of its own for that name, so everything the ships do is written here. What the
-- ships are (hull, size, speed, weapon) and how many come from where is in rules/fleet_ships.json.
local WING = 2          -- the species number of the raiders (species.json)
local SHIP = 5          -- the category of a ship, as against a shot or a spark
local PHASE_FIGHT = 2   -- the fight's phase once shots may be exchanged

-- What rules/fleet_ships.json gives the raiders: the numbers of each kind of ship by its name, and the fleets by size.
-- Angles are 65536 to a turn; a speed unit is an eighth of a unit in a frame, so a speed of 160 covers twenty units a
-- frame. A ship is gone when it has taken twice its hull (`damage_per_hull`): 240 here. A lance bolt does 150 and 50 more
-- for each working part of the courier's fourth bay, so with the courier as fitted (four coils, 350) one hit destroys a
-- raider, and so does one from a ship with only two coils (250).
local ships, fleets = starspeed.fleet_ships("raiders")
local RAIDER = ships.raider or error("rules/fleet_ships.json: \"raiders\" needs a ship named \"raider\", because "
  .. "scripts/raiders.lua flies it. Put it back under \"ships\".")
local GUN = RAIDER.weapons.bolt or error("rules/fleet_ships.json: the ship \"raider\" of \"raiders\" needs a weapon named "
  .. "\"bolt\", because scripts/raiders.lua fires it. Put it back under \"weapons\".")
-- How near a raider comes to the courier before it stops. It is a gap, as the gun's reach is: the distance between the
-- two ships less their two radii (`fight.aim_at` tells it), so a stand-off of 250 is 666 units centre to centre.
local STAND_OFF = 250

-- Sets up one raider at a place, facing the courier unless told otherwise. Returns its index, or nil when the table of objects is full.
local function raider_at(x, y, z, heading, pitch)
  local n = fight.allocate()
  if n < 0 then return nil end
  local s = fight.object(n)
  s.category, s.owner, s.model = SHIP, WING, RAIDER.model
  s.hull, s.radius = RAIDER.hull, RAIDER.radius
  s.top_speed, s.turn_rate = RAIDER.top_speed, RAIDER.turn_rate
  s.x, s.y, s.z = x, y, z
  s.previous_x, s.previous_y, s.previous_z = x, y, z
  s.heading, s.pitch, s.roll = heading or 0x8000, pitch or 0, 0
  s.speed = RAIDER.top_speed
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

  -- `level` is 0 to 3: how big a fleet. The file has two fleets, a small one of two raiders and a larger one of three,
  -- a level past the last takes the last, and one below 0 the first. They start ahead of the
  -- courier on lines that run a few units off its nose (the courier's lance goes straight ahead and the raiders hold
  -- their stand-off on those lines, so that a pilot who does no more than fire hits them: see the README).
  spawn = function(_, level)
    for _, ship in ipairs(fleets[math.max(1, math.min(level + 1, #fleets))]) do
      raider_at(ship.place[1], ship.place[2], ship.place[3], ship.heading, ship.pitch)
    end
  end,

  think = function(_, i, _)
    local s = fight.object(i)
    if s.category ~= SHIP then return end
    local look = fight.aim_at(i, 0)            -- how this ship sees the courier (object 0)
    s.want_yaw, s.want_pitch = look.yaw_error, look.pitch_error
    -- Close in until the courier is near, then hold off.
    s.speed = look.gap > STAND_OFF and RAIDER.top_speed or 0
    if s.cooldown > 0 then s.cooldown = s.cooldown - 1 end
    if fight.phase == PHASE_FIGHT and s.cooldown == 0 and look.gap < GUN.reach
        and math.abs(look.yaw_error) < 0x0500 and math.abs(look.pitch_error) < 0x0500 then
      -- The bolt is aimed to cross the nose line this far ahead. A raider touching the courier has a gap below nothing,
      -- which is no distance to aim at: its own size is taken then.
      local n = fight.fire_bolt(i, 0, look.gap >= 0 and look.gap or RAIDER.radius, GUN.damage,
        GUN.life)
      if n >= 0 then
        local bolt = fight.object(n)
        bolt.category, bolt.owner, bolt.model = 1, WING, GUN.model
        if GUN.speed > 0 then bolt.speed = GUN.speed end -- (else it flies as fast as the fight's bolts do)
      end
      s.cooldown = GUN.cooldown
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
