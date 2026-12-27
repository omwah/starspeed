-- starspeed-studio wrote this file; changed by hand, the studio only reads it. sha256: 3926bd34c357f7eb27bf26a5b703204537e809eccc99c023879e7a853d1ed60d
-- A scene on a timeline: its movements, camera shots, sounds and music.
local timeline = {
  tempo = 60,
  beats = 9.5,
  made_by = "tools/scene_timelines.py",
  made_print = "b8bf7e5cf693e5d6ba418a2a8ebbbb4ded09e5d4ba00fbe66e34e52070b161b2",
  clips = {
    { id = 1, at = 0, kind = "camera", title = "The airlock", camera = "airlock" },
    { id = 2, at = 0, kind = "sound", cue = "effect.cockpit.ship_engines_start", row = 1 },
    { id = 3, at = 0, kind = "glow", body = "tug", level = 20 },
    { id = 4, at = 0, kind = "light", body = "tug", light = "port", level = 40 },
    { id = 5, at = 0, kind = "light", body = "tug", light = "starboard", level = 40 },
    { id = 6, at = 6, kind = "light", body = "ark_lamps", light = "flood", fade_in = 1.5, level = 0 },
    { id = 7, at = 6, kind = "light", body = "ark_lamps", light = "airlock", fade_in = 2, level = 30 },
    { id = 8, at = 0.42857142857142855, kind = "particles", body = "tug", level = 100, emitter = "airlock" },
    { id = 9, at = 0.7142857142857143, beats = 0.7142857142857143, kind = "particles", body = "tug", level = 0, emitter = "airlock" },
    { id = 10, at = 0.5, beats = 3, kind = "move", title = "Off the airlock", body = "tug", movement = "starspeed.move_to", version = 1, params = { to = { dock = "sys.second.dock", offset = { 2400, 0, 500 } }, ease = "in_out" } },
    { id = 11, at = 3.5, beats = 1.5, kind = "move", title = "Turning out", body = "tug", movement = "starspeed.face", version = 1, params = { toward = "out" } },
    { id = 12, at = 4.5, kind = "camera", title = "From astern", camera = "behind" },
    { id = 13, at = 5, kind = "glow", body = "tug", level = 100 },
    { id = 14, at = 5, kind = "sound", cue = "effect.cockpit.pass_by", row = 1 },
    { id = 15, at = 5, beats = 12, kind = "move", title = "Away", body = "tug", movement = "starspeed.move_to", version = 1, params = { to = { of = "out", at = { 0, 0, 0 } }, ease = "in", nose = true } },
    { id = 16, at = 8, kind = "values", cockpit = "seat", values = { speed = 40, throttle = 166, compass = { from_arg = "to", bearing = 0, elevation = 0, in_sight = true } } },
    { id = 17, at = 8, kind = "values", body = "ark_lamps", values = { shown = false } },
    { id = 18, at = 8, kind = "cockpit", title = "The wheelhouse", cockpit = "seat" },
  },
  patterns = {},
}

local player = require("starspeed.timeline")
starspeed.scene3d("first_departure", player.options(timeline), function(s, args)
  player.play(s, timeline, args)
end)
