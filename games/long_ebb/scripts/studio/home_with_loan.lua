-- starspeed-studio wrote this file; changed by hand, the studio only reads it. sha256: 71f5e2dad9375ac8e53911a00c96ed575e424d91fa2a076c8d9c23bff8baa793
-- A scene on a timeline: its movements, camera shots, sounds and music.
local timeline = {
  tempo = 60,
  beats = 11,
  made_by = "tools/scene_timelines.py",
  made_print = "99f941a7d48fcd52b72c9d4d1dfdd473985e1035f9eb2cdba3a5830adf54fe6a",
  clips = {
    { id = 1, at = 0, kind = "camera", title = "Out of the drive", camera = "behind" },
    { id = 2, at = 0, kind = "drive", level = 100, along = "tug" },
    { id = 3, at = 0, kind = "glow", body = "tug", level = 100 },
    { id = 4, at = 0, kind = "sound", cue = "effect.cockpit.drive_slowing", row = 1 },
    { id = 5, at = 0, beats = 1.5, kind = "drive", level = 0, ease = "out" },
    { id = 6, at = 0, beats = 3, kind = "move", title = "Slowing", body = "tug", movement = "starspeed.move_to", version = 1, params = { to = { dock = "sys.second.dock", offset = { 5000, -22000, 1800 }, turn = "dock" }, ease = "out" } },
    { id = 7, at = 1, kind = "glow", body = "tug", level = 30 },
    { id = 8, at = 0, kind = "light", body = "tug", light = "port", level = 40 },
    { id = 9, at = 0, kind = "light", body = "tug", light = "starboard", level = 40 },
    { id = 10, at = 0, kind = "light", body = "ark_lamps", light = "flood", level = 0 },
    { id = 11, at = 6, kind = "light", body = "ark_lamps", light = "flood", fade_in = 2, level = 100 },
    { id = 12, at = 3, kind = "camera", title = "Past her flank", camera = "flank" },
    { id = 13, at = 3, beats = 5, kind = "move", title = "In past her", body = "tug", movement = "starspeed.move_to", version = 1, params = { to = { dock = "sys.second.dock", offset = { 0, -2500, 250 }, turn = "dock" }, ease = "in_out" } },
    { id = 14, at = 8, kind = "camera", title = "The airlock", camera = "airlock" },
    { id = 15, at = 8, beats = 2.5, kind = "move", title = "To the airlock", body = "tug", movement = "starspeed.move_to", version = 1, params = { to = { dock = "sys.second.dock", turn = "dock" }, ease = "out" } },
    { id = 16, at = 8, kind = "glow", body = "tug", level = 10 },
    { id = 17, at = 10, kind = "glow", body = "tug", level = 0 },
    { id = 18, at = 10, beats = 1, kind = "fade", fade = "out", to = "black" },
  },
  patterns = {},
}

local player = require("starspeed.timeline")
starspeed.scene3d("home_with_loan", player.options(timeline), function(s, args)
  player.play(s, timeline, args)
end)
