-- The bridge of the Patient Hand: the ark's own room, where the Warden is met in person.
--
-- Its set file is rooms/bridge.json (made with its picture by tools/bridge_room.py). The Warden's conversation is the
-- one its calls have (dialog/warden.json), shown in the room; all else is a look and a line. Nothing of the game leads
-- here yet: it is opened alone with `starspeed --data games/long_ebb --room bridge --entry hatch`.
local ss = starspeed
local numbers = require("numbers")

local WARDEN = 5 -- the Warden's number among the species
-- Where the pilot stands to talk to the Warden: the Warden's `walk_to` in the set file, which a script cannot read
-- (tools/bridge_room.py --check holds the two to be the same).
local AT_DESK = { 744, 820 }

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
}

ss.room("bridge", { music = "music.talk.warden", music_after = "stop",
                    talks = { warden = { by = "warden", species = WARDEN } } }, function(r)
  local pilot, warden = r.player(), r.object("warden")
  pilot:dress(PILOTS[ss.vars.get("mod.long-ebb.pilot")] or PILOTS[1])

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

  function warden:on_click()
    if briefed() and day() == 0 then
      -- (Its usual talk greets a pilot who has been out and back.)
      r.say({ by = warden, text = LINES.sent })
    else
      talk()
    end
  end

  -- The first time aboard, the pilot walks from the hatch to the desk and is briefed. The act key ends the Warden's
  -- call and the walk with it.
  if r.entry() == "hatch" and not r.loaded() and not briefed() then
    pilot:walk_to(AT_DESK[1], AT_DESK[2], { wait = false })
    if r.say({ by = warden, text = LINES.called, ticks = 210 }) then
      pilot:place(AT_DESK[1], AT_DESK[2])
    end
    while pilot:moving() do r.wait(1) end
    pilot:face("e")
    talk()
  end
end)
