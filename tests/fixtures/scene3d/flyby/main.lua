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
-- and a camera of the world's still mesh that is cut to only where the system has one. Played
-- alone with
--   starspeed --data games/long_ebb --mods tests/fixtures/scene3d --scene3d harbour --args '{"system": 0}'
local ss = starspeed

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

ss.scene3d("harbour", { skip = "escape" }, function(s, args)
  local tug = s.body("tug")
  s.view(s.camera("ark"))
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
