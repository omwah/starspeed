-- The outpost's morning: the airlock opens, an astronaut walks out, looks about and waves, a robot mends a crate, and
-- the gun turns to look along the horizon. Every model plays clips of its own file (`animate`), or has a part of it
-- turned here (`turn_part`): docs/modding/experimental/scenes-3d.md, "Models that move".
local ss = starspeed

ss.scene3d("outpost", { skip = "escape" }, function(s)
  local crew, bot, airlock, turret = s.body("crew"), s.body("bot"), s.body("airlock"), s.body("turret")

  -- The robot works all the while, with sparks from the arm it works with.
  bot:emit("weld", 100)

  s.view(s.camera("yard"))
  s.fade({ to = "black", ticks = 35, out = false })
  s.wait(40)

  -- The doors open and stay open. The clip's own length says how long that takes.
  airlock:animate("Open")
  s.wait_clip(airlock)

  -- The walk clip stays on its spot, and the scene moves the body: 1.6 metres a second, 24 units to a metre.
  crew:animate("Walk", { loop = true })
  crew:move({ to = { 0, 40, 24 }, ticks = 70 * 180 // 38 })
  s.wait(150)
  airlock:animate("Open", { speed = -100 })
  s.wait_for(crew)

  -- A named part can be turned too, over what a clip does with it: here the head, and the lamp on it goes with it.
  crew:animate("Idle", { loop = true })
  s.view(s.camera("crew"), { blend = 50 })
  s.wait(40)
  crew:turn_part("head", { to = { 50, 0, 0 }, ticks = 30, ease = "in_out" })
  s.wait_part(crew, "head")
  s.wait(20)
  crew:turn_part("head", { to = { 0, 0, 0 }, ticks = 30, ease = "in_out" })
  s.wait_part(crew, "head")
  s.wait(crew:animate("Wave"))
  crew:animate("Idle", { loop = true })

  -- The gun has no clip: its head is turned here, and then the barrels are lifted.
  s.view(s.camera("guns"))
  turret:turn_part("base_turret_gun_head", { to = { 100, 0, 0 }, ticks = 120, ease = "in_out" })
  s.wait_part(turret, "base_turret_gun_head")
  turret:turn_part("base_turret_gun_head", { to = { 100, 25, 0 }, ticks = 50, ease = "in_out" })
  s.wait(90)

  s.fade({ to = "black", ticks = 35 })
  s.wait(35)
end)

-- The hangar: a 2D room, whose people and things are the same models drawn as sprites by `starspeed-pack sprite
-- render`. The astronaut is the player's actor, the robot an object with two states, the crate one that stands still.
ss.room("hangar", function(r)
  local crew, bot, crate = r.object("crew"), r.object("bot"), r.object("crate")
  local window, door = r.object("window"), r.object("door")

  function bot:on_click()
    self:set_state(self:state() == "work" and "rest" or "work")
  end

  function window:on_click()
    crew:face("s")
    crew:play("wave_s")
    crew:wait_tag()
    crew:play("stand_s")
    r.say({ by = crew, text = "Nobody out there yet." })
  end

  function crate:on_click()
    r.say({ by = crew, text = "Spare parts for the gun." })
  end

  function door:on_click() r.leave() end
end)
