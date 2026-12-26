-- The busy room: a market hall with three who sell, 48 small things that move and The Long Ebb's people and machines:
-- six pilots and the Warden who walk, stop and gesture, four porters who carry parts to and fro, and five fitters at
-- work. No one is asked for anything: the room plays 20 seconds of itself (and goes on for as long as it is left open).
-- Nothing here draws a random number, so every run is the same.

-- The lines the pilots and the Warden walk along, over and over; the eye's side of the hall is down the picture, and who is
-- nearer is larger. A walker rests at every other place of its round.
local ROUNDS = {
  pilot_1 = { { 160, 334 }, { 285, 334 }, { 285, 304 }, { 160, 304 } },
  pilot_2 = { { 470, 344 }, { 340, 344 }, { 340, 322 }, { 470, 322 } },
  pilot_3 = { { 200, 268 }, { 330, 268 }, { 330, 296 }, { 200, 296 } },
  pilot_4 = { { 490, 298 }, { 400, 298 }, { 400, 266 }, { 490, 266 } },
  pilot_5 = { { 100, 344 }, { 230, 344 }, { 230, 318 }, { 180, 318 } },
  pilot_6 = { { 390, 334 }, { 250, 316 }, { 370, 286 }, { 500, 334 } },
  warden = { { 180, 312 }, { 440, 312 }, { 440, 282 }, { 180, 282 } },
}
local WALKERS = { "pilot_1", "pilot_2", "pilot_3", "pilot_4", "pilot_5", "pilot_6", "warden" }
-- What each pilot does where it rests, by turns, and for how long.
local GESTURES = { { "talk", 110 }, { "weigh", 130 }, { "nod", 80 }, { "open", 100 } }

-- Where each porter takes a part up and sets it down, and the way it faces there.
local CARRIES = {
  { from = { 150, 290, "w" }, to = { 250, 290, "e" } },
  { from = { 480, 310, "e" }, to = { 370, 310, "w" } },
  { from = { 360, 262, "w" }, to = { 260, 262, "w" } },
  { from = { 130, 342, "w" }, to = { 250, 342, "e" } },
}
-- Where each fitter works: one place or two, and the way it faces at each. It walks from one to the other.
local STATIONS = {
  { { 175, 262, "nw" } },
  { { 455, 262, "ne" } },
  { { 500, 338, "e" }, { 420, 338, "s" } },
  { { 150, 322, "w" }, { 215, 328, "n" } },
  { { 300, 278, "n" }, { 390, 276, "e" } },
}

local function carry(r, porter, part, from, to)
  porter:face(from[3])
  porter:play("reach_" .. from[3])
  porter:wait_tag()
  part:hide()
  porter:play("lift_" .. from[3])
  porter:wait_tag()
  porter:dress("automaton_porter_loaded") -- (it stands and walks with the part in its hands)
  porter:walk_to(to[1], to[2])
  porter:face(to[3])
  porter:dress("automaton_porter")
  porter:play("set_" .. to[3])
  r.wait(40) -- (when its hands leave the part)
  part:place(to[1], to[2])
  part:show()
  porter:wait_tag()
end

starspeed.room("hall", { leave = "key" }, function(r)
  for round, name in ipairs(WALKERS) do
    local walker = r.actor(name)
    r.thread(function()
      local rests = round
      while true do
        for i, place in ipairs(ROUNDS[name]) do
          walker:walk_to(place[1], place[2])
          if i % 2 == 0 then
            walker:face("s")
            if name == "warden" then
              walker:play("look_s")
              r.wait(90)
            else
              rests = rests + 1
              local gesture = GESTURES[rests % #GESTURES + 1]
              walker:play(gesture[1] .. "_s")
              r.wait(gesture[2])
            end
          end
        end
      end
    end)
  end
  for i, way in ipairs(CARRIES) do
    local porter, part = r.actor("porter_" .. i), r.actor("part_" .. i)
    r.thread(function()
      while true do
        carry(r, porter, part, way.from, way.to)
        r.wait(40 + 30 * i)
        carry(r, porter, part, way.to, way.from)
        r.wait(40 + 30 * i)
      end
    end)
  end
  for i, places in ipairs(STATIONS) do
    local fitter = r.actor("fitter_" .. i)
    r.thread(function()
      while true do
        for _, place in ipairs(places) do
          fitter:walk_to(place[1], place[2])
          fitter:face(place[3])
          fitter:play("work_" .. place[3])
          r.wait(150 + 45 * i)
          fitter:play("look_" .. place[3])
          fitter:wait_tag()
          fitter:play("work_" .. place[3])
          r.wait(60)
        end
      end
    end)
  end
  -- Those who stand talk by turns, and the Warden between them.
  r.thread(function()
    local who = { "vellid", "orrow", "sesh" }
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
