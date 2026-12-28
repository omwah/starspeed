-- What the behaviours of the fleets' ships (`scripts/behaviours/`) share: how a ship turns, aims, slows down, keeps clear
-- of others, draws off after a ram, runs and fires. Each works on the fight of the call now running (`fight`).
--
-- The ships fly by thrust, as the tug does with its flight assist on (`thrust_flight`): a ship's velocity is its own,
-- turning leaves it where it was, and each frame its engines move it by at most `accel` toward the nose times the speed
-- asked for (`want_speed`, held to the top speed). So a ship that turns drifts and overshoots, and a heavy one takes long
-- to change its way. A ship asks for a turn and its turn rate limits it. A bolt leaves with the velocity of the ship that
-- fires it plus its weapon's `speed` (`shots_inherit_velocity`), and a ship drifts, so a ship does not put its nose on the
-- tug to fire: it puts it where its bolt, with the ship's own way added, goes to the tug (`bolt_place`). It leads none of
-- the tug's own way (`TARGET_LEAD`), so a tug that keeps moving gets out from under.
--
-- A `weapon` here is one of a behaviour's values: its numbers are as they are flown (starspeed.behaviours).

-- The most a shot may be told of how far off its mark is.
local FURTHEST_MARK = 0x7FFF

-- The furthest from a ship, along an axis, that the place it aims its bolt at is taken (`bolt_place`).
local AIM_REACH = 1000000

-- The places of the world run from -WORLD_EDGE to just under WORLD_EDGE along each axis: the engine refuses one outside.
local WORLD_EDGE = 0x400000

-- The share (percent) of the tug's own velocity (or a craft's) that a ship leads when it fires: none.
local TARGET_LEAD = 0

-- A ship steers aside when, at the velocities both have now, it would come within this many units of the sizes of another
-- ship or of the tug (`steer_clear`).
local ROOM = 200

-- The angle a turn is clamped to when a ship turns to face something (a quarter turn).
local QUARTER = 0x4000

-- The mode of a ship that is drawing off after a ram.
local DRAWING_OFF = 9

-- A number held between two.
local function between(n, low, high) return n < low and low or (n > high and high or n) end

local function abs(n) return n < 0 and -n or n end

-- A place's number along an axis, held inside the world.
local function in_world(n) return between(n, -WORLD_EDGE, WORLD_EDGE - 1) end

-- A way brought back along itself until no axis of it is longer than AIM_REACH.
local function within_reach(x, y, z)
  local most = math.max(abs(x), abs(y), abs(z))
  if most <= AIM_REACH then return x, y, z end
  return x * AIM_REACH // most, y * AIM_REACH // most, z * AIM_REACH // most
end

-- An angle held in sixteen bits, as a signed number (a turn that goes round comes out as the short way).
local function wrap(n) return ((n + 0x8000) & 0xFFFF) - 0x8000 end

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

-- The whole square root of a whole number of 0 or more.
local function root(n)
  if n < 2 then return n end
  local x, y = n, (n + 1) // 2
  while y < x do x, y = y, (y + n // y) // 2 end
  return x
end

local function length(x, y, z) return root(x * x + y * y + z * z) end

-- Turns the ship at `i` toward a place, as `face` does toward an object, and reports what it sees of the place. With
-- `steep` it pitches to the place however far round it is.
local function head_for(i, x, y, z, gain, steep)
  local s = fight.object(i)
  local a = fight.aim_point(i, in_world(x), in_world(y), in_world(z))
  s.want_yaw = urge(a.yaw_error, gain)
  if steep or abs(a.yaw_error) < ASTERN then
    s.want_pitch = urge(a.pitch_error, gain)
  else
    s.want_pitch = urge(-wrap(s.pitch), 1)
  end
  return a
end

-- The place the ship at `i` puts its nose on for a bolt of `weapon` to meet `at`: a bolt leaves with the ship's velocity
-- and its own speed along its nose, so the ship points off against its own drift (and leads TARGET_LEAD of the other's way).
local function bolt_place(i, at, weapon)
  local s, t = fight.object(i), fight.object(at)
  local mine, theirs = fight.velocity(i), fight.velocity(at)
  local vx = theirs.x * TARGET_LEAD // 100 - mine.x
  local vy = theirs.y * TARGET_LEAD // 100 - mine.y
  local vz = theirs.z * TARGET_LEAD // 100 - mine.z
  local dx, dy, dz = t.x - s.x, t.y - s.y, t.z - s.z
  local x, y, z = within_reach(dx, dy, dz)
  local speed = weapon.speed
  -- (How far the bolt goes of itself gives how long the two velocities have to act; a few goes settle it. A ship faster
  -- than its bolt has no place that the bolt meets: the guess grows with every go. Only the way matters then, so every
  -- guess is brought back within AIM_REACH before the next is made of it, and none outgrows a whole number.)
  for _ = 1, 3 do
    local far = length(x, y, z)
    x, y, z = within_reach(dx + vx * far // speed, dy + vy * far // speed, dz + vz * far // speed)
  end
  return in_world(s.x + x), in_world(s.y + y), in_world(s.z + z)
end

-- How the ship at `i` is lined up for a shot of `weapon` at `at`.
local function shot_at(i, at, weapon)
  return fight.aim_point(i, bolt_place(i, at, weapon))
end

-- The most speed a ship may have and still come down to `least` within `room` units, using half its engines: a speed
-- unit is an eighth of a unit a frame, so from `v` the whole of `accel` takes it down in (v * v - least * least) /
-- (16 * accel) units.
local function slowing(s, room, least)
  if room <= 0 then return least end
  return math.min(s.top_speed, root(least * least + 8 * s.accel * room))
end

-- Whether the object at `j` is a ship of a fleet.
local function fleet_ship(j)
  local o = fight.object(j)
  return o.category == 5 and o.owner >= 2 and o.owner < 0x80
end

-- Steers the ship at `i` aside, at `speed`, when at the velocities they have now it would come within ROOM of another ship
-- of a fleet or of the tug in the next `look` frames: away from where the other will be at its nearest. Returns true when
-- it did.
local function steer_clear(i, group, speed, look)
  local s = fight.object(i)
  local room = group:distance(ROOM)
  local mine = fight.velocity(i)
  local soonest, ax, ay, az = look + 1, 0, 0, 0
  for j = 0, fight.count - 1 do
    if j ~= i and (j == 0 or (j >= 2 and fleet_ship(j))) then
      local o = fight.object(j)
      local px, py, pz = o.x - s.x, o.y - s.y, o.z - s.z
      local theirs = fight.velocity(j)
      local vx, vy, vz = mine.x - theirs.x, mine.y - theirs.y, mine.z - theirs.z
      local vv = vx * vx + vy * vy + vz * vz
      local when = 0
      if vv > 0 then when = math.max(0, 8 * (px * vx + py * vy + pz * vz) // vv) end
      if when < soonest then
        local mx, my, mz = px - vx * when // 8, py - vy * when // 8, pz - vz * when // 8
        local need = s.radius + o.radius + room
        if mx * mx + my * my + mz * mz < need * need then
          -- (Dead ahead there is no side it is on: it goes across, to the right or left by its index.)
          if abs(mx) + abs(my) + abs(mz) < need // 4 then
            local side = (i & 1) == 0 and 1 or -1
            mx, my, mz = py * side, -px * side, 0
          end
          soonest, ax, ay, az = when, -mx, -my, -mz
        end
      end
    end
  end
  if soonest > look then return false end
  local far = math.max(1, length(ax, ay, az))
  head_for(i, s.x + ax * 3000 // far, s.y + ay * 3000 // far, s.z + az * 3000 // far, 2, true)
  s.want_speed = speed
  return true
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

-- Whether the ship at `i`, whose own things are `ship`, is drawing off after a ram, and what it does if it is. A ship that
-- is bumped (a scrape too: it is touching the hull) goes into the mode `DRAWING_OFF` and turns away from what it struck,
-- backing off while it is still facing it and at its top speed once it has come round, for `frames`, then goes back to its
-- first mode (0). Returns true when it is drawing off this frame, so that the ship's own thinking is skipped.
local function drawing_off(i, s, ship, frames)
  local hit = fight.impact(i)
  if s.mode ~= DRAWING_OFF and hit and hit.frames <= 1 then
    s.mode, s.timer, ship.struck = DRAWING_OFF, frames, hit.other
  end
  if s.mode ~= DRAWING_OFF then return false end
  s.timer = s.timer - 1
  if s.timer <= 0 then
    s.mode = 0
    return false
  end
  turn_from(i, ship.struck, true)
  return true
end

-- How many ships of its people are left in the fight with the ship `s`.
local function ships_left(s)
  local left = 0
  for j = 2, fight.count - 1 do
    local o = fight.object(j)
    if o.category == 5 and o.owner == s.owner then left = left + 1 end
  end
  return left
end

-- Whether the ship at `i` runs, as `after` ships of its people are gone (0: it never does), and has it run if so.
local function running(i, s, group, after)
  if after == 0 or group.size - ships_left(s) < after then return false end
  run_from(i, 0)
  return true
end

-- Fires one bolt of `weapon` from the ship at `i` at what it faces, to cross its line of fire `range` ahead (the tug's
-- distance, which is the gap between the two plus both sizes), and makes it the ship's side's.
local function fire(i, weapon, side, range)
  local s = fight.object(i)
  local n = fight.fire_bolt(i, side, between(range, 0, FURTHEST_MARK), weapon.damage, weapon.life)
  if n >= 0 then
    local shot = fight.object(n)
    shot.category, shot.owner, shot.model = 1, s.owner, weapon.model
    shot.speed = weapon.speed
  end
  s.cooldown = weapon.cooldown
end

-- Counts a cooldown down.
local function cool(s)
  if s.cooldown > 0 then s.cooldown = s.cooldown - 1 end
end

-- ---- what a behaviour says of its values (`notes`) ----------------------------------------------

-- Under this a ship's aim is hardly ever true enough to fire.
local NARROW = 16

-- Puts what is odd about `fire_within` at the end of the sentences `out`.
local function aim_notes(out, v)
  if v.fire_within < NARROW then
    out[#out + 1] = "It fires only with its aim within " .. v.fire_within .. ", less than a tenth of a degree, so it seldom or never fires."
  end
end

return {
  aim_notes = aim_notes,
  DRAWING_OFF = DRAWING_OFF, QUARTER = QUARTER,
  between = between, abs = abs, wrap = wrap, urge = urge, root = root, length = length, alive = alive,
  face = face, head_for = head_for, bolt_place = bolt_place, shot_at = shot_at, slowing = slowing,
  steer_clear = steer_clear, turn_from = turn_from, drawing_off = drawing_off, ships_left = ships_left,
  running = running, fire = fire, cool = cool,
}
