-- Small Trade's script: the lamp wheel, a wager machine in the back room of Pell's stall at Quay,
-- and Pell's store room behind it, where Dobb the keeper trades.
-- The wheel's room is rooms/lamp_wheel.json (the backdrop, the wheel's sprite in its four states, the
-- door and the plate of its rules); Pell's talk enters it with the action room:lamp_wheel, and leaving it
-- (the door, or Escape) goes back to the talk. The way at its right edge is an exit (the set file's
-- "exit"): it goes on to the store room, rooms/store_room.json, by its entry "hall"; the store room's
-- doorway goes back to the lamp hall by its entry "store", and Escape there goes back to the talk too.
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

-- Pell's store room: Dobb, the keeper (an actor of the set file, behind the counter), trades the quay's
-- goods. Acting on him walks the captain to the counter; he asks, and the trade page opens over the room
-- (r.trade): as it closes he is told how many deals were made (his on_trade), and the thread goes on with
-- the same count. The room's own variable "visits" (the game's room.store_room.visits, saved with it)
-- counts the visits; the ledger on the counter tells it. The game may be saved here (rules/saving.json
-- names a room inside the page of a system): a load enters the room again as it stood, and its function
-- runs again with r.loaded() true.
ss.room("store_room", function(r, args)
  local keeper, ledger, shelves = r.actor("keeper"), r.object("ledger"), r.object("shelves")
  local captain = r.player()
  if ss.game.playing() and not r.loaded() then
    r.set_var("visits", r.var("visits") + 1)
  end

  function keeper:on_click()
    captain:walk_to(500, 316)
    captain:face("n")
    local again = ss.game.playing() and r.var("visits") > 1
    r.say({ by = keeper, text = again and "Back again? Goods for the quay, then."
                                      or "Dobb keeps Pell's stores. Goods for the quay?" })
    local asked = r.choice({ by = keeper, words = "Trade?", default = 2,
                             answers = { "Show me the goods.", "Not now." } })
    if asked == 1 then
      local deals = r.trade({ species = 2, by = keeper })
      r.say({ by = keeper, text = deals > 0 and "Pleasure doing business." or "Nothing today, then." })
    end
  end

  -- As the trade page opens Dobb turns to his shelves; as it closes after a deal he goes along the
  -- counter to put the goods away (a walk that does not wait: on_trade is a plain call), else he turns
  -- back to the captain.
  function keeper:on_trade(what, deals)
    if what == "open" then
      keeper:face("n")
    elseif deals > 0 then
      keeper:walk_to(420, 290, { wait = false })
    else
      keeper:face("s")
    end
  end

  function ledger:on_click()
    local visits = ss.game.playing() and r.var("visits") or 0
    r.caption({ text = ("Dobb's ledger: the captain has come by %d %s."):format(
                  visits, visits == 1 and "time" or "times"),
                x = 320, y = 322, align = "centre", ticks = 280 })
  end

  function shelves:on_click()
    r.say({ by = captain, text = "Crates, tea, lamp oil and wire: the goods of the quay." })
  end
end)

-- The order book, a page of controls opened over the star chart: scripts/order_book.lua.
require("scripts.order_book")
