-- What the set's scenes in space have in common: the sky, the world, and a camera that goes from place to place.
local stage = {}

-- The sky (a ball about everything, with the dust and the stars on it) and, unless told not, the world. The engine's
-- own stars are put out: the sky has its own.
function stage.heavens(s, world)
  s.sky({ stars = false, dust = false })
  s.spawn({ id = "sky", model = "fleet.stage:sky", kind = "shot", radius = 2000000, at = { 0, 0, 0 } })
  if world ~= false then
    s.spawn({ id = "world", model = "fleet.stage:world", kind = "shot", radius = 270000, at = world or { -720000, -730000, -300000 } })
  end
end

-- A camera that goes through `places` in `ticks` ticks and looks at the way through `aims` as it goes. It is cut to.
function stage.travel(s, id, places, aims, fov, ticks, ease)
  local rig = s.spawn({ id = id .. "_rig", model = "ships:spark", kind = "shot", shown = false, at = places[1] })
  local aim = s.spawn({ id = id .. "_aim", model = "ships:spark", kind = "shot", shown = false, at = aims[1] })
  if #places > 1 then rig:move({ path = places, curve = "smooth", ticks = ticks, ease = ease or "in_out" }) end
  if #aims > 1 then aim:move({ path = aims, curve = "smooth", ticks = ticks, ease = ease or "in_out" }) end
  local camera = s.new_camera({ id = id, of = rig, at = { 0, 0, 0 }, look = aim, fov = fov, avoid_hulls = false })
  s.view(camera)
  return camera
end

return stage
