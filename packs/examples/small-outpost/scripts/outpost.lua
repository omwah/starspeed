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

  -- The walk clip stays on its spot, and the scene moves the body: the crew are small robots with quick steps, 26 units
  -- a second at half again the clip's speed. `blend` has the limbs go over to a clip from how they were, in so many
  -- ticks. Each step is heard at a mark of the clip. The way goes over the sill, down two steps and out on the pad.
  crew:animate("Walk", { loop = true, blend = 15, speed = 150 })
  local function walk(y, z)
    local _, from = table.unpack(crew:where())
    crew:move({ to = { 0, y, z }, ticks = 70 * (y - from) // 26 })
    s.wait_for(crew)
  end
  walk(-86, 36)
  walk(-83, 30)
  walk(-75, 30)
  walk(-72, 24)
  airlock:animate("Open", { speed = -100 })
  walk(-10, 24)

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

-- The officer of the watch makes a report. The shapes of the face are of its model (`officer.glb`), and models/ships.json
-- makes expressions of them and says which are its mouth, which moves by itself while a line is typed out. The eyes blink
-- in the clip the model plays.
ss.scene3d("watch", { skip = "escape" }, function(s)
  local officer = s.body("officer")

  -- A line in the box below, typed out. The key shows all of it, and then goes on.
  local function say(text)
    s.say({ speaker = "Watch officer", text = text, body = officer, letters_per_second = 24, key = true, ticks = 420 })
  end

  s.view(s.camera("face"))
  s.fade({ to = "black", ticks = 25, out = false })
  s.wait(25)
  officer:express("happy", { ticks = 20, ease = "in_out" })
  say("Good morning! All doors are shut, and the coffee is hot.")

  officer:express("worried", { ticks = 15, ease = "in_out" })
  s.view(s.camera("side"), { blend = 60 })
  say("One thing, though. Somebody has been hammering at that chest since five o'clock.")

  -- One shape alone goes where the expression left it: here the eyes, to the side.
  officer:shape("look_left", 100, { ticks = 8 })
  s.wait(40)
  officer:express("surprised", { ticks = 6 })
  say("Oh. It has stopped. Is the chest open?")
  officer:express(false, { ticks = 20 })
  s.wait(20)

  s.fade({ to = "black", ticks = 25 })
  s.wait(25)
end)

-- The hangar: a 2D room, whose people and things are the same models drawn as sprites by `starspeed-pack sprite
-- render`. The astronaut is the player's actor, the robot an object with two states, the crate one that stands still.
ss.room("hangar", function(r)
  local crew, bot, crate = r.object("crew"), r.object("bot"), r.object("crate")
  local window, door = r.object("window"), r.object("door")

  -- The marks of the walk's clip, its steps, are events of the sprite. The sprite has no sounds: they are played here.
  function crew:on_frame(name)
    if name == "step" then r.sound("effect.outpost.step") end
  end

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

-- The bay: the same kind of room, whose people are the 3D models themselves (rooms/bay.json names a model of
-- models/ships.json where the hangar names a sprite), so they turn to any side, and have faces and hands.
-- The officer's words are a conversation (dialog/officer.json), which says the look each of them is said with. The room
-- shows it over the officer. On a page of its own (`starspeed --talk officer`) the speaker is the same model, near by:
-- scenes/2d/officer.json.
ss.room("bay", { talks = { officer = { by = "officer", talk = "officer" } } }, function(r)
  local crew, mate, hammer = r.object("crew"), r.object("mate"), r.object("hammer")
  local officer, door = r.object("officer"), r.object("door")
  local screen, crates = r.object("screen"), r.object("crates")

  -- The mate works while the hammer is there. The knocks and the steps are heard at the marks of the clips.
  -- The room's variable `hammering` is 1 while the mate works, and the officer's conversation reads it as
  -- `room.bay.hammering` (dialog/officer.json). A saved game keeps who holds the hammer, and this function runs again as
  -- one is loaded, so the variable is right then too. (Without a game there are no variables, and no conversation.)
  local function hammering(on)
    if ss.game.playing() then r.set_var("hammering", on and 1 or 0) end
  end
  local function work()
    local on = hammer:held() == "mate"
    hammering(on)
    if on then
      mate:face("e")
      mate:play("hammer")
    end
  end
  work()

  function officer:on_click()
    self:turn(-60)
    r.talk("officer")
    self:turn(20)
  end

  -- The hammer is an object of its own, which goes from hand to hand. Who holds it is saved with the game.
  function mate:on_click()
    local was_working = hammer:held() == "mate"
    local giver, taker = crew, mate
    if was_working then giver, taker = mate, crew end
    hammering(false)
    mate:face("w")
    giver:play("wave")
    giver:wait_tag()
    giver:play("stand")
    hammer:held({ by = taker, part = "item_r", turn = { 90, 0, 112 } })
    work()
    if was_working then
      officer:express("surprised", { ticks = 6 })
      r.say({ by = officer, text = "Oh. That is better." })
      officer:express(false, { ticks = 30 })
    end
  end

  function screen:on_click()
    crew:face("s")
    crew:play("wave")
    crew:wait_tag()
    crew:play("stand")
    r.say({ by = crew, text = "Nobody out there yet." })
  end

  function crates:on_click()
    r.say({ by = crew, text = "Spare parts for the gun." })
  end

  function door:on_click() r.leave() end
end)
