-- The three fleets' ships: how each is set up (`spawn`) and how each thinks, once a frame (`think`).
--
--   ebb_kites    the Vellid's kites hold station and never fire: there is something to see while talking
--   ebb_hammers  the Orrow's hammer charges the tug and fires heavy bolts, then holds a line that passes it at a
--                clear distance, goes on past it and comes about for another charge; its sparks hold formation on it
--                and break off to chase a craft the tug has launched
--   ebb_skiffs   the Sesh's skiffs circle the tug at a set gap, dart in one at a time and break away to one side before
--                they reach it, and all run when the first of them is destroyed; their hits upset the tug's controls (the
--                species' `hits`)
--
-- THE NUMBERS. What each kind of ship is (hull, size, speed, engines, turning, model, mass), what its weapons do, and
-- which ships a fleet has and where they start are in `rules/fleet_ships.json`; how the ships fly and fight is here.
--
-- A fleet is small (`level` 0: the file's first list of `fleets`) or full (`level` 1 and up: the second, or the file's
-- third and fourth for the levels 2 and 3, if it has them). An encounter
-- instead places its ships one by one (`placed`, given each ship's kind, place, heading and pitch); `kinds` names what
-- can be placed, the most of each a fleet can have, and its size (for the check of overlaps). Places and sizes are the
-- fight's own units; angles are 65536 to a turn. The ships' sizes are those of their models (`models/fleet.*.json`), and
-- a model is named by its place in its fleet's list: 256 is the first, 257 the second.
--
-- THE PACE. Every speed, acceleration and distance written here and in that file is for a fight at a pace of 100 (but not
-- those of a people whose `paced` is false there: the kites, which are there to be looked at); `paced` takes it to the
-- pace the game's rules give (`pace_percent` in `rules/fight_world.json`), so that the one number there makes the whole
-- fight faster and bigger by as much. Turns, times (frames), sizes, hit points and damage are not paced.
-- THE SHIPS' SPEED. A ship's top speed and its `accel` are also taken at `ship_speed_percent` of the same file
-- (`sped`), as the tug's and the craft's are, so that the ships keep their proportions when every ship is made faster:
-- each takes the time it took to reach its top speed and to stop, over that many times the distance. Bolts, turns,
-- ranges and gaps are not.
--
-- The ships fly by thrust, as the tug does with its flight assist on (`thrust_flight`): a ship's velocity is its own,
-- turning leaves it where it was, and each frame its engines move it by at most `accel` toward the nose times the speed
-- asked for (`want_speed`, held to the top speed). So a ship that turns drifts and overshoots, and a heavy one takes long
-- to change its way: the hammer needs a hundred and twenty frames (eight seconds) from rest to its top speed, a spark
-- fifty-six and a skiff forty-one. A ship asks for a turn and its turn rate limits it (a frame's turn is the rate over
-- fifteen: a hammer's 0x0800 is 11 degrees a second and takes it sixteen seconds to come half round; a skiff's 0x3000 is
-- 67 and takes it two and two thirds). It leans into a turn (`bank_gain`, `bank_limit`). A bump changes a ship's
-- velocity and gives it a small spin, its engines bring the velocity back as they can, and every ship reads
-- `fight.impact(i)` and, after a ram, turns away for a while. The kites have no engines: a kite that is rammed drifts on
-- for ever at the speed it was thrown, as does a tug with no power cells: the fights keep no timeout and no brake.
-- A ram costs by the speed the two meet at (`damage_ref_speed` 330 in `rules/fight_world.json`), and nothing below
-- `damage_floor_speed` (220); neither is paced, so at a pace of 200 a hammer at its top speed (240) rams at a cost.
-- Nothing here wraps: the hammers' and skiffs' fleets start seven to ten thousand units off (paced), and come in at their
-- own speeds. A bolt leaves with the velocity of the ship that fires it plus its weapon's `speed`
-- (`shots_inherit_velocity`), and a ship drifts, so a ship does not put its nose on the tug to fire: it puts it where its
-- bolt, with the ship's own way added, goes to the tug (`bolt_place`). It leads none of the tug's own way
-- (`TARGET_LEAD`), so a tug that keeps moving gets out from under.
local ss = starspeed

-- A speed, an acceleration or a distance of this file, at the fight's pace.
local function paced(n) return n * fight.pace // 100 end

-- The most speed a ship may have (the tug's top speed is cut there too).
local FASTEST = 32767

-- A speed or an acceleration of a ship's own, at the ships' percent (`ship_speed_percent` in `rules/fight_world.json`,
-- 100 unless the game says: every ship's top speed and the engines that take it there and back, so that a ship takes the
-- time to its top speed and to stop that it did, over that many times the distance) and then at the pace. Not a bolt's
-- speed, a turn or a distance.
local function sped(n) return (n * fight.ship_speed // 100) * fight.pace // 100 end

-- The fleets by the number of their species, as `rules/fleet_ships.json` gives them: `ships`, the numbers of each kind;
-- `starts`, the ships of each fleet, the smallest first; and `paced`, whether the numbers are taken at the fight's pace.
--
-- Of the ships' numbers: a ship is gone when it has taken twice its `hull` (the tug's lance does 150 a hit with its two
-- lenses and a shot comes every 0.35 seconds, so a hammer takes some forty-three hits, a skiff seventeen and a spark
-- fifteen). `accel` is what its engines change its velocity by in a frame, in the units of speed. The most of a turn it
-- makes in a frame is a fifteenth of `turn_rate`. `mass` is what a bump, a shot and a blast weigh it at, read as tonnes:
-- the tug is 512. It is kept apart from the hull: a spark and a skiff are small light craft that take many hits to
-- break. `hold_mass` is the mass a ship's attitude hold is sized for (`hold_mass_ref` in `rules/fight_world.json`): the
-- kite, spark and skiff give their earlier, heavier weights, so that being light does not make them stop a spin any
-- faster. A ship asked to turn is steered by a small part of what it is asked each frame, so a ship that must come round
-- asks for one or two times the angle that is left (`urge`). A bolt of the tug's hits a ship's own boxes (the fight is
-- flown in the wide world), so a small, quick ship is not hit as often as a sphere round it would be, and it takes more
-- shots to break than its hull alone says (`tests/long_ebb_pacing_test.cpp` flies the fights).
--
-- Of the weapons': the tug's ship rules turn each point of `damage` into a part for every 40, so a bolt of 40 breaks one
-- part and a heavy bolt of 80 two. A bolt's `speed` of 1000 is 125 units a frame at a pace of 100.
local fleets = {}
for number, name in pairs({ [2] = "vellid", [3] = "orrow", [4] = "sesh" }) do
  local ships, starts, is_paced = ss.fleet_ships(name)
  for kind, ship in pairs(ships) do
    ship.paced = is_paced
    for called, weapon in pairs(ship.weapons) do
      weapon.paced = is_paced
      if weapon.speed == 0 then
        error("rules/fleet_ships.json: the weapon " .. called .. " of the " .. kind .. " needs a speed of its own, "
          .. "because the ships aim by it. Give it one, for example \"speed\": 1000.")
      end
    end
  end
  fleets[number] = { name = name, ships = ships, starts = starts, paced = is_paced }
end

-- A kind of ship of a species that the thinking below is written for, which the file must have.
local function ship_named(species, kind)
  local fleet = fleets[species]
  return fleet.ships[kind] or error("rules/fleet_ships.json: \"" .. fleet.name .. "\" needs a ship named \"" .. kind
    .. "\", because scripts/fights.lua flies it. Put it back under \"ships\".")
end

-- A weapon of such a ship, which the file must have too.
local function weapon_named(species, kind, called)
  return ship_named(species, kind).weapons[called] or error("rules/fleet_ships.json: the ship \"" .. kind .. "\" of \""
    .. fleets[species].name .. "\" needs a weapon named \"" .. called
    .. "\", because scripts/fights.lua fires it. Put it back under \"weapons\".")
end

-- The weapons the ships' thinking fires.
local HEAVY = weapon_named(3, "hammer", "heavy")
local LIGHT = weapon_named(3, "spark", "light")
local DART = weapon_named(4, "skiff", "dart")

-- A speed or a distance of a weapon or a fleet, at the fight's pace where its numbers are paced.
local function pace_of(whose, n) return whose.paced and paced(n) or n end

-- How fast a weapon's bolt flies, and the most of what a shot may be told of how far off its mark is.
local function bolt_speed(weapon) return math.max(1, math.min(FASTEST, pace_of(weapon, weapon.speed))) end
local FURTHEST_MARK = 0x7FFF

-- The furthest from a ship, along an axis, that the place it aims its bolt at is taken (`bolt_place`).
local AIM_REACH = 1000000

-- The places of the world run from -WORLD_EDGE to just under WORLD_EDGE along each axis: the engine refuses one outside.
local WORLD_EDGE = 0x400000

-- The share (percent) of the tug's own velocity (or a craft's) that a ship leads when it fires: none.
local TARGET_LEAD = 0

-- How a ship leans into a turn: six times the 16-bit turn it made in a frame, at most 0x2AAA (sixty degrees).
local BANK_GAIN, BANK_LIMIT = 6, 0x2AAA

-- How near a spark with no hammer to follow comes to the tug, and the gap under which it turns away from the tug whatever
-- it is doing (a hammer's escort that has followed it past the tug).
local SPARK_STANDOFF, SPARK_CLEAR = 1500, 900

-- A ship steers aside when, at the velocities both have now, it would come within this many units of the sizes of another
-- ship or of the tug (`steer_clear`).
local ROOM = 200

-- The angle a turn is clamped to when a ship turns to face something (a quarter turn).
local QUARTER = 0x4000

-- The mode of a ship that is drawing off after a ram, and how long it draws off for (frames).
local DRAWING_OFF, DRAW_OFF_FRAMES = 9, 45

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

-- Sets up one ship of `kind` for `species` at a place, facing `heading` (and `pitch`, 0 where not given), and gives
-- it its index, or nil when the fight's table is full. It is under way at its top speed, as a ship that has been
-- flying in for a while.
local function ship_at(kind, species, x, y, z, heading, pitch)
  local n = fight.allocate()
  if n < 0 then return nil end
  local s = fight.object(n)
  local stats = fleets[species].ships[kind]
  s.category, s.owner, s.model = 5, species, stats.model
  local top, accel = stats.top_speed, stats.accel
  if stats.paced then top, accel = sped(top), sped(accel) end
  -- (A top speed cut at FASTEST takes the engines down with it, so the time to reach it is the one the percent says.)
  if top > FASTEST then top, accel = FASTEST, accel * FASTEST // top end
  if stats.accel > 0 then accel = between(accel, 1, FASTEST) end
  s.hull, s.radius, s.top_speed, s.turn_rate = stats.hull, stats.radius, top, stats.turn_rate
  s.mass = stats.mass
  s.hold_mass = stats.hold_mass
  s.accel = accel
  s.thrust_flight = stats.accel > 0 and 1 or 0
  s.bank_gain, s.bank_limit = BANK_GAIN, BANK_LIMIT
  s.x, s.y, s.z = x, y, z
  s.previous_x, s.previous_y, s.previous_z = x, y, z
  s.heading, s.pitch, s.roll = heading, pitch or 0, 0
  s.speed, s.want_speed = top, top
  s.target, s.cooldown, s.mode, s.flag_36, s.light = 0, 0, 0, 0, 0
  return n
end

-- A species' kinds of ship, as `kinds` names them: the size of each, and the most of it a fleet can have, for those that
-- `most` names.
local function kinds_of(species, most)
  local kinds = {}
  for kind, ship in pairs(fleets[species].ships) do
    kinds[kind] = { size = ship.radius, most = most and most[kind] }
  end
  return kinds
end

-- Sets up the ships of an encounter for `species`, in the order given; `each` is told of every one set up.
local function place(list, species, each)
  for _, p in ipairs(list) do
    local n = ship_at(p.kind, species, p.x, p.y, p.z, p.heading, p.pitch)
    if n and each then each(n, p.kind) end
  end
end

-- The ships of a species' fleet of this `level`, as `place` takes them (a level past the last fleet is the last's, and one
-- below 0 the first's).
local function fleet_of(species, level)
  local fleet = fleets[species]
  local list = {}
  for k, ship in ipairs(fleet.starts[between(level + 1, 1, #fleet.starts)]) do
    local at = ship.place
    list[k] = { kind = ship.kind, x = pace_of(fleet, at[1]), y = pace_of(fleet, at[2]), z = pace_of(fleet, at[3]),
      heading = ship.heading, pitch = ship.pitch }
  end
  return list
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
  local speed = bolt_speed(weapon)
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
local function steer_clear(i, speed, look)
  local s = fight.object(i)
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
        local need = s.radius + o.radius + paced(ROOM)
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

-- Fires one bolt of `weapon` from the ship at `i` at what it faces, to cross its line of fire `range` ahead (the tug's
-- distance, which is the gap between the two plus both sizes), and makes it the ship's side's.
local function fire(i, weapon, side, range)
  local s = fight.object(i)
  local n = fight.fire_bolt(i, side, between(range, 0, FURTHEST_MARK), weapon.damage, weapon.life)
  if n >= 0 then
    local shot = fight.object(n)
    shot.category, shot.owner, shot.model = 1, s.owner, weapon.model
    shot.speed = bolt_speed(weapon)
  end
  s.cooldown = weapon.cooldown
end

-- Counts a cooldown down.
local function cool(s)
  if s.cooldown > 0 then s.cooldown = s.cooldown - 1 end
end

-- The Vellid's kites: two of them, a little way off and a little apart. (Their places are not paced: they are there to be
-- looked at while talking, and have no engines.)
ss.species_maker("ebb_kites", {
  kinds = kinds_of(2),
  placed = function(list)
    struck = {}
    place(list, 2)
  end,
  spawn = function(_, level)
    struck = {}
    place(fleet_of(2, level), 2)
  end,
  think = function(_, i, _)
    local s = fight.object(i)
    s.speed, s.want_speed = 0, 0
    if drawing_off(i, s) then return end
    face(i, 0, 1)
  end,
})

-- The Orrow's hammer and sparks. `leader` is the hammer's place in the table, or -1 when there is none; `passes` is how
-- many passes it has made, and `x`, `y`, `z` the line it holds on the one it is making. (There is one set of them for
-- every hammer, which is right only while a fight has a single leader, as the fleets here have.)
local hammers = { leader = -1, passes = 0, x = 0, y = 0, z = 0 }

-- The gap at which the hammer stops charging and takes the line it will pass on, and how near the tug must be to its nose for
-- that (it will pass it).
local HOLD_OFF_GAP, HOLD_OFF_AHEAD = 1400, 0x2000
-- A pass is over when the tug is behind the line and this far off: the hammer then comes about, and as it turns it brakes
-- what is left of its way, which takes it some nine hundred units further, so that the next charge has a run. A pass that
-- has not got there in PASS_FRAMES (fifty seconds: a tug that follows it) is ended too.
local COME_ABOUT_GAP, PASS_FRAMES = 1500, 750
-- While the tug is further than this off its nose a hammer coming about asks for a quarter of its speed: it brakes the way
-- that takes it off and turns short. A gap under HAMMER_NEAR with the nose not yet on it starts a new pull-away.
local CHARGE_ON, HAMMER_NEAR = 0x1800, 500
-- How far from the tug's middle the hammer's line passes, in quarters of the hammer's radius: the first pass of a fight is
-- the close one (the radius: its flank goes by with the tug's whole hull to spare, a near miss), the rest give it a
-- radius and a half.
local CLOSE_PASS, WIDE_PASS = 4, 6
-- A spark further than this from the hammer closes on it; one nearer takes the hammer's way. Under this pace it has no
-- way to follow, and turns to the tug.
local FORMATION_GAP, FOLLOW_PACE = 1400, 40

-- The hammer takes a line and holds it, whatever the tug does: a pass.
local function take_line(s, x, y, z)
  local far = math.max(1, length(x, y, z))
  hammers.x, hammers.y, hammers.z = x * 4000 // far, y * 4000 // far, z * 4000 // far
  s.mode, s.timer = 1, PASS_FRAMES
end

-- The hammer's own thinking: it charges the tug at its top speed and fires its heavy bolts from their reach in. At a gap
-- of HOLD_OFF_GAP it stops steering at the tug: it takes a line that passes it at a clear distance (not at its middle) and
-- holds it, so that a tug that moves out of the line has dodged it. When the tug is well behind it, it comes about for
-- another charge. A ram turns it away for a while, and it draws off before it comes about.
local function hammer_thinks(i, s)
  local was = s.mode
  if drawing_off(i, s) then return end
  local t = fight.object(0)
  local dx, dy, dz = t.x - s.x, t.y - s.y, t.z - s.z
  local a = fight.aim_at(i, 0)
  if was == DRAWING_OFF then take_line(s, -dx, -dy, -dz) end
  s.want_speed = s.top_speed
  if s.mode == 1 then
    head_for(i, s.x + hammers.x, s.y + hammers.y, s.z + hammers.z, 2)
    s.timer = s.timer - 1
    local behind = hammers.x * dx + hammers.y * dy + hammers.z * dz < 0
    if (behind and a.gap >= paced(COME_ABOUT_GAP)) or s.timer <= 0 then s.mode = 0 end
    return
  end
  local x, y, z = bolt_place(i, 0, HEAVY)
  local sighted = head_for(i, x, y, z, 2)
  if abs(sighted.yaw_error) > CHARGE_ON then s.want_speed = s.top_speed // 4 end
  if a.gap <= paced(HOLD_OFF_GAP) and abs(a.yaw_error) < HOLD_OFF_AHEAD then
    local offset = s.radius * (hammers.passes == 0 and CLOSE_PASS or WIDE_PASS) // 4
    local across = (hammers.passes & 1) == 0 and 1 or -1
    local flat = math.max(1, root(dx * dx + dy * dy))
    take_line(s, dx - dy * offset * across // flat, dy + dx * offset * across // flat, dz)
    hammers.passes = hammers.passes + 1
    return
  end
  if a.gap < paced(HAMMER_NEAR) then
    -- (Close in and not lined up: it goes on the way it is going, and out.)
    local v = fight.velocity(i)
    if v.x * dx + v.y * dy + v.z * dz < 0 and length(v.x, v.y, v.z) > sped(FOLLOW_PACE) then
      take_line(s, v.x, v.y, v.z)
    else
      take_line(s, -dx, -dy, -dz)
    end
    return
  end
  if fight.phase == 2 and s.cooldown == 0 and a.gap < pace_of(HEAVY, HEAVY.reach) and abs(sighted.yaw_error) < 0x0600
      and abs(sighted.pitch_error) < 0x0600 then
    fire(i, HEAVY, 0, a.gap + paced(2400))
  end
end

-- A spark chases the nearest craft the tug has launched when one is near; otherwise it holds formation on the hammer (or,
-- with no hammer, closes on the tug).
local function spark_thinks(i, s)
  if drawing_off(i, s) then return end
  if fight.aim_at(i, 0).gap < paced(SPARK_CLEAR) then
    turn_from(i, 0)
    return
  end
  fight.retarget_nearest(i, paced(3000))
  local chasing = s.target ~= 0
  local leader_there = hammers.leader >= 0 and alive(hammers.leader)
  if chasing or not leader_there then
    local x, y, z = bolt_place(i, s.target, LIGHT)
    head_for(i, x, y, z, 2)
    -- (It closes on the tug but slows to a stand-off short of it, and holds its place there firing.)
    if s.target == 0 then
      local gap = fight.aim_at(i, 0).gap - paced(SPARK_STANDOFF)
      s.want_speed = gap > 0 and slowing(s, gap, 0) or 0
    else
      s.want_speed = s.top_speed
    end
  else
    -- In formation it wants the hammer's velocity, and while it is far from the hammer a speed toward it as well, no
    -- more than it can take off again by the time it is there.
    local head = fight.object(hammers.leader)
    local v = fight.velocity(hammers.leader)
    local vx, vy, vz = v.x, v.y, v.z
    local gap = fight.aim_at(i, hammers.leader).gap
    if gap > paced(FORMATION_GAP) then
      local far = math.max(1, fight.distance(i, hammers.leader))
      local close = slowing(s, gap - paced(FORMATION_GAP), sped(60))
      vx = vx + (head.x - s.x) * close // far
      vy = vy + (head.y - s.y) * close // far
      vz = vz + (head.z - s.z) * close // far
    end
    local way = length(vx, vy, vz)
    if way >= sped(FOLLOW_PACE) then
      head_for(i, s.x + vx * 8, s.y + vy * 8, s.z + vz * 8, 2)
    else
      local x, y, z = bolt_place(i, 0, LIGHT)
      head_for(i, x, y, z, 2)
    end
    s.want_speed = math.min(way, s.top_speed)
  end
  if steer_clear(i, s.top_speed // 2, 40) then return end
  local at = fight.aim_at(i, s.target)
  local line = shot_at(i, s.target, LIGHT)
  if fight.phase == 2 and s.cooldown == 0 and at.gap < pace_of(LIGHT, LIGHT.reach) and abs(line.yaw_error) < 0x0600
      and abs(line.pitch_error) < 0x0600 then
    fire(i, LIGHT, i & 3, at.gap + paced(1600))
  end
end

-- Sets up a list of the Orrow's ships, as `place` takes it, and notes the hammer.
local function set_up_hammers(list)
  hammers.leader, hammers.passes = -1, 0
  struck = {}
  place(list, 3, function(n, kind)
    if kind == "hammer" then hammers.leader = n end
  end)
end

ss.species_maker("ebb_hammers", {
  -- (One hammer at most: the sparks have one leader.)
  kinds = kinds_of(3, { hammer = 1 }),
  placed = set_up_hammers,
  -- (Two sparks alone start nearer than the hammer's escort does, which falls in behind it.)
  spawn = function(_, level) set_up_hammers(fleet_of(3, level)) end,
  think = function(_, i, _)
    local s = fight.object(i)
    cool(s)
    if i == hammers.leader then
      hammer_thinks(i, s)
    else
      spark_thinks(i, s)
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
-- The speed of a dart, in quarters of the top speed: one that came in faster could not get its way out of the tug's before
-- it reached it.
local DART_PACE = 3

-- Sets up a list of the Sesh's skiffs, as `place` takes it, and counts them.
local function set_up_skiffs(list)
  skiffs.size, skiffs.darter, skiffs.wait, skiffs.last = 0, -1, 60, -1
  struck = {}
  place(list, 4, function() skiffs.size = skiffs.size + 1 end)
end

ss.species_maker("ebb_skiffs", {
  kinds = kinds_of(4),
  placed = set_up_skiffs,
  -- Two come in from either side, ahead; the third of a full fleet from off to the left and behind, so that it takes a few
  -- seconds to come round to the tug.
  spawn = function(_, level) set_up_skiffs(fleet_of(4, level)) end,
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
      -- Circling: close on the gap, then turn along it, at half speed, leaning in while it is wide of the gap (a ship
      -- that drifts runs wide of the way its nose goes). The first to be ready, and only when none is darting, darts in.
      s.want_speed = s.top_speed // 2
      local circle, wide = paced(CIRCLE_GAP), paced(CIRCLE_GAP + 1000)
      if a.gap > wide then
        s.want_yaw = urge(a.yaw_error, 2)
        s.want_speed = slowing(s, a.gap - wide, s.top_speed // 2)
      else
        -- (Six angle units for each unit wide of the gap at a pace of 100: the same lean for the same share of it.)
        local lean = between((a.gap - circle) * 600 // fight.pace, -0x1000, 0x2000)
        local side = (i & 1) == 0 and 1 or -1
        s.want_yaw = urge(wrap(a.yaw_error + side * (QUARTER - lean)), 1)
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
      local x, y, z = bolt_place(i, 0, DART)
      local line = head_for(i, x, y, z, 2)
      s.want_speed = abs(line.yaw_error) < DART_LINED_UP and s.top_speed * DART_PACE // 4 or s.top_speed // 2
      s.timer = s.timer - 1
      if fight.phase == 2 and s.cooldown == 0 and a.gap < pace_of(DART, DART.reach) and abs(line.yaw_error) < DART_ACROSS then
        fire(i, DART, 0, a.gap + paced(1600))
        s.flag_36 = 1
      end
      if a.gap < paced(BREAK_CLOSE) or (a.gap < paced(BREAK_GAP) and s.flag_36 ~= 0) or s.timer <= 0 then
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
    -- (A dart looks less far ahead: it is meant to come near, and breaks away of itself.)
    steer_clear(i, s.top_speed // 2, s.mode == 1 and 12 or 30)
  end,
})
