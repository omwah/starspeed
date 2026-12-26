-- The movements a 3D scene's bodies can be given on a timeline, and how scripts add their own.
--
--   require("starspeed.movements")
--   starspeed.register_movement{
--     name = "my_pack.hop", version = 1, title = "Hop",
--     params = { { name = "height", type = "number", default = 200, min = 1 } },
--     run = function(s, body, p, ticks, later) ... end,
--   }
--
-- `params` is a list, in the order a form shows them; each has a `name`, a `type` ("place",
-- "number", "body", "flag" or "choice", which also has `choices`, a list of words), and may have a
-- `default`, a `min`, a `max` and `optional = true` (one with no default may be left out only so). `run` is given the scene, the body, the values
-- and the ticks the movement lasts; `later(offset, fn)` calls `fn` so many ticks after the start.
--
-- A movement with `moves = "camera"` moves the scene's camera and no body. Its `run` is given
-- (s, camera, p, ticks, later): `camera.new(record)` makes a camera of the scene (a set file's keys),
-- and `camera.pass(records, ticks, ease)` shows the first and goes through the others in turn over
-- `ticks`. A parameter of type "point" is three whole numbers from -4194304 to
-- 4194304.
--
-- It never waits. A movement starts from where the body is and as it goes, and says how it goes as
-- it ends (`body:move{..., arrive = velocity}`), so that two joined neither jump nor jerk.
--
-- A released movement does not change: a better one is registered under the next `version`, and
-- what was made with the old one keeps its look.
--
-- A pack keeps its own movements in `scripts/movements/`, one or more to a file, each file doing
-- nothing but registering them: the game loads them, and starspeed-studio reads them to make its
-- forms. Places and speeds are whole units of the wide world (24 to a metre) and units a second.
local ss = starspeed

local M = { registered = {} }

local kinds = { place = true, point = true, number = true, body = true, flag = true, choice = true }

local function wrong(name, what)
  error("register_movement" .. (name and (" '" .. name .. "'") or "") .. ": " .. what, 3)
end

-- Adds a movement (see above).
function M.register(def)
  if type(def) ~= "table" or type(def.name) ~= "string" or not def.name:match("^[%w_]+%.[%w_]+$") then
    wrong(nil, "give a table with a 'name' made of two words and a dot, such as \"my_pack.hop\".")
  end
  if math.type(def.version) ~= "integer" or def.version < 1 then
    wrong(def.name, "'version' must be a whole number from 1.")
  end
  if type(def.run) ~= "function" then wrong(def.name, "'run' must be a function.") end
  if def.params ~= nil and type(def.params) ~= "table" then wrong(def.name, "'params' must be a list.") end
  for _, p in ipairs(def.params or {}) do
    if type(p) ~= "table" or type(p.name) ~= "string" or not kinds[p.type] then
      wrong(def.name, "each of 'params' needs a 'name' and a 'type': \"place\", \"point\", \"number\", \"body\", \"flag\" or \"choice\".")
    end
    if p.type == "choice" and (type(p.choices) ~= "table" or type(p.choices[1]) ~= "string") then
      wrong(def.name, "a parameter of type \"choice\" needs 'choices', a list of words.")
    end
  end
  if def.moves ~= nil and def.moves ~= "body" and def.moves ~= "camera" then
    wrong(def.name, "'moves' must be \"body\" (the default) or \"camera\".")
  end
  local key = def.name .. "@" .. def.version
  if M.registered[key] then
    wrong(def.name, "version " .. def.version .. " is registered already. A changed movement takes the next version.")
  end
  M.registered[key] = def
  if ss.tell_movement then ss.tell_movement(def) end
end

-- The movement of that name and version.
function M.find(name, version)
  local def = M.registered[name .. "@" .. (version or 1)]
  if not def then
    error("There is no movement named '" .. tostring(name) .. "' of version " .. tostring(version or 1) ..
      ". A pack's own movements are registered by the files of scripts/movements/.", 2)
  end
  return def
end

ss.register_movement = M.register

-- ---- the program's own movements --------------------------------------------------------------

local ticks_a_second = 70

local function root(n)
  if n <= 0 then return 0 end
  local x = math.floor(math.sqrt(n))
  while x > 0 and x * x > n do x = x - 1 end
  while (x + 1) * (x + 1) <= n do x = x + 1 end
  return x
end

-- The velocity of `speed` units a second from the place `from` toward the place `to`.
local function toward(from, to, speed)
  local x, y, z = to[1] - from[1], to[2] - from[2], to[3] - from[3]
  local length = root(x * x + y * y + z * z)
  if length == 0 or speed == 0 then return { 0, 0, 0 } end
  return { x * speed // length, y * speed // length, z * speed // length }
end

-- The velocity a movement ends with: `speed` toward `heading` and `pitch` where given, else as the
-- way from `from` to `to` points.
local function arriving(s, p, from, to)
  local speed = p.speed or 0
  if p.heading or p.pitch then return s.offset(p.heading or 0, p.pitch or 0, speed) end
  return toward(from, to, speed)
end

local function number(name, default, min, max, optional)
  return { name = name, type = "number", default = default, min = min, max = max, optional = optional }
end

M.register{
  name = "starspeed.fly_to", version = 1, title = "Fly to",
  params = {
    { name = "to", type = "place" },
    number("speed", 0, 0, 1000000),
    number("heading", nil, -360, 360, true),
    number("pitch", nil, -90, 90, true),
    { name = "nose", type = "flag", default = true },
  },
  run = function(s, body, p, ticks)
    local from, to = body:where(), s.where(p.to)
    if not to then return end
    local docking = type(p.to) == "table" and p.to.dock ~= nil and p.to.turn ~= nil
    body:move{ to = p.to, ticks = ticks, arrive = arriving(s, p, from, to), nose = p.nose and not docking }
  end,
}

M.register{
  name = "starspeed.move_to", version = 1, title = "Move to",
  params = {
    { name = "to", type = "place" },
    { name = "ease", type = "choice", choices = { "linear", "in", "out", "in_out" }, default = "linear" },
    { name = "nose", type = "flag", default = false },
  },
  run = function(s, body, p, ticks)
    if s.where(p.to) then body:move{ to = p.to, ticks = ticks, ease = p.ease, nose = p.nose } end
  end,
}

M.register{
  name = "starspeed.fly_past", version = 1, title = "Fly past",
  params = {
    { name = "past", type = "place" },
    { name = "to", type = "place" },
    number("speed", nil, 0, 1000000, true),
  },
  run = function(s, body, p, ticks, later)
    local from, past, to = body:where(), s.where(p.past), s.where(p.to)
    if not past or not to then return end
    local first = math.max(1, ticks // 2)
    local second = math.max(1, ticks - first)
    local passing, ending = {}, {}
    for k = 1, 3 do
      passing[k] = (to[k] - from[k]) * ticks_a_second // ticks
      ending[k] = (to[k] - past[k]) * ticks_a_second // second
    end
    if p.speed then ending = toward(past, to, p.speed) end
    body:move{ to = past, ticks = first, arrive = passing, nose = true }
    later(first, function() body:move{ to = to, ticks = second, arrive = ending, nose = true } end)
  end,
}

M.register{
  name = "starspeed.stop", version = 1, title = "Come to rest",
  params = {},
  run = function(s, body, p, ticks)
    local at, v, to = body:where(), body:going(), {}
    for k = 1, 3 do to[k] = at[k] + v[k] * ticks // (2 * ticks_a_second) end
    body:move{ to = to, ticks = ticks, arrive = { 0, 0, 0 } }
  end,
}

M.register{
  name = "starspeed.coast", version = 1, title = "Go on as it goes",
  params = {},
  run = function(s, body, p, ticks)
    local at, v, to = body:where(), body:going(), {}
    for k = 1, 3 do to[k] = at[k] + v[k] * ticks // ticks_a_second end
    body:move{ to = to, ticks = ticks, arrive = v }
  end,
}

M.register{
  name = "starspeed.orbit", version = 1, title = "Orbit",
  params = {
    { name = "of", type = "body" },
    number("degrees", 90, -3600, 3600),
    number("radius", nil, 1, 4000000, true),
  },
  run = function(s, body, p, ticks, later)
    local centre = s.body(p.of):where()
    local at = body:where()
    local x, y, z = at[1] - centre[1], at[2] - centre[2], at[3] - centre[3]
    local radius = p.radius or root(x * x + y * y)
    local start = math.floor(math.deg(math.atan(x, y)) + 0.5)
    local parts = math.max(1, (math.abs(p.degrees) + 44) // 45)
    parts = math.min(parts, ticks)
    -- The speed along the circle: the arc's length over the time.
    local speed = radius * math.abs(p.degrees) * 355 // (113 * 180) * ticks_a_second // ticks
    local side = p.degrees < 0 and -90 or 90
    local function leg(k)
      local angle = start + p.degrees * k // parts
      local out = s.offset(angle, 0, radius)
      local of = s.body(p.of):where()
      local length = ticks * k // parts - ticks * (k - 1) // parts
      body:move{ to = { of[1] + out[1], of[2] + out[2], of[3] + z }, ticks = length,
        arrive = s.offset(angle + side, 0, speed), nose = true }
    end
    leg(1)
    for k = 2, parts do
      later(ticks * (k - 1) // parts, function() leg(k) end)
    end
  end,
}

M.register{
  name = "starspeed.dock", version = 1, title = "Dock",
  params = { { name = "at", type = "body" } },
  run = function(s, body, p, ticks)
    local place = { dock = p.at .. ".dock", turn = "dock", optional = true }
    if s.where(place) then
      body:move{ to = place, ticks = ticks, arrive = { 0, 0, 0 } }
    end
  end,
}

M.register{
  name = "starspeed.follow", version = 1, title = "Keep beside",
  params = { { name = "of", type = "body" }, { name = "offset", type = "place" } },
  run = function(s, body, p)
    body:follow{ of = s.body(p.of), offset = p.offset }
  end,
}

M.register{
  name = "starspeed.face", version = 1, title = "Turn to face",
  params = { { name = "toward", type = "body" } },
  run = function(s, body, p, ticks)
    body:face{ toward = s.body(p.toward), ticks = ticks }
  end,
}

M.register{
  name = "starspeed.turn_to", version = 1, title = "Turn to",
  params = { number("heading", 0, -360, 360), number("pitch", 0, -90, 90), number("roll", 0, -360, 360) },
  run = function(s, body, p, ticks)
    body:turn{ to = { p.heading, p.pitch, p.roll }, ticks = ticks, ease = "in_out" }
  end,
}

M.register{
  name = "starspeed.face_place", version = 1, title = "Turn to face a place",
  params = { { name = "toward", type = "place" } },
  run = function(s, body, p, ticks)
    if s.where(p.toward) then body:face{ toward = p.toward, ticks = ticks } end
  end,
}

M.register{
  name = "starspeed.place", version = 1, title = "Put at",
  params = {
    { name = "to", type = "place" },
    number("heading", nil, -360, 360, true),
    number("pitch", nil, -90, 90, true),
    number("roll", nil, -360, 360, true),
  },
  run = function(s, body, p)
    if not s.where(p.to) then return end
    local turn = (p.heading or p.pitch or p.roll) and { p.heading or 0, p.pitch or 0, p.roll or 0 } or nil
    body:place{ at = p.to, turn = turn }
  end,
}

-- ---- the program's own camera movements -------------------------------------------------------
--
-- `target` is the body the camera looks at. With `with_target` (the default) the camera's points are
-- measured from the target along its own axes (right, ahead, up) and ride with it; without, they are
-- places of the world. `look_at`, where it is given, is the point the camera looks at in place of the
-- target's middle, measured as its other points are. With `level` the picture is level with the
-- world, not with the target: the points are found from the target as the movement starts, and stay.

local function point(name, x, y, z)
  return { name = name, type = "point", default = { x, y, z } }
end

local target = { name = "target", type = "body" }
local look_at = { name = "look_at", type = "point", optional = true }
local with_target = { name = "with_target", type = "flag", default = true }
local level = { name = "level", type = "flag", default = false }
local fov = number("fov", 50, 20, 120)
local ease = { name = "ease", type = "choice", choices = { "linear", "in", "out", "in_out" }, default = "in_out" }

local function held(n) return math.max(-32767, math.min(32767, n)) end

-- A camera of the record given that looks at the target: of it, or of the world.
local function watching(p, at, look_at)
  local record = { at = at, fov = p.fov, optional = p.target:sub(1, 4) == "sys." or nil }
  if p.with_target then record.of = p.target end
  if look_at then
    record.look_at = look_at
  else
    record.look = p.target
  end
  return record
end

-- The values with the points named as places of the world, where the movement is `level`; none
-- where its star system has no such target.
local function levelled(s, p, names)
  if not p.level or not p.with_target then return p end
  local out = {}
  for key, value in pairs(p) do out[key] = value end
  out.with_target = false
  for _, name in ipairs(names) do
    if p[name] then
      out[name] = s.where({ of = p.target, at = p[name], optional = true })
      if not out[name] then return nil end
    end
  end
  return out
end

-- The share (in 65536ths) of the way gone at the share `q` of the time, as the game eases it.
local function eased(ease, q)
  if ease == "in" then return q * q // 65536 end
  if ease == "out" then return 65536 - (65536 - q) * (65536 - q) // 65536 end
  if ease == "in_out" then return (3 * q * q * 65536 - 2 * q * q * q) >> 32 end
  return q
end

-- A camera is blended from one to the next by its place and its angles, which would let the aim
-- slip off the target in the middle of a long way. So the way is cut into short stretches, each
-- beginning and ending with a camera that looks right at the target, and the easing is in where
-- those cameras stand.
local stretches = 32

local function between(s, camera, p, ticks)
  p = levelled(s, p, { "from", "to", "look_at" })
  if not p then return end
  local n = math.max(1, math.min(stretches, ticks - 1))
  local records = {}
  for k = 0, n do
    local share, at = eased(p.ease, k * 65536 // n), {}
    for axis = 1, 3 do at[axis] = p.from[axis] + (p.to[axis] - p.from[axis]) * share // 65536 end
    records[k + 1] = watching(p, at, p.look_at)
  end
  camera.pass(records, ticks)
end

M.register{
  name = "starspeed.camera_hold", version = 1, title = "Hold on a target", moves = "camera",
  params = { target, point("at", 1800, -2400, 700), look_at, with_target, level, fov },
  run = function(s, camera, p, ticks)
    p = levelled(s, p, { "at", "look_at" })
    if p then camera.pass({ watching(p, p.at, p.look_at) }, ticks) end
  end,
}

M.register{
  name = "starspeed.camera_push_in", version = 1, title = "Push in", moves = "camera",
  params = { target, point("from", 2400, -4800, 1200), point("to", 700, -1400, 350), look_at, with_target, level, fov, ease },
  run = between,
}

M.register{
  name = "starspeed.camera_pull_back", version = 1, title = "Pull back", moves = "camera",
  params = { target, point("from", 700, -1400, 350), point("to", 2400, -4800, 1200), look_at, with_target, level, fov, ease },
  run = between,
}

M.register{
  name = "starspeed.camera_pan", version = 1, title = "Pan", moves = "camera",
  params = { target, point("at", 3000, -2400, 600), point("from", 0, -700, 0), point("to", 0, 700, 0),
    with_target, fov, ease },
  run = function(s, camera, p, ticks)
    camera.pass({ watching(p, p.at, p.from), watching(p, p.at, p.to) }, ticks, p.ease)
  end,
}

M.register{
  name = "starspeed.camera_orbit", version = 1, title = "Orbit the camera", moves = "camera",
  params = { target, number("degrees", 90, -3600, 3600), number("start", 135, -360, 360),
    number("radius", 2400, 1, 32767), number("height", 600, -32767, 32767), with_target, fov,
    { name = "ease", type = "choice", choices = { "linear", "in", "out", "in_out" }, default = "linear" } },
  run = function(s, camera, p, ticks)
    local centre = { 0, 0, 0 }
    if not p.with_target then
      centre = s.where({ of = p.target, at = { 0, 0, 0 }, optional = true })
      if not centre then return end
    end
    -- Straight stretches of 10 degrees or less.
    local n = math.max(1, (math.abs(p.degrees) + 9) // 10)
    n = math.min(n, 3600, math.max(1, ticks - 1))
    local records = {}
    for k = 0, n do
      local turned
      if p.ease == "in" then
        turned = p.degrees * k * k // (n * n)
      elseif p.ease == "out" then
        turned = p.degrees * (n * n - (n - k) * (n - k)) // (n * n)
      elseif p.ease == "in_out" then
        turned = p.degrees * k * k * (3 * n - 2 * k) // (n * n * n)
      else
        turned = p.degrees * k // n
      end
      local out = s.offset(p.start + turned, 0, p.radius)
      records[k + 1] = watching(p,
        { held(centre[1] + out[1]), held(centre[2] + out[2]), held(centre[3] + p.height) })
    end
    camera.pass(records, ticks)
  end,
}

M.register{
  name = "starspeed.camera_follow", version = 1, title = "Follow", moves = "camera",
  params = { target, point("at", 0, -2400, 600), point("look_at", 0, 600, 0), number("lag", 50, 0, 1000), fov },
  run = function(s, camera, p, ticks)
    local record = { of = p.target, at = p.at, look_at = p.look_at, fov = p.fov,
      optional = p.target:sub(1, 4) == "sys." or nil }
    if p.lag > 0 then record.motion = { kind = "chase", place_lag = p.lag, turn_lag = p.lag } end
    camera.pass({ record }, ticks)
  end,
}

return M
