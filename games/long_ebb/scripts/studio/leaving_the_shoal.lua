-- starspeed-studio wrote this file; changed by hand, the studio only reads it. sha256: d34fa198f13ac8d484e436ed6677b60c4adad7f5b8d16749474e96c02d990fec
-- A scene on a timeline: its movements, camera shots, sounds and music.
local timeline = {
  tempo = 60,
  beats = 26.014285714285716,
  made_by = "tools/scene_timelines.py",
  made_print = "b1ec78344cb9f7b16285a256451b98ce2aecbfd1280aea81934690aa325bbef9",
  walk_args = { { outcome = "fair_wind" }, { outcome = "cast_off" } },
  clips = {
    { id = 1, at = 0, kind = "camera", title = "Black", camera = "opening" },
    { id = 2, at = 0, beats = 1, kind = "fade", fade = "in", to = "black" },
    { id = 3, at = 0, beats = 0.014285714285714285, kind = "move", body = "sunward", movement = "starspeed.face", version = 1, params = { toward = "sunward_sun" } },
    { id = 4, at = 0.014285714285714285, beats = 0.014285714285714285, kind = "move", body = "ark", movement = "starspeed.face_place", version = 1, params = { toward = { of = "sunward", at = { 0, -4000000, 0 } } } },
    { id = 5, at = 0.04285714285714286, kind = "values", when = { arg = "outcome", is_not = "cast_off" }, body = "tug", values = { shown = true } },
    { id = 6, at = 0.04285714285714286, beats = 5.957142857142857, kind = "move", title = "Beside her", when = { arg = "outcome", is_not = "cast_off" }, body = "tug", movement = "starspeed.follow", version = 1, params = { of = "ark", offset = { -670, 3050, 270 } } },
    { id = 7, at = 0.04285714285714286, beats = 15.957142857142857, kind = "sound", cue = "effect.drive.run", fade_out = 2, row = 1 },
    { id = 8, at = 0.04285714285714286, beats = 0.014285714285714285, kind = "move", body = "before_rig", movement = "starspeed.place", version = 1, params = { to = { of = "ark", at = { -1400, 4200, 600 } } } },
    { id = 9, at = 0.04285714285714286, kind = "camera", title = "Before her", camera = "before" },
    { id = 10, at = 0.04285714285714286, beats = 5.957142857142857, over = 6, kind = "move", title = "Under way", body = "ark", movement = "starspeed.move_to", version = 1, params = { to = { of = "ark", at = { 0, 700, 0 } }, ease = "in" } },
    { id = 11, at = 6, beats = 0.014285714285714285, kind = "move", body = "astern_rig", movement = "starspeed.place", version = 1, params = { to = { of = "ark", at = { -600, -3400, 900 } } } },
    { id = 12, at = 6, kind = "camera", title = "Astern", camera = "astern" },
    { id = 13, at = 6, beats = 10, kind = "move", title = "Beside her, astern", when = { arg = "outcome", is_not = "cast_off" }, body = "tug", movement = "starspeed.follow", version = 1, params = { of = "ark", offset = { -670, -2160, 770 } } },
    { id = 14, at = 6, beats = 10, kind = "move", title = "Going", body = "ark", movement = "starspeed.move_to", version = 1, params = { to = { of = "ark", at = { 0, 9000, 0 } }, ease = "in" } },
    { id = 15, at = 14, beats = 2, kind = "fade", fade = "out", to = "black" },
    { id = 16, at = 16, kind = "end", title = "End, cast off", when = { arg = "outcome", is = "cast_off" } },
    { id = 17, at = 16, beats = 0.014285714285714285, kind = "move", when = { arg = "outcome", is_not = "cast_off" }, body = "ark", movement = "starspeed.place", version = 1, params = { to = { 0, 0, 0 }, heading = 16, pitch = -21, roll = -32 } },
    { id = 18, at = 16, beats = 0.014285714285714285, kind = "move", when = { arg = "outcome", is_not = "cast_off" }, body = "tug", movement = "starspeed.place", version = 1, params = { to = { 1815, -1082, 1991 }, heading = 16, pitch = -21, roll = -32 } },
    { id = 19, at = 16, kind = "values", when = { arg = "outcome", is_not = "cast_off" }, body = "far_world", values = { shown = true } },
    { id = 20, at = 16, kind = "values", when = { arg = "outcome", is_not = "cast_off" }, body = "far_sun", values = { shown = true } },
    { id = 21, at = 16.014285714285716, beats = 10, kind = "move", title = "Arriving", when = { arg = "outcome", is_not = "cast_off" }, body = "ark", movement = "starspeed.move_to", version = 1, params = { to = { of = "ark", at = { 0, 900, 0 } }, ease = "linear" } },
    { id = 22, at = 16.014285714285716, beats = 10, kind = "move", title = "Arriving", when = { arg = "outcome", is_not = "cast_off" }, body = "tug", movement = "starspeed.move_to", version = 1, params = { to = { of = "tug", at = { 0, 900, 0 } }, ease = "linear" } },
    { id = 23, at = 16.014285714285716, kind = "camera", title = "Coming in", when = { arg = "outcome", is_not = "cast_off" }, camera = "arrive" },
    { id = 24, at = 16.014285714285716, beats = 2, kind = "fade", when = { arg = "outcome", is_not = "cast_off" }, fade = "in", to = "black" },
    { id = 25, at = 24.014285714285716, beats = 2, kind = "fade", when = { arg = "outcome", is_not = "cast_off" }, fade = "out", to = "black" },
  },
  patterns = {},
}

local player = require("starspeed.timeline")
starspeed.scene3d("leaving_the_shoal", player.options(timeline), function(s, args)
  player.play(s, timeline, args)
end)
