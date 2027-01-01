-- The outpost's morning: the airlock opens, an astronaut walks out, looks about and waves, a mate hammers at a chest, a
-- robot mends a crate, and the gun turns to look along the horizon. The models play clips (`animate`), which the crew
-- share, or have a part of them turned here (`turn_part`): docs/modding/experimental/scenes-3d.md, "Models that move".
local ss = starspeed

ss.scene3d("outpost", { skip = "escape" }, function(s)
  local crew, bot, airlock, turret = s.body("crew"), s.body("bot"), s.body("airlock"), s.body("turret")
  local mate, hammer = s.body("mate"), s.body("hammer")

  -- The robot works all the while, with sparks from the arm it works with.
  bot:emit("weld", 100)

  -- The mate's clip has marks where the hammer comes down and where it goes up again (models/ships.json), and sparks fly
  -- between the two. The hammer is a body of its own, which the scene's file has the mate's hand hold.
  hammer:emit("chips", 0)
  s.on_mark(function(body, mark)
    if body == mate then
      hammer:emit("chips", mark == "hit" and 100 or 0)
    end
  end)

  s.view(s.camera("yard"))
  s.fade({ to = "black", ticks = 35, out = false })
  s.wait(40)

  -- The doors open and stay open, and the clip's own mark says when they are.
  airlock:animate("Open")
  s.wait_mark(airlock, "open")

  -- The walk clip stays on its spot, and the scene moves the body: 1.6 metres a second, 24 units to a metre. `blend`
  -- has the limbs go over to a clip from how they were, in so many ticks. Each step is heard at a mark of the clip.
  crew:animate("Walk", { loop = true, blend = 15 })
  crew:move({ to = { 0, 40, 24 }, ticks = 70 * 180 // 38 })
  s.wait(150)
  airlock:animate("Open", { speed = -100 })
  s.wait_for(crew)

  -- A named part can be turned too, over what a clip does with it: here the head, and the lamp on it goes with it.
  crew:animate("Idle", { loop = true, blend = 20 })
  s.view(s.camera("crew"), { blend = 50 })
  s.wait(40)
  crew:turn_part("head", { to = { 50, 0, 0 }, ticks = 30, ease = "in_out" })
  s.wait_part(crew, "head")
  s.wait(20)
  crew:turn_part("head", { to = { 0, 0, 0 }, ticks = 30, ease = "in_out" })
  s.wait_part(crew, "head")
  s.wait(crew:animate("Wave", { blend = 15 }))
  crew:animate("Idle", { loop = true, blend = 20 })

  -- Three blows of the hammer, and the next shot comes with the third.
  s.view(s.camera("mate"))
  for _ = 1, 3 do
    s.wait_mark(mate, "hit")
  end

  -- The gun has no clip: its head is turned here, and then the barrels are lifted.
  s.view(s.camera("guns"))
  turret:turn_part("base_turret_gun_head", { to = { 100, 0, 0 }, ticks = 120, ease = "in_out" })
  s.wait_part(turret, "base_turret_gun_head")
  turret:turn_part("base_turret_gun_head", { to = { 100, 25, 0 }, ticks = 50, ease = "in_out" })
  s.wait(90)

  s.fade({ to = "black", ticks = 35 })
  s.wait(35)
end)
