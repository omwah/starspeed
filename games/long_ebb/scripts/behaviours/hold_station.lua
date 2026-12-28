-- Hold station: the Vellid's kites. A ship that stays where it is, turned to the player's ship, and never fires: there is
-- something to see while talking. One with no engines that is rammed drifts on for ever at the speed it was thrown, as does
-- a tug with no power cells: the fights keep no timeout and no brake.
local fly = require("scripts.flying")

starspeed.register_behaviour{
  name = "ebb.hold_station", version = 1, title = "Hold station",
  about = "Stays where it is and never fires.",
  params = {
    { name = "faces_player", type = "flag", title = "Turns to the player's ship", default = true },
    { name = "draw_off", type = "number", unit = "frames", title = "Draws off after a ram for", default = 45, min = 0, max = 1000,
      about = "How long the ship turns and flies away from what it struck. It needs engines to get anywhere." },
  },
  think = function(i, v, _, ship)
    local s = fight.object(i)
    s.speed, s.want_speed = 0, 0
    if fly.drawing_off(i, s, ship, v.draw_off) then return end
    if v.faces_player then
      fly.face(i, 0, 1)
    else
      s.want_yaw, s.want_pitch = 0, 0
    end
  end,
}
