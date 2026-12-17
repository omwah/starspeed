-- A 3D scene to watch and to test with, made of the Long Ebb's own models: the tug flies in along
-- a curve and turns its nose as it goes, a hornet comes out beside it and keeps station, a warden's
-- hammer turns to face the tug, and words come up, then it all fades to black. Its cameras: one far
-- off that drifts and keeps the tug in the middle, a blend to one that circles the tug, a cut to one
-- that frames the tug and the hammer together, a blend to the game's own chase view, a cut to the
-- tug's own cockpit (the game's cockpit, its instruments set by the script, the hammer marked as
-- the target and turning in the display, the way the tug goes marked, the compass on Harbour), a
-- cut to the hornet's own panel, a cut to the view out of the hammer with nothing over it (the tug
-- in it, the hammer not), and a cut to one the tug flies past as a blow shakes it. Played alone with
--   starspeed --data games/long_ebb --mods tests/fixtures/scene3d --scene3d flyby
--
-- And a scene set in a star system, the one it is played for (`args.system`): the system's own
-- second body circled by a camera, the tug brought in from behind its docking place to the mark
-- with the mark's attitude, a look from where ships come in toward the system's world in the sky,
-- and a camera of the world's still mesh that is cut to only where the system has one; a blow strikes
-- the ark as it begins. Played
-- alone with
--   starspeed --data games/long_ebb --mods tests/fixtures/scene3d --scene3d harbour --args '{"system": 0}'
--
-- And a scene of words and choices over the flyby's set: words that wait for a key, a choice in
-- the answers' buttons (its third answer shown only where the arguments say), a choice in a menu's
-- lines, words in a box of the set's own, and a wait for a key that gives up after two seconds.
-- What it is answered is written to the mod's variables (played alone there are none); the third
-- answer asks for the engine room, which opens once the scene has gone. Played alone with
--   starspeed --data games/long_ebb --mods tests/fixtures/scene3d --scene3d hail --answers 2,1
--
-- And a scene of blows and blasts over the flyby's set, `strike`: the tug's drive glowing, the
-- hammer turning to it and firing a bolt that strikes its shield, a blow on its hull, a beam from
-- the hammer; then out of the tug's cockpit a missile's blow that flashes the glass and shakes the
-- view; then the tug's lance bolt flies to the hammer and blows it up, and a blast where a ship
-- of the hammer's kind would come in. Played alone with
--   starspeed --data games/long_ebb --mods tests/fixtures/scene3d --scene3d strike
--
-- And a scene of the drive, `drive_out`, set in the system it is played for: the tug against the
-- stars of the drive's full rush, seen from a camera that circles it, its drive glowing and humming;
-- then out of its cockpit, the name of the system over the rush; then from behind it as the rush
-- falls away over a second and the tug slows to a stop with the system's ark ahead, and a fade.
-- `args.still` plays it with no rush, `args.no_tug` with the tug hidden. Played alone with
--   starspeed --data games/long_ebb --mods tests/fixtures/scene3d --scene3d drive_out --args '{"system": 0}'
local ss = starspeed

--- Writes a variable of the mod's where a game is being played.
local function note(name, value)
  pcall(ss.vars.set, name, value)
end

ss.scene3d("flyby", { skip = "escape", music = "keep", music_after = "keep" }, function(s, args)
  local tug = s.body("tug")
  local hammer = s.body("hammer")
  s.fade({ to = "black", ticks = 70, out = false })
  s.view(s.camera("wide"))
  local hum = s.sound("effect.cockpit.ship_hum")
  tug:move({ path = "approach", curve = "smooth", ticks = 560,
             ease = "out", nose = true })
  s.caption({ text = args.title or "THE LONG EBB", x = 480, y = 40, align = "centre",
              colour = 255, ticks = 210 })
  s.wait(210)

  s.view(s.camera("hero"), { blend = 40 })
  local hornet = s.spawn({ id = "hornet", model = "ships:hornet", kind = "craft",
                           owner = "player", at = { -300, -1800, 120 } })
  hornet:follow({ of = tug, offset = { -900, -400, 150 } })
  hammer:face({ toward = tug, ticks = 280 })
  s.wait(90)

  s.view(s.camera("both"))
  s.say({ speaker = "TUG", text = "A hammer off the bow, turning to us.", ticks = 80 })
  s.say({ box = "corner", text = "FRAMED", ticks = 80 })
  s.wait(80)

  s.view(s.camera("behind"), { blend = 30, ease = "in_out" })
  s.rect({ x = 0, y = 470, w = 960, h = 50, colour = 0, ticks = 40 })
  s.caption({ text = "Harbour, ahead", x = 480, y = 482, align = "centre", colour = 255,
              ticks = 40 })
  s.wait(40)

  local seat = s.cockpit("seat")
  s.readings(seat, { speed = 40, throttle = 30, hull = 85, shields = { 70, 40 }, fuel = 420,
                     missiles = 6, target = hammer, target_hull = 70, message = "WARDEN AHEAD",
                     flight_path = { 150, 1000, 40 }, label = "FORE",
                     compass = { bearing = 30, elevation = 5, name = "HARBOUR" } })
  s.view(seat)
  s.wait(25)

  local flown = s.new_cockpit({ id = "hornet_seat", of = hornet, layout = "craft", craft = 2 })
  s.readings(flown, { speed = 120, hull = 90, charge = 75, label = "HORNET" })
  s.view(flown)
  s.wait(13)

  s.view(s.cockpit("warden"))
  s.wait(12)

  s.view(s.camera("pass"))
  s.shake(200, 60)
  s.wait_for(tug)
  s.stop_sound(hum, 35)
  s.fade({ to = "black", ticks = 70 })
  s.wait(70)
end)

-- (The walk plays it at the system it is made for: the others have no second body to dock at.)
ss.scene3d("harbour", { skip = "escape", walk_args = { { system = 0 } } }, function(s, args)
  local tug = s.body("tug")
  s.view(s.camera("ark"))
  -- (A blow on the ark: its flash and sparks where it struck; nothing of it changes in the game.)
  s.hit({ body = "sys.second", weapon = "missile", from = tug })
  s.caption({ text = ss.system_name(args.system or 0) or "", x = 480, y = 40, align = "centre",
              colour = 255, ticks = 140 })
  tug:move({ to = { dock = "sys.second.dock", offset = { 0, -600, 0 }, turn = "dock" },
             ticks = 420, ease = "in_out" })
  s.wait(210)

  s.view(s.camera("behind"), { blend = 40 })
  s.wait(100)

  local far = s.spawn({ id = "far", model = "ships:tug", shown = false,
                        at = { toward = "sys.world", distance = 4000000 } })
  s.view(s.new_camera({ id = "world", at = { 0, 0, 0 }, look = far, fov = 40 }))
  s.wait_for(tug)

  s.view(s.camera("still"))
  s.fade({ to = "black", ticks = 70 })
  s.wait(70)
end)

ss.scene3d("hail", { set = "flyby", skip = "escape",
                     on_skip = function(s) note("hail_skipped", s.tick()) end },
  function(s, args)
    local tug = s.body("tug")
    s.view(s.camera("hero"))
    tug:velocity({ 0, 600, 0 })
    local heard = s.say({ speaker = "TUG", text = "A ship off the bow, hailing us.", key = true })
    note("heard", heard and 1 or 0)
    local answer = s.choice({ name = "hail", speaker = "HAMMER", words = "Stand to, or go on?",
                              default = 1, timeout = 700,
                              answers = { "Stand to", "Go on",
                                          { text = "Show the hold", shown = args.hold == true } } })
    note("hail", answer)
    if answer == 1 then
      s.say({ box = "corner", text = "STANDING TO", ticks = 70 })
      s.wait(70)
    elseif answer == 2 then
      local speed = s.choice({ box = "menu", default = 2, answers = { "Full ahead", "Half ahead" } })
      note("speed", speed)
    else
      ss.screen.open("engine_room")
    end
    local pressed = s.wait_key({ ticks = 140 })
    note("pressed", pressed and 1 or 0)
    s.fade({ to = "black", ticks = 35 })
    s.wait(35)
  end)

ss.scene3d("strike", { set = "flyby", skip = "escape" }, function(s)
  local tug = s.body("tug")
  local hammer = s.body("hammer")
  s.view(s.camera("both"))
  tug:velocity({ 0, 300, 0 })
  tug:glow(80)
  tug:lights(3)
  hammer:face({ toward = tug, ticks = 40 })
  s.wait(40)

  local way = s.shoot({ from = hammer, to = tug, speed = 18000, model = "ships:cannon_bolt",
                        result = "shield" })
  s.wait(way)
  s.hit({ body = tug, weapon = "bolt", from = hammer })
  s.beam({ from = hammer, to = tug, ticks = 30 })
  s.wait(20)

  s.view(s.cockpit("seat"))
  s.readings(s.cockpit("seat"), { speed = 30, hull = 60, target = hammer, target_hull = 100,
                                  message = "HULL STRUCK" })
  s.hit({ body = tug, weapon = "missile", from = hammer, damage = 60 })
  s.shake(220, 40)
  s.wait(30)

  s.view(s.camera("hero"))
  way = s.shoot({ from = tug, to = hammer, speed = 24000, effect = "blast" })
  s.wait(way + 20)
  s.blast({ at = { -2000, 6000, 300 }, radius = 60 })
  s.flash({ body = tug, ticks = 12 })
  s.wait(60)
end)

ss.scene3d("drive_out", { skip = "any", music = "keep", music_after = "keep" }, function(s, args)
  local tug = s.body("tug")
  local seat = s.cockpit("seat")
  if args.no_tug then tug:hide() end

  s.view(s.camera("warp"))
  if not args.still then s.drive(100, { along = tug }) end
  tug:glow(100)
  local hum = s.sound("effect.drive.loop")
  tug:velocity({ 0, 1200, 0 })
  s.wait(280)

  s.view(seat)
  s.caption({ text = ss.system_name(args.system or 0) or "", x = 480, y = 40, align = "centre",
              colour = 255, ticks = 120 })
  s.wait(140)

  s.view(s.camera("out"))
  s.stop_sound(hum, 10)
  s.sound("effect.cockpit.drive_slowing")
  s.drive(0, { ticks = 70, ease = "out" })
  tug:move({ to = { 0, -30000, 0 }, ticks = 210, ease = "out" })
  tug:glow(20)
  s.wait(280)

  s.fade({ to = "black", ticks = 70 })
  s.wait(70)
end)
