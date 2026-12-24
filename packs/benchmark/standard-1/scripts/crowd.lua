-- 2. The crowd: 96 ships of three kinds, each a body of its own that weaves on its way, two lines that pass each other
-- before the world with four shots and two blasts a second between them. The camera turns slowly. 20 seconds.
local stage = require("scripts.stage")

-- The camera looks along `ahead`; a place is given as so far to its right, so far off and so far up.
local ahead, right = { -0.78, -0.62 }, { -0.62, 0.78 }
local function place(across, off, up)
  return { math.floor(right[1] * across + ahead[1] * off), math.floor(right[2] * across + ahead[2] * off), up }
end

starspeed.scene3d("crowd", { set = false, skip = "none", music = "keep", music_after = "keep" }, function(s)
  stage.heavens(s, { -760000, -740000, -330000 })
  local line, others = {}, {}

  -- One ship on its way: a smooth path of four places, `way` to the right or to the left, with a weave of its own.
  local function ship(list, model, across, off, up, way, heading, weave)
    local path = {}
    local a, b = s.random(weave * 2 + 1) - weave, s.random(weave * 2 + 1) - weave
    for i = 0, 3 do
      local k = (i % 2 == 0) and 1 or -1
      path[i + 1] = place(across + way * i, off + a * k, up + b * k // 2)
    end
    local body = s.spawn({ id = "ship_" .. (#line + #others), model = "fleet.crowd:" .. model, kind = "ship",
                           at = path[1], turn = { heading, s.random(7) - 3, s.random(21) - 10 } })
    body:move({ path = path, curve = "smooth", ticks = 1400 })
    body:turn({ to = { heading + s.random(9) - 4, s.random(9) - 4, s.random(31) - 15 }, ticks = 1400, ease = "in_out" })
    list[#list + 1] = body
  end

  -- The heavy line: six files of four hammers, that go to the left.
  for file = 0, 5 do
    for rank = 0, 3 do
      ship(line, "hammer", 7600 - file * 2600 + rank * 500, 7600 + rank * 2700 + (file % 2) * 700,
           -1500 + rank * 640 - (file % 2) * 260, -900, 196, 60)
    end
  end
  -- Kites over them, in six wedges of six, and skiffs in the foreground, in twelve threes, that go to the right.
  for wedge = 0, 5 do
    local across, off, up = -5200 + wedge * 1900, 4300 + (wedge * 37 % 5) * 900, 420 + (wedge * 23 % 4) * 360
    for i = 0, 5 do
      local side = (i % 2 == 0) and 1 or -1
      ship(others, "kite", across - ((i + 1) // 2) * 520, off + side * ((i + 1) // 2) * 560, up + (i % 3) * 90, 700, -6, 90)
    end
  end
  for group = 0, 11 do
    local across, off, up = -3900 + (group % 6) * 1350, 2100 + (group // 6) * 2100 + (group % 3) * 420,
                            -620 + (group * 29 % 5) * 250
    for i = 0, 2 do
      ship(others, "skiff", across - i * 330, off + ((i == 1) and 380 or (i == 2) and -300 or 0), up + i * 70, 1000, -10, 120)
    end
  end

  stage.travel(s, "eye", { place(-900, -500, 500), place(700, 200, 250) }, { place(-1500, 8000, 0), place(1700, 8000, 100) },
               56, 1400)
  for beat = 0, 79 do                               -- A quarter of a second each, 17 or 18 ticks.
    local from, to = line, others
    if beat % 2 == 1 then from, to = others, line end
    local a, b = from[s.random(#from) + 1], to[s.random(#to) + 1]
    s.shoot({ from = a, to = b, speed = 9000, model = (beat % 2 == 1) and "ships:own_bolt" or "ships:foe_bolt",
              weapon = "bolt", result = (beat % 3 == 0) and "shield" or "hull", sound = false })
    if beat % 2 == 0 then
      s.blast({ at = place(s.random(9000) - 4500, 3400 + s.random(5200), s.random(2600) - 1000),
                radius = 160 + s.random(5) * 90, sound = false })
    end
    s.wait(beat % 2 == 0 and 17 or 18)
  end
end)
