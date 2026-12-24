-- 5. The bursts: 24 ships near the camera, and every second six blasts, twelve blows and four beams among them. The
-- engine draws at most 64 flashes and sparks of blows at a time, which this keeps full. 20 seconds.
local stage = require("scripts.stage")

local ahead, right = { -0.78, -0.62 }, { -0.62, 0.78 }
local function place(across, off, up)
  return { math.floor(right[1] * across + ahead[1] * off), math.floor(right[2] * across + ahead[2] * off), up }
end

starspeed.scene3d("bursts", { set = false, skip = "none", music = "keep", music_after = "keep" }, function(s)
  stage.heavens(s, { -760000, -740000, -330000 })
  local blue, red = {}, {}
  local function ship(list, model, across, off, up, heading, roll)
    local at = place(across, off, up)
    local body = s.spawn({ id = "ship_" .. (#blue + #red), model = model, kind = "ship", owner = "none", at = at,
                           turn = { heading, 0, roll } })
    body:move({ path = { at, place(across + 60, off - 70, up + 50), place(across - 50, off + 50, up - 40),
                         place(across + 80, off, up + 30) }, curve = "smooth", ticks = 1400 })
    body:turn({ to = { heading + 8, 4, -roll }, ticks = 1400, ease = "in_out" })
    list[#list + 1] = body
    return body
  end
  -- Four tugs with their drives lit, eight escorts about them, and twelve raiders that come from the right.
  for i = 0, 3 do
    ship(blue, "ships:tug", -1500 + i * 420, 1900 + i * 900, -330 + i * 190, 300 - i * 5, 6 - i * 4):glow(100)
  end
  for i = 0, 7 do
    ship(blue, "fleet.darts:dart", -950 + (i % 4) * 330, 900 + (i // 4) * 1150 + (i % 4) * 260,
         -260 + (i * 5 % 8) * 95, 22 - (i % 3) * 7, -14 + (i * 11 % 28))
  end
  for i = 0, 11 do
    ship(red, "fleet.talons:talon", 330 + (i % 4) * 330 + (i // 4) * 110, 1000 + (i // 4) * 900 + (i % 4) * 230,
         -330 + (i * 7 % 12) * 75, 218 + (i % 5) * 9, -18 + (i * 13 % 36))
  end
  stage.travel(s, "eye", { place(-260, -120, 120), place(220, 60, 40) }, { place(-120, 2200, 40), place(160, 2200, 60) },
               58, 1400)
  -- 12 beats a second, 70 ticks to the second: a blow in each, a blast in every second one, a beam in every third.
  local gone = 0
  for beat = 0, 239 do
    local us, them = blue, red
    if beat % 2 == 1 then us, them = red, blue end
    local from, to = us[s.random(#us) + 1], them[s.random(#them) + 1]
    local weapons = { "bolt", "missile", "beam", "ray" }
    s.hit({ body = to, from = from, weapon = weapons[beat % 4 + 1], result = (beat % 3 == 0) and "shield" or "hull",
            damage = 60, sound = false })
    if beat % 2 == 0 then
      s.blast({ at = place(s.random(2600) - 1300, 1100 + s.random(2600), s.random(1100) - 450),
                radius = 60 + s.random(6) * 50, sound = false })
    end
    if beat % 3 == 0 then s.beam({ from = from, to = to, ticks = 14 }) end
    local tick = (beat + 1) * 70 // 12
    if tick > gone then s.wait(tick - gone) end
    gone = tick
  end
end)
