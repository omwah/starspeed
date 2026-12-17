-- The program's arrival at home (starspeed.arrival), taken as a game's script takes it: played at each
-- arrival at a system of the player's own people. It counts the times it was played in a game.
--   starspeed --data games/long_ebb --mods tests/fixtures/scene3d_arrival --scene3d home_arrival --args '{"system": 0}'
local ss = starspeed

local name = require("starspeed.arrival").use()

ss.on("scene3d_ended", function(e)
  if e.name == name and ss.game.playing() then ss.vars.add("played", 1) end
end)
