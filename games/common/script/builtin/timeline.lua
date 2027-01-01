-- A 3D scene written as a timeline: the script starspeed-studio writes holds one table of plain
-- values and gives it to this module.
--
--   local timeline = { tempo = 120, beats = 20, clips = { ... }, patterns = { ... } }
--   local player = require("starspeed.timeline")
--   starspeed.scene3d("name", player.options(timeline), function(s) player.play(s, timeline) end)
--
-- Times are in beats, to a quarter of a beat or to a whole tick; `tempo` is in beats a minute. Each is turned into
-- ticks of the game's clock (70 a second) counted from the scene's start and rounded once, so that
-- nothing drifts. The clips:
--
--   { at = 0, beats = 8, kind = "move", body = "tug", movement = "starspeed.fly_to", version = 1,
--     params = { to = { 0, 0, 0 } } }
--   { at = 0, beats = 8, kind = "camera_move", movement = "starspeed.camera_orbit", version = 1,
--     params = { target = "tug" } }      a movement of the camera, which a cut ends
--   { at = 0, kind = "camera", camera = "wide", blend = 2 }   a cut, or a move over `blend` beats
--   { at = 4, kind = "sound", cue = "effect.x", beats = 4, fade_in = 1, fade_out = 1 }
--   { at = 0, kind = "music", cue = "music.x", beats = 16, fade_in = 2, fade_out = 4 }
--   { at = 8, kind = "pattern", pattern = "name" }
--   { at = 0, beats = 4, kind = "words", text = "Cast off.", speaker = "Warden" }
--                            with body = "warden" its model's mouth moves as the words are said; with
--                            letters_per_second = 25 they are typed out (a choice's words take both too)
--   { at = 4, kind = "choice", answers = { "Yes", "No" }, default = 1, words = "Go?", speaker = "Warden",
--     name = "go", timeout = 8 }
--   { at = 0, beats = 2, kind = "fade", fade = "in", to = "black" }     or fade = "out", to = "white"
--   { at = 8, kind = "cockpit", cockpit = "seat", hud = "layout" }     a cut to a cockpit of the set
--   { at = 8, kind = "values", cockpit = "seat", values = { speed = 40 }, beats = 2 }
--   { at = 8, kind = "values", body = "tug", values = { lights = 3 } }
--   { at = 0, beats = 1, kind = "glow", body = "tug", level = 100 }    the drive's burn on a body
--   { at = 4, beats = 8, kind = "light", body = "tug", light = "work", level = 100, fade_in = 1, fade_out = 1 }
--                            a lamp of the body's model: at `level` for 8 beats, then as it was before
--   { at = 0, beats = 1, kind = "particles", body = "tug", emitter = "valve", level = 100 }   what an emitter of the
--     body's model gives off
--   { at = 0, beats = 8, kind = "animate", body = "crew", clip = "Walk", loop = true, speed = 100 }   the body's
--     model plays a clip of its own; after `beats` it stands as its file leaves it, unless another clip plays by then.
--     With blend = 1 it comes to the clip over a beat from how it stood, and goes from it so
--   { at = 0, beats = 4, kind = "express", body = "crew", expression = "happy", level = 100, blend = 0.5 }   the face of
--     the body's model comes to an expression over half a beat; after `beats` it goes back so, unless another is set by then
--   { at = 4, kind = "hold", body = "tool", by = "crew", part = "hand_r", turn = { 0, 90, 0 }, offset = { 0, 2, 0 } }
--     from then on a named part of the other body's model holds the body, until a movement takes it or another holds it
--   { at = 0, beats = 4, kind = "drive", level = 100, ease = "out", along = "tug" }   the drive's rush
--   { at = 2, kind = "blow", body = "tug", weapon = "bolt", result = "hull", from = "foe", damage = 5 }
--   { at = 3, kind = "blast", body = "foe" }
--   { at = 2, beats = 1, kind = "shake", amount = 80 }
--   { at = 8, kind = "values", body = "tug", values = { shown = false } }   hides a body, or shows it
--   { at = 6, kind = "end" }                            the scene ends here, before its length
--
-- Any clip may be played only for some of the arguments the scene is given:
-- `when = { arg = "replaced", is = true }`, or `when = { arg = "outcome", is_not = "cast_off" }`.
-- A movement may be cut off before it is over: with `over = 6` beside `beats = 5` it goes as a
-- movement of 6 beats does, and the clip ends after 5, where another movement takes the body (with
-- none there, the body goes on with what it was doing last).
-- `walk_args = { { replaced = false }, { replaced = true } }` in the timeline says what the pack's
-- check plays the scene with.
-- A glow, an emitter's level or a cockpit's numbers with `beats` go from what they were (a glow and an emitter from 0
-- where the timeline has not set them) to the new value over that time. The
-- words of a compass may name a system given to the scene: `compass = { from_arg = "to", bearing = 0,
-- elevation = 0, in_sight = true }` (no compass where the scene was given none). At a choice the timeline
-- holds until it is answered: every later clip comes that much later. A movement may run past the
-- scene's end, which cuts it off.
--
-- A clip of a model with no `beats` plays to its end and stays there, or with `loop` goes on. Its `speed` is in per cent
-- of its own, below 0 backwards.
--
-- A lamp with no `beats` stays at its level from then on. Every lamp shines at 100 until a clip says otherwise.
--
-- A sound with no `beats` plays to its end; a tune with none plays on. A pattern is
-- `patterns.name = { beats = 4, clips = { ... } }`, its clips timed from its own start, and is
-- placed as often as wanted.
local movements = require("starspeed.movements")

local M = {}

-- The tick of the beat `beats` of a timeline at `tempo`: the nearest, a half one rounded up.
function M.tick(tempo, beats)
  return math.floor(beats * 4200 / tempo + 0.5)
end

-- Whether the clip is played with the arguments given.
function M.wanted(clip, args)
  local when = clip.when
  if not when then return true end
  local value = (args or {})[when.arg]
  if when.is ~= nil then return value == when.is end
  return value ~= when.is_not
end

-- The clips of the timeline with those of its patterns in their places.
function M.clips(t)
  local out = {}
  for _, clip in ipairs(t.clips or {}) do
    if clip.kind == "pattern" then
      local pattern = (t.patterns or {})[clip.pattern]
      if not pattern then error("The timeline has no pattern named '" .. tostring(clip.pattern) .. "'.") end
      for _, inner in ipairs(pattern.clips or {}) do
        local copy = {}
        for key, value in pairs(inner) do copy[key] = value end
        copy.at = clip.at + inner.at
        out[#out + 1] = copy
      end
    else
      out[#out + 1] = clip
    end
  end
  return out
end

-- The options the scene is registered with.
function M.options(t)
  local music = false
  for _, clip in ipairs(M.clips(t)) do
    if clip.kind == "music" then music = true end
  end
  return { skip = "escape", music = "keep", music_after = music and "stop" or "keep", walk_args = t.walk_args }
end

-- At one tick: what ends is ended before what starts; bodies move before a camera is cut to.
local order = { stop = 1, sound = 2, music = 2, move = 3, later = 4, camera = 5, shot = 6, choice = 7 }

-- What a cockpit's numbers are before the script has said: what a ramp begins from.
local numbers = { speed = 0, throttle = 0, hull = 100, fuel = 500, missiles = 0, gun_wait = 0,
  target_hull = 100, charge = 0 }

-- The readings to give a cockpit: the values, with a compass that names a system of the scene's arguments.
local function readings(values, args)
  local out = {}
  for key, value in pairs(values) do out[key] = value end
  local compass = out.compass
  if type(compass) == "table" and compass.from_arg then
    local index = (args or {})[compass.from_arg]
    local name = type(index) == "number" and starspeed.system_name(index) or nil
    out.compass = name and { bearing = compass.bearing or 0, elevation = compass.elevation or 0, name = name,
      in_sight = compass.in_sight == true } or false
  end
  return out
end

-- The values of a movement clip: the movement's defaults, and over them what the clip gives.
local function values(def, clip)
  local p = {}
  for _, param in ipairs(def.params or {}) do p[param.name] = param.default end
  for key, value in pairs(clip.params or {}) do p[key] = value end
  return p
end

-- What a camera movement is given: the cameras it makes (named by `count`) and the way through them.
local function rig(s, count, later)
  local camera = {}
  function camera.new(record)
    record.id = "tl_camera_" .. count()
    return s.new_camera(record)
  end
  function camera.pass(records, ticks, ease)
    local made = {}
    for i, record in ipairs(records) do made[i] = camera.new(record) end
    s.view(made[1])
    local legs = math.min(#made - 1, ticks - 1)
    for k = 1, legs do
      -- (A blend goes from the camera last shown: the first stretch starts a tick after the cut.)
      local from = k == 1 and 1 or ticks * (k - 1) // legs
      local to = ticks * k // legs
      later(from, function()
        if k > 1 then s.view(made[k]) end
        s.view(made[k + 1], { blend = math.max(1, to - from), ease = ease or "linear" })
      end)
    end
  end
  return camera
end

function M.play(s, t, args)
  local queue, made = {}, 0
  local held = 0 -- ticks spent waiting at choices
  local function add(tick, rank, fn)
    made = made + 1
    local one = { tick = tick, rank = order[rank], made = made, fn = fn }
    local at = #queue + 1
    while at > 1 do
      local before = queue[at - 1]
      if before.tick < one.tick or (before.tick == one.tick and before.rank <= one.rank) then break end
      at = at - 1
    end
    table.insert(queue, at, one)
  end
  local function tick(beats) return M.tick(t.tempo, beats) end

  -- In the order of their times, so that a ramp begins where the one before it ended.
  local clips, finish = {}, tick(t.beats)
  for _, clip in ipairs(M.clips(t)) do
    if M.wanted(clip, args) then
      clips[#clips + 1] = clip
      if clip.kind == "end" then finish = math.min(finish, tick(clip.at)) end
    end
  end
  -- (A glow, an emitter or a drive set at once comes before one that starts to change it at the same beat.)
  local ramped = { glow = true, particles = true, drive = true }
  local function changes(c) return ramped[c.kind] and c.beats and 1 or 0 end
  -- (By ticks: a time in a pattern is a sum, which may be a hair off the same time written out.)
  table.sort(clips, function(a, b)
    local first, second = tick(a.at), tick(b.at)
    if first ~= second then return first < second end
    if changes(a) ~= changes(b) then return changes(a) < changes(b) end
    return (a.id or 0) < (b.id or 0)
  end)
  local glows, lamps, emitters, shown, cameras = {}, {}, {}, {}, 0
  local playing_clip = {} -- by body, the clip its model plays
  local face = {} -- by body, the clip that gave its face an expression
  local function body_of(clip) return clip.body and s.body(clip.body) or nil end

  -- Calls `set` with `from`..`to` at each tick from `start` for `ticks` (once, with `to`, for none).
  local function ramp(start, ticks, from, to, set)
    if ticks <= 0 then
      add(start, "move", function() set(to) end)
      return
    end
    for k = 0, ticks do
      add(start + k, "move", function() set(from + (to - from) * k // ticks) end)
    end
  end

  for _, clip in ipairs(clips) do
    local from = tick(clip.at)
    local to = clip.beats and tick(clip.at + clip.beats)
    if clip.kind == "camera" then
      local blend = clip.blend and tick(clip.at + clip.blend) - from or 0
      add(from, "camera", function()
        if blend > 0 then
          s.view(s.camera(clip.camera), { blend = blend })
        else
          s.view(s.camera(clip.camera))
        end
      end)
    elseif clip.kind == "move" then
      local def = movements.find(clip.movement, clip.version)
      add(from, "move", function()
        local lasts = clip.over and tick(clip.at + clip.over) or to or from
        def.run(s, s.body(clip.body), values(def, clip), math.max(1, lasts - from), function(offset, fn)
          -- (What a movement cut off would do later is left out: the body may be another's by then.)
          if not clip.over or from + offset < to then add(from + offset, "later", fn) end
        end)
      end)
    elseif clip.kind == "camera_move" then
      local def = movements.find(clip.movement, clip.version)
      add(from, "shot", function()
        local function later(offset, fn) add(from + offset, "later", fn) end
        local function count()
          cameras = cameras + 1
          return cameras
        end
        def.run(s, rig(s, count, later), values(def, clip), math.max(1, (to or from) - from), later)
      end)
    elseif clip.kind == "sound" then
      local playing
      local fade_in = clip.fade_in and tick(clip.at + clip.fade_in) - from or 0
      add(from, "sound", function() playing = s.sound(clip.cue, { fade_in = fade_in }) end)
      if to then
        local fade = clip.fade_out and to - tick(clip.at + clip.beats - clip.fade_out) or 0
        add(to - fade, "stop", function() if playing then s.stop_sound(playing, fade) end end)
      end
    elseif clip.kind == "music" then
      local fade_in = clip.fade_in and tick(clip.at + clip.fade_in) - from or 0
      add(from, "music", function() s.music(clip.cue, { fade = fade_in }) end)
      if to then
        local fade = clip.fade_out and to - tick(clip.at + clip.beats - clip.fade_out) or 0
        add(to - fade, "stop", function() s.music("stop", { fade = fade }) end)
      end
    elseif clip.kind == "words" then
      add(from, "move", function()
        s.say{ text = clip.text, speaker = clip.speaker, ticks = to and to - from or 0, body = body_of(clip),
          letters_per_second = clip.letters_per_second }
      end)
    elseif clip.kind == "choice" then
      add(from, "choice", function()
        local before = s.tick()
        s.choice{ answers = clip.answers, default = clip.default, words = clip.words, speaker = clip.speaker,
          name = clip.name, timeout = clip.timeout and tick(clip.at + clip.timeout) - from or 0,
          body = body_of(clip), letters_per_second = clip.letters_per_second }
        held = held + (s.tick() - before)
      end)
    elseif clip.kind == "fade" then
      add(from, "move", function()
        s.fade{ to = clip.to or "black", ticks = (to or from) - from, out = clip.fade ~= "in" }
      end)
    elseif clip.kind == "cockpit" then
      add(from, "camera", function()
        s.view(s.cockpit(clip.cockpit), clip.hud and { hud = clip.hud } or nil)
      end)
    elseif clip.kind == "values" and clip.body then
      add(from, "move", function()
        if clip.values.lights then s.body(clip.body):lights(clip.values.lights) end
        if clip.values.shown == true then s.body(clip.body):show() end
        if clip.values.shown == false then s.body(clip.body):hide() end
      end)
    elseif clip.kind == "values" then
      local seen = shown[clip.cockpit] or {}
      shown[clip.cockpit] = seen
      local ticks = to and to - from or 0
      local at_once = {}
      for key, value in pairs(clip.values) do
        if numbers[key] and ticks > 0 then
          ramp(from, ticks, seen[key] or numbers[key], value, function(now)
            s.readings(s.cockpit(clip.cockpit), { [key] = now })
          end)
        else
          at_once[key] = value
        end
        if numbers[key] then seen[key] = value end
      end
      if next(at_once) then
        add(from, "move", function() s.readings(s.cockpit(clip.cockpit), readings(at_once, args)) end)
      end
    elseif clip.kind == "glow" then
      ramp(from, to and to - from or 0, glows[clip.body] or 0, clip.level, function(level)
        s.body(clip.body):glow(level)
      end)
      glows[clip.body] = clip.level
    elseif clip.kind == "light" then
      local lamp = clip.body .. " " .. clip.light
      local before = lamps[lamp] or 100
      local function set(level) s.body(clip.body):light(clip.light, level) end
      ramp(from, clip.fade_in and tick(clip.at + clip.fade_in) - from or 0, before, clip.level, set)
      if to then
        local fade = clip.fade_out and to - tick(clip.at + clip.beats - clip.fade_out) or 0
        ramp(to - fade, fade, clip.level, before, set)
      else
        lamps[lamp] = clip.level
      end
    elseif clip.kind == "particles" then
      local name = clip.body .. "/" .. clip.emitter
      ramp(from, to and to - from or 0, emitters[name] or 0, clip.level, function(level)
        s.body(clip.body):emit(clip.emitter, level)
      end)
      emitters[name] = clip.level
    elseif clip.kind == "animate" then
      -- (Left out where the clip has none: a whole number of ticks, as the call takes it.)
      local blend = clip.blend and tick(clip.at + clip.blend) - from or nil
      add(from, "move", function()
        playing_clip[clip.body] = clip
        s.body(clip.body):animate(clip.clip, { loop = clip.loop, speed = clip.speed, blend = blend })
      end)
      if to then
        add(to, "later", function()
          if playing_clip[clip.body] == clip then s.body(clip.body):animate(false, { blend = blend }) end
        end)
      end
    elseif clip.kind == "express" then
      local blend = clip.blend and tick(clip.at + clip.blend) - from or 0
      add(from, "move", function()
        face[clip.body] = clip
        s.body(clip.body):express(clip.expression, { level = clip.level, ticks = blend, ease = "in_out" })
      end)
      if to then
        add(to, "later", function()
          if face[clip.body] == clip then s.body(clip.body):express(false, { ticks = blend, ease = "in_out" }) end
        end)
      end
    elseif clip.kind == "hold" then
      add(from, "move", function()
        s.body(clip.body):follow{ of = s.body(clip.by), part = clip.part, offset = clip.offset, turn = clip.turn }
      end)
    elseif clip.kind == "drive" then
      add(from, "move", function()
        s.drive(clip.level, { ticks = to and to - from or 0, ease = clip.ease, along = clip.along })
      end)
    elseif clip.kind == "blow" then
      add(from, "move", function()
        s.hit{ body = clip.body, weapon = clip.weapon, result = clip.result, from = clip.from, damage = clip.damage }
      end)
    elseif clip.kind == "blast" then
      add(from, "move", function() s.blast{ body = clip.body } end)
    elseif clip.kind == "shake" then
      add(from, "move", function() s.shake(clip.amount, (to or from) - from) end)
    elseif clip.kind ~= "end" then
      error("A timeline has no clip of the kind '" .. tostring(clip.kind) .. "'.")
    end
  end

  local function wait_until(at)
    if at + held > s.tick() then s.wait(at + held - s.tick()) end
  end
  while queue[1] and queue[1].tick <= finish do
    local one = table.remove(queue, 1)
    wait_until(one.tick)
    one.fn()
  end
  wait_until(finish)
end

return M
