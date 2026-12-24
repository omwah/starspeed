-- The ladder: about 2,000, 10,000, 50,000, 200,000 and 800,000 triangles, each as one detailed ship and as many plain
-- ones of 500, before the same camera on the same way. Nothing else is shown but the engine's own stars. 10 seconds.
local stage = require("scripts.stage")

local steps = { { "2k", 4 }, { "10k", 20 }, { "50k", 100 }, { "200k", 400 }, { "800k", 1600 } }

local function eye(s)
  s.sky({ stars = true, dust = false })
  stage.travel(s, "eye", { { 31000, 27000, 11000 }, { 33000, 9000, 7000 }, { 30000, -7000, 6000 } },
               { { 0, 2200, 0 }, { 0, 1400, 0 }, { 0, -900, 0 } }, 56, 700)
  s.wait(700)
end

local options = { set = false, skip = "none", music = "keep", music_after = "keep" }

for _, step in ipairs(steps) do
  local name, many = step[1], step[2]

  starspeed.scene3d("ladder_one_" .. name, options, function(s)
    s.spawn({ id = "ark", model = "fleet.ladder:one_" .. name, kind = "shot", at = { 0, 0, 0 } })
    eye(s)
  end)

  -- The ships fill the same long space as the ark, the smaller the more there are, so that about as much of the
  -- picture is covered. Each has its place on a spiral that widens in the middle, a little out of line.
  starspeed.scene3d("ladder_many_" .. name, options, function(s)
    local size = 14800 / math.sqrt(many / 4)         -- A ship's length.
    local long = 17000 - size * 0.35
    for i = 0, many - 1 do
      local k = (i + 0.5) / many
      local along = (2 * k - 1)
      local turn = i * 2.399963
      local wide = 8200 * math.sqrt(1 - along * along * 0.75) * math.sqrt(((i * 0.618034) % 1) * 0.9 + 0.1)
      s.spawn({ id = "ship_" .. i, model = "fleet.ladder:many_" .. name, kind = "shot",
                at = { math.floor(wide * math.cos(turn)), math.floor(along * long),
                       math.floor(wide * 0.75 * math.sin(turn)) },
                turn = { s.random(15) - 7, s.random(9) - 4, s.random(41) - 20 } })
    end
    eye(s)
  end)
end
