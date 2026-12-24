-- The busy room: a market hall with four who sell and keep watch, 48 small things that move and three who walk. No one is asked
-- for anything: the room plays 20 seconds of itself (and goes on for as long as it is left open).
-- The lines each walks along, over and over; the eye's side of the hall is down the picture, and who is nearer is larger.
local ROUNDS = {
  porter = { { 470, 262 }, { 470, 292 }, { 250, 292 }, { 250, 262 } },
  steward = { { 215, 318 }, { 215, 278 }, { 420, 278 }, { 420, 318 } },
  courier = { { 120, 338 }, { 330, 338 }, { 330, 304 }, { 480, 304 }, { 480, 338 } },
}
local REST = { porter = 50, steward = 90, courier = 30 }

starspeed.room("hall", { leave = "key" }, function(r)
  for round, name in ipairs({ "porter", "steward", "courier" }) do
    local walker = r.actor(name)
    r.thread(function()
      while true do
        for i, place in ipairs(ROUNDS[name]) do
          walker:walk_to(place[1], place[2])
          if i % 2 == 0 then
            walker:face("s")
            r.wait(REST[name] + 20 * round)
          end
        end
      end
    end)
  end
  -- Those who stand talk by turns.
  r.thread(function()
    local who = { "vellid", "orrow", "sesh", "warden" }
    while true do
      for _, name in ipairs(who) do
        r.actor(name):play("talk_s")
        r.wait(140)
        r.actor(name):play("stand_s")
        r.wait(35)
      end
    end
  end)
end)
