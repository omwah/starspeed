-- 1. The ark approach: a very large ship before a world, and a small one that comes to her. 20 seconds:
-- far off (0 to 7), along her side (7 to 14), at her airlock (14 to 20).
local stage = require("scripts.stage")

starspeed.scene3d("ark_approach", { set = false, skip = "none", music = "keep", music_after = "keep" }, function(s)
  stage.heavens(s)
  s.spawn({ id = "ark", model = "fleet.stage:ark", kind = "shot", at = { 0, 0, 0 } })
  local tug = s.spawn({ id = "tug", model = "ships:tug", kind = "ship", owner = "player", at = { 21000, 15000, 3000 } })
  tug:glow(80)
  tug:move({ path = { { 21000, 15000, 3000 }, { 13000, 8200, 1500 }, { 7600, 3400, 300 }, { 5200, 600, 100 },
                      { 3600, 0, 0 } }, curve = "smooth", ticks = 1400, ease = "out" })
  tug:face({ toward = { 0, -2000, 0 }, ticks = 1 })
  stage.travel(s, "far", { { 38000, 21000, 9000 }, { 30000, 17000, 6500 } }, { { 0, 0, 0 }, { 0, 1500, 0 } }, 48, 500)
  s.wait(490)
  stage.travel(s, "flank", { { 12500, 14000, 2200 }, { 11000, 4000, 1300 } }, { { 0, 5000, 200 }, { 0, -4000, 300 } }, 58, 500)
  s.wait(490)
  stage.travel(s, "airlock", { { 7200, 3300, 1500 }, { 5600, 2300, 900 } }, { { 2600, -300, 0 }, { 2600, 0, 0 } }, 50, 430)
  tug:glow(25)
  s.wait(420)
end)
