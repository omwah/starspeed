-- The Long Ebb's own rules that need only numbers and the game's variables: how long a journey is
-- and what it costs in days and fuel, what is met and who attacks, and which deals are made. Each
-- answers without asking the rule underneath, which is the program's own and is never reached.
local ss = starspeed
local numbers = require("numbers")
-- The three fleets' ships (their set-ups and what they do each frame).
require("scripts.fights")

-- Days are kept in the game's own variable (`mod.long-ebb.day`); a new game starts at 0.
local function day() return ss.vars.get("mod.long-ebb.day") end

-- The days a leg takes are added as the leg is flown.
ss.on("leg_flown", function(_)
  ss.vars.add("day", numbers.days_a_leg)
end)

-- Every deposit mined at the Orrow's guarded system is counted (in the game's own variable
-- `mod.long-ebb.slag_mined`), so that what the Orrow make of it can be read from one place.
ss.on("deposit_mined", function(e)
  if e.system == numbers.guarded_system then
    ss.vars.add("slag_mined", 1)
  end
end)

-- The peoples' numbers by name (the game's own list), and the items by number (`items.lua`).
local people = {}
for _, s in ipairs(ss.game.species_list) do people[s.name] = s.number end
local items = require("items")
local lender_of = { tide_chart = "vellid", keel_weld = "orrow", wake_line = "sesh" }

-- What a deal does to the story. A loan that comes aboard is noted (`loan_<people>`), a keel weld
-- bought from the Sesh is a stolen one (`stolen_weld`), and a deal that gives the Sesh a lance part
-- breaks the Oath of Cold Barrels, if it was sworn (`oath_breaches`: the program ends the treaty and
-- raises the grievance, which a script cannot write).
ss.on("trade_completed", function(e)
  for _, item in ipairs(e.received) do
    local id = items[item + 1]
    if lender_of[id] then ss.vars.set("loan_" .. lender_of[id], 1) end
    if id == "keel_weld" and e.species == people.sesh then ss.vars.set("stolen_weld", 1) end
  end
  if e.species == people.sesh and ss.vars.get("ebb.oath") == 1 and ss.vars.get("ebb.oath_broken") == 0 then
    for _, item in ipairs(e.given) do
      local id = items[item + 1]
      if id == "lance_emitter" or id == "lance_lens" then
        ss.vars.add("oath_breaches", 1)
        break
      end
    end
  end
end)

-- A fight won against a people whose loan is held wrongs that people (the ending reads it).
-- Whether the gauntlet is waiting: the Sesh were asked to run it and the skiffs have not been broken.
local function gauntlet_waits()
  return ss.vars.get("ebb.gauntlet") == 1 and ss.vars.get("ebb.skiffs_beaten") == 0
end

-- Whether the wager for the Wingman is waiting: it was agreed and its three skiffs have not been broken.
local function wing_wager_waits()
  return ss.vars.get("ebb.wing_wager") == 1
end

-- Whether the fight now on is the gauntlet's (told as it begins: the program puts the wake line in the hold as it ends,
-- and that wake line wrongs no one).
local in_gauntlet = false
ss.on("fight_started", function(e)
  in_gauntlet = e.species == people.sesh and gauntlet_waits()
end)

ss.on("fight_ended", function(e)
  if not e.won then return end
  if e.species == people.orrow and ss.hold.count("keel_weld") > 0 then ss.vars.add("fought_orrow", 1) end
  -- (The program has just put the wager's Wingman aboard: that fight wrongs no one either.)
  local wager_won = ss.vars.get("mod.long-ebb.wing_prize") == 1
  if wager_won then ss.vars.set("wing_prize", 0) end
  if e.species == people.sesh and not in_gauntlet and not wager_won and ss.hold.count("wake_line") > 0 then
    ss.vars.add("fought_sesh", 1)
  end
  in_gauntlet = false
end)

-- The Log, under the pause menu and on the L key.
local log = require("log")
ss.page("log", log.page)
ss.menu_line("pause_menu", { label = "Log", opens = "log" })
-- L opens the Log over the cockpit and the chart, and L or Escape closes it (Alt-L is still the load dialog).
ss.register_action("mod.long-ebb.log", { "key:l" }, "both", "log")

-- A journey is one leg for each started `leg_length` units, each as long as the others.
ss.override("travel.legs", function(_, a)
  local count = math.max(1, (a.distance + numbers.leg_length - 1) // numbers.leg_length)
  local legs, left = {}, a.distance
  for i = 1, count do
    local length = left // (count - i + 1)
    legs[i] = length
    left = left - length
  end
  return { legs = legs }
end)

-- A leg burns what the working pairs of coil and bell allow; with none the tug cannot leave, which
-- the program is told by a fuel no tank holds.
ss.override("travel.fuel_for", function(_, a)
  local pairs_working = a.working_pairs
  if pairs_working >= 3 then return { fuel = numbers.fuel_three_pairs } end
  if pairs_working == 2 then return { fuel = numbers.fuel_two_pairs } end
  if pairs_working == 1 then return { fuel = numbers.fuel_one_pair } end
  return { fuel = 65535 }
end)

-- The nearest species' home to a place, within `radius`, or -1.
local function nearest_home(a, radius)
  local best, found = nil, -1
  for _, s in ipairs(a.systems) do
    if s.species ~= 0 and s.species ~= -1 then
      local dx, dy, dz = s.x - a.position[1], s.y - a.position[2], s.z - a.position[3]
      local d = math.sqrt(dx * dx + dy * dy + dz * dz)
      if best == nil or d <= best then best, found = d, s.species end
    end
  end
  if best ~= nil and best <= radius then return found end
  return -1
end

-- Who is met at the end of a leg: one leg in three; the species by the cluster's table of
-- encounters (`encounters.json`), or the nearest home within the table's radius; never one that has
-- a treaty or does not travel. The fleet is small until `small_fleets_until`, then full.
ss.override("travel.roll_encounter", function(_, a)
  local ranges = {
    { low = 0, high = numbers.sesh_to, species = 4 },
    { low = numbers.sesh_to, high = numbers.orrow_to, species = 3 },
    { low = numbers.orrow_to, high = numbers.vellid_to, species = 2 },
  }
  local out = { species = -1, level = 0, forced = a.forced }
  -- The gauntlet: two skiffs, the small size, meet the next leg and each one after it until they are broken.
  if gauntlet_waits() then
    out.species, out.level = people.sesh, 0
    return out
  end
  -- The wager for the Wingman: three skiffs, the full size, in the same way.
  if wing_wager_waits() then
    out.species, out.level = people.sesh, 1
    return out
  end
  -- A species that has set out to find the ship does, whatever the roll would say.
  if a.forced ~= 0 then
    out.species, out.forced = a.forced, 0
    out.level = day() < numbers.small_fleets_until and 0 or 1
    return out
  end
  if ss.random(numbers.meet_one_in) ~= 0 then return out end
  local pick = ss.random(numbers.pick_modulus)
  local species = -1
  for _, r in ipairs(ranges) do
    if pick >= r.low and pick < r.high then species = r.species end
  end
  if pick >= numbers.near_from then species = nearest_home(a, numbers.near_radius) end
  for _, treaty in ipairs(a.treaties) do
    if treaty == species then species = -1 end
  end
  local traits = species ~= -1 and ss.species_traits(species) or nil
  if traits and traits.never_met_on_journeys then species = -1 end
  out.species = species
  out.level = day() < numbers.small_fleets_until and 0 or 1
  return out
end)

-- Whether a species that is met attacks, by the rule its entry in `species.json` gives for the
-- cluster: always, never, by chance, or by a field of its record (its standing) against a value.
-- The game's fights are written (`scripts/fights.lua`, `rules/fight.json`), so a fleet that attacks opens one.
local fights_written = true

local function would_attack(a)
  local traits = ss.species_traits(a.species)
  local rule = traits and traits.attacks and traits.attacks[tostring(a.cluster)] or { what = "never" }
  if rule.what == "never" then return { attacks = false } end
  if rule.what == "standing" then
    local value = ss.vars.get("species." .. a.species .. "." .. (rule.field or "standing"))
    local test = rule.test or "at_least"
    local passes = (test == "at_least" and value >= rule.value) or (test == "above" and value > rule.value)
      or (test == "equals" and value == rule.value) or (test == "not_equals" and value ~= rule.value)
    if not passes then return { attacks = false } end
  end
  if rule.chance and rule.chance.mask ~= 0 then
    local drawn = ss.random15() & rule.chance.mask
    for _, accepted in ipairs(rule.chance.accept) do
      if accepted == drawn then return { attacks = true } end
    end
    return { attacks = false }
  end
  return { attacks = true }
end

ss.override("travel.attacks", function(_, a)
  if not fights_written then return { attacks = false } end
  if a.species == people.sesh and (gauntlet_waits() or wing_wager_waits()) then return { attacks = true } end
  return would_attack(a)
end)

-- Prices are the species' rows as the game gives them.
ss.override("trade.prices", function(_, a)
  return { sells = a.sells, buys = a.buys }
end)

-- Nobody in the Shoal gives anything away: a deal is made when the offer is worth at least what
-- is asked and at most `deal_margin` more.
ss.override("trade.acceptable", function(_, a)
  return {
    acceptable = a.offered ~= 0 and a.requested ~= 0 and a.offered >= a.requested
      and a.offered <= a.requested + numbers.deal_margin,
  }
end)

-- A wager with the Sesh, told by the conversation as `mod.long-ebb.wager:won` or `:lost`: how many
-- were won and lost are kept, for the game's ending to read.
ss.action("mod.long-ebb.wager", function(call)
  if call.arg ~= "won" and call.arg ~= "lost" then return { handled = false, follow_up = "" } end
  ss.vars.add("wagers_" .. call.arg, 1)
  return { handled = true, follow_up = "" }
end)
