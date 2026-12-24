-- 3. The swarm: forty small ships that steer, close in, shoot and break away, against one tug. Nothing of The Long
-- Ebb's own fights is used. Their bolts do next to no harm and their hulls are made whole every frame, so that the fight
-- is never over: `starspeed --data <this pack> --fight 2:1`, and recordings/swarm_flight.input is 20 seconds of it.
local SPECIES, SHIP, BOLT = 2, 5, 3
local SHIPS = 40
local HULL = 900

local FULL = 65536
local WORLD, SKY = 0x102, 0x103
local passes = {}       -- How many runs each ship has made: its next way out is worked out from it.

-- A whole number that looks picked at random, from 0 to `n - 1`, the same every time for the same two.
local function pick(a, b, n)
  return ((a * 7919 + b * 104729 + 12345) * 1103515245 // 65536) % n
end

local function clamp(v, most)
  return v > most and most or (v < -most and -most or v)
end

local function put(x, y, z, k)
  local n = fight.allocate()
  if n < 0 then return end
  local s = fight.object(n)
  s.category, s.owner, s.model = SHIP, SPECIES, 0x100 + k % 2
  s.hull, s.radius, s.mass = HULL, 240, 1
  s.top_speed = (760 + 45 * (k % 7)) * fight.pace // 100
  s.turn_rate = 4200 + 260 * (k % 5)
  s.bank_gain, s.bank_limit = 14, 0x3000
  s.x, s.y, s.z = x, y, z
  s.previous_x, s.previous_y, s.previous_z = x, y, z
  s.heading, s.pitch, s.roll = 0x8000, 0, 0
  s.speed = s.top_speed
  s.target, s.cooldown, s.timer = 0, 10 + pick(k, 1, 40), 0
  s.mode = k % 3 == 0 and 1 or 0
  passes[n] = k
end

local function scenery(model, x, y, z, heading)
  local n = fight.allocate()
  if n < 0 then return end
  local s = fight.object(n)
  s.category, s.owner, s.model = SHIP, SPECIES, model
  s.hull, s.radius, s.mass = HULL, 1, 65535
  s.x, s.y, s.z = x, y, z
  s.previous_x, s.previous_y, s.previous_z = x, y, z
  s.heading, s.pitch, s.roll = heading, 0, 0
end

starspeed.species_maker("swarm", {
  -- Four loose wedges ahead of the tug.
  spawn = function()
    passes = {}
    for k = 0, SHIPS - 1 do
      local wedge, place = k // 10, k % 10
      local side = place % 2 == 0 and 1 or -1
      local back = (place + 1) // 2
      put((wedge - 1.5) * 2600 // 1 + side * back * 520 | 0, 5200 + wedge % 2 * 1500 + back * 430,
          (wedge % 2 * 2 - 1) * 700 + pick(k, 3, 500) - 250, k)
    end
    -- A practice fight has no star system about it, so the sky and the world are two still bodies of the fight.
    scenery(SKY, 0, 0, -200000, 0)
    scenery(WORLD, -330000, 980000, -330000, 21300)   -- Turned so that its near side is the one it has.
  end,

  think = function(_, i)
    local s = fight.object(i)
    if s.category ~= SHIP then return end
    s.damage_taken = 0
    if s.model >= WORLD then return end
    local tug = fight.object(0)
    local look = fight.aim_at(i, 0)
    local run = passes[i] or i
    s.timer = s.timer + 1
    local aim
    if s.mode == 0 then
      -- In: at the tug, each a little to its own side.
      aim = { yaw_error = look.yaw_error, pitch_error = look.pitch_error }
      if look.gap < 1500 then
        local near = 1500 - look.gap
        aim.yaw_error = aim.yaw_error + (pick(i, 5, 2) * 2 - 1) * near * 5
        aim.pitch_error = aim.pitch_error + (pick(i, 6, 2) * 2 - 1) * near * 3
      end
      if look.gap < (i % 5 == 0 and 420 or 800 + i * 13) or s.timer > 40 + pick(run, 2, 60) then
        s.mode, s.timer = 1, 0
        passes[i] = run + SHIPS
      end
    else
      -- Out: to a place about the tug, most of them ahead of it, and round again.
      local angle = pick(run, 7, 628) / 100
      local far, wide = 1300 + pick(run, 8, 1500), 250 + pick(run, 9, 1300)
      local turn, rise = tug.heading * 2 * math.pi / FULL, tug.pitch * 2 * math.pi / FULL
      local across, up = wide * math.cos(angle), wide * 0.5 * math.sin(angle)
      local level = far * math.cos(rise) - up * math.sin(rise)
      local x = tug.x + across * math.cos(turn) + level * math.sin(turn)
      local y = tug.y - across * math.sin(turn) + level * math.cos(turn)
      local z = tug.z + far * math.sin(rise) + up * math.cos(rise)
      aim = fight.aim_point(i, x // 1 | 0, y // 1 | 0, z // 1 | 0)
      if aim.distance < 600 or s.timer > 24 + pick(run, 4, 50) then s.mode, s.timer = 0, 0 end
    end
    s.want_yaw, s.want_pitch = clamp(aim.yaw_error // 1 | 0, 0x7000), clamp(aim.pitch_error // 1 | 0, 0x3800)
    s.speed = s.mode == 1 and look.gap > 2600 and s.top_speed * 2 or s.top_speed
    if s.cooldown > 0 then s.cooldown = s.cooldown - 1 end
    if fight.phase == 2 and s.cooldown == 0 and look.gap < 5200 and math.abs(look.yaw_error) < 0x0900
        and math.abs(look.pitch_error) < 0x0900 then
      local n = fight.fire_bolt(i, s.timer & 1, look.gap, 1, 14)
      if n >= 0 then
        local bolt = fight.object(n)
        bolt.category, bolt.owner, bolt.model = 1, SPECIES, BOLT
      end
      s.cooldown = 16 + pick(run, s.timer, 26)
    end
  end,
})
