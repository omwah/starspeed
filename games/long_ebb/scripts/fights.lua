-- The three fleets' ships: how each fleet is set up (`spawn`, `placed`), and that each ship thinks as its behaviour says.
--
--   ebb_kites    the Vellid's kites hold station and never fire
--   ebb_hammers  the Orrow's hammer charges the tug and passes it; its sparks escort it
--   ebb_skiffs   the Sesh's skiffs circle the tug and dart in one at a time (their hits upset the tug's controls: the
--                species' `hits`)
--
-- HOW THEY FLY AND FIGHT is in `scripts/behaviours/`, a file for each behaviour, and what those share in
-- `scripts/flying.lua`. Which behaviour a kind of ship has, and its values where they are not the usual ones, is with the
-- ship's numbers in `rules/fleet_ships.json` (`behaviour`; starspeed-studio changes it there). Any ship may have any
-- behaviour it has the engines and the weapon for. A new one is registered by a file of its own, which is required below.
--
-- THE NUMBERS. What each kind of ship is (hull, size, speed, engines, turning, model, mass), what its weapons do, and
-- which ships a fleet has and where they start are in `rules/fleet_ships.json` too.
--
-- A fleet is small (`level` 0: the file's first list of `fleets`) or full (`level` 1 and up: the second, or the file's
-- third and fourth for the levels 2 and 3, if it has them). An encounter
-- instead places its ships one by one (`placed`, given each ship's kind, place, heading and pitch); `kinds` names what
-- can be placed, the most of each a fleet can have, and its size (for the check of overlaps). Places and sizes are the
-- fight's own units; angles are 65536 to a turn. The ships' sizes are those of their models (`models/fleet.*.json`), and
-- a model is named by its place in its fleet's list: 256 is the first, 257 the second.
--
-- THE PACE. Every speed, acceleration and distance written in that file and in the behaviours is for a fight at a pace of
-- 100 (but not those of a people whose `paced` is false there: the kites, which are there to be looked at); the scripts
-- take it to the pace the game's rules give (`pace_percent` in `rules/fight_world.json`), so that the one number there
-- makes the whole fight faster and bigger by as much. Turns, times (frames), sizes, hit points and damage are not paced.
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
-- bolt, with the ship's own way added, goes to the tug (`bolt_place` in `scripts/flying.lua`). It leads none of the tug's own way
-- (`TARGET_LEAD`), so a tug that keeps moving gets out from under.
local ss = starspeed
local behaviours = require("starspeed.behaviours")
require("scripts.behaviours.hold_station")
require("scripts.behaviours.charge_and_pass")
require("scripts.behaviours.escort")
require("scripts.behaviours.circle_and_dart")

-- The most speed a ship may have (the tug's top speed is cut there too).
local FASTEST = 32767

-- A speed or an acceleration of a ship's own, at the ships' percent (`ship_speed_percent` in `rules/fight_world.json`,
-- 100 unless the game says: every ship's top speed and the engines that take it there and back, so that a ship takes the
-- time to its top speed and to stop that it did, over that many times the distance) and then at the pace. Not a bolt's
-- speed, a turn or a distance.
local function sped(n) return (n * fight.ship_speed // 100) * fight.pace // 100 end

-- The fleets by the number of their species, as `rules/fleet_ships.json` gives them: `ships`, the numbers of each kind;
-- `fleets`, the ships of each fleet, the smallest first; and `paced`, whether the numbers are taken at the fight's pace.
-- Reading them checks that every ship can do what its behaviour needs.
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
local fleets = { [2] = behaviours.fleet("vellid"), [3] = behaviours.fleet("orrow"), [4] = behaviours.fleet("sesh") }
for _, fleet in pairs(fleets) do
  for kind, ship in pairs(fleet.ships) do
    for called, weapon in pairs(ship.weapons) do
      if weapon.speed == 0 then
        error("rules/fleet_ships.json: the weapon " .. called .. " of the " .. kind .. " needs a speed of its own, "
          .. "because the ships aim by it. Give it one, for example \"speed\": 1000.")
      end
    end
  end
end

-- How a ship leans into a turn: six times the 16-bit turn it made in a frame, at most 0x2AAA (sixty degrees).
local BANK_GAIN, BANK_LIMIT = 6, 0x2AAA

-- A number held between two.
local function between(n, low, high) return n < low and low or (n > high and high or n) end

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
  if fleets[species].paced then top, accel = sped(top), sped(accel) end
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
  fleets[species]:add(n, kind)
  return n
end

-- A species' kinds of ship, as `kinds` names them: the size of each, and the most of it a fleet can have. (One at most of
-- a kind that another follows: the escorts have one leader.)
local function kinds_of(species)
  local fleet, kinds = fleets[species], {}
  for kind, ship in pairs(fleet.ships) do
    kinds[kind] = { size = ship.radius, most = fleet.leads[kind] and 1 or nil }
  end
  return kinds
end

-- Begins a fight with the ships of `species` that `list` gives, in its order.
local function place(list, species)
  fleets[species]:begin()
  for _, p in ipairs(list) do ship_at(p.kind, species, p.x, p.y, p.z, p.heading, p.pitch) end
end

-- The ships of a species' fleet of this `level`, as `place` takes them (a level past the last fleet is the last's, and one
-- below 0 the first's).
local function fleet_of(species, level)
  local fleet = fleets[species]
  local function paced(n) return fleet.paced and n * fight.pace // 100 or n end
  local list = {}
  for k, ship in ipairs(fleet.fleets[between(level + 1, 1, #fleet.fleets)]) do
    local at = ship.place
    list[k] = { kind = ship.kind, x = paced(at[1]), y = paced(at[2]), z = paced(at[3]),
      heading = ship.heading, pitch = ship.pitch }
  end
  return list
end

-- What a species' ships do in a fight.
local function flown_by_behaviour(species)
  return {
    kinds = kinds_of(species),
    placed = function(list) place(list, species) end,
    spawn = function(_, level) place(fleet_of(species, level), species) end,
    think = function(_, i, _) fleets[species]:think(i) end,
  }
end

-- (The kites' places are not paced: they are there to be looked at while talking. Two sparks alone start nearer than the
-- hammer's escort does, which falls in behind it. Two skiffs come in from either side, ahead; the third of a full fleet
-- from off to the left and behind, so that it takes a few seconds to come round to the tug.)
ss.species_maker("ebb_kites", flown_by_behaviour(2))
ss.species_maker("ebb_hammers", flown_by_behaviour(3))
ss.species_maker("ebb_skiffs", flown_by_behaviour(4))
