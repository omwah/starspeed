-- The bridge of the Patient Hand: the ark's own room, where the Warden is met in person.
--
-- Its set file is rooms/bridge.json (made with its picture by tools/bridge_room.py). The Warden's conversation is the
-- one its calls have (dialog/warden.json), shown in the room; all else is a look and a line. The Warden walks its rounds
-- meanwhile, and stops for a pilot who comes to it, and two automatons work: a fitter at the closed panel, and a porter who
-- carries it a part and takes it away again. They say nothing. Nothing of the game leads here yet: it is opened alone with `starspeed --data games/long_ebb --room bridge --entry hatch`.
local ss = starspeed
local numbers = require("numbers")

local WARDEN = 5 -- the Warden's number among the species
-- Where the pilot stands to talk to the Warden at its desk. (The places here are the room's own measures', which
-- tools/bridge_room.py --check holds them to.)
local AT_DESK = { 744, 820 }

-- The places the Warden goes round between, the way it faces at each, and how long it may stay (ticks: so many, and up to
-- as many again).
local ROUNDS = {
  desk = { at = { 960, 768 }, face = "s", stay = 700 },
  window = { at = { 1095, 538 }, face = "n", stay = 500 },
  seed = { at = { 338, 829 }, face = "s", stay = 350 },
  hatch = { at = { 210, 722 }, face = "n", stay = 300 },
}
local PLACES = { "desk", "window", "seed", "hatch" }
-- How near the pilot comes before the Warden stops for them, and how far off they are gone again (units across the
-- picture, at a scale of 100 percent; the floor is seen low, so a unit down it counts for more).
local NEAR, GONE, DOWN = 330, 420, 2.5
-- How far from the Warden's feet the pilot stands to talk.
local TALKS_AT = 205
-- How long it takes to look about, as it does now and then where it stays.
local LOOK = 222
-- The ground each keeps about its feet, that neither walks through the other.
local GROUND = { 95, 32 }

-- The places the porter carries its part between, before the case the part is set down on at each.
local PORTER = {
  spares = { at = { 1137, 591 }, face = "e" },
  panel = { at = { 1567, 694 }, face = "e" },
}

-- The pilots the player chooses among, by the number of the choice, which mod.long-ebb.pilot keeps (none made: the
-- first). Each is a costume of sprites/, any of which walks the bridge as the others do.
local PILOTS = { "bridge_pilot_1", "bridge_pilot_2", "bridge_pilot_3" }

-- What is said at the things of the bridge, by the pilot where it is not the Warden's.
local LINES = {
  called = "Marrow. Up here, at the desk.",                               -- the Warden, as the pilot first comes in
  sent = "You have what I have. The hatch is behind you.",                -- the Warden, asked again before the first leg
  chart_first = "Seven suns under the glass, and forty marks round the rim. Every mark is lit.",
  chart = "Day %d of forty. %d left before the Ebb.",
  window = "Harbour's sun, low in the dust. The Ebb is out past it, and coming.",
  window_near = "There were stars at the edge of the dust. The Ebb has put them out.",
  seed = "Garden seed, sealed to last a hundred years. It is the last of it.",
  seats_left = "Seats for a watch of four, the belts buckled over nobody.",
  seats_right = "The ark's machines work standing. They leave the seats free.",
  bottle = "A little ship under full sail, in a bottle. She cannot move either.",
  painting = "Harbour, painted by somebody who knew it. They used up the red.",
  plants = "Dug up at Harbour, and potted in coolant tins. They lean toward the sun.",
  cargo = "Packed, strapped and numbered. The numbers run past what is here.",
  mending = "A pump, a lamp and a hinge, each waiting for one part.",
}

ss.room("bridge", { music = "music.talk.warden", music_after = "stop",
                    talks = { warden = { by = "warden", species = WARDEN } } }, function(r)
  local pilot, warden = r.player(), r.actor("warden")
  pilot:dress(PILOTS[ss.vars.get("mod.long-ebb.pilot")] or PILOTS[1])
  pilot:keep_ground(GROUND[1], GROUND[2])
  warden:keep_ground(GROUND[1], GROUND[2])

  local function day() return ss.vars.get("mod.long-ebb.day") end
  local function briefed() return ss.vars.get("species." .. WARDEN .. ".met") ~= 0 end

  -- The Warden's talk, the pilot moving a little now and then as its words are read and an answer is chosen: one of four
  -- movements, never the one just made, after a rest of no fixed length. The room's own numbers choose, so a replay moves
  -- the same. Each is a tag's name before its way, and the ticks its hands or head take.
  local MOVES = { { "talk_", 140 }, { "open_", 126 }, { "weigh_", 150 }, { "nod_", 96 } }
  local talks, talking = 0, false
  local function talk()
    talks, talking = talks + 1, true
    local this, last = talks, r.random(#MOVES)
    local function over() return not talking or talks ~= this end
    r.thread(function()
      while true do
        r.wait(240 + r.random(420))
        if over() then return end
        last = (last + 1 + r.random(#MOVES - 1)) % #MOVES
        local move = MOVES[last + 1]
        pilot:play(move[1] .. pilot:facing():gsub("^[ns](.)", "%1"))
        r.wait(move[2])
        if over() then return end
        pilot:face(pilot:facing())
      end
    end)
    r.talk("warden")
    talking = false
    pilot:face(pilot:facing())
  end

  local function look(id, words)
    local thing = r.object(id)
    function thing:on_click()
      -- (In a narrower box than the talk's, so the Warden's face stays in sight.)
      r.say({ by = pilot, text = type(words) == "function" and words() or words, box = "aside" })
    end
  end
  look("chart", function()
    if day() == 0 then return LINES.chart_first end
    return LINES.chart:format(day(), math.max(0, numbers.deadline - day()))
  end)
  look("window", function()
    return numbers.deadline - day() <= numbers.tide_warning_days and LINES.window_near or LINES.window
  end)
  look("seed", LINES.seed)
  look("seats_left", LINES.seats_left)
  look("seats_right", LINES.seats_right)
  for _, id in ipairs({ "bottle", "painting", "plants", "cargo", "mending" }) do look(id, LINES[id]) end

  -- ---- the Warden's rounds

  local held = false -- the pilot has been sent to the Warden, or talks to it

  -- How far the pilot is from the Warden over the floor, as it looks from here.
  local function apart()
    local px, py = pilot:at()
    local wx, wy = warden:at()
    return math.sqrt((px - wx) ^ 2 + ((py - wy) * DOWN) ^ 2)
  end
  local function face_pilot() warden:face(pilot:at()) end

  -- A little time goes by on the Warden's rounds: whether nothing stopped it. The pilot near, it stops, turns to them and
  -- stays so, turning as they move, until they have gone and a moment more.
  local function goes_on(ticks)
    r.wait(ticks)
    if not held and apart() > NEAR then return true end
    warden:stop()
    while held or apart() <= GONE do
      face_pilot()
      r.wait(4)
    end
    r.wait(50 + r.random(60))
    return false
  end

  local function rounds(here)
    while true do
      if here then
        local place = ROUNDS[here]
        local left = place.stay + r.random(place.stay)
        local looks = 150 + r.random(250) -- (when it next looks about, for LOOK ticks)
        warden:face(place.face)
        while left > 0 do
          if goes_on(5) then
            left, looks = left - 5, looks - 5
            if looks <= 0 and looks > -5 then warden:play("look_" .. place.face) end
            if looks <= -LOOK then
              looks = 250 + r.random(400)
              warden:face(place.face)
            end
          else
            looks = 150 + r.random(250)
            warden:face(place.face)
          end
        end
      end
      local last = here
      repeat here = PLACES[1 + r.random(#PLACES)] until here ~= last
      local to = ROUNDS[here].at
      repeat
        warden:walk_to(to[1], to[2], { wait = false })
        local kept_on = true
        while kept_on and warden:moving() do kept_on = goes_on(3) end
      until kept_on
    end
  end

  -- The Warden is come to: it stops where it is, the pilot walks up beside it, on the side they come from (at its desk, to
  -- the desk's corner), and they turn to each other.
  local function come_to_warden()
    held = true
    warden:stop()
    face_pilot()
    local px = pilot:at()
    local x, y = warden:at()
    local desk = ROUNDS.desk.at
    if x == desk[1] and y == desk[2] then
      pilot:walk_to(AT_DESK[1], AT_DESK[2])
    elseif apart() > TALKS_AT * 1.2 or apart() < TALKS_AT * 0.7 then
      local side = px < x and -1 or 1
      pilot:walk_to(x + side * TALKS_AT, y + 6)
    end
    face_pilot()
    pilot:face(x, y)
  end

  function warden:on_click()
    come_to_warden()
    if briefed() and day() == 0 then
      -- (Its usual talk greets a pilot who has been out and back.)
      r.say({ by = warden, text = LINES.sent })
    else
      talk()
    end
    held = false
  end

  -- ---- the automatons

  local part, porter, fitter = r.actor("part"), r.actor("porter"), r.actor("fitter")
  porter:keep_ground(GROUND[1], GROUND[2])
  fitter:keep_ground(GROUND[1], GROUND[2])
  local brought = false -- a part has just been set down before the fitter

  -- The fitter works on, looking round over its shoulder now and then, and at a part brought to it.
  r.thread(function()
    while true do
      fitter:play("work_nw")
      local left = 900 + r.random(900)
      while left > 0 and not brought do
        r.wait(5)
        left = left - 5
      end
      brought = false
      fitter:play("look_nw")
      fitter:wait_tag()
    end
  end)

  -- The porter takes the part up at one place, walks there with it and sets it down at the other. Where someone stands in
  -- its place it waits near by.
  local function carry(from, to)
    porter:face(from.face)
    porter:play("reach_" .. from.face)
    porter:wait_tag()
    part:hide()
    porter:play("lift_" .. from.face)
    porter:wait_tag()
    porter:dress("automaton_porter_loaded") -- (it stands and walks with the part in its hands)
    while not porter:walk_to(to.at[1], to.at[2]) do r.wait(70) end
    porter:face(to.face)
    porter:dress("automaton_porter")
    porter:play("set_" .. to.face)
    r.wait(40) -- (when its hands leave the part)
    part:place(to.at[1], to.at[2])
    part:show()
    porter:wait_tag()
  end
  r.thread(function()
    -- (A game loaded in the room has it begin again, with the part where it is fetched.)
    local spares, panel = PORTER.spares, PORTER.panel
    for _, one in ipairs({ porter, part }) do
      one:place(spares.at[1], spares.at[2])
      one:face(spares.face)
    end
    part:show()
    while true do
      r.wait(200 + r.random(300))
      carry(spares, panel)
      brought = true
      r.wait(400 + r.random(400))
      carry(panel, spares)
    end
  end)

  -- The first time aboard, the pilot walks from the hatch to the desk and is briefed. The act key ends the Warden's
  -- call and the walk with it.
  if r.entry() == "hatch" and not r.loaded() and not briefed() then
    pilot:walk_to(AT_DESK[1], AT_DESK[2], { wait = false })
    if r.say({ by = warden, text = LINES.called, ticks = 210 }) then
      pilot:place(AT_DESK[1], AT_DESK[2])
    end
    while pilot:moving() do r.wait(1) end
    pilot:face("e")
    face_pilot()
    talk()
    r.thread(function() rounds("desk") end)
  elseif r.loaded() then
    r.thread(function() rounds(nil) end)
  else
    -- (On any other visit it is found somewhere on them, away from the hatch the pilot comes in by.)
    local here = PLACES[1 + r.random(#PLACES - 1)]
    warden:place(ROUNDS[here].at[1], ROUNDS[here].at[2])
    r.thread(function() rounds(here) end)
  end
end)
