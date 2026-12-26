-- starspeed-studio wrote this file; changed by hand, the studio only reads it. sha256: fa5b6eb4086074266f8bd2c95afea00373975aa013c97908e0ca8976b7fe2db6
-- A scene on a timeline: its movements, camera shots, sounds and music.
local timeline = {
  tempo = 60,
  beats = 17,
  made_by = "tools/opening_scene.py",
  made_print = "19840af63ebdcac990f5229bd09a188065ad422ff9200d5e771dc58f6424d461",
  clips = {
    { id = 1, at = 0, beats = 7, kind = "camera_move", movement = "starspeed.camera_push_in", version = 1, params = { target = "sys.second", from = { 23095, -47500, 950 }, to = { 21095, -41500, 1450 }, look_at = { 8300, 20000, 700 }, level = true, fov = 62, ease = "in_out" } },
    { id = 2, at = 7, beats = 6, kind = "camera_move", movement = "starspeed.camera_push_in", version = 1, params = { target = "sys.second", from = { 32000, 1500, -3000 }, to = { 29500, 0, -2200 }, look_at = { 0, 0, 0 }, level = false, fov = 55, ease = "linear" } },
    { id = 3, at = 13, beats = 4, kind = "camera_move", movement = "starspeed.camera_push_in", version = 1, params = { target = "sys.second", from = { 7900, -7200, 1700 }, to = { 6900, -5600, 1400 }, look_at = { 4750, 3000, 1000 }, level = false, fov = 66, ease = "linear" } },
    { id = 4, at = 0, beats = 17, kind = "move", body = "tug", movement = "starspeed.move_to", version = 1, params = { to = { dock = "sys.second.dock", turn = "dock" }, ease = "out" } },
    { id = 5, at = 0, kind = "glow", body = "tug", level = 40 },
    { id = 6, at = 13, kind = "glow", body = "tug", level = 10 },
    { id = 7, at = 16, kind = "glow", body = "tug", level = 0 },
    { id = 8, at = 7, kind = "sound", cue = "effect.cockpit.ship_hum", row = 1 },
    { id = 9, at = 0, beats = 1, kind = "fade", fade = "in", to = "black" },
    { id = 10, at = 16, beats = 1, kind = "fade", fade = "out", to = "black" },
  },
  patterns = {},
}

local player = require("starspeed.timeline")
starspeed.scene3d("ark_at_harbour", player.options(timeline), function(s, args)
  player.play(s, timeline, args)
end)
