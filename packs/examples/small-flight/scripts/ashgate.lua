-- A 3D scene with a choice: the courier comes out of the drive at Ashgate, the wardens' post, and a warden on
-- patrol there hails it. Its set (the courier, the warden, the post's buoy, two cameras and the courier's cockpit) is
-- scenes/3d/ashgate_hail.json; what happens, and when, is written here. The main script takes it with
-- `require("scripts.ashgate")`.
--
-- It is placed at the moment the courier comes out of the drive at Ashgate, in place of the cockpit's own showing of
-- it, once a game. The warden asks the courier's business: the first answer (the default, which Escape takes) is
-- fuel and scrap; the second puts the courier through to the post, whose talk opens as the scene ends; the third,
-- offered only once the courier has won a fight, reports the raiders. The answer is kept in the game's variable
-- `mod.small-flight.ashgate_hail`. Play it alone with
--   starspeed --data packs/examples/small-flight --scene3d ashgate_hail --args '{"system": 2}'
local ss = starspeed

local ASHGATE = 2 -- Ashgate's place in clusters/1.json, from 0, as the events give a system

-- Keeps the answer taken in the game's variables, where a game is being played (a scene played alone has none).
local function keep(answer)
  if ss.game.playing() then ss.vars.set("ashgate_hail", answer) end
end

-- Whether the courier has won a fight in this game (scripts/raiders.lua counts them).
local function has_won_a_fight()
  return ss.game.playing() and ss.vars.get("mod.small-flight.fights_won") > 0
end

ss.scene3d("ashgate_hail", {
  skip = "escape",
  -- (Skipped, the scene is as if the default had been taken.)
  on_skip = function() keep(1) end,
  -- (The walk plays it at Ashgate only: its words name the wardens' post.)
  walk_args = { { system = ASHGATE } },
}, function(s, args)
  local courier, warden, buoy = s.body("courier"), s.body("warden"), s.body("buoy")
  local width = s.space()

  -- Out of the drive, seen from behind the courier: the stars' rush falls away as it slows.
  s.view(s.camera("behind"))
  s.drive(100, { along = courier })
  s.drive(0, { ticks = 105, ease = "out" })
  if ss.has_sound("effect.cockpit.drive_slowing") then s.sound("effect.cockpit.drive_slowing") end
  courier:move({ to = { 0, -4700, 0 }, ticks = 210, ease = "out" })
  -- (Its drive leaves a wake of sparks, as content/model_looks.json has it.)
  courier:glow(100)
  buoy:spin({ dps = { 20, 0, 0 } })
  s.caption({ text = (ss.system_name(args.system or ASHGATE) or "Ashgate"):upper(), x = width // 2, y = 24,
              align = "centre", ticks = 175 })
  s.wait(140)
  courier:glow(20)

  -- The warden turns to the courier, the two of them in the picture.
  s.view(s.camera("both"), { blend = 35 })
  warden:face({ toward = courier, ticks = 105 })
  -- A valve of the warden's blows off as it turns.
  warden:emit("valve", 100)
  s.wait_for(courier)
  courier:glow(0)
  warden:emit("valve", 0)

  -- Out of the courier's cockpit, the warden marked as the target, the hail.
  local seat = s.cockpit("seat")
  s.readings(seat, { speed = 0, target = warden, message = "HAILED BY THE WARDENS" })
  s.view(seat)
  local answer = s.choice({
    name = "business",
    speaker = "WARDEN",
    words = "Wardens' post, Ashgate. Courier, state your business.",
    answers = { "Fuel, and scrap to sell.",
                "Put me through to the post.",
                { text = "Raiders on the lane. We broke them.", shown = has_won_a_fight() } },
    default = 1,
  })
  keep(answer)

  local reply
  if answer == 1 then
    reply = "Berth two. Keep your lance cold inside the post."
  elseif answer == 2 then
    reply = "Putting you through to Warden Oss."
    -- (A request: the talk opens once the scene has ended, at the system the ship is at.)
    ss.talk.open(3)
  else
    reply = "Then the lane owes you. It is logged."
  end
  s.say({ speaker = "WARDEN", text = reply, key = true, ticks = 280 })
  s.fade({ to = "black", ticks = 35 })
  s.wait(35)
end)

-- Placed as the courier comes out of the drive at Ashgate, in place of the cockpit's showing it (`replaceable`: a
-- cockpit where no fight may come). Once a game: `once` is left at its default.
ss.on("drive_exit", function(e)
  if e.system == ASHGATE and e.replaceable then
    ss.play_scene3d("ashgate_hail", { system = e.system }, { place = "instead" })
  end
end)
