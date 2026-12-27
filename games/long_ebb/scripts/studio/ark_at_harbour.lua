-- starspeed-studio wrote this file; changed by hand, the studio only reads it. sha256: 2b9b692a7d4eb36e9246a61f4804f85c31f7984acc5e800ea52e73fa38c5a62e
-- A scene on a timeline: its movements, camera shots, sounds and music.
local timeline = {
  tempo = 60,
  beats = 17,
  made_by = "tools/scene_timelines.py",
  made_print = "8d5c4db0bef8c09943f0f14a28e41c6b2c64810f36b68344ef9a3123e76d19c7",
  clips = {
    { id = 1, at = 0, beats = 7, kind = "camera_move", title = "Her, the sun and the world", movement = "starspeed.camera_push_in", version = 1, params = { target = "sys.second", from = { 23095, -47500, 950 }, to = { 21095, -41500, 1450 }, look_at = { 8300, 20000, 700 }, level = true, fov = 62, ease = "in_out" } },
    { id = 2, at = 7, beats = 6, kind = "camera_move", title = "Her right flank", movement = "starspeed.camera_push_in", version = 1, params = { target = "sys.second", from = { 32000, 1500, -3000 }, to = { 29500, 0, -2200 }, look_at = { 0, 0, 0 }, level = false, fov = 55, ease = "linear" } },
    { id = 3, at = 13, beats = 4, kind = "camera_move", title = "The airlock", movement = "starspeed.camera_push_in", version = 1, params = { target = "sys.second", from = { 7900, -7200, 1700 }, to = { 6900, -5600, 1400 }, look_at = { 4750, 3000, 1000 }, level = false, fov = 66, ease = "linear" } },
    { id = 4, at = 0, beats = 17, kind = "move", body = "tug", movement = "starspeed.move_to", version = 1, params = { to = { dock = "sys.second.dock", turn = "dock" }, ease = "out" } },
    { id = 5, at = 0, kind = "light", body = "tug", light = "port", level = 0 },
    { id = 6, at = 13, kind = "light", body = "tug", light = "starboard", level = 40 },
    { id = 7, at = 0, kind = "light", body = "ark_lamps", light = "airlock", level = 25 },
    { id = 8, at = 0, kind = "light", body = "ark_lamps", light = "flood", level = 0 },
    { id = 9, at = 10, kind = "light", body = "ark_lamps", light = "airlock", fade_in = 2, level = 100 },
    { id = 10, at = 13, kind = "light", body = "ark_lamps", light = "flood", fade_in = 1, level = 100 },
    { id = 11, at = 0, kind = "glow", body = "tug", level = 40 },
    { id = 12, at = 13, kind = "glow", body = "tug", level = 10 },
    { id = 13, at = 16, kind = "glow", body = "tug", level = 0 },
    { id = 14, at = 7, kind = "sound", cue = "effect.cockpit.ship_hum", row = 1 },
    { id = 15, at = 0, beats = 1, kind = "fade", fade = "in", to = "black" },
    { id = 16, at = 16, beats = 1, kind = "fade", fade = "out", to = "black" },
  },
  patterns = {},
}

local player = require("starspeed.timeline")
starspeed.scene3d("ark_at_harbour", player.options(timeline), function(s, args)
  player.play(s, timeline, args)
end)
