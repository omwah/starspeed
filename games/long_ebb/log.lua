-- The Log: the page the pause menu and the L key open. It tells the day and the days left, which suns drown and
-- when (once the Vellid have said), which loans are aboard, and how each of the three peoples
-- stands with the player, in the words of `words/screens.json` (made into `log_words.lua`).
local ss = starspeed
local words = require("log_words")
local numbers = require("numbers")

local log = {}

-- The notes a page may add, in the order they are told, each with the variable (of the
-- conversations) that says it is so and the words' key. A note may be hidden by a later fact.
local notes = {
  { key = "archive_aboard", var = "ebb.archive_aboard" },
  { key = "copies_aboard", var = "ebb.case_copies", unless = "ebb.copies_delivered" },
  { key = "oath", var = "ebb.oath", unless = "ebb.oath_broken" },
  { key = "oath_broken", var = "ebb.oath_broken" },
  { key = "bounty", var = "ebb.bounty", unless = "ebb.bounty_paid" },
  { key = "gauntlet", var = "ebb.gauntlet", unless = "ebb.skiffs_beaten" },
  { key = "skiffs_beaten", var = "ebb.skiffs_beaten" },
  { key = "wing_wager", var = "ebb.wing_wager" },
  { key = "knows_debt", var = "ebb.knows_debt" },
  { key = "knows_name", var = "ebb.knows_name" },
  { key = "saw_herd", var = "ebb.saw_herd" },
}

-- The species' numbers by name (the game's own list).
local function species_numbers()
  local out = {}
  for _, s in ipairs(ss.game.species_list) do out[s.name] = s.number end
  return out
end

-- A people's grievance as the Log tells it: what its record holds, with what the script has counted
-- and the program has not yet answered (the ice taken at the guarded system, a broken oath).
local function grievance_of(name, number)
  local standing = ss.vars.get("species." .. number .. ".standing")
  if name == "orrow" then
    local pending = ss.vars.get("mod.long-ebb.slag_mined") - ss.vars.get("ebb.slag_answered")
    if pending > 0 then standing = standing + 3 * pending end
    if ss.vars.get("mod.long-ebb.oath_breaches") > 0 and ss.vars.get("ebb.oath") == 1
        and ss.vars.get("ebb.oath_broken") == 0 then
      standing = 20
    end
  end
  return math.min(standing, 24)
end

-- The words for a grievance: the last band whose `from` it reaches.
local function grievance_words(standing)
  local said = words.log.grievance_words[1].words
  for _, band in ipairs(words.log.grievance_words) do
    if standing >= band.from then said = band.words end
  end
  return said
end

-- The lines of the page for the day `day`.
function log.lines(day)
  local w = words.log
  local lines = {}
  local function add(text, colour)
    lines[#lines + 1] = colour and { text = text, colour = colour } or text
  end
  add(string.format(w.day, day), "yellow")
  local left = numbers.deadline - day
  if left <= 0 then
    add(w.no_days_left, "red")
  elseif left == 1 then
    add(w.one_day_left, "red")
  else
    add(string.format(w.days_left, left))
  end
  -- Where the tug lies the Ebb may be close, or have stilled the drive (the program notes it as the tug arrives).
  local stage = ss.vars.get("ebb.stage_here")
  if stage >= 2 then
    add(w.stranded, "red")
  elseif stage == 1 then
    local days = ss.vars.get("ebb.days_here")
    add(string.format(days == 1 and w.ebb_close_one or w.ebb_close, days), "yellow")
  end
  add("")
  if ss.vars.get("ebb.knows_days") == 1 then
    for _, drowning in ipairs(words.drowning) do
      if day >= drowning.day then
        add(string.format(w.drowned, drowning.name), "red")
      else
        add(string.format(w.drowns, drowning.name, drowning.day))
      end
    end
  else
    add(w.drowns_unknown, "grey")
  end
  add("")
  add(w.loans_heading, "yellow")
  for _, loan in ipairs(words.loans) do
    local name = words.items[loan][1]
    if ss.hold.count(loan) > 0 then
      add(string.format(w.loan_aboard, name), "green")
    else
      add(string.format(w.loan_wanted, name))
    end
  end
  add("")
  add(w.peoples_heading, "yellow")
  local number_of = species_numbers()
  for _, people in ipairs(words.peoples) do
    local number = number_of[people.key]
    local name = people.name
    if ss.vars.get("species." .. number .. ".met") == 0 then
      add(string.format(w.unmet, name))
    elseif ss.vars.get("species." .. number .. ".treaty") >= 1 then
      add(string.format(w.treaty, name), "green")
    else
      add(string.format(w.grievance, name, grievance_words(grievance_of(people.key, number))))
    end
  end
  -- What a caller who was hung up on sent, until the next talk with them.
  for _, people in ipairs({ "warden", "vellid", "orrow", "sesh" }) do
    if ss.vars.get("mod.long-ebb.cut_" .. people) == 1 then
      add("")
      add(words.calls[people], "grey")
    end
  end
  local told = false
  for _, note in ipairs(notes) do
    if ss.vars.get(note.var) == 1 and not (note.unless and ss.vars.get(note.unless) == 1) then
      if not told then add(""); told = true end
      add(w.notes[note.key])
    end
  end
  return lines
end

-- The page, made each time it is shown, as the game stands.
function log.page()
  return { title = words.log.title, kind = "text", lines = log.lines(ss.vars.get("mod.long-ebb.day")) }
end

return log
