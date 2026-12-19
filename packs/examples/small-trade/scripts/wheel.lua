-- Small Trade's one script: the lamp wheel, a wager machine in the back room of Pell's stall at Quay.
-- Its room is rooms/lamp_wheel.json (the backdrop, the wheel's sprite in its four states, the door and
-- the plate of its rules); Pell's talk enters it with the action room:lamp_wheel, and leaving it (the
-- door, or Escape) goes back to the talk.
--
-- A pull costs a token and three lamps pay three: the player starts with five. The game keeps the pulls
-- and the wins in its variables mod.small-trade.wheel_pulls and mod.small-trade.wheel_wins, saved with
-- it, and works the tokens out from them. A pull is settled, and kept, before the reels are shown
-- turning, so that leaving the room in the middle of a spin changes nothing. The wheel's numbers are
-- the room's own (r.random): the same in a replay, and others each time the room is entered. The
-- wheel says how each pull came out (r.say) and offers another (r.choice).
--
-- The captain, the player's actor (the set file's "actors"), walks the floor of the room: a click on
-- the floor walks there, and a click on the wheel or the window walks to the place the set file gives
-- them (their walk_to) before their on_click runs, so the wheel is pulled with the captain at its lever.
local ss = starspeed

local PULLS, WINS = "mod.small-trade.wheel_pulls", "mod.small-trade.wheel_wins"
local START, PAYS = 5, 3

local function count(name)
  return ss.game.playing() and ss.vars.get(name) or 0
end

local function tokens()
  return START - count(PULLS) + PAYS * count(WINS)
end

ss.room("lamp_wheel", function(r, args)
  local wheel, rules, door = r.object("wheel"), r.object("rules"), r.object("door")
  local shown, said -- the captions of the tokens left and of what was last said

  local function show_tokens(left)
    if shown then r.clear(shown) end
    shown = r.caption({ text = ("Tokens: %d"):format(left), x = 628, y = 8, align = "right" })
  end
  local function say(text)
    if said then r.clear(said) end
    said = r.caption({ text = text, x = 320, y = 322, align = "centre", ticks = 280 })
  end
  show_tokens(tokens())

  function wheel:on_click()
    if tokens() <= 0 then
      r.say({ by = self, text = "The wheel is dark: you have no tokens left." })
      return
    end
    repeat
      local win = r.random(100) < 30
      if ss.game.playing() then
        ss.vars.add("wheel_pulls", 1)
        if win then ss.vars.add("wheel_wins", 1) end
      end
      show_tokens(tokens() - (win and PAYS or 0))
      r.sound("effect.ui.confirm")
      self:set_state("spin")
      r.wait(105)
      self:set_state(win and "win" or "lose")
      show_tokens(tokens())
      -- The wheel says how the pull came out, over itself, until its words have had their time or
      -- the player skips them (a click, Return, Space or a pad's South).
      r.say({ by = self, text = win and "Three lamps! The wheel pays three tokens." or "No match. The wheel keeps the token." })
      if self:state() ~= "idle" then self:wait_tag() end -- until its lights are done
      -- Then it offers another pull in the strip at the bottom of the room, while there are
      -- tokens left: the second answer, the one chosen as it comes up, leaves it be (Escape
      -- leaves the room, as at any time).
      local again = tokens() > 0 and r.choice({
        name = "again", by = self, words = "Another pull?",
        answers = { "Pull again.", "Leave the wheel be." }, default = 2,
      }) == 1
    until not again
  end

  function wheel:on_frame(name)
    if name == "chime" then r.sound("effect.trade.deal") end
  end

  function rules:on_click()
    say(("A token a pull; three lamps pay %d. Pell gives you %d to start."):format(PAYS, START))
  end

  function door:on_click()
    r.leave()
  end

  -- The window: the captain, come to it and looking out (its walk_to and facing), turns back to the room
  -- and says what is out there.
  local window, captain = r.object("window"), r.player()
  function window:on_click()
    r.wait(35)
    captain:face("s")
    r.say({ by = captain, text = "Lamps along the quay, and the dark past them." })
  end
end)
