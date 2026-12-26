-- starspeed-studio wrote this file; changed by hand, the studio only reads it. sha256: 11410f7676b5c4146c65b14a746b73a141bf3588389fcd92bb8ff73249513c9c
-- A scene on a timeline: its movements, camera shots, sounds and music.
local timeline = {
  tempo = 60,
  beats = 7.5,
  made_by = "tools/scene_timelines.py",
  made_print = "341af427d183407704fea2f5ffe1becad3ec51441094f92d8aa9f651dbc57346",
  walk_args = { { replaced = false }, { replaced = true } },
  clips = {
    { id = 1, at = 0, kind = "camera", title = "The rush", camera = "rush" },
    { id = 2, at = 0, kind = "drive", level = 100, along = "tug" },
    { id = 3, at = 0, kind = "glow", body = "tug", level = 100 },
    { id = 4, at = 0, kind = "sound", when = { arg = "replaced", is_not = true }, cue = "effect.drive.loop", row = 1 },
    { id = 5, at = 0, beats = 2.642857142857143, kind = "sound", when = { arg = "replaced", is = true }, cue = "effect.drive.loop", fade_out = 0.14285714285714285, row = 2 },
    { id = 6, at = 2.5, kind = "camera", title = "The place ahead", camera = "ahead" },
    { id = 7, at = 2.5, kind = "sound", when = { arg = "replaced", is = true }, cue = "effect.cockpit.drive_slowing", row = 1 },
    { id = 8, at = 2.5, beats = 1.5, kind = "drive", when = { arg = "replaced", is = true }, level = 0, ease = "out" },
    { id = 9, at = 2.5, beats = 3.5, kind = "move", title = "Coming out", when = { arg = "replaced", is = true }, body = "tug", movement = "starspeed.move_to", version = 1, params = { to = { 0, 0, 0 }, ease = "out" } },
    { id = 10, at = 4, kind = "glow", when = { arg = "replaced", is = true }, body = "tug", level = 20 },
    { id = 11, at = 6, kind = "glow", when = { arg = "replaced", is = true }, body = "tug", level = 0 },
    { id = 12, at = 5, kind = "values", when = { arg = "replaced", is_not = true }, cockpit = "seat", values = { speed = 1000000 } },
    { id = 13, at = 5, kind = "cockpit", title = "Wheelhouse, in the rush", when = { arg = "replaced", is_not = true }, cockpit = "seat" },
    { id = 14, at = 6, kind = "end", title = "End, in the rush", when = { arg = "replaced", is_not = true } },
    { id = 15, at = 6.5, kind = "values", when = { arg = "replaced", is = true }, cockpit = "seat", values = { speed = 0, throttle = 0 } },
    { id = 16, at = 6.5, kind = "cockpit", title = "Wheelhouse, standing", when = { arg = "replaced", is = true }, cockpit = "seat" },
  },
  patterns = {},
}

local player = require("starspeed.timeline")
starspeed.scene3d("first_sight", player.options(timeline), function(s, args)
  player.play(s, timeline, args)
end)
