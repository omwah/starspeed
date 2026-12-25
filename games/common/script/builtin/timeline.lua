-- A 3D scene written as a timeline: the script starspeed-studio writes holds one table of plain
-- values and gives it to this module.
--
--   local timeline = { tempo = 120, beats = 20, clips = { ... }, patterns = { ... } }
--   local player = require("starspeed.timeline")
--   starspeed.scene3d("name", player.options(timeline), function(s) player.play(s, timeline) end)
--
-- Times are in beats, to a quarter of a beat; `tempo` is in beats a minute. Each is turned into
-- ticks of the game's clock (70 a second) counted from the scene's start and rounded once, so that
-- nothing drifts. The clips:
--
--   { at = 0, beats = 8, kind = "move", body = "tug", movement = "starspeed.fly_to", version = 1,
--     params = { to = { 0, 0, 0 } } }
--   { at = 0, kind = "camera", camera = "wide", blend = 2 }   a cut, or a move over `blend` beats
--   { at = 4, kind = "sound", cue = "effect.x", beats = 4, fade_in = 1, fade_out = 1 }
--   { at = 0, kind = "music", cue = "music.x", beats = 16, fade_in = 2, fade_out = 4 }
--   { at = 8, kind = "pattern", pattern = "name" }
--
-- A sound with no `beats` plays to its end; a tune with none plays on. A pattern is
-- `patterns.name = { beats = 4, clips = { ... } }`, its clips timed from its own start, and is
-- placed as often as wanted.
local movements = require("starspeed.movements")

local M = {}

-- The tick of the beat `beats` of a timeline at `tempo`.
function M.tick(tempo, beats)
  local quarters = math.floor(beats * 4 + 0.5)
  return (quarters * 2100 + tempo) // (2 * tempo)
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
  return { skip = "escape", music = "keep", music_after = music and "stop" or "keep" }
end

-- At one tick: what ends is ended before what starts; bodies move before a camera is cut to.
local order = { stop = 1, sound = 2, music = 2, move = 3, later = 4, camera = 5 }

function M.play(s, t)
  local queue, made = {}, 0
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

  for _, clip in ipairs(M.clips(t)) do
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
        local p = {}
        for _, param in ipairs(def.params or {}) do p[param.name] = param.default end
        for key, value in pairs(clip.params or {}) do p[key] = value end
        def.run(s, s.body(clip.body), p, math.max(1, (to or from) - from), function(offset, fn)
          add(from + offset, "later", fn)
        end)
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
    else
      error("A timeline has no clip of the kind '" .. tostring(clip.kind) .. "'.")
    end
  end

  local function wait_until(at)
    if at > s.tick() then s.wait(at - s.tick()) end
  end
  while queue[1] do
    local one = table.remove(queue, 1)
    wait_until(one.tick)
    one.fn()
  end
  wait_until(tick(t.beats))
end

return M
