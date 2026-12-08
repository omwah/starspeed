-- The three fleets' ships: how each is set up (`spawn`) and how each thinks, once a frame (`think`).
--
--   ebb_kites    the Vellid's kites hold station and never fire: there is something to see while talking
--   ebb_hammers  the Orrow's hammer charges the tug and fires heavy bolts, then holds off and passes it at a clear
--                distance and comes about for another charge; its sparks hold formation on it and break off to chase a
--                craft the tug has launched
--   ebb_skiffs   the Sesh's skiffs circle the tug at a set gap, dart in one at a time and break away to one side before
--                they reach it, and all run when the first of them is destroyed; their hits upset the tug's controls (the
--                species' `hits`)
--
-- A fleet is small (`level` 0) or full (`level` 1 and up). Places and sizes are the fight's own units; angles are 65536
-- to a turn. The ships' sizes are those of their models (`models/fleet.*.json`), and a model is named by its place in
-- its fleet's list: `0x100` is the first, `0x101` the second.
--
-- The ships fly like ships, in the wide world, and keep their way: a ship asks for a speed (`want_speed`) and its engines
-- take it there at `accel` (a fortieth of its top speed a frame: a little over two seconds to its top), and it asks for a
-- turn and its turn rate limits it (a frame's turn is the rate over fifteen: a hammer's 0x1000 is some 26 degrees a second
-- and takes it seven seconds to come half round; a skiff's 0x3000 is 79 and takes it two and a quarter). It leans into a turn (`bank_gain`, `bank_limit`). A bump
-- gives it a drift and a small spin, and every ship reads `fight.impact(i)` and, after a ram, turns away for a while.
-- A ram by a hammer at its own top speed costs the tug 58 points on a still tug and 101 on one flying at it (one and a half
-- to two and a half parts: `damage_ref_speed` 330 in `rules/fight_world.json`), and a ship that cannot thrust (a kite, a tug with
-- no power cells) that is rammed drifts on for ever at the speed it was thrown: the fights keep no timeout and no brake.
-- Nothing here wraps: the fleets start six to nine thousand units off, and come in at their own speeds. A bolt leaves with the
-- velocity of the ship that fires it plus its own `BOLT_SPEED` (`shots_inherit_velocity`), so the skiffs, which fly fastest, start
-- farther off than they did to keep the first hit past five and a half seconds. A ship fires with its nose on the tug and its
-- engines cancelling any drift, so there is no lead for its drift: measured, a bolt strays 0.2 degrees at most from the nose.
local ss = starspeed

-- The ships' numbers: hull (a ship is gone when it has taken twice its hull; the tug's lance does 150 a hit with its
-- two lenses and a shot comes every 0.35 seconds, so a hammer takes some forty-three hits, a skiff seventeen and a spark
-- fifteen), size, top speed, how fast it turns (the most of a turn it makes in a frame is a fifteenth of this), and its mass
-- (what a bump, a shot and a blast weigh it at, read as tonnes: the tug is 512). The mass is kept apart from the hull:
-- a spark and a skiff are small light craft that take many hits to break. `hold_mass` is the mass a ship's attitude
-- hold is sized for (`hold_mass_ref` in `rules/fight_world.json`): the kite, spark and skiff give their earlier,
-- heavier weights, so that being light does not make them stop a spin any faster. The sizes are those of the models
-- (`models/fleet.*.json`). A ship asked to turn is steered by a small part of what it is asked each frame, so a ship
-- that must come round asks for one or two times the angle that is left (`urge`). A bolt of the tug's hits a ship's own
-- boxes (the fight is flown in the wide world), so a small, quick ship is not hit as often as a sphere round it would
-- be, and it takes more shots to break than its hull alone says. With these numbers a tug that sits and shoots,
-- turning to the ship in its sights, wins in some twenty seconds against two sparks, forty against the hammer and its
-- sparks and twenty to thirty against two or three skiffs (they run when the first is lost), and loses some six of its
-- 22 parts to the hammer and one to four to the sparks or the skiffs (`tests/long_ebb_pacing_test.cpp` flies it).
local ships = {
  kite = { hull = 600, radius = 788, top_speed = 0, turn_rate = 0x0300, model = 0x100, mass = 400, hold_mass = 900 },
  hammer = { hull = 3200, radius = 1812, top_speed = 280, turn_rate = 0x1000, model = 0x100, mass = 3200 },
  spark = { hull = 1100, radius = 338, top_speed = 225, turn_rate = 0x2000, model = 0x101, mass = 25, hold_mass = 1100 },
  skiff = { hull = 1250, radius = 410, top_speed = 575, turn_rate = 0x3000, model = 0x100, mass = 40, hold_mass = 1700 },
}

-- What the bolts do. The tug's ship rules turn each point into a part for every 40, so a bolt of 40 breaks one
-- part and a heavy bolt of 80 two.
local bolts = {
  heavy = { damage = 80, life = 60, model = 0x11, cooldown = 30 },
  light = { damage = 40, life = 60, model = 3, cooldown = 40 },
  dart = { damage = 40, life = 60, model = 3, cooldown = 6 },
}

-- How fast a bolt flies (units a second: 125 a frame).
local BOLT_SPEED = 1000

-- A ship reaches its top speed in forty frames (`accel` is a fortieth of its top speed): a little over two seconds.
local ACCEL_FRAMES = 40

-- How a ship leans into a turn: six times the 16-bit turn it made in a frame, at most 0x2AAA (sixty degrees).
local BANK_GAIN, BANK_LIMIT = 6, 0x2AAA

-- How near a spark with no hammer to follow comes to the tug, the stretch over which it eases off to that gap, and the gap
-- under which it turns away from the tug whatever it is doing (a hammer's escort that has followed it past the tug).
local SPARK_STANDOFF, SPARK_EASE, SPARK_CLEAR = 1500, 2000, 900

-- The angle a turn is clamped to when a ship turns to face something (a quarter turn).
local QUARTER = 0x4000

-- The mode of a ship that is drawing off after a ram, and how long it draws off for (frames).
local DRAWING_OFF, DRAW_OFF_FRAMES = 9, 45

local function abs(n) return n < 0 and -n or n end

-- An angle held in sixteen bits, as a signed number (a turn that goes round comes out as the short way).
local function wrap(n) return ((n + 0x8000) & 0xFFFF) - 0x8000 end

-- A number held between two.
local function between(n, low, high) return n < low and low or (n > high and high or n) end

-- Sets up one ship of `kind` for `species` at a place, facing `heading`, and gives it its index, or nil when the
-- fight's table is full. It is under way at its top speed, as a ship that has been flying in for a while.
local function ship_at(kind, species, x, y, z, heading)
  local n = fight.allocate()
  if n < 0 then return nil end
  local s = fight.object(n)
  local stats = ships[kind]
  s.category, s.owner, s.model = 5, species, stats.model
  s.hull, s.radius, s.top_speed, s.turn_rate = stats.hull, stats.radius, stats.top_speed, stats.turn_rate
  s.mass = stats.mass
  s.hold_mass = stats.hold_mass or 0
  s.accel = stats.top_speed // ACCEL_FRAMES
  s.bank_gain, s.bank_limit = BANK_GAIN, BANK_LIMIT
  s.x, s.y, s.z = x, y, z
  s.previous_x, s.previous_y, s.previous_z = x, y, z
  s.heading, s.pitch, s.roll = heading, 0, 0
  s.speed, s.want_speed = stats.top_speed, stats.top_speed
  s.target, s.cooldown, s.mode, s.flag_36, s.light = 0, 0, 0, 0, 0
  return n
end

-- Whether the ship at `i` is a ship of the fight still (not gone, not an explosion).
local function alive(i)
  local s = fight.object(i)
  return s.category == 5 and s.owner < 0x80
end

-- A turn asked for, `gain` times as much as is left to turn, as far as a turn can be said. (A ship is steered by what it
-- is asked each frame and takes a small part of it, limited by its turn rate: a gain of one or two eases it round.)
local function urge(turn, gain)
  local asked = turn * gain
  return asked > 0x7FFF and 0x7FFF or (asked < -0x7FFF and -0x7FFF or asked)
end

-- How far off its nose the ship's mark may be for the ship to pitch to it (about 70 degrees): with the mark further round
-- than that, such as one a ship has just passed, it keeps level while it comes round, and does not climb or dive.
local ASTERN = 0x3000

-- Turns the ship at `i` to face `at` (an index), and reports what it sees. `gain` is how hard it turns.
local function face(i, at, gain)
  local s = fight.object(i)
  local a = fight.aim_at(i, at)
  s.want_yaw = urge(a.yaw_error, gain or 1)
  if abs(a.yaw_error) < ASTERN then
    s.want_pitch = urge(a.pitch_error, gain or 1)
  else
    s.want_pitch = urge(-wrap(s.pitch), 1)
  end
  return a
end

-- Turns the ship at `i` away from `at` and has it go full speed, or, when `backing` and `at` is still ahead of its nose,
-- go astern at half speed until it has come round (a heavy ship that cannot turn quickly would else drive on into what it
-- struck).
local function turn_from(i, at, backing)
  local s = fight.object(i)
  local a = fight.aim_at(i, at)
  if backing and abs(a.yaw_error) < QUARTER then
    s.want_speed = -(s.top_speed // 2)
  else
    s.want_speed = s.top_speed
  end
  s.want_yaw = urge(wrap(a.yaw_error + 0x8000), 2)
  s.want_pitch = urge(-wrap(s.pitch), 1)
  return a
end

-- Turns the ship at `i` away from the tug and runs.
local function run_from(i, at)
  local a = turn_from(i, at)
  fight.flee(i, a.gap)
end

-- What each ship drew off from when it was rammed: the index it struck, by the ship's own index.
local struck = {}

-- Whether the ship at `i` is drawing off after a ram, and what it does if it is. A ship that is bumped (a scrape too: it is touching the hull) goes
-- into the mode `DRAWING_OFF` and turns away from what it struck, backing off while it is still facing it and at its top speed
-- once it has come round, for `DRAW_OFF_FRAMES`, then goes back to its first mode (0). Returns true when it is drawing off this frame, so that the ship's own thinking is skipped.
local function drawing_off(i, s)
  local hit = fight.impact(i)
  if s.mode ~= DRAWING_OFF and hit and hit.frames <= 1 then
    s.mode, s.timer, struck[i] = DRAWING_OFF, DRAW_OFF_FRAMES, hit.other
  end
  if s.mode ~= DRAWING_OFF then return false end
  s.timer = s.timer - 1
  if s.timer <= 0 then
    s.mode = 0
    return false
  end
  turn_from(i, struck[i], true)
  return true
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
    struck = {}
    ship_at("kite", 2, -2250, 5400, 600, 0x8000)
    ship_at("kite", 2, 2250, 6300, -500, 0x8000)
  end,
  think = function(_, i, _)
    local s = fight.object(i)
    s.speed, s.want_speed = 0, 0
    if drawing_off(i, s) then return end
    face(i, 0, 1)
  end,
})

-- The Orrow's hammer and sparks. `leader` is the hammer's place in the table, or -1 when there is none; `passes` is how
-- many passes it has made, `hold` the heading it holds on the one it is making (16 bits) and `across` which side of the
-- tug it passes on (1 or -1). `mark` and `since` belong to the charge it is making: the gap it last made progress
-- from and the frames since. (There is one set of them for every hammer, which is right only while
-- a fight has a single leader, as the fleets here have.)
local hammers = { leader = -1, passes = 0, hold = 0, across = 1, mark = 0, since = 0 }

-- The gap at which the hammer stops charging and holds off to pass, and how near it may fire from.
local HOLD_OFF_GAP, HAMMER_RANGE = 1800, 4000
-- The hammer holds off only with the tug within this of its nose (it will pass it), and for no longer than this many frames
-- (eight seconds): a tug that drifts beside it or behind it does not keep it holding a heading that points away.
local HOLD_OFF_AHEAD, HOLD_OFF_FRAMES = 0x2000, 135
-- The radius of the circle a ship flies at its top speed with its turn rate full on. A frame moves it speed/8 units for
-- each speed unit (the world's four ticks of eight fine units, at 256 to the unit) and turns it by turn_rate/15
-- sixteen-bit units (the turn rate is by the second, at 15 frames a second), so the radius is speed * 15 * 65536 /
-- (8 * 2 pi * turn_rate) = speed * 19556 / turn_rate: 1337 units for the hammer.
local function turning_radius(s)
  return s.top_speed * 19556 // math.max(1, s.turn_rate)
end
-- The frames a half turn takes at the ship's turn rate.
local function half_turn_frames(s)
  return 32768 * 15 // math.max(1, s.turn_rate)
end
-- How far from the tug's middle the hammer's middle passes, in quarters of the hammer's radius: the first pass of a fight is
-- the close one (three quarters of the radius: its flank goes by with the tug's whole hull to spare, a near miss), the
-- rest give it a radius and a half.
local CLOSE_PASS, WIDE_PASS = 4, 6
-- A charge whose gap has not fallen by this many units from where it last did within a half turn and a half again has
-- failed: a hammer that has the tug inside its turning circle circles it for ever, and one that is chasing a tug thrown
-- away at nearly its own speed never closes the gap. It holds off as it is, on the heading it has, and comes about for
-- a fresh charge from a distance. (The gap grows while the hammer turns round at the start of a charge, which the window
-- allows for.)
local CHARGE_PROGRESS = 100

ss.species_maker("ebb_hammers", {
  spawn = function(_, level)
    hammers.leader, hammers.passes, hammers.mark, hammers.since = -1, 0, 0, 0
    struck = {}
    if level >= 1 then hammers.leader = ship_at("hammer", 3, 0, 9000, 0, 0x8000) or -1 end
    -- (Two sparks alone start nearer than the hammer's escort does, which falls in behind it.)
    local y = level >= 1 and 9400 or 7000
    ship_at("spark", 3, -2600, y, 750, 0x8000)
    ship_at("spark", 3, 2600, y, -750, 0x8000)
  end,
  think = function(_, i, _)
    local s = fight.object(i)
    cool(s)
    if i == hammers.leader then
      -- The hammer flies straight at the tug at its own top speed (280, 25 metres a second) and fires its heavy bolts from
      -- 3400 off. At a gap of 1800 it stops charging: it turns to a line that passes the tug at a clear distance (not at
      -- its middle: the first pass of a fight is a close one, the rest a radius and a half off) and holds it, so that it
      -- goes by, and when the tug is well behind it comes about for another charge. A ram turns it away for a while.
      if drawing_off(i, s) then return end
      local a = fight.aim_at(i, 0)
      s.want_speed = s.top_speed
      if s.mode == 1 then
        s.want_yaw = urge(wrap(hammers.hold - s.heading), 2)
        s.want_pitch = urge(-wrap(s.pitch), 1)
        s.timer = s.timer - 1
        -- It comes about once the tug is well behind it (further than 0x6000 off the nose) and so far off that it turns with
        -- room to line up for the next charge: the diameter of its turning circle and the hold-off gap. (One that came about
        -- with the tug nearer put the tug inside the circle.)
        if (abs(a.yaw_error) > 0x6000 and a.gap >= 2 * turning_radius(s) + HOLD_OFF_GAP) or s.timer <= 0 then
          s.mode, hammers.mark, hammers.since = 0, 0, 0
        end
        return
      end
      a = face(i, 0, 2)
      if a.gap <= HOLD_OFF_GAP and abs(a.yaw_error) < HOLD_OFF_AHEAD then
        local offset = s.radius * (hammers.passes == 0 and CLOSE_PASS or WIDE_PASS) // 4
        local reach = fight.distance(i, 0)
        local angle = between(offset * 10430 // math.max(reach, 1), 0, 0x3000)
        hammers.across = (hammers.passes & 1) == 0 and 1 or -1
        hammers.hold = (s.heading + a.yaw_error + hammers.across * angle) & 0xFFFF
        hammers.passes = hammers.passes + 1
        s.mode, s.timer = 1, HOLD_OFF_FRAMES
        return
      end
      -- (Progress is the gap falling CHARGE_PROGRESS below where it was last marked; the first frame of a charge marks it.)
      hammers.since = hammers.since + 1
      if hammers.mark == 0 or a.gap <= hammers.mark - CHARGE_PROGRESS then
        hammers.mark, hammers.since = a.gap, 0
      elseif hammers.since >= half_turn_frames(s) * 3 // 2 then
        hammers.hold = s.heading & 0xFFFF
        s.mode, s.timer = 1, HOLD_OFF_FRAMES
        return
      end
      if fight.phase == 2 and s.cooldown == 0 and a.gap < HAMMER_RANGE and abs(a.yaw_error) < 0x0600
          and abs(a.pitch_error) < 0x0600 then
        fire(i, "heavy", 0, a.gap + 2400)
      end
      return
    end
    -- A spark chases the nearest craft the tug has launched when one is near; otherwise it holds formation on the
    -- hammer (or, with no hammer, closes on the tug).
    if drawing_off(i, s) then return end
    if fight.aim_at(i, 0).gap < SPARK_CLEAR then
      turn_from(i, 0)
      return
    end
    fight.retarget_nearest(i, 3000)
    local chasing = s.target ~= 0
    local leader_there = hammers.leader >= 0 and alive(hammers.leader)
    local a
    if chasing or not leader_there then
      a = face(i, s.target, 2)
      -- (It closes on the tug but eases off to a stand-off short of it, and holds its place there firing.)
      if s.target == 0 then
        s.want_speed = between(s.top_speed * (a.gap - SPARK_STANDOFF) // SPARK_EASE, 0, s.top_speed)
      else
        s.want_speed = s.top_speed
      end
    else
      a = face(i, hammers.leader, 2)
      local head = fight.object(hammers.leader)
      if a.gap > 1400 then
        s.want_speed = head.speed + 60
      else
        -- In formation: the hammer's heading and speed. (A heading is read from the attitude as an angle, and a ship
        -- pitched past straight up or down reads it half a turn round: a spark would then turn about. The hammer and its
        -- sparks fly near level, as they face a tug that is near their own plane, so it is left so.)
        s.want_speed = head.speed
        s.want_yaw = urge(wrap(head.heading - s.heading), 1)
        s.want_pitch = 0
      end
    end
    local at = fight.aim_at(i, s.target)
    if fight.phase == 2 and s.cooldown == 0 and at.gap < 3200 and abs(at.yaw_error) < 0x0600
        and abs(at.pitch_error) < 0x0600 then
      fire(i, "light", i & 3, at.gap + 1600)
    end
  end,
})

-- The Sesh's skiffs. `size` counts how many were set up and `darter` is the one that is darting in now.
local skiffs = { size = 0, darter = -1, wait = 0, last = -1 }
local CIRCLE_GAP, DART_ACROSS = 2600, 0x0700
-- The gap at which a skiff breaks off a dart, and how far round from the tug it turns to do it (a little over a quarter
-- of a turn, so that it goes by to one side and well clear).
local BREAK_GAP, BREAK_TURN = 1400, 0x5000
-- A dart is broken off at 1400 only once it has fired; whatever it has done, below 900. It flies at half speed until the tug is
-- within this of its nose.
local BREAK_CLOSE, DART_LINED_UP = 900, 0x1000

ss.species_maker("ebb_skiffs", {
  spawn = function(_, level)
    skiffs.size, skiffs.darter, skiffs.wait, skiffs.last = 0, -1, 60, -1
    struck = {}
    local count = level >= 1 and 3 or 2
    -- Two come in from either side, ahead; a third from off to the left and behind, so that it takes a few
    -- seconds to come round to the tug.
    local places = { { -5000, 8500, 0x8000 }, { 5000, 8500, 0x8000 }, { -9300, -3000, 0 } }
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
    cool(s)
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
    if drawing_off(i, s) then return end
    local a = face(i, 0, 2)
    if s.mode == 0 then
      -- Circling: close on the gap, then turn along it, at half speed. The first to be ready, and only when none
      -- is darting, darts in.
      s.want_speed = (a.gap > CIRCLE_GAP + 1600) and s.top_speed or s.top_speed // 2
      if a.gap > CIRCLE_GAP + 1000 then
        s.want_yaw = urge(a.yaw_error, 2)
      else
        s.want_yaw = urge(wrap(a.yaw_error + ((i & 1) == 0 and QUARTER or -QUARTER)), 1)
      end
      if skiffs.darter >= 0 and not (alive(skiffs.darter) and fight.object(skiffs.darter).mode == 1) then
        skiffs.darter = -1
        skiffs.wait = 20 + 10 * (i & 3)
      end
      if skiffs.darter < 0 then
        skiffs.wait = skiffs.wait - 1
        -- (Not the one that darted last, so long as there is another: else the first in the table would always be it.)
        if skiffs.wait <= 0 and fight.phase == 2 and (i ~= skiffs.last or left < 2 or not alive(skiffs.last)) then
          skiffs.darter, skiffs.last = i, i
          s.mode, s.flag_36 = 1, 0
          s.timer = 110
        end
      end
    elseif s.mode == 1 then
      -- Darting: at the tug, firing as it comes; then away to one side at a gap of 1400.
      -- (At half speed until the tug is near the nose: a skiff that is still coming round does not fly past.)
      s.want_speed = abs(a.yaw_error) < DART_LINED_UP and s.top_speed or s.top_speed // 2
      s.timer = s.timer - 1
      if fight.phase == 2 and s.cooldown == 0 and a.gap < 2400 and abs(a.yaw_error) < DART_ACROSS then
        fire(i, "dart", 0, a.gap + 1600)
        s.flag_36 = 1
      end
      if a.gap < BREAK_CLOSE or (a.gap < BREAK_GAP and s.flag_36 ~= 0) or s.timer <= 0 then
        s.mode = 2
        s.timer = 40
      end
    else
      -- Breaking away: round to one side, the tug on the quarter behind, for a while.
      s.want_speed = s.top_speed
      s.want_yaw = urge(wrap(a.yaw_error + ((i & 1) == 0 and BREAK_TURN or -BREAK_TURN)), 2)
      s.want_pitch = urge(-wrap(s.pitch), 1)
      s.timer = s.timer - 1
      if s.timer <= 0 then s.mode = 0 end
    end
  end,
})
