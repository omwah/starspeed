-- A 3D scene to watch and to test with, made of the Long Ebb's own models: the tug flies in along
-- a curve and turns its nose as it goes, a hornet comes out beside it and keeps station, the camera
-- cuts from far off to beside the tug and to behind it, a warden's hammer turns to face the tug,
-- and words come up, then it all fades to black. Played alone with
--   starspeed --data games/long_ebb --mods tests/fixtures/scene3d --scene3d flyby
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

  s.view(s.camera("hero"))
  local hornet = s.spawn({ id = "hornet", model = "ships:hornet", kind = "craft",
                           owner = "player", at = { -300, -1800, 120 } })
  hornet:follow({ of = tug, offset = { -900, -400, 150 } })
  hammer:face({ toward = tug, ticks = 280 })
  s.wait(210)

  s.view(s.camera("behind"))
  s.rect({ x = 0, y = 500, w = 960, h = 40, colour = 0, ticks = 140 })
  s.caption({ text = "Harbour, ahead", x = 480, y = 512, align = "centre", colour = 255,
              ticks = 140 })
  s.wait_for(tug)
  s.stop_sound(hum, 35)
  s.fade({ to = "black", ticks = 70 })
  s.wait(70)
end)
