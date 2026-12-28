-- How the ships a pack's game fights behave: what a script can have them do, and which of it the pack's data has each
-- kind of ship do, with what values.
--
--   local behaviours = require("starspeed.behaviours")
--   starspeed.register_behaviour{
--     name = "my_pack.close_in", version = 1, title = "Close in", about = "Flies at the player's ship and fires.",
--     needs = { "engines" },
--     params = { { name = "gun", type = "weapon", title = "Fires" },
--                { name = "near", type = "number", unit = "distance", title = "Stops at", default = 250, min = 0, max = 5000 } },
--     think = function(i, v, group, ship) ... end,
--   }
--
-- `think` is called for each ship that behaves so, once a frame: `i` is the ship's index in the fight, `v` its values by
-- name, `group` what the ships of its people share in this fight, and `ship` what is its own. Both are new tables with
-- each fight, and a behaviour keeps in them what it likes under names of its own. `group.ships` has every ship that was
-- set up by its index (`kind`, and what `ship` has), `group.last` the index of the last one of each kind, `group.size`
-- how many there were.
--
-- `needs` says what a ship must have: "engines" (its `top_speed` is above 0), "thrust" (its `accel` is too, so that it
-- flies by thrust) and "turning" (its `turn_rate` is above 0). A parameter of type "weapon" or "ship" is a need too.
--
-- `params` is a list, in the order a form shows them. Each has a `name`, a `type` and a `title`, and may have an `about`:
--   "number"  a whole number: `default`, `min` and `max`, and a `unit`: "distance", "speed", "frames", "angle" (65536 to
--             the turn), "percent" or "ships". A distance and a speed are taken at the pace of the fights, as the numbers
--             of `rules/fleet_ships.json` are, unless `paced` is false for the people there. `around` = true says that a
--             distance is one from the player's ship, which starspeed-studio draws round it.
--   "flag"    true or false: `default`.
--   "choice"  one of `choices`, a list of words: `default`.
--   "weapon"  one of the ship's weapons. `v` has the weapon itself: its `name` and its numbers as they are flown.
--   "ship"    another kind of ship of its people, by its name: one to follow, for example.
-- The last two have no default. Left out, it is the only one there is, and where there are several the file must say which.
--
-- `notes(v, ship, player)`, where it is given, is told the values as they are written (a weapon with its numbers) and gives
-- a list of sentences about values that do not go together. They are told by starspeed-studio and stop nothing. `ship` has
-- the ship's `radius`, `top_speed`, `accel` and `turn_rate`, and `player` the `radius` and the `top_speed` of a new game's
-- ship (no `top_speed` where the game does not say it), the speeds as they are flown at a pace of 100: at eight to a unit
-- a frame they go with the distances as they are written.
--
-- A released behaviour does not change: a better one is registered under the next `version`, and the ships that have the
-- old one keep it.
--
-- A pack keeps its behaviours in `scripts/behaviours/`, one or more to a file, each file doing nothing but registering
-- them: the pack's script requires the files, and starspeed-studio reads them to make its forms. A ship's own is in
-- `rules/fleet_ships.json`:
--   "behaviour": {"name": "my_pack.close_in", "version": 1, "values": {"near": 400}}
-- What `values` leaves out is the default.
--
-- A behaviour can also be made with no script at all: `behaviours` of the same file puts one together from phases, and
-- starspeed-studio edits it. `fleet` registers those as `built.<name>` (the names that start so are kept for them), and
-- `starspeed.phases` flies them.
local ss = starspeed

local M = { registered = {} }

local units = { distance = true, speed = true, frames = true, angle = true, percent = true, ships = true }
local needs_known = { engines = true, thrust = true, turning = true }

local function whole(n) return math.type(n) == "integer" end
local function plain(name) return type(name) == "string" and #name <= 32 and name:match("^[a-z][a-z0-9_]*$") ~= nil end
local function words(text) return type(text) == "string" and text ~= "" and utf8.len(text) ~= nil end

-- Whether it is a list: its keys are 1 to as many as it has.
local function list(t)
  if type(t) ~= "table" then return false end
  local count = 0
  for _ in pairs(t) do count = count + 1 end
  return count == #t
end

-- The furthest from 0 that a number of the file may be.
local FURTHEST = 1000000000

local function wrong(name, what)
  error("register_behaviour" .. (name and (" '" .. name .. "'") or "") .. ": " .. what, 0)
end

-- Refuses a parameter that will not do.
local function check_param(def, p, seen)
  if type(p) ~= "table" or not plain(p.name) then
    wrong(def.name, "each of 'params' needs a 'name' of small letters, digits and _, such as \"circle_gap\".")
  end
  local function bad(what) wrong(def.name, "the parameter '" .. p.name .. "' " .. what) end
  if seen[p.name] then bad("is there twice.") end
  seen[p.name] = true
  if not words(p.title) then bad("needs a 'title', the words a form shows for it, such as \"Circles at\".") end
  if p.about ~= nil and not words(p.about) then bad("has an 'about' that is not text.") end
  if p.type == "number" then
    if not (whole(p.default) and whole(p.min) and whole(p.max)) or p.min > p.default or p.default > p.max then
      bad("needs whole numbers for 'default', 'min' and 'max', with the default from min to max.")
    end
    if p.min < -FURTHEST or p.max > FURTHEST then
      bad("may go from -" .. FURTHEST .. " to " .. FURTHEST .. ", and its 'min' or 'max' is further.")
    end
    if p.unit ~= nil and not units[p.unit] then
      bad("has a 'unit' that is not one of \"distance\", \"speed\", \"frames\", \"angle\", \"percent\" and \"ships\".")
    end
    if p.around ~= nil and type(p.around) ~= "boolean" then bad("needs an 'around' of true or false, or none.") end
    if p.around and p.unit ~= "distance" then bad("is 'around' the player's ship, so its 'unit' must be \"distance\".") end
  elseif p.type == "flag" then
    if type(p.default) ~= "boolean" then bad("needs a 'default' of true or false.") end
  elseif p.type == "choice" then
    local good, found = list(p.choices), false
    for _, one in ipairs(good and p.choices or {}) do good, found = good and words(one), found or one == p.default end
    if not good or not found then
      bad("needs 'choices', a list of words such as { \"left\", \"right\" }, and a 'default' that is one of them.")
    end
  elseif p.type == "weapon" or p.type == "ship" then
    if p.default ~= nil then bad("has a 'default', and one of type \"" .. p.type .. "\" has none.") end
  else
    bad("needs a 'type': \"number\", \"flag\", \"choice\", \"weapon\" or \"ship\".")
  end
end

-- Adds a behaviour.
local function add(def)
  if type(def) ~= "table" or type(def.name) ~= "string" or #def.name > 64 or not def.name:match("^[%w_]+%.[%w_]+$") then
    wrong(nil, "give a table with a 'name' made of two words and a dot, such as \"my_pack.close_in\", of at most 64 letters.")
  end
  if not whole(def.version) or def.version < 1 or def.version > 1000 then
    wrong(def.name, "'version' must be a whole number from 1 to 1000.")
  end
  if not words(def.title) then wrong(def.name, "'title' must be the words a form shows for it, such as \"Close in\".") end
  if def.about ~= nil and not words(def.about) then wrong(def.name, "'about' must be a sentence that says what it does.") end
  if type(def.think) ~= "function" then wrong(def.name, "'think' must be a function.") end
  if def.notes ~= nil and type(def.notes) ~= "function" then wrong(def.name, "'notes' must be a function.") end
  if def.needs ~= nil and not list(def.needs) then wrong(def.name, "'needs' must be a list.") end
  for _, need in ipairs(def.needs or {}) do
    if not needs_known[need] then
      wrong(def.name, "'needs' may have \"engines\", \"thrust\" and \"turning\", and no '" .. tostring(need) .. "'.")
    end
  end
  if def.params ~= nil and not list(def.params) then wrong(def.name, "'params' must be a list.") end
  local seen = {}
  for _, p in ipairs(def.params or {}) do check_param(def, p, seen) end
  local key = def.name .. "@" .. def.version
  if M.registered[key] then
    wrong(def.name, "version " .. def.version .. " is registered already. A changed behaviour takes the next version.")
  end
  M.registered[key] = def
  if ss.tell_behaviour then ss.tell_behaviour(def) end
end

-- Adds a behaviour of a script's (see above).
function M.register(def)
  if type(def) == "table" and type(def.name) == "string" and def.name:sub(1, 6) == "built." then
    wrong(def.name, "names that start with \"built.\" are for the behaviours that rules/fleet_ships.json makes of phases. "
      .. "Give it another first word, such as \"my_pack." .. def.name:sub(7) .. "\".")
  end
  add(def)
end
ss.register_behaviour = M.register

-- ---- whether a ship can behave so --------------------------------------------------------------

local function sorted(names)
  local out = {}
  for name in pairs(names) do out[#out + 1] = name end
  table.sort(out)
  return out
end

-- Adds the behaviours that the data makes of phases, those not added yet: `built` is what `starspeed.fleet_ships` gives
-- after the rest (nil: the data makes none).
function M.build(built)
  if not built then return end
  local phases = require("starspeed.phases")
  for _, name in ipairs(sorted(built.behaviours)) do
    if not M.registered["built." .. name .. "@1"] then
      add(phases.behaviour(name, built.behaviours[name], built.damage_per_hull))
    end
  end
end

local function listed(names) return table.concat(names, ", ") end

-- Every behaviour that is registered, in words.
local function known()
  local all = {}
  for _, def in pairs(M.registered) do all[#all + 1] = def end
  table.sort(all, function(a, b)
    if a.name ~= b.name then return a.name < b.name end
    return a.version < b.version
  end)
  for k, def in ipairs(all) do all[k] = def.name .. " (version " .. def.version .. ")" end
  return listed(all)
end

-- One need of a behaviour: what it is, why the ship has not got it, and which of its numbers is 0; or nil.
local function lacking(need, numbers)
  if need ~= "turning" and numbers.top_speed <= 0 then
    return "engines", "has none: its top_speed is 0. Give it a top_speed above 0", "top_speed"
  elseif need == "thrust" and numbers.accel <= 0 then
    return "engines", "has none: its accel is 0. Give it an accel above 0, for example 4", "accel"
  elseif need == "turning" and numbers.turn_rate <= 0 then
    return "a ship that can turn", "cannot: its turn_rate is 0. Give it a turn_rate above 0", "turn_rate"
  end
end

-- The value of a parameter that names one of what the ship or its people have (`there`, sorted names), or nil and what is
-- wrong, and `none_is` where it is that there are none.
local function one_of_these(p, given, there, subject, called, what, none, none_is)
  if given ~= nil then
    for _, name in ipairs(there) do
      if name == given then return name end
    end
    if #there == 0 then return nil, none, none_is end
    return nil, "The value \"" .. p.name .. "\" of the behaviour of " .. subject .. " is " ..
      (type(given) == "string" and ("\"" .. given .. "\"") or tostring(given)) .. ", and it must be one of " .. what .. ": " ..
      listed(there) .. "."
  end
  if #there == 1 then return there[1] end
  if #there == 0 then return nil, none, none_is end
  return nil, called .. " needs to know which of " .. what .. " it is to use, and " .. subject .. " has several to choose from: " ..
    listed(there) .. ". Say which with the value \"" .. p.name .. "\", for example \"" .. p.name .. "\": \"" .. there[1] .. "\"."
end

-- The value of the parameter `p` for the ship, as it is written, or nil and what is wrong in a sentence.
local function value_for(def, p, given, people, kind, ships, subject, called)
  if p.type == "weapon" then
    return one_of_these(p, given, sorted(ships[kind].weapons), subject, called, "the weapons of the ship",
      called .. " needs a weapon, and " .. subject .. " has none. Give the ship a weapon under \"weapons\", or choose another behaviour for it.",
      "weapon")
  elseif p.type == "ship" then
    local others = sorted(ships)
    for k = #others, 1, -1 do
      if others[k] == kind then table.remove(others, k) end
    end
    return one_of_these(p, given, others, subject, called, "the other kinds of ship of its people",
      called .. " needs another kind of ship to go with, and \"" .. people .. "\" has no other than the " .. kind ..
      ". Give that people a second kind of ship under \"ships\", or choose another behaviour for this one.", "ship")
  end
  if given == nil then return p.default end
  local good, takes
  if p.type == "number" then
    good = whole(given) and given >= p.min and given <= p.max
    takes = "a whole number from " .. p.min .. " to " .. p.max .. ", for example " .. p.default
  elseif p.type == "flag" then
    good = type(given) == "boolean"
    takes = "true or false"
  else
    for _, one in ipairs(p.choices) do good = good or one == given end
    takes = "one of: " .. listed(p.choices)
  end
  if good then return given end
  return nil, "The value \"" .. p.name .. "\" of the behaviour of " .. subject .. " is " ..
    (type(given) == "string" and ("\"" .. given .. "\"") or tostring(given)) .. ", and it must be " .. takes .. "."
end

-- What the ship of the kind `kind` of `people` does, whose kinds of ship are `ships` as `starspeed.fleet_ships` gives them:
-- its behaviour and the behaviour's values as they are written, those left out too. Where it cannot: nil, a sentence, and
-- what the ship has not got, if it is that: "top_speed", "accel", "turn_rate", "weapon" or "ship" (another kind).
function M.fit(people, kind, ships)
  local numbers = ships[kind]
  local subject = "the ship \"" .. kind .. "\" of \"" .. people .. "\""
  local asked = numbers.behaviour
  if not asked then
    return nil, "The ship \"" .. kind .. "\" of \"" .. people .. "\" has no behaviour, and the pack's script flies it by one. Give it " ..
      "a \"behaviour\", for example {\"name\": \"" .. (next(M.registered) and sorted(M.registered)[1]:match("^[^@]+") or "my_pack.close_in") ..
      "\"}. The behaviours are: " .. known() .. "."
  end
  local version = asked.version or 1
  local def = M.registered[asked.name .. "@" .. version]
  if not def then
    return nil, "The ship \"" .. kind .. "\" of \"" .. people .. "\" has the behaviour " .. asked.name .. " of version " .. version ..
      ", which the pack's scripts do not register. The behaviours are: " .. known() .. "."
  end
  local called = "The behaviour \"" .. def.title .. "\" (" .. def.name .. ")"
  for _, need in ipairs(def.needs or {}) do
    local what, why, lacks = lacking(need, numbers)
    if what then
      return nil, called .. " needs " .. what .. ", and " .. subject .. " " .. why .. ", or choose another behaviour for it.",
        lacks
    end
  end
  local values, names = {}, {}
  for _, p in ipairs(def.params or {}) do
    local why, lacks
    values[p.name], why, lacks = value_for(def, p, (asked.values or {})[p.name], people, kind, ships, subject, called)
    if why then return nil, why, lacks end
    names[#names + 1] = p.name
  end
  for _, name in ipairs(sorted(asked.values or {})) do
    if values[name] == nil then
      return nil, called .. " has no value named \"" .. name .. "\", which " .. subject .. " gives. " ..
        (#names > 0 and ("Its values are: " .. listed(names) .. ".") or "It has no values.")
    end
  end
  return def, values
end

-- The kind of ship that each kind goes with, by a parameter of type "ship" (`fit` has been asked of each).
local function goes_with(fitted)
  local out = {}
  for kind, its in pairs(fitted) do
    for _, p in ipairs(its.def.params or {}) do
      if p.type == "ship" then out[kind] = its.values[p.name] end
    end
  end
  return out
end

-- What each kind of ship of a people does: `def` and `values` by kind, of those that can. Then, by kind, a sentence for each
-- that cannot, and what it lacks (`fit`; "leader": the ships that go with each other in a ring have nobody to lead them).
function M.fit_each(people, ships)
  local fitted, wrong, lacks = {}, {}, {}
  for _, kind in ipairs(sorted(ships)) do
    local def, values, lack = M.fit(people, kind, ships)
    if def then fitted[kind] = { def = def, values = values } else wrong[kind], lacks[kind] = values, lack end
  end
  local with = goes_with(fitted)
  for _, kind in ipairs(sorted(ships)) do
    local at, way = with[kind], { kind }
    while at and at ~= kind and #way <= 16 do
      way[#way + 1] = at
      at = with[at]
    end
    if at == kind then
      way[#way + 1] = kind
      lacks[kind] = "leader"
      wrong[kind] = "In \"" .. people .. "\" the ships follow each other in a ring, so none of them leads: " ..
        table.concat(way, " follows ") .. ". Give one of them a behaviour that follows no other ship."
    end
  end
  return fitted, wrong, lacks
end

-- What every kind of ship of a people does: `def` and `values` by kind; nil and a sentence where one cannot.
function M.fit_all(people, ships)
  local fitted, wrong = M.fit_each(people, ships)
  local first = sorted(wrong)[1]
  if first then return nil, wrong[first] end
  return fitted
end

-- What the behaviour of a ship with the numbers `numbers` says of values, as they are written, that do not go together: a
-- list of sentences. `player` has the numbers of the player's ship, and `ship_speed` is the percent the ships' speeds are
-- taken at. Where the behaviour's `notes` fails or gives anything else, the list says that.
function M.notes(def, values, numbers, player, ship_speed)
  if not def.notes then return {} end
  local v = {}
  for _, p in ipairs(def.params or {}) do
    v[p.name] = values[p.name]
    if p.type == "weapon" then
      v[p.name] = { name = values[p.name] }
      for name, number in pairs(numbers.weapons[values[p.name]]) do v[p.name][name] = number end
    end
  end
  local function sped(n) return n * (ship_speed or 100) // 100 end
  local ship = { radius = numbers.radius, top_speed = sped(numbers.top_speed), accel = sped(numbers.accel),
    turn_rate = numbers.turn_rate }
  local ran, notes = pcall(def.notes, v, ship, player or {})
  local called = "What the behaviour \"" .. def.title .. "\" (" .. def.name .. ") says of its values cannot be told, because its 'notes' "
  if not ran then return { called .. "stopped with an error: " .. (words(notes) and notes or "it gave no text") } end
  if notes == nil then return {} end
  local good = list(notes)
  for _, one in ipairs(good and notes or {}) do good = good and words(one) end
  if good then return notes end
  return { called .. "must give a list of sentences, for example { \"It never fires.\" }, and gave something else." }
end

-- ---- the fights --------------------------------------------------------------------------------

local fastest = 32767

local Fleet, Group = {}, {}
Fleet.__index, Group.__index = Fleet, Group

-- The ships that `rules/fleet_ships.json` gives a people, each with its behaviour: `ships`, `fleets` and `paced`, as
-- `starspeed.fleet_ships` gives them, and `leads`, the kinds that another kind follows. An error, which names the file,
-- where a ship cannot behave as the file says.
function M.fleet(people)
  local ships, fleets, paced, built = ss.fleet_ships(people)
  M.build(built)
  local fitted, why = M.fit_all(people, ships)
  if not fitted then error("rules/fleet_ships.json: " .. why, 0) end
  -- (The first ship of the smallest fleet is the usual kind: what a ship is flown as that no kind was given for.)
  local usual = fleets[1] and fleets[1][1] and fleets[1][1].kind or sorted(ships)[1]
  local leads = {}
  for _, leader in pairs(goes_with(fitted)) do leads[leader] = true end
  return setmetatable({ people = people, ships = ships, fleets = fleets, paced = paced, leads = leads, fitted = fitted,
    usual = usual }, Fleet)
end

-- Begins a fight: the ships share nothing yet.
function Fleet:begin()
  self.group = setmetatable({ ships = {}, last = {}, size = 0, paced = self.paced }, Group)
end

-- Says that the object `i` of the fight is a ship of the kind `kind`.
function Fleet:add(i, kind)
  local group = self.group
  group.ships[i] = { kind = kind }
  group.last[kind] = i
  group.size = group.size + 1
end

-- What the pace of the fight now running is for the ships of the group, in percent, and a distance and a speed of
-- theirs taken at it (a behaviour's own: those of its values are taken at it already).
function Group:pace() return self.paced and fight.pace or 100 end
function Group:distance(n) return self.paced and n * fight.pace // 100 or n end
function Group:speed(n) return self.paced and (n * fight.ship_speed // 100) * fight.pace // 100 or n end

-- The values of a kind of ship as they are flown.
function Fleet:flown(kind)
  local group, its, out = self.group, self.fitted[kind], {}
  for _, p in ipairs(its.def.params or {}) do
    local value = its.values[p.name]
    if p.unit == "distance" then
      value = group:distance(value)
    elseif p.unit == "speed" then
      value = group:speed(value)
    elseif p.type == "weapon" then
      local weapon = { name = value }
      for name, number in pairs(self.ships[kind].weapons[value]) do weapon[name] = number end
      weapon.reach = group:distance(weapon.reach)
      -- (0: it flies as the fight's bolts do. One that has a speed keeps some at any pace.)
      if weapon.speed > 0 then weapon.speed = math.max(1, math.min(fastest, group:distance(weapon.speed))) end
      value = weapon
    end
    out[p.name] = value
  end
  return out
end

-- Has the ship at `i` think for this frame. One that was not added, such as a ship that a mod puts into the fight, is flown
-- as the people's usual kind, that of the first ship of their smallest fleet. It is followed by none, and not counted among
-- those the fight began with (`group.size`).
function Fleet:think(i)
  if not self.group then self:begin() end
  local group = self.group
  local ship = group.ships[i]
  if not ship then
    ship = { kind = self.usual }
    group.ships[i] = ship
  end
  -- (The pace is known once a fight runs, and stays through it.)
  if not ship.values then ship.values, ship.think = self:flown(ship.kind), self.fitted[ship.kind].def.think end
  ship.think(i, ship.values, group, ship)
end

return M
