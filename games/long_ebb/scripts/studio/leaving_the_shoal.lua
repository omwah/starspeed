-- starspeed-studio wrote this file; changed by hand, the studio only reads it. sha256: 33eab912814bd1e494893dee2fa62140010572f085427cb533a097e58c8aad3b
-- A scene on a timeline: its movements, camera shots, sounds and music.
local timeline = {
  tempo = 60,
  beats = 26.014285714285716,
  made_by = "tools/scene_timelines.py",
  made_print = "221e2564899239f8dd96ce84e7d7adcf0d21edf72221c7c54d2e420cb6bc389b",
  walk_args = { { outcome = "fair_wind" }, { outcome = "cast_off" } },
  clips = {
    { id = 1, at = 0, kind = "camera", title = "Black", camera = "opening" },
    { id = 2, at = 0, kind = "light", body = "ark", light = "bell_above", level = 0 },
    { id = 3, at = 2, kind = "light", body = "ark", light = "bell_above", fade_in = 3, level = 100 },
    { id = 4, at = 0, kind = "light", body = "ark", light = "bell_below", level = 0 },
    { id = 5, at = 2, kind = "light", body = "ark", light = "bell_below", fade_in = 3, level = 100 },
    { id = 6, at = 0, kind = "light", body = "ark", light = "bell_left", level = 0 },
    { id = 7, at = 2, kind = "light", body = "ark", light = "bell_left", fade_in = 3, level = 100 },
    { id = 8, at = 0, kind = "light", body = "ark", light = "bell_right", level = 0 },
    { id = 9, at = 2, kind = "light", body = "ark", light = "bell_right", fade_in = 3, level = 100 },
    { id = 10, at = 0, beats = 1, kind = "fade", fade = "in", to = "black" },
    { id = 11, at = 0, beats = 0.014285714285714285, kind = "move", body = "sunward", movement = "starspeed.face", version = 1, params = { toward = "sunward_sun" } },
    { id = 12, at = 0.014285714285714285, beats = 0.014285714285714285, kind = "move", body = "ark", movement = "starspeed.face_place", version = 1, params = { toward = { of = "sunward", at = { 0, -4000000, 0 } } } },
    { id = 13, at = 0.04285714285714286, kind = "values", when = { arg = "outcome", is_not = "cast_off" }, body = "tug", values = { shown = true } },
    { id = 14, at = 0.04285714285714286, beats = 5.957142857142857, kind = "move", title = "Beside her", when = { arg = "outcome", is_not = "cast_off" }, body = "tug", movement = "starspeed.follow", version = 1, params = { of = "ark", offset = { -670, 3050, 270 } } },
    { id = 15, at = 0.04285714285714286, beats = 15.957142857142857, kind = "sound", cue = "effect.drive.run", fade_out = 2, row = 1 },
    { id = 16, at = 0.04285714285714286, beats = 0.014285714285714285, kind = "move", body = "before_rig", movement = "starspeed.place", version = 1, params = { to = { of = "ark", at = { -1400, 4200, 600 } } } },
    { id = 17, at = 0.04285714285714286, kind = "camera", title = "Before her", camera = "before" },
    { id = 18, at = 0.04285714285714286, beats = 5.957142857142857, over = 6, kind = "move", title = "Under way", body = "ark", movement = "starspeed.move_to", version = 1, params = { to = { of = "ark", at = { 0, 700, 0 } }, ease = "in" } },
    { id = 19, at = 6, beats = 0.014285714285714285, kind = "move", body = "astern_rig", movement = "starspeed.place", version = 1, params = { to = { of = "ark", at = { -600, -3400, 900 } } } },
    { id = 20, at = 6, kind = "camera", title = "Astern", camera = "astern" },
    { id = 21, at = 6, beats = 10, kind = "move", title = "Beside her, astern", when = { arg = "outcome", is_not = "cast_off" }, body = "tug", movement = "starspeed.follow", version = 1, params = { of = "ark", offset = { -670, -2160, 770 } } },
    { id = 22, at = 6, beats = 10, kind = "move", title = "Going", body = "ark", movement = "starspeed.move_to", version = 1, params = { to = { of = "ark", at = { 0, 9000, 0 } }, ease = "in" } },
    { id = 23, at = 14, beats = 2, kind = "fade", fade = "out", to = "black" },
    { id = 24, at = 16, kind = "end", title = "End, cast off", when = { arg = "outcome", is = "cast_off" } },
    { id = 25, at = 16, beats = 0.014285714285714285, kind = "move", when = { arg = "outcome", is_not = "cast_off" }, body = "ark", movement = "starspeed.place", version = 1, params = { to = { 0, 0, 0 }, heading = 16, pitch = -21, roll = -32 } },
    { id = 26, at = 16, beats = 0.014285714285714285, kind = "move", when = { arg = "outcome", is_not = "cast_off" }, body = "tug", movement = "starspeed.place", version = 1, params = { to = { 1815, -1082, 1991 }, heading = 16, pitch = -21, roll = -32 } },
    { id = 27, at = 16, kind = "values", when = { arg = "outcome", is_not = "cast_off" }, body = "far_world", values = { shown = true } },
    { id = 28, at = 16, kind = "values", when = { arg = "outcome", is_not = "cast_off" }, body = "far_sun", values = { shown = true } },
    { id = 29, at = 16.014285714285716, beats = 10, kind = "move", title = "Arriving", when = { arg = "outcome", is_not = "cast_off" }, body = "ark", movement = "starspeed.move_to", version = 1, params = { to = { of = "ark", at = { 0, 900, 0 } }, ease = "linear" } },
    { id = 30, at = 16.014285714285716, beats = 10, kind = "move", title = "Arriving", when = { arg = "outcome", is_not = "cast_off" }, body = "tug", movement = "starspeed.move_to", version = 1, params = { to = { of = "tug", at = { 0, 900, 0 } }, ease = "linear" } },
    { id = 31, at = 16.014285714285716, kind = "camera", title = "Coming in", when = { arg = "outcome", is_not = "cast_off" }, camera = "arrive" },
    { id = 32, at = 16.014285714285716, beats = 2, kind = "fade", when = { arg = "outcome", is_not = "cast_off" }, fade = "in", to = "black" },
    { id = 33, at = 24.014285714285716, beats = 2, kind = "fade", when = { arg = "outcome", is_not = "cast_off" }, fade = "out", to = "black" },
  },
  patterns = {},
}

local player = require("starspeed.timeline")
starspeed.scene3d("leaving_the_shoal", player.options(timeline), function(s, args)
  player.play(s, timeline, args)
end)
