-- A short 3D scene to test placing scenes at the game's moments with: the tug standing in empty
-- space for a second. It is placed at a moment where the game variable
-- mod.scene3d-moments.<moment> says how (1: before, 2: after, 3: instead; 0, as it starts: not
-- placed), played once a game where mod.scene3d-moments.once is 1 (else each time). It counts the
-- times it is asked for and played, and writes down, for the moment it was played for, the count
-- it was played at.
--   starspeed --data games/long_ebb --mods tests/fixtures/scene3d --scene3d moment
local ss = starspeed

local places = { "before", "after", "instead" }
local moments = { "game_started", "departed", "meeting", "drive_exit", "arrived", "docked",
                  "talk_closed", "fight_ended", "ship_destroyed", "ship_lost", "ending_reached",
                  "base_beaten" }

for _, moment in ipairs(moments) do
  ss.on(moment, function(e)
    local place = places[ss.vars.get("mod.scene3d-moments." .. moment)]
    if place then
      local asked = ss.play_scene3d("moment", { moment = moment, system = e.system },
                                    { place = place,
                                      once = ss.vars.get("mod.scene3d-moments.once") == 1 })
      if asked then ss.vars.add("asked", 1) end
    end
  end)
end

ss.scene3d("moment", { set = false, skip = "any" }, function(s, args)
  ss.vars.add("played", 1)
  if args.moment then ss.vars.set("played_" .. args.moment, ss.vars.get("mod.scene3d-moments.played")) end
  s.spawn({ id = "tug", model = "ships:tug", owner = "player", at = { 0, 2000, 0 } })
  s.view(s.new_camera({ id = "near", at = { 0, -2000, 400 }, look_at = { 0, 2000, 0 } }))
  s.wait(70)
end)
