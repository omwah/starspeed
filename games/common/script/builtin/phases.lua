-- Flies the behaviours that a pack's data makes of phases (`behaviours` in `rules/fleet_ships.json`): approach, circle, dart
-- in, break away, keep formation, hold off and run, each with values and with what ends it. `starspeed.behaviours` asks for
-- this file only where the data has one, and registers it as `built.<name>`, so that a ship takes it as it takes any other.
-- What the phases and their ends are, with their usual values and ranges, is in games/common/combat/built_behaviours.cpp;
-- the program has checked the data by that before it is here.
--
-- A ship begins in the first phase. Each frame the ends of its phase are looked at in their order, and the first that has
-- come true leads to the phase it names (`go`), or to the next in the list, from the last to the first. The ends under
-- `always` are looked at before them, whatever the phase is; each counts once when it comes true, and again only after it
-- has been untrue. A ship changes its phase once a frame at most, so whatever leads to whatever, a frame has an end.
--
-- Everything is reckoned in whole numbers from the fight itself and from what this fight's ships keep (`group`, `ship`),
-- both new with each fight: the same fight is flown the same again.
--
-- A ship that flies by thrust (`thrust_flight`) asks for a speed and drifts; another has the speed it is given at once.
local M = {}

-- The angles: a quarter turn, how far round from the player's ship one that breaks away turns (a little over a quarter),
-- how far off its nose its mark may be for it to pitch to it, and for a dart to be lined up.
local QUARTER, BREAK_TURN, ASTERN, LINED_UP = 0x4000, 0x5000, 0x3000, 0x1000
-- The places of the world run from -WORLD_EDGE to just under WORLD_EDGE; the furthest an aim is taken along an axis; and
-- the most a shot may be told of how far off its mark is.
local WORLD_EDGE, AIM_REACH, FURTHEST_MARK = 0x400000, 1000000, 0x7FFF
-- A ship steers aside where it would come within this of the sizes of another ship.
local ROOM = 200
-- A ship that is rammed draws off for so many frames.
local DRAW_OFF = 45
-- How far wide of its circle a ship flies straight back at it.
local WIDE = 1000
-- Under this speed the ship it goes with has no way to follow; and the least it closes up at.
local FOLLOW_SPEED, CLOSE_SPEED = 40, 60
-- The fight's phase once shots may be exchanged, and once the ship's people are in their retreat.
local FIGHTING, RETREAT = 2, 3

local function between(n, low, high) return n < low and low or (n > high and high or n) end
local function abs(n) return n < 0 and -n or n end
local function in_world(n) return between(n, -WORLD_EDGE, WORLD_EDGE - 1) end
local function wrap(n) return ((n + 0x8000) & 0xFFFF) - 0x8000 end
local function urge(turn, gain) return between(turn * gain, -0x7FFF, 0x7FFF) end

local function root(n)
  if n < 2 then return n end
  local x, y = n, (n + 1) // 2
  while y < x do x, y = y, (y + n // y) // 2 end
  return x
end
local function length(x, y, z) return root(x * x + y * y + z * z) end

local function within_reach(x, y, z)
  local most = math.max(abs(x), abs(y), abs(z))
  if most <= AIM_REACH then return x, y, z end
  return x * AIM_REACH // most, y * AIM_REACH // most, z * AIM_REACH // most
end

-- ---- flying ------------------------------------------------------------------------------------

-- Whether the object at `i` is a ship of `owner`'s in the fight still.
local function alive(i, owner)
  if not i or i >= fight.count then return false end
  local s = fight.object(i)
  return s.category == 5 and s.owner == owner
end

local function set_speed(s, n)
  if s.thrust_flight ~= 0 then
    s.want_speed = n
  else
    s.speed = math.max(n, 0)
  end
end

local function steer(s, yaw, pitch, gain, steep)
  s.want_yaw = urge(yaw, gain)
  if steep or abs(yaw) < ASTERN then
    s.want_pitch = urge(pitch, gain)
  else
    s.want_pitch = urge(-wrap(s.pitch), 1)
  end
end

local function head_for(i, x, y, z, steep)
  local a = fight.aim_point(i, in_world(x), in_world(y), in_world(z))
  steer(fight.object(i), a.yaw_error, a.pitch_error, 2, steep)
  return a
end

-- The place the ship at `i` puts its nose on for a bolt of `weapon` (nil: none) to meet the player's ship. A bolt that
-- leaves with the way of a ship that drifts is pointed off against that way.
local function mark(i, group, weapon)
  local s, t = fight.object(i), fight.object(0)
  if not weapon or weapon.speed <= 0 or s.thrust_flight == 0 or group.shots_go_straight then return t.x, t.y, t.z end
  local way = fight.velocity(i)
  local dx, dy, dz = t.x - s.x, t.y - s.y, t.z - s.z
  local x, y, z = within_reach(dx, dy, dz)
  for _ = 1, 3 do
    local far = length(x, y, z)
    x, y, z = within_reach(dx - way.x * far // weapon.speed, dy - way.y * far // weapon.speed, dz - way.z * far // weapon.speed)
  end
  return in_world(s.x + x), in_world(s.y + y), in_world(s.z + z)
end

-- The most speed, up to `most`, that the ship can still take down to `least` within `room` units.
local function slowing(s, room, least, most)
  if room <= 0 then return math.min(least, most) end
  if s.thrust_flight == 0 then return math.min(most, math.max(least, room * 8 // 15)) end
  return math.min(most, root(least * least + 8 * s.accel * room))
end

-- Fires `weapon` at the player's ship where the phase's values let it and the ship is lined up (`line`).
local function try_fire(i, s, values, weapon, group, gap, line)
  if not values.fires or not weapon or fight.phase ~= FIGHTING or s.cooldown > 0 or gap >= weapon.reach
      or abs(line.yaw_error) >= values.fire_within or abs(line.pitch_error) >= values.fire_within then
    return false
  end
  local n = fight.fire_bolt(i, 0, between(gap + s.radius + fight.object(0).radius, 0, FURTHEST_MARK), weapon.damage, weapon.life)
  s.cooldown = weapon.cooldown
  if n < 0 then return false end
  local shot, way = fight.object(n), fight.velocity(i)
  shot.category, shot.owner, shot.model = 1, s.owner, weapon.model
  if weapon.speed > 0 then shot.speed = weapon.speed end
  -- (In a game whose shots leave without the ship's own way there is nothing to point off against.)
  if abs(way.x) + abs(way.y) + abs(way.z) > FOLLOW_SPEED then
    group.shots_go_straight = shot.vx == 0 and shot.vy == 0 and shot.vz == 0
  end
  return true
end

-- Steers the ship aside where it would come too near another ship or the player's in the next `look` frames.
local function steer_clear(i, s, group, look)
  local room, mine = group:distance(ROOM), fight.velocity(i)
  local soonest, ax, ay, az = look + 1, 0, 0, 0
  for j = 0, fight.count - 1 do
    local o = fight.object(j)
    if j ~= i and (j == 0 or (j >= 2 and o.category == 5 and o.owner >= 2 and o.owner < 0x80)) then
      local px, py, pz = o.x - s.x, o.y - s.y, o.z - s.z
      local theirs = fight.velocity(j)
      local vx, vy, vz = mine.x - theirs.x, mine.y - theirs.y, mine.z - theirs.z
      local vv = vx * vx + vy * vy + vz * vz
      local when = vv > 0 and math.max(0, 8 * (px * vx + py * vy + pz * vz) // vv) or 0
      if when < soonest then
        local mx, my, mz = px - vx * when // 8, py - vy * when // 8, pz - vz * when // 8
        local need = s.radius + o.radius + room
        if mx * mx + my * my + mz * mz < need * need then
          -- (Dead ahead there is no side it is on: it goes across, to the right or left by its number.)
          if abs(mx) + abs(my) + abs(mz) < need // 4 then
            local across = (i & 1) == 0 and 1 or -1
            mx, my, mz = py * across, -px * across, 0
          end
          soonest, ax, ay, az = when, -mx, -my, -mz
        end
      end
    end
  end
  if soonest > look then return end
  local far = math.max(1, length(ax, ay, az))
  head_for(i, s.x + ax * 3000 // far, s.y + ay * 3000 // far, s.z + az * 3000 // far, true)
  set_speed(s, s.top_speed // 2)
end

local function turn_from(i, s, at, backing)
  local a = fight.aim_at(i, at)
  if backing and abs(a.yaw_error) < QUARTER then
    set_speed(s, -(s.top_speed // 2))
  else
    set_speed(s, s.top_speed)
  end
  steer(s, wrap(a.yaw_error + 0x8000), 0, 2)
  s.want_pitch = urge(-wrap(s.pitch), 1)
  return a
end

local function run(i, s)
  fight.flee(i, turn_from(i, s, 0).gap)
end

-- 1 to the ship's right, -1 to its left.
local function side_of(i, side)
  if side == "either" then return (i & 1) == 0 and 1 or -1 end
  return side == "right" and 1 or -1
end

-- ---- whose turn it is to dart ------------------------------------------------------------------

-- `group.turns`: `darter`, the ship that has the turn, and `queue`, those that wait for it, the first come first.
local function turns_of(group)
  group.turns = group.turns or { queue = {} }
  return group.turns
end

local function leave_queue(group, i)
  local queue = turns_of(group).queue
  for k = #queue, 1, -1 do
    if queue[k] == i then table.remove(queue, k) end
  end
end

-- Whether the ship may dart now: it has the turn then. Else it waits for it.
local function take_turn(i, s, me, group)
  local turns = turns_of(group)
  if turns.darter == i then return true end
  me.waits = true
  local queue, there = turns.queue, false
  for _, one in ipairs(queue) do there = there or one == i end
  if not there then queue[#queue + 1] = i end
  while queue[1] ~= i and not alive(queue[1], s.owner) do table.remove(queue, 1) end
  if fight.phase ~= FIGHTING or queue[1] ~= i or (turns.darter and alive(turns.darter, s.owner)) then return false end
  leave_queue(group, i)
  turns.darter, me.waits = i, false
  return true
end

-- ---- the phases --------------------------------------------------------------------------------

local flown = {}

function flown.approach(i, s, me, values, group, seen)
  local x, y, z = mark(i, group, values.fires and seen.weapon)
  local line = head_for(i, x, y, z)
  set_speed(s, s.top_speed * values.speed // 100)
  return line, 12
end

function flown.dart(i, s, me, values, group, seen)
  if values.takes_turns and not take_turn(i, s, me, group) then
    -- (Only where a dart is what the ship begins with: it waits where it is.)
    me.frames = 0
    steer(s, seen.aim.yaw_error, seen.aim.pitch_error, 2)
    set_speed(s, 0)
    return nil, 30
  end
  local x, y, z = mark(i, group, values.fires and seen.weapon)
  local line = head_for(i, x, y, z)
  local percent = abs(line.yaw_error) < LINED_UP and values.speed or math.min(values.speed, 50)
  set_speed(s, s.top_speed * percent // 100)
  return line, 12
end

function flown.circle(i, s, me, values, group, seen)
  local a, slow = seen.aim, s.top_speed * values.speed // 100
  local wide = values.gap + group:distance(WIDE)
  if a.gap > wide then
    steer(s, a.yaw_error, a.pitch_error, 2)
    set_speed(s, slowing(s, a.gap - wide, slow, s.top_speed))
  else
    -- (It leans in while it is wide of the gap, and out while it is within it.)
    local lean = between((a.gap - values.gap) * 600 // group:pace(), -0x1000, 0x2000)
    steer(s, a.yaw_error, a.pitch_error, 1)
    s.want_yaw = urge(wrap(a.yaw_error + side_of(i, values.side) * (QUARTER - lean)), 1)
    set_speed(s, slow)
  end
  return nil, 30
end

function flown.break_away(i, s, me, values, group, seen)
  steer(s, wrap(seen.aim.yaw_error + side_of(i, values.side) * BREAK_TURN), 0, 2)
  s.want_pitch = urge(-wrap(s.pitch), 1)
  set_speed(s, s.top_speed * values.speed // 100)
  return nil, 30
end

function flown.keep_formation(i, s, me, values, group, seen)
  local fast = 0
  if seen.leader then
    local head, way = fight.object(seen.leader), fight.velocity(seen.leader)
    local vx, vy, vz = way.x, way.y, way.z
    local gap = fight.aim_at(i, seen.leader).gap
    if gap > values.gap then
      local far = math.max(1, fight.distance(i, seen.leader))
      local close = slowing(s, gap - values.gap, group:speed(CLOSE_SPEED), s.top_speed)
      vx, vy, vz = vx + (head.x - s.x) * close // far, vy + (head.y - s.y) * close // far, vz + (head.z - s.z) * close // far
    end
    fast = length(vx, vy, vz)
    if fast >= group:speed(FOLLOW_SPEED) then head_for(i, s.x + vx * 8, s.y + vy * 8, s.z + vz * 8) end
  end
  local x, y, z = mark(i, group, values.fires and seen.weapon)
  if fast < group:speed(FOLLOW_SPEED) then head_for(i, x, y, z) end
  set_speed(s, math.min(fast, s.top_speed))
  return fight.aim_point(i, x, y, z), 30
end

function flown.hold_off(i, s, me, values, group, seen)
  local x, y, z = mark(i, group, values.fires and seen.weapon)
  local line = head_for(i, x, y, z)
  local room = seen.aim.gap - values.gap
  set_speed(s, room > 0 and slowing(s, room, 0, s.top_speed * values.speed // 100) or 0)
  return line, 30
end

-- ---- what ends them ----------------------------------------------------------------------------

local true_now = {
  nearer_than = function(value, seen) return seen.aim.gap < value end,
  farther_than = function(value, seen) return seen.aim.gap > value end,
  after = function(value, _, frames) return frames >= value end,
  has_fired = function(value, _, _, me) return me.shots >= value end,
  hull_under = function(value, seen) return seen.taken * 100 > (100 - value) * seen.whole end,
  ships_lost = function(value, seen) return seen.lost() >= value end,
  rammed = function(_, seen) return seen.rammed end,
  leader_gone = function(_, seen) return not seen.leader end,
}

-- How the behaviour is flown by one ship: its distances at the pace of the fight, and its ends by the phases' numbers.
local function begun(def, group)
  local numbers = {}
  for k, phase in ipairs(def.phases) do numbers[phase.name] = k end
  local function ends_of(ends, next_one)
    local out = {}
    for k, e in ipairs(ends) do
      local value = e.value
      if e.when == "nearer_than" or e.when == "farther_than" then value = group:distance(value) end
      out[k] = { when = e.when, value = value, go = e.go and numbers[e.go] or next_one }
    end
    return out
  end
  local me = { at = 1, frames = 0, age = 0, shots = 0, draws_off = 0, came = {}, phases = {} }
  for k, phase in ipairs(def.phases) do
    local values, after = {}, k % #def.phases + 1
    for name, value in pairs(phase.values) do values[name] = value end
    if values.gap then values.gap = group:distance(values.gap) end
    me.phases[k] = { does = phase.does, values = values, ends = ends_of(phase.ends, after), after = after }
  end
  me.always = ends_of(def.always, 1)
  return me
end

-- Goes on to the phase `to`. False where it must wait for its turn first.
local function go_on(i, s, me, group, to)
  local phase = me.phases[to]
  local turn = phase.does == "dart" and phase.values.takes_turns
  if turn and not take_turn(i, s, me, group) then return false end
  local turns = turns_of(group)
  if not turn and turns.darter == i then turns.darter = nil end
  me.at, me.frames, me.shots = to, 0, 0
  return true
end

-- Looks at the ends, and gives what led to another phase, if anything did.
local function look_at_ends(i, s, me, group, seen)
  for k, e in ipairs(me.always) do
    if not true_now[e.when](e.value, seen, me.age, me) then
      me.came[k] = false
    elseif not me.came[k] then
      if e.go == me.at then
        me.came[k] = true
      elseif go_on(i, s, me, group, e.go) then
        me.came[k] = true
        return e.when
      end
    end
  end
  local phase = me.phases[me.at]
  for _, e in ipairs(phase.ends) do
    if true_now[e.when](e.value, seen, me.frames, me) and go_on(i, s, me, group, e.go) then return e.when end
  end
  if phase.does == "keep_formation" and not seen.leader and phase.after ~= me.at and go_on(i, s, me, group, phase.after) then
    return "leader_gone"
  end
end

local function think(def, per_hull, i, v, group, ship)
  local s = fight.object(i)
  if s.cooldown > 0 then s.cooldown = s.cooldown - 1 end
  local me = ship.phases
  if not me then
    me = begun(def, group)
    ship.phases = me
  end
  -- (A people one of whose ships has run is in its retreat: the others go too.)
  if fight.phase == RETREAT then return run(i, s) end
  if not me.waits then leave_queue(group, i) end
  me.waits, me.frames, me.age = false, me.frames + 1, me.age + 1

  local hit = fight.impact(i)
  local leader = v.follow and group.last[v.follow]
  local seen = { aim = fight.aim_at(i, 0), weapon = v.weapon, taken = s.damage_taken, whole = s.hull * per_hull,
    rammed = hit ~= nil and hit.frames <= 1, leader = leader ~= i and alive(leader, s.owner) and leader or nil }
  function seen.lost()
    local left = 0
    for j = 2, fight.count - 1 do
      if alive(j, s.owner) then left = left + 1 end
    end
    return group.size - left
  end
  local led = look_at_ends(i, s, me, group, seen)
  s.mode = me.at - 1

  -- A ship that is rammed draws off first, unless that is what brought it to another phase.
  if led == "rammed" then
    me.draws_off = 0
  elseif seen.rammed and me.draws_off == 0 then
    me.draws_off, me.struck = DRAW_OFF, hit.other
  end
  local phase = me.phases[me.at]
  if phase.does == "run" then return run(i, s) end
  if me.draws_off > 0 then
    me.draws_off = me.draws_off - 1
    turn_from(i, s, me.struck >= 0 and me.struck < fight.count and me.struck ~= i and me.struck or 0, true)
    return
  end
  local line, look = flown[phase.does](i, s, me, phase.values, group, seen)
  if line and try_fire(i, s, phase.values, v.weapon, group, seen.aim.gap, line) then me.shots = me.shots + 1 end
  steer_clear(i, s, group, look)
end

-- ---- what is odd about one ---------------------------------------------------------------------

local function plain(name) return (name:gsub("_", " ")) end
local function called(phase) return "the phase \"" .. plain(phase.name) .. "\"" end
local function frames(n) return n .. (n == 1 and " frame" or " frames") end
local function capital(text) return text:sub(1, 1):upper() .. text:sub(2) end

local NEVER_ENDS = " The fight may never end."
-- Under this a ship's aim is hardly ever true enough to fire.
local NARROW = 16
-- A ship that breaks away as far as this is out of the fight for most of it.
local FAR_OFF = 20000
-- A phase of so few frames is over before a ship has its aim, where it is not known how fast it turns; and a ship that runs
-- so many frames into a fight has hardly been in it.
local HARDLY_ANY, SOON = 5, 75

-- Why the end `e` of `phase` cannot come true, in a sentence, or nil. Whether it `fires` there is known already.
local function cannot_come(phase, e, fires)
  local gap = phase.values.gap
  if e.when == "has_fired" and not fires then
    return capital(called(phase)) .. " ends once the ship has fired, and it does not fire there, so that never comes true."
  end
  if e.when == "nearer_than" and phase.does == "hold_off" and e.value <= gap then
    return capital(called(phase)) .. " ends nearer than " .. e.value .. " and the ship stops at " .. gap ..
      ", so that comes true only if the player's ship comes to it."
  end
  if e.when == "nearer_than" and phase.does == "circle" and e.value <= gap then
    return capital(called(phase)) .. " ends nearer than " .. e.value .. " and the ship circles at " .. gap ..
      ", so that seldom or never comes true."
  end
  if e.when == "nearer_than" and phase.does == "break_away" then
    return capital(called(phase)) .. " ends nearer than " .. e.value .. " and the ship flies away in it, so that seldom or never comes true."
  end
end

-- What is odd about the behaviour `def`, a list of sentences. With `v` and `ship`, as a behaviour's `notes` are given them,
-- about a ship that has it; without, about the behaviour by itself.
local function notes_of(def, v, ship)
  local out = {}
  local function say(text) out[#out + 1] = text end
  local weapon = v and v.weapon
  local numbers, reached = {}, {}
  for k, phase in ipairs(def.phases) do numbers[phase.name] = k end

  -- (Whether the ship fires in a phase, and why not where the phase says that it does.)
  -- (`hurried`: how many frames a phase in which it flies at its mark is over after, too few to come round to it.)
  local fires, asked, silent, hurried = {}, false, {}, {}
  local round = ship and ship.turn_rate > 0 and QUARTER * 15 // ship.turn_rate or HARDLY_ANY
  for k, phase in ipairs(def.phases) do
    local values = phase.values
    fires[k] = values.fires == true
    asked = asked or fires[k]
    if fires[k] and weapon then
      local reach = weapon.reach
      if phase.does == "hold_off" and values.gap >= reach then
        fires[k] = false
        silent[k] = "In " .. called(phase) .. " it holds off at " .. values.gap .. " and its weapon reaches " .. reach .. ", so it never fires there."
      elseif phase.does == "approach" or phase.does == "dart" then
        for _, e in ipairs(phase.ends) do
          if e.when == "nearer_than" and e.value >= reach and fires[k] then
            fires[k] = false
            silent[k] = capital(called(phase)) .. " ends nearer than " .. e.value .. " and its weapon reaches " .. reach
              .. ", so it never fires there."
          end
        end
      end
    end
    if fires[k] and (phase.does == "approach" or phase.does == "dart") then
      for _, e in ipairs(phase.ends) do
        if e.when == "after" and e.value < round then hurried[k] = math.min(e.value, hurried[k] or e.value) end
      end
    end
  end

  -- Which phases a ship comes to at all.
  local way = { 1 }
  reached[1] = true
  local function come_to(k)
    if not reached[k] then
      reached[k] = true
      way[#way + 1] = k
    end
  end
  for _, e in ipairs(def.always) do come_to(numbers[e.go]) end
  local at = 1
  while way[at] do
    local k = way[at]
    local phase, after = def.phases[k], k % #def.phases + 1
    for _, e in ipairs(phase.ends) do
      if not (e.when == "has_fired" and not fires[k]) then come_to(e.go and numbers[e.go] or after) end
    end
    if phase.does == "keep_formation" then come_to(after) end
    at = at + 1
  end

  for _, e in ipairs(def.always) do
    if e.when == "after" and e.value < SOON and def.phases[numbers[e.go]].does == "run" then
      say("From any phase the ship runs after " .. frames(e.value) .. ", so the fight is over almost as it begins.")
    end
  end
  local any, seldom = false, false
  for k, phase in ipairs(def.phases) do
    if not reached[k] then
      say("Nothing leads to " .. called(phase) .. ", so the ship never does it.")
    else
      any = any or (fires[k] and not hurried[k])
      seldom = seldom or (fires[k] and hurried[k] ~= nil)
      if silent[k] then say(silent[k]) end
      if phase.does ~= "run" then
        local hopeless = true
        for _, e in ipairs(phase.ends) do
          local why = cannot_come(phase, e, fires[k])
          if why then say(why) else hopeless = false end
        end
        local out_of_it = false
        for _, e in ipairs(def.always) do out_of_it = out_of_it or numbers[e.go] ~= k end
        if phase.does == "keep_formation" and #def.phases == 1 then
          say("With nobody left to go with, the ship has no other phase to go on to, so it stops and turns to the player's ship.")
        elseif #phase.ends == 0 and not out_of_it and phase.does ~= "keep_formation" then
          say("Nothing ends " .. called(phase) .. ", so once the ship is in it, it does that for the rest of the fight."
            .. (phase.does == "break_away" and NEVER_ENDS or ""))
        elseif #phase.ends > 0 and hopeless and not out_of_it then
          say("So " .. called(phase) .. " may never end." .. (phase.does == "break_away" and NEVER_ENDS or ""))
        end
        if phase.does == "break_away" then
          -- (The end that comes first, of those it can be told of how far off the ship is by then.)
          local nearest, off
          for _, e in ipairs(phase.ends) do
            local away
            if e.when == "after" and ship then
              away = ship.top_speed * phase.values.speed // 100 * e.value // 8
            elseif e.when == "farther_than" then
              away = e.value
            end
            if away and (not nearest or away < nearest) then nearest, off = away, e end
          end
          if nearest and nearest >= FAR_OFF then
            say("In " .. called(phase) .. " it flies off " .. (off.when == "after"
              and "for " .. frames(off.value) .. ", some " .. nearest .. " units,"
              or "until it is farther than " .. nearest .. " units away,") .. " so it is seldom near." .. NEVER_ENDS)
          end
        end
        if hurried[k] then
          say(capital(called(phase)) .. " ends after " .. frames(hurried[k]) .. (ship and ship.turn_rate > 0
            and ", and the ship needs about " .. round .. " to come round to the player's ship, so it"
            or ", too soon for the ship to take aim, so it") .. " seldom or never fires there.")
        end
        if fires[k] and phase.values.fire_within < NARROW then
          say("In " .. called(phase) .. " it fires only with its aim within " .. phase.values.fire_within
            .. ", less than a tenth of a degree, so it seldom or never fires there.")
        end
      end
    end
  end
  if not any and seldom then
    say("The ship has no other phase to fire in." .. NEVER_ENDS)
  elseif not any then
    if def.phases[1].does == "run" then
      say("The ship runs as soon as the fight begins.")
    elseif asked then
      say("The ship never fires in any phase it comes to." .. NEVER_ENDS)
    else
      say("The ship never fires, because no phase has it fire." .. NEVER_ENDS)
    end
  end
  return out
end

-- The behaviour `def` of the data, named `name` there, as `starspeed.behaviours` registers one. `per_hull` is the damage
-- that a point of hull takes.
function M.behaviour(name, def, per_hull)
  local params, fires, follows, moves = {}, false, false, false
  for _, phase in ipairs(def.phases) do
    fires = fires or phase.values.fires == true
    follows = follows or phase.does == "keep_formation"
    moves = moves or phase.does ~= "hold_off"
  end
  if fires then params[#params + 1] = { name = "weapon", type = "weapon", title = "Fires" } end
  if follows then
    params[#params + 1] = { name = "follow", type = "ship", title = "Goes with",
      about = "The kind of ship it keeps formation with. A fleet then has at most one of that kind." }
  end
  return {
    name = "built." .. name, version = 1, title = def.title, about = def.about,
    needs = moves and { "engines", "turning" } or { "turning" }, params = params,
    think = function(i, v, group, ship) think(def, per_hull, i, v, group, ship) end,
    notes = function(v, ship) return notes_of(def, v, ship) end,
    odd = notes_of(def),
  }
end

return M
