-- starspeed-studio wrote this file; changed by hand, the studio only reads it. sha256: 5dfe30241aed34cdcc1e0e43c29b7c7114b8dbc7a96d2d78de86b539302fd873
-- A scene on a timeline: its movements, camera shots, sounds and music.
local timeline = {
  tempo = 60,
  beats = 7.5,
  made_by = "tools/scene_timelines.py",
  made_print = "d800ae832decd012b8d40e4e578946b1f595015233ae346763d50683fa7c33a5",
  walk_args = { { replaced = false, view = "middle" }, { replaced = true, view = "middle" }, { replaced = true, view = "left" }, { replaced = true, view = "right" } },
  clips = {
    { id = 1, at = 0, kind = "camera", title = "The rush", camera = "rush" },
    { id = 2, at = 0, kind = "drive", level = 100, along = "tug" },
    { id = 3, at = 0, kind = "glow", body = "tug", level = 100 },
    { id = 4, at = 0, kind = "light", body = "tug", light = "port", level = 20 },
    { id = 5, at = 0, kind = "light", body = "tug", light = "starboard", level = 20 },
    { id = 6, at = 0, kind = "light", body = "tug", light = "work", level = 0 },
    { id = 7, at = 0, kind = "light", body = "tug", light = "stern", level = 0 },
    { id = 8, at = 3, kind = "light", when = { arg = "replaced", is = true }, body = "tug", light = "work", fade_in = 1, level = 100 },
    { id = 9, at = 3, kind = "light", when = { arg = "replaced", is = true }, body = "tug", light = "stern", fade_in = 1, level = 100 },
    { id = 10, at = 0, kind = "sound", when = { arg = "replaced", is_not = true }, cue = "effect.drive.loop", row = 1 },
    { id = 11, at = 0, beats = 2.642857142857143, kind = "sound", when = { arg = "replaced", is = true }, cue = "effect.drive.loop", fade_out = 0.14285714285714285, row = 2 },
    { id = 12, at = 2.5, kind = "camera", title = "The place ahead", when = { arg = "view", is = "middle" }, camera = "ahead" },
    { id = 13, at = 2.5, kind = "camera", title = "Ahead, to the right", when = { arg = "view", is = "right" }, camera = "ahead_right" },
    { id = 14, at = 2.5, kind = "camera", title = "Ahead, to the left", when = { arg = "view", is = "left" }, camera = "ahead_left" },
    { id = 15, at = 2.5, kind = "sound", when = { arg = "replaced", is = true }, cue = "effect.cockpit.drive_slowing", row = 1 },
    { id = 16, at = 2.5, beats = 1.5, kind = "drive", when = { arg = "replaced", is = true }, level = 0, ease = "out" },
    { id = 17, at = 2.5, beats = 3.5, kind = "move", title = "Coming out", when = { arg = "replaced", is = true }, body = "tug", movement = "starspeed.move_to", version = 1, params = { to = { 0, 0, 0 }, ease = "out" } },
    { id = 18, at = 4, kind = "glow", when = { arg = "replaced", is = true }, body = "tug", level = 20 },
    { id = 19, at = 6, kind = "glow", when = { arg = "replaced", is = true }, body = "tug", level = 0 },
    { id = 20, at = 5, kind = "values", when = { arg = "replaced", is_not = true }, cockpit = "seat", values = { speed = 1000000 } },
    { id = 21, at = 5, kind = "cockpit", title = "Wheelhouse, in the rush", when = { arg = "replaced", is_not = true }, cockpit = "seat" },
    { id = 22, at = 6, kind = "end", title = "End, in the rush", when = { arg = "replaced", is_not = true } },
    { id = 23, at = 6.5, kind = "values", when = { arg = "replaced", is = true }, cockpit = "seat", values = { speed = 0, throttle = 0 } },
    { id = 24, at = 6.5, kind = "cockpit", title = "Wheelhouse, standing", when = { arg = "replaced", is = true }, cockpit = "seat" },
  },
  patterns = {},
}

local player = require("starspeed.timeline")
starspeed.scene3d("first_sight", player.options(timeline), function(s, args)
  player.play(s, timeline, args)
end)
