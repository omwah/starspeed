-- The three fleets' ships: how each is set up (`spawn`) and how each thinks, once a frame (`think`).
--
--   ebb_kites    the Vellid's kites hold station and never fire: there is something to see while talking
--   ebb_hammers  the Orrow's hammer charges the tug and fires heavy bolts; its sparks hold formation on it and
--                break off to chase a craft the tug has launched
--   ebb_skiffs   the Sesh's skiffs circle the tug at a set gap, dart in one at a time, and all run when the
--                first of them is destroyed; their hits upset the tug's controls (the species' `hits`)
--
-- A fleet is small (`level` 0) or full (`level` 1 and up). Places and sizes are the fight's own units; angles are 65536
-- to a turn. The ships' sizes are those of their models (`models/fleet.*.json`), and a model is named by its place in
-- its fleet's list: `0x100` is the first, `0x101` the second.
local ss = starspeed

-- The ships' numbers: hull (a ship is gone when it has taken twice its hull; the tug's lance does 150 a hit with its
-- two lenses and a shot comes every 0.35 seconds, so a hammer takes some forty-three hits, a skiff seventeen and a spark
-- fifteen), size, speed, how fast it turns, and its mass (what a bump weighs it at: the tug is 512). The mass is kept
-- apart from the hull: a skiff is as heavy in a bump as it was when its hull was 1700. The sizes are those of the models
-- (`models/fleet.*.json`). The tug's gun carries about 1000 units, and a ship asked to turn is steered by a small part
-- of what it is asked each frame, so a ship that must come round quickly asks for several times the angle (`urge`).
-- A bolt of the tug's hits a ship's own boxes (the fight is flown in the wide world), so a small, quick ship is not hit
-- as often as a sphere round it would be, and it takes more shots to break than its hull alone says. With these numbers a
-- tug that sits and shoots, turning to the ship in its sights, wins in some twenty-five seconds against two sparks,
-- forty against the hammer and its sparks and twenty to thirty-five against two or three skiffs (they run when the
-- first is lost), and loses some six of its 22 parts to the hammer and two to the sparks or the skiffs
-- (`tests/long_ebb_pacing_test.cpp` flies it and checks).
local ships = {
  kite = { hull = 600, radius = 788, top_speed = 0, turn_rate = 0x0300, model = 0x100, mass = 900 },
  hammer = { hull = 3200, radius = 1812, top_speed = 280, turn_rate = 0x0C00, model = 0x100, mass = 3200 },
  spark = { hull = 1100, radius = 338, top_speed = 225, turn_rate = 0x1800, model = 0x101, mass = 1100 },
  skiff = { hull = 1250, radius = 410, top_speed = 575, turn_rate = 0x3000, model = 0x100, mass = 1700 },
}

-- What the bolts do. The tug's ship rules turn each point into a part for every 40, so a bolt of 40 breaks one
-- part and a heavy bolt of 80 two.
local bolts = {
  heavy = { damage = 80, life = 60, model = 0x11, cooldown = 30 },
  light = { damage = 40, life = 60, model = 3, cooldown = 90 },
  dart = { damage = 40, life = 60, model = 3, cooldown = 10 },
}

-- How fast a bolt flies (units a second: 125 a frame), and how far the ships rush in from where the fleets start.
local BOLT_SPEED = 1000
local RUSH_FROM = 6000

-- How near a spark with no hammer to follow comes to the tug.
local SPARK_STANDOFF = 1500

-- The angle a turn is clamped to when a ship turns to face something (a quarter turn).
local QUARTER = 0x4000

local function abs(n) return n < 0 and -n or n end

-- An angle held in sixteen bits, as a signed number (a turn that goes round comes out as the short way).
local function wrap(n) return ((n + 0x8000) & 0xFFFF) - 0x8000 end

-- Sets up one ship of `kind` for `species` at a place, facing `heading`, and gives it its index, or nil when the
-- fight's table is full.
local function ship_at(kind, species, x, y, z, heading)
  local n = fight.allocate()
  if n < 0 then return nil end
  local s = fight.object(n)
  local stats = ships[kind]
  s.category, s.owner, s.model = 5, species, stats.model
  s.hull, s.radius, s.top_speed, s.turn_rate = stats.hull, stats.radius, stats.top_speed, stats.turn_rate
  s.mass = stats.mass
  s.x, s.y, s.z = x, y, z
  s.previous_x, s.previous_y, s.previous_z = x, y, z
  s.heading, s.pitch, s.roll = heading, 0, 0
  s.speed = stats.top_speed
  s.target, s.cooldown, s.mode, s.flag_36, s.light = 0, 0, 0, 0, 0
  return n
end

-- Whether the ship at `i` is a ship of the fight still (not gone, not an explosion).
local function alive(i)
  local s = fight.object(i)
  return s.category == 5 and s.owner < 0x80
end

-- Brings a ship in from far off: its speed is its own once the gap to the tug is `RUSH_FROM` or less, and up to
-- `extra` more the further it is, so that a fleet that starts a long way off is on the tug in a few seconds.
local function rush(s, gap, extra)
  local more = (gap - RUSH_FROM) // 12
  if more < 0 then more = 0 end
  return s.top_speed + (more > extra and extra or more)
end

-- A turn asked for, `gain` times as much as is left to turn, as far as a turn can be said. (A ship is steered by what it
-- is asked each frame and takes a small part of it, so a ship that must come round quickly asks for more.)
local function urge(turn, gain)
  local asked = turn * gain
  return asked > 0x7FFF and 0x7FFF or (asked < -0x7FFF and -0x7FFF or asked)
end

-- Turns the ship at `i` to face `at` (an index), and reports what it sees. `gain` is how hard it turns.
local function face(i, at, gain)
  local s = fight.object(i)
  local a = fight.aim_at(i, at)
  s.want_yaw, s.want_pitch = urge(a.yaw_error, gain or 1), urge(a.pitch_error, gain or 1)
  return a
end

-- Turns the ship at `i` away from `at` and runs.
local function run_from(i, at)
  local s = fight.object(i)
  local a = fight.aim_at(i, at)
  s.speed = s.top_speed
  s.want_yaw = wrap(a.yaw_error + 0x8000)
  s.want_pitch = wrap(-a.pitch_error)
  fight.flee(i, a.gap)
end

-- Fires one bolt of `kind` from the ship at `i` at what it faces, to cross its line of fire `range` ahead (the tug's
-- distance, which is the gap between the two plus both sizes), and makes it the ship's side's.
local function fire(i, kind, side, range)
  local s = fight.object(i)
  local bolt = bolts[kind]
  local n = fight.fire_bolt(i, side, math.max(0, range or 1800), bolt.damage, bolt.life)
  if n >= 0 then
    local shot = fight.object(n)
    shot.category, shot.owner, shot.model = 1, s.owner, bolt.model
    shot.speed = BOLT_SPEED
  end
  s.cooldown = bolt.cooldown
end

-- Counts a cooldown down.
local function cool(s)
  if s.cooldown > 0 then s.cooldown = s.cooldown - 1 end
end

-- The Vellid's kites: two of them, a little way off and a little apart.
ss.species_maker("ebb_kites", {
  spawn = function(_, _)
    ship_at("kite", 2, -2250, 5400, 600, 0x8000)
    ship_at("kite", 2, 2250, 6300, -500, 0x8000)
  end,
  think = function(_, i, _)
    local s = fight.object(i)
    s.speed = 0
    face(i, 0)
  end,
})

-- The Orrow's hammer and sparks. `leader` is the hammer's place in the table, or -1 when there is none.
local hammers = { leader = -1 }

ss.species_maker("ebb_hammers", {
  spawn = function(_, level)
    hammers.leader = -1
    if level >= 1 then hammers.leader = ship_at("hammer", 3, 0, 14000, 0, 0x8000) or -1 end
    ship_at("spark", 3, -4000, 11000, 750, 0x8000)
    ship_at("spark", 3, 4000, 11000, -750, 0x8000)
  end,
  think = function(_, i, _)
    local s = fight.object(i)
    if i == hammers.leader then
      -- The hammer rushes in, then flies straight at the tug at its own top speed (280, 25 metres a second, from 6000
      -- units in) and fires its heavy bolts from a long way off. When it runs into the tug (the hulls' boxes touch:
      -- the two close at 25 to 31 metres a second, the tug is thrown back and loses 11 to 17 points, under one part)
      -- it draws off for a while. It often passes close by a tug that holds still without touching it.
      local a = face(i, 0, 4)
      cool(s)
      if s.timer > 0 then
        s.timer = s.timer - 1
        s.speed = s.top_speed
        s.want_yaw, s.want_pitch = wrap(a.yaw_error + 0x8000), wrap(-a.pitch_error)
        return
      end
      s.speed = rush(s, a.gap, 400)
      if fight.bumped(i) then s.timer = 45 end
      if fight.phase == 2 and s.cooldown == 0 and a.gap < 3400 and abs(a.yaw_error) < 0x0600
          and abs(a.pitch_error) < 0x0600 then
        fire(i, "heavy", 0, a.gap + 2400)
      end
      return
    end
    -- A spark chases the nearest craft the tug has launched when one is near; otherwise it holds formation on the
    -- hammer (or, with no hammer, closes on the tug).
    fight.retarget_nearest(i, 3000)
    local chasing = s.target ~= 0
    local leader_there = hammers.leader >= 0 and alive(hammers.leader)
    local a
    if chasing or not leader_there then
      a = face(i, s.target)
      -- (It closes on the tug but stops short of it, and holds its place there firing.)
      s.speed = (s.target == 0 and a.gap < SPARK_STANDOFF) and 0 or rush(s, a.gap, 450)
    else
      a = face(i, hammers.leader)
      if a.gap > 1400 then
        s.speed = rush(s, a.gap, 450)
      else
        -- In formation: the hammer's heading and speed. (A heading is read from the attitude as an angle, and a ship
        -- pitched past straight up or down reads it half a turn round: a spark would then turn about. The hammer and its
        -- sparks fly near level, as they face a tug that is near their own plane, so it is left so.)
        local head = fight.object(hammers.leader)
        s.speed = head.speed
        s.want_yaw = wrap(head.heading - s.heading)
        s.want_pitch = 0
      end
    end
    cool(s)
    local at = fight.aim_at(i, s.target)
    if fight.phase == 2 and s.cooldown == 0 and at.gap < 3200 and abs(at.yaw_error) < 0x0600
        and abs(at.pitch_error) < 0x0600 then
      fire(i, "light", i & 3, at.gap + 1600)
    end
  end,
})

-- The Sesh's skiffs. `fleet` counts how many were set up and `darter` is the one that is darting in now.
local skiffs = { size = 0, darter = -1, wait = 0 }
local CIRCLE_GAP, DART_ACROSS = 2600, 0x0700

ss.species_maker("ebb_skiffs", {
  spawn = function(_, level)
    skiffs.size, skiffs.darter, skiffs.wait = 0, -1, 45
    local count = level >= 1 and 3 or 2
    -- Two come in from either side, ahead; a third from off to the left and behind, so that it takes a few
    -- seconds to come round to the tug (from straight behind it was on the tug in three and a half).
    local places = { { -3750, 7000, 0x8000 }, { 3750, 7000, 0x8000 }, { -7000, -3000, 0 } }
    for k = 1, count do
      local place = places[k]
      local n = ship_at("skiff", 4, place[1], place[2], 0, place[3])
      if n then
        fight.object(n).mode = 0
        skiffs.size = skiffs.size + 1
      end
    end
  end,
  think = function(_, i, _)
    local s = fight.object(i)
    local a = face(i, 0, 4)
    -- When the first of them is destroyed, all run.
    local left = 0
    for j = 2, fight.count - 1 do
      local o = fight.object(j)
      if o.category == 5 and o.owner == 4 then left = left + 1 end
    end
    if left < skiffs.size then
      run_from(i, 0)
      return
    end
    cool(s)
    if s.mode == 0 then
      -- Circling: close on the gap, then turn along it, at half speed. The first to be ready, and only when none
      -- is darting, darts in.
      s.speed = (a.gap > CIRCLE_GAP + 1600) and rush(s, a.gap, 400) or s.top_speed // 2
      if a.gap > CIRCLE_GAP + 1000 then
        s.want_yaw = a.yaw_error
      else
        s.want_yaw = wrap(a.yaw_error + ((i & 1) == 0 and QUARTER or -QUARTER))
      end
      if skiffs.darter >= 0 and not (alive(skiffs.darter) and fight.object(skiffs.darter).mode == 1) then
        skiffs.darter = -1
        skiffs.wait = 20 + 10 * (i & 3)
      end
      if skiffs.darter < 0 then
        skiffs.wait = skiffs.wait - 1
        if skiffs.wait <= 0 and fight.phase == 2 then
          skiffs.darter = i
          s.mode = 1
          s.timer = 110
        end
      end
    elseif s.mode == 1 then
      -- Darting: straight at the tug, firing as it comes; then away.
      s.speed = s.top_speed
      s.want_yaw, s.want_pitch = urge(a.yaw_error, 4), urge(a.pitch_error, 4)
      s.timer = s.timer - 1
      if fight.phase == 2 and s.cooldown == 0 and a.gap < 2800 and abs(a.yaw_error) < DART_ACROSS then
        fire(i, "dart", 0, a.gap + 1600)
      end
      if a.gap < 900 or s.timer <= 0 then
        s.mode = 2
        s.timer = 40
      end
    else
      -- Breaking away: the other way for a while.
      s.speed = s.top_speed
      s.want_yaw = wrap(a.yaw_error + 0x8000)
      s.want_pitch = wrap(-a.pitch_error)
      s.timer = s.timer - 1
      if s.timer <= 0 then s.mode = 0 end
    end
  end,
})
