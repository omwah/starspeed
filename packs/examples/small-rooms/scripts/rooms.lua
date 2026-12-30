-- Small Rooms' one script: Hollin's quay, Maren's chandlery on it and the workshop behind that, three rooms
-- (rooms/quay.json, rooms/chandlery.json and rooms/workshop.json, made from the Tiled maps rooms/*.tmj).
--
-- A new game starts on the quay (rules/new_game.json), by its entry "boat". Nothing lies under the rooms: Escape opens
-- the Pause menu, and the game is saved and loaded in whichever room the player is in (rules/saving.json).
--
-- The story of the evening: Maren's tide clock has stopped, and its winding key is lost in the workshop. The
-- key is on the workshop's pegboard; taking it is kept in mod.small-rooms.key, winding the clock in
-- mod.small-rooms.wound (the game's variables, saved with it, which Maren's graph reads). Each is settled as
-- the player acts, before it is shown, so leaving in the middle changes nothing.
local ss = starspeed

local KEY, WOUND = "mod.small-rooms.key", "mod.small-rooms.wound"

local function get(name)
  return ss.game.playing() and ss.vars.get(name) or 0
end

-- The ways between the rooms are exits of their set files (no handler of the script's runs for them); the event
-- room_clicked, told of every object acted on, lets the script knock a door's sound for each.
local DOORS = { shop_door = true, front_door = true, curtain = true, doorway = true }
ss.on("room_clicked", function(e)
  if DOORS[e.object] then ss.sound("effect.room.door") end
end)

-- The quay, where a new game starts: the chandlery's door is the way on, and the rest is there to be looked at.
ss.room("quay", function(r, args)
  local captain = r.player()

  if not r.loaded() and r.entry() == "boat" then
    r.say_background({ by = captain, text = "Hollin, and the chandler's lamp is still lit." })
  end

  local SEEN = {
    window = "Lamps, coils of rope, and somebody at the counter.",
    sign = "A ship on a blue board: the chandler's.",
    tower = "The old harbour tower. Nobody has lit it yet.",
    boat = "Made fast. She will keep until morning.",
    ship = "A merchantman, unloaded today and riding high.",
    cart = "Stores for the chandlery, by the chalk marks.",
    landing = "Casks and crates, still damp from the crossing.",
  }
  for id, words in pairs(SEEN) do
    r.object(id).on_click = function() r.say({ by = captain, text = words }) end
  end
end)

-- The chandlery. Maren (an object of the set file, a sprite in several states) talks with her conversation shown in
-- the room (r.talk): its words over her, its lines in the strip. Her graph's actions change the room
-- (room_state:): "Show me your stock." sets the room's variable trade, which this script reads as the talk ends
-- and opens the trade page over the room (r.trade); she turns to her shelves while it is open (on_trade).
ss.room("chandlery", { talks = { maren = { by = "maren", species = 3 } } }, function(r, args)
  local clock, maren, bell = r.object("clock"), r.object("maren"), r.object("bell")
  local barrels, window, bottle = r.object("barrels"), r.object("window"), r.object("bottle")
  local captain = r.player()

  if not r.loaded() then
    -- (A load brings the room back as it was saved: its objects' states are kept, and nothing is counted.)
    clock:set_state(get(WOUND) >= 1 and "running" or "stopped")
    if ss.game.playing() then r.set_var("visits", r.var("visits") + 1) end
    if r.entry() == "street" then
      -- (Set above the names of what stands along the wall, which the pointer may bring up while she speaks.)
      r.say_background({ by = maren, box = { x = 960, y = 124 }, text = r.var("visits") > 1 and "Back again? Shut the door, love."
                                                                 or "Come in out of the wind!" })
    end
  end

  function maren:on_click()
    r.talk("maren")
    if r.var("trade") == 1 then
      r.set_var("trade", 0)
      local deals = r.trade({ species = 3, by = maren })
      r.say({ by = maren, text = deals > 0 and "Good doing business. Mind the step."
                                            or "Nothing caught your eye? Another time." })
    end
  end

  function maren:on_trade(what, deals)
    if what == "open" then
      maren:set_state("shelf")
    else
      maren:set_state(deals > 0 and "back_nod" or "back")     -- (she turns round again, and nods after a deal)
    end
  end

  function maren:on_frame(name)
    if name == "pleased" then r.sound("effect.ui.confirm") end
  end

  function clock:on_click()
    if get(WOUND) >= 1 then
      r.say({ by = captain, text = "Its hand creeps toward high water." })
    elseif get(KEY) == 0 then
      r.say({ by = captain, text = "Stopped at low water. It wants winding, and I have no key." })
    else
      ss.vars.set("wound", 1)
      r.sound("effect.room.wind")
      self:set_state("winding")       -- twice round, then "running" (the state's next)
      self:wait_tag()
      self:set_state("chime")
      r.say({ by = maren, text = "Oh, listen to her! Come and talk to me, courier." })
    end
  end

  function clock:on_frame(name)
    if name == "chime" then r.sound("effect.room.chime") end
  end

  function bell:on_click()
    r.sound("effect.room.chime")
    maren:set_state("shelf")          -- she turns to her shelves, then "reach" (the state's next)
    r.wait(330)
    maren:set_state("back_nod")
    maren:wait_tag()                  -- round again,
    maren:wait_tag()                  -- and a nod
    r.say({ by = maren, text = "I'm right here, love. No need to ring." })
  end

  -- A choice of the room's own (r.choice): its answer is told to every script as room_choice.
  function barrels:on_click()
    local sniff = r.choice({ name = "tar", by = captain, words = "Pine tar, by the smell.",
                             answers = { "Open a lid.", "Leave them be." }, default = 2 })
    if sniff == 1 then
      r.say({ by = captain, text = "Black as the harbour, and it smells of a whole forest." })
    end
  end

  function window:on_click()
    captain:face("s")
    r.say({ by = captain, text = "The last of the sun on the swell, and two ships at their moorings." })
  end

  function bottle:on_click()
    r.say({ by = maren, text = "My father's. He swore he sailed her in there himself." })
  end
end)

-- The workshop. The key hangs on the pegboard until it is taken; the signal lantern's shutter is chosen in a strip
-- and kept in the room's variable shutter; the stove's fire flickers by a thread that blocks nothing. The light of
-- both falls on whoever stands near (the set file's lamps), and follows what the pictures of them show.
ss.room("workshop", function(r, args)
  local key, lantern, fire = r.object("key"), r.object("lantern"), r.object("fire")
  local pegboard, stove, bench, high_window = r.object("pegboard"), r.object("stove"), r.object("bench"),
                                              r.object("high_window")
  local captain = r.player()
  local SHUTTERS = { "red", "green", "white", "dark" }

  -- The lamps signal_red, signal_green and signal_white: the one of the open shutter burns, and none when it is closed.
  local function light_signal()
    for i, colour in ipairs(SHUTTERS) do
      if colour ~= "dark" then r.lamp("signal_" .. colour, r.var("shutter") == i and 100 or 0) end
    end
  end

  -- The fire lights less while it is low.
  local function light_stove()
    r.lamp("stove", fire:state() == "low" and 60 or 100)
  end

  if get(KEY) >= 1 then key:hide() end
  if not r.loaded() then lantern:set_state(SHUTTERS[r.var("shutter")] or "dark") end
  -- (How the lamps burn is not saved: it is set each time the room is entered, and as a game is loaded.)
  light_signal()
  light_stove()

  r.thread(function()
    while true do
      r.wait(50 + r.random(120))
      fire:set_state(fire:state() == "low" and "high" or "low")
      light_stove()
    end
  end)

  function key:on_click()
    ss.vars.set("key", 1)
    self:hide()
    r.sound("effect.ui.confirm")
    r.say({ by = captain, text = "The clock's winding key, hung on a peg and forgotten." })
  end

  function pegboard:on_click()
    r.say({ by = captain, text = get(KEY) >= 1 and "Hammer, saw, spanner, a coil of line."
                                               or "Hammer, saw, spanner... and a brass key." })
  end

  function lantern:on_click()
    local shutter = r.choice({ name = "shutter", by = captain, words = "Which shutter?", default = 4,
                               answers = { "Red.", "Green.", "White.", "Close it." } })
    r.set_var("shutter", shutter)
    r.sound("effect.room.shutter")
    lantern:set_state(SHUTTERS[shutter])
    light_signal()
  end

  function stove:on_click()
    r.say({ by = captain, text = "Warm. Maren keeps it in all night for the glue pot." })
  end

  function bench:on_click()
    r.say({ by = captain, text = "Shavings, a vice, and a half-made block for a sheet." })
  end

  function high_window:on_click()
    r.caption({ text = "Dusk over Hollin, through a pane the size of a book.", x = 640, y = 40,
                align = "centre", ticks = 210 })
  end
end)
