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

-- The system whose ice the Orrow guard: every deposit mined there is counted (in the game's own variable
-- `mod.long-ebb.slag_mined`), so that what the Orrow make of it can be read from one place.
local GUARDED = ss.system("slag")
ss.on("deposit_mined", function(e)
  if e.system == GUARDED then
    ss.vars.add("slag_mined", 1)
  end
end)

-- The peoples' numbers by name, and the items' ids by number, from the game's own lists.
local people = {}
for _, s in ipairs(ss.game.species_list) do people[s.name] = s.number end
local items = {}
for _, item in ipairs(ss.game.items) do items[item.number] = item.id end
local lender_of = { tide_chart = "vellid", keel_weld = "orrow", wake_line = "sesh" }

-- What a deal does to the story. A loan that comes aboard is noted (`loan_<people>`), a keel weld
-- bought from the Sesh is a stolen one (`stolen_weld`), and a deal that gives the Sesh a lance part
-- breaks the Oath of Cold Barrels, if it was sworn (`oath_breaches`: the program ends the treaty and
-- raises the grievance, which a script cannot write).
ss.on("trade_completed", function(e)
  for _, item in ipairs(e.received) do
    local id = items[item]
    if lender_of[id] then ss.vars.set("loan_" .. lender_of[id], 1) end
    if id == "keel_weld" and e.species == people.sesh then ss.vars.set("stolen_weld", 1) end
  end
  if e.species == people.sesh and ss.vars.get("ebb.oath") == 1 and ss.vars.get("ebb.oath_broken") == 0 then
    for _, item in ipairs(e.given) do
      local id = items[item]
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

-- A leg burns what the working pairs of coil and bell allow; with none the tug cannot leave, which
-- the program is told by a fuel no tank holds.
ss.override("travel.fuel_for", function(_, a)
  local pairs_working = a.working_pairs
  if pairs_working >= 3 then return { fuel = numbers.fuel_three_pairs } end
  if pairs_working == 2 then return { fuel = numbers.fuel_two_pairs } end
  if pairs_working == 1 then return { fuel = numbers.fuel_one_pair } end
  return { fuel = 65535 }
end)

-- Who is met at the end of a leg is the program's own roll: the program rolls the leg's chance first (one leg in
-- `meet_one_in` of `encounters.json`; `a.met` says whether it passed, and `base` meets no one when it did not), then
-- the species by the cluster's table or the nearest home within the table's radius, never one that has a treaty or
-- does not travel. The game adds only its special cases, which are met whatever the chance said, and sizes the
-- fleet: the Sesh of the gauntlet and of the wager wait on the next leg and each one after it, and a species that
-- has set out to find the ship is the next one met. The fleet is small until `small_fleets_until`, then full.
ss.override("travel.roll_encounter", function(base, a)
  local out = { species = -1, level = 0, forced = a.forced }
  if gauntlet_waits() then
    out.species = people.sesh
    return out
  end
  if wing_wager_waits() then
    out.species, out.level = people.sesh, 1
    return out
  end
  if a.forced ~= 0 then
    out.species, out.forced = a.forced, 0
  else
    out = base(a)
  end
  out.level = day() < numbers.small_fleets_until and 0 or 1
  return out
end)

-- Whether a species met attacks is the rule its entry in `species.json` gives for the cluster (the program's),
-- except that the Sesh of the gauntlet and of the wager always do.
ss.override("travel.attacks", function(base, a)
  if a.species == people.sesh and (gauntlet_waits() or wing_wager_waits()) then return { attacks = true } end
  return base(a)
end)

-- A fleet that attacks ignores a hail, but the Sesh of the gauntlet and of the wager always answer: their
-- conversations are the gauntlet's and the wager's.
ss.override("travel.answers_hail", function(base, a)
  if a.species == people.sesh and (gauntlet_waits() or wing_wager_waits()) then return { answers = true } end
  return base(a)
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

-- The game's own 3D scenes, and the moments they are played at.
require("scripts.scenes")

-- The ark's bridge, a room to walk about.
require("scripts.bridge")

-- The walk aboard her from the tug, where it lies docked, and back.
require("scripts.boarding")

-- The calls made to the tug.
require("scripts.calls")
