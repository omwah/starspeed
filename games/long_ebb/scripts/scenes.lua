-- The Long Ebb's own 3D scenes (their sets are scenes/3d/<name>.json), and the moments of a game they are played at.
-- Each is played once where it says so, and Escape skips any of them. They use the game's own models, sounds and
-- star systems, and put no words up.
--
-- The ark herself changes as each loan is brought home to her, in any order: what is shown of her (her model, the
-- picture of Harbour's page, her bridge) is by `mod.long-ebb.ark_look` and content/stand_ins.json (see below).
--
--   ark_at_harbour      a new game, before the Warden's first talk: the Patient Hand before her gold sun, and the
--                       Marrow coming down her right side to the airlock on her flank
--   first_departure     the first time the tug sets out from Harbour: it backs off the airlock and turns out, the
--                       ark behind it, then the view from its wheelhouse as the drive begins
--   first_sight         the first time the tug comes to each of the other six systems: the tug in the drive's rush,
--                       the place ahead as the rush falls away, then the wheelhouse
--   home_with_loan      the tug comes home to Harbour with a tide chart, a keel weld or a wake line aboard that it
--                       has not come home with before: out of the drive, in past the ark, to the airlock
--   leaving_the_shoal   before the Fair wind and the Cast off endings: the ark, her sails spread, goes from Harbour;
--                       for Fair wind the Marrow beside her and, last, the world she was bound for; for Cast off
--                       nobody by
--
-- Watched alone: starspeed --data games/long_ebb --scene3d <name> (first_sight with --args '{"system": 3}', and
-- '{"system": 3, "replaced": true}' for its arrival in a cockpit where no fight may come; leaving_the_shoal with
-- '{"outcome": "cast_off"}' for Cast off).
local ss = starspeed

local harbour = 0
-- The loans the ark needs, by the item that is each.
local loans = { "tide_chart", "keel_weld", "wake_line" }

local scene = { skip = "escape", music = "keep", music_after = "keep" }

local function options(more)
  local out = {}
  for key, value in pairs(scene) do out[key] = value end
  for key, value in pairs(more or {}) do out[key] = value end
  return out
end

-- A hidden body at `of`'s middle facing the system's sun (from its first tick on), for places measured from it: a
-- place behind it has the sun beyond `of`.
local function facing_the_sun(s, id, of)
  local sun = s.spawn({ id = id .. "_sun", model = "ships:tug", shown = false,
                        at = { toward = "sys.sun", distance = 4000000 } })
  local body = s.spawn({ id = id, model = "ships:tug", shown = false, at = { of = of, at = { 0, 0, 0 } } })
  body:face({ toward = sun, ticks = 1 })
  return body
end

-- A camera on a hidden body put at `place`, looking at `look`: a camera may stand further off than a set's cameras.
local function camera_at(s, id, place, look, fov)
  local rig = s.spawn({ id = id .. "_rig", model = "ships:tug", shown = false, at = place })
  return s.new_camera({ id = id, of = rig, at = { 0, 0, 0 }, look = look, fov = fov }), rig
end

-- 1. The ark at Harbour.
ss.scene3d("ark_at_harbour", options(), function(s)
  local tug = s.body("tug")
  s.fade({ to = "black", ticks = 70, out = false })
  -- The Marrow is on its way in from the first tick to the last: one move in a straight line up her right
  -- side from 30,000 units astern of the airlock and 18,000 off it to the airlock, nose to her bow as she docks (her crew door, in her left
  -- side, to the airlock), slowing all the
  -- way (`out`: 50 units a tick at first, 30 at the cut to her flank, 12 at the cut to the airlock, none as it
  -- docks), so that nothing jumps or changes pace at the cuts. It is 12,100 units off at the cut to her flank
  -- and 1,900 at the cut to the airlock. (Its line starts well out from her, to pass outside every box of her
  -- drive block and her ring.)
  tug:glow(40)
  tug:move({ to = { dock = "sys.second.dock", turn = "dock" }, ticks = 1190, ease = "out" })
  -- Three shots. She lies with her bow toward her sun and her world, so the first is from off her right quarter: all
  -- of her on the left, her length running to the sun past her bow, the world on the right, and the Marrow coming in
  -- below, between the two. The camera comes in slowly and the three keep their places. Then her right flank whole,
  -- the Marrow passing up it, and last the airlock from astern, the sun over her bow and the world beyond as it docks.
  local ahead = s.spawn({ id = "ahead", model = "ships:tug", shown = false,
                          at = { of = "sys.second", at = { 8300, 20000, 700 } } })
  local push, rig = camera_at(s, "push", { of = "sys.second", at = { 23000, -47000, 1000 } }, ahead, 62)
  rig:move({ to = { of = "sys.second", at = { 21000, -41000, 1500 } }, ticks = 490, ease = "in_out" })
  s.view(push)
  s.wait(490)
  s.view(s.camera("flank"))
  s.sound("effect.cockpit.ship_hum")
  s.wait(420)
  s.view(s.camera("airlock"))
  tug:glow(10)
  s.wait(210)
  tug:glow(0)
  s.fade({ to = "black", ticks = 70 })
  s.wait(70)
end)

-- 2. The first departure from Harbour (`args.to`, the system the journey is for, names the compass's mark).
ss.scene3d("first_departure", options(), function(s, args)
  local tug = s.body("tug")
  s.view(s.camera("airlock"))
  s.sound("effect.cockpit.ship_engines_start")
  tug:glow(20)
  s.wait(35)
  -- Off the airlock, then turned out, away from her.
  tug:move({ to = { dock = "sys.second.dock", offset = { 2400, 0, 500 } }, ticks = 210, ease = "in_out" })
  s.wait(210)
  local out = s.spawn({ id = "out", model = "ships:tug", shown = false,
                        at = { of = "sys.second", at = { 90000, 30000, 12000 } } })
  tug:face({ toward = out, ticks = 105 })
  s.wait(70)
  s.view(s.camera("behind"))
  s.wait(35)
  tug:glow(100)
  s.sound("effect.cockpit.pass_by")
  tug:move({ to = { of = out, at = { 0, 0, 0 } }, ticks = 840, ease = "in", nose = true })
  s.wait(210)
  local seat = s.cockpit("seat")
  local name = type(args.to) == "number" and ss.system_name(args.to) or nil
  s.readings(seat, { speed = 40, throttle = 166,
                     compass = name and { bearing = 0, elevation = 0, name = name, in_sight = true } or false })
  s.view(seat)
  s.wait(105)
end)

-- 3. The first sight of a system (`args.system`). With `args.replaced` the game shows nothing of the tug coming
-- out (it stands in its cockpit as the scene ends), so the scene shows it all; without, the cockpit shows the rush
-- falling away after the scene, so the scene ends in the rush.
ss.scene3d("first_sight", options({ walk_args = { {}, { replaced = true } } }), function(s, args)
  local tug = s.body("tug")
  local hum = s.sound("effect.drive.loop")
  s.view(s.camera("rush"))
  s.drive(100, { along = tug })
  tug:glow(100)
  s.wait(175)
  s.view(s.camera("ahead"))
  if args.replaced then
    s.stop_sound(hum, 10)
    s.sound("effect.cockpit.drive_slowing")
    s.drive(0, { ticks = 105, ease = "out" })
    tug:move({ to = { 0, 0, 0 }, ticks = 245, ease = "out" })
    s.wait(105)
    tug:glow(20)
    s.wait(140)
    tug:glow(0)
    s.wait(35)
  else
    s.wait(175)
  end
  -- The wheelhouse as the cockpit is then: standing, the throttle at nothing; or still in the rush, as the drive's
  -- cockpit shows it, the slider at its top (a speed past it is shown there) and no throttle's tick.
  local seat = s.cockpit("seat")
  if args.replaced then
    s.readings(seat, { speed = 0, throttle = 0 })
  else
    s.readings(seat, { speed = 1000000 })
  end
  s.view(seat)
  s.wait(70)
end)

-- 4. Home to Harbour with a loan aboard.
ss.scene3d("home_with_loan", options(), function(s)
  local tug = s.body("tug")
  s.view(s.camera("behind"))
  s.drive(100, { along = tug })
  tug:glow(100)
  s.sound("effect.cockpit.drive_slowing")
  s.drive(0, { ticks = 105, ease = "out" })
  tug:move({ to = { dock = "sys.second.dock", offset = { 5000, -22000, 1800 }, turn = "dock" }, ticks = 210,
             ease = "out" })
  s.wait(70)
  tug:glow(30)
  s.wait(140)
  s.view(s.camera("flank"))
  tug:move({ to = { dock = "sys.second.dock", offset = { 0, -2500, 250 }, turn = "dock" }, ticks = 350,
             ease = "in_out" })
  s.wait(350)
  s.view(s.camera("airlock"))
  tug:move({ to = { dock = "sys.second.dock", turn = "dock" }, ticks = 175, ease = "out" })
  tug:glow(10)
  s.wait(140)
  tug:glow(0)
  s.fade({ to = "black", ticks = 70 })
  s.wait(70)
end)

-- The last shot of a Fair wind: she comes to the world she was bound for, under its own sun. (No system of the game
-- is there: the two are models, as far off as makes them look as large as a system's own. The shot looks a way that
-- has the light of a scene's bodies on its left, where the new sun is, and Harbour's world and sun out of the picture:
-- a heading of 321 degrees and 40 down. The turns are those of the bodies as that way shows them.)
local function landfall(s, ark, tug)
  -- (A place by how far to the right, ahead and up it is in that view.)
  local function seen(x, y, z)
    return { (777 * x - 482 * y - 405 * z) // 1000, (629 * x + 595 * y + 500 * z) // 1000, (766 * z - 643 * y) // 1000 }
  end
  ark:place({ at = { 0, 0, 0 }, turn = { 16, -21, -32 } })
  tug:place({ at = seen(730, -2800, 250), turn = { 16, -21, -32 } })
  s.spawn({ id = "far_world", model = "ships:far_world", at = seen(13000, 124300, 5500), turn = { 141, 24, -8 } })
  s.spawn({ id = "far_sun", model = "ships:far_sun", at = seen(-4130, 9960, 650), turn = { 110, 36, -20 } })
  s.wait(1)
  ark:move({ to = { of = ark, at = { 0, 900, 0 } }, ticks = 700, ease = "linear" })
  tug:move({ to = { of = tug, at = { 0, 900, 0 } }, ticks = 700, ease = "linear" })
  local arrive = camera_at(s, "arrive", seen(750, -3900, 700), ark, 52)
  s.view(arrive)
  s.fade({ to = "black", ticks = 140, out = false })
  s.wait(560)
  s.fade({ to = "black", ticks = 140 })
  s.wait(140)
end

-- 5. Leaving the Shoal (`args.outcome`: "fair_wind", with the Marrow beside her, or "cast_off", alone). The ark and
-- the tug are of the set `ships` at a seventeenth of their size (no set takes the ark at her own), seen as near as
-- makes them as large; the system's world and sun are in its sky and look the same from anywhere. (The tug keeps well
-- on the eye's side of her in each shot, clear of her sails and her line: beside her it is a speck.)
ss.scene3d("leaving_the_shoal", options({ walk_args = { { outcome = "fair_wind" }, { outcome = "cast_off" } } }),
  function(s, args)
    local ark = s.body("ark")
    local tug = s.body("tug")
    local fair = args.outcome ~= "cast_off"
    -- She goes away from the sun: seen from ahead of her, the sun is behind her.
    local sunward = facing_the_sun(s, "sunward", ark)
    s.fade({ to = "black", ticks = 70, out = false })
    s.wait(1)
    ark:face({ toward = { of = sunward, at = { 0, -4000000, 0 } }, ticks = 1 })
    s.wait(2)
    if fair then
      tug:show()
      tug:follow({ of = ark, offset = { -670, 3050, 270 } })
    end
    local hum = s.sound("effect.drive.run")
    local before = camera_at(s, "before", { of = ark, at = { -1400, 4200, 600 } }, ark, 50)
    s.view(before)
    ark:move({ to = { of = ark, at = { 0, 700, 0 } }, ticks = 420, ease = "in" })
    s.wait(417)
    local astern = camera_at(s, "astern", { of = ark, at = { -600, -3400, 900 } }, ark, 45)
    s.view(astern)
    if fair then tug:follow({ of = ark, offset = { -670, -2160, 770 } }) end
    ark:move({ to = { of = ark, at = { 0, 9000, 0 } }, ticks = 700, ease = "in" })
    s.wait(560)
    s.stop_sound(hum, 140)
    s.fade({ to = "black", ticks = 140 })
    s.wait(140)
    if fair then landfall(s, ark, tug) end
  end)

-- What the ark shows of the loans brought home to her: `mod.long-ebb.ark_look`, a sum of 1 for the tide chart (the dome
-- on her forward deckhouse, her bow lit, and on her bridge the world she is bound for), 2 for the keel weld (her wound
-- plated over) and 4 for the wake line (the harness and the line at her bow). content/stand_ins.json shows her by it. A
-- loan is hers from the tug's docking at her with it, or from the tug's setting out again if it did not dock; one that
-- goes out of the hold (the tide chart can be sold) goes from her too.
local function show_loans(is_hers)
  local look, bit = 0, 1
  for _, loan in ipairs(loans) do
    if ss.hold.count(loan) > 0 and is_hers(loan, bit) then look = look + bit end
    bit = bit * 2
  end
  if look ~= ss.vars.get("mod.long-ebb.ark_look") then ss.vars.set("ark_look", look) end
end
local function shown_already(_, bit) return ss.vars.get("mod.long-ebb.ark_look") // bit % 2 == 1 end
local function every_loan() return true end

ss.on("docked", function(e)
  if e.system == harbour then show_loans(every_loan) end
end)
ss.on("arrived", function(e)
  if e.system == harbour then show_loans(every_loan) end
end)
ss.on("departed", function(e)
  if e.from == harbour then show_loans(every_loan) end
end)
ss.on("hold_changed", function(e)
  -- (Handed over to the Warden at the end, they are hers for good.)
  if e.delta < 0 and ss.vars.get("ebb.handed_over") == 0 then show_loans(shown_already) end
end)

-- What a game plays, and when. (None of it is for the scenes played alone: they have no game.)

-- A fleet met on the way to a system (`mod.long-ebb.met_on_the_way`, kept with the game, so that a game loaded in
-- the middle of a meeting remembers it): the system's first sight, and home with a loan, wait for a quiet arrival.
ss.on("departed", function(e)
  ss.vars.set("met_on_the_way", 0)
  if e.from == harbour then ss.play_scene3d("first_departure", { to = e.to }, { place = "before" }) end
end)
ss.on("meeting", function() ss.vars.set("met_on_the_way", 1) end)

-- `mod.long-ebb.ark_marked`: the game keeps what the ark shows. One saved before it did shows the loans aboard that have
-- been brought home.
ss.on("game_started", function() ss.vars.set("ark_marked", 1) end)
ss.on("game_loaded", function()
  if ss.vars.get("mod.long-ebb.ark_marked") ~= 0 then return end
  ss.vars.set("ark_marked", 1)
  show_loans(function(loan)
    return ss.ship_system() == harbour or ss.vars.get("mod.long-ebb.home_with_" .. loan) ~= 0
  end)
end)

-- `mod.long-ebb.scenes_marked`: the game keeps the marks of the scenes seen. A new game has nothing to mark.
ss.on("game_started", function()
  ss.vars.set("scenes_marked", 1)
  ss.play_scene3d("ark_at_harbour", nil, { place = "before" })
  -- (The scene ends with the Marrow at the ark's airlock: that is where the game finds it.)
  ss.dock_ship("harbour.dock")
end)

-- A game saved before the game had its scenes has none of their marks: they are set from what the game knows, so
-- that only what has not been done yet is shown. Its new game is behind it, and so is its first departure once a
-- day has gone by (only a journey passes days) or another system has been visited; each visited system has been
-- seen; a loan aboard while the tug is at Harbour has been brought home. (A loan aboard away from Harbour has its
-- coming home shown, as it may not have been home yet.)
ss.on("game_loaded", function()
  if ss.vars.get("mod.long-ebb.scenes_marked") ~= 0 then return end
  ss.vars.set("scenes_marked", 1)
  ss.vars.set_any("scene3d.ark_at_harbour.seen", 1)
  local away = ss.vars.get("mod.long-ebb.day") > 0
  local index = 1
  while ss.system_name(index) do
    if ss.system_visited(index) then
      ss.vars.set("sighted_" .. index, 1)
      away = true
    end
    index = index + 1
  end
  if away then ss.vars.set_any("scene3d.first_departure.seen", 1) end
  if ss.ship_system() == harbour then
    for _, loan in ipairs(loans) do
      if ss.hold.count(loan) > 0 then ss.vars.set("home_with_" .. loan, 1) end
    end
  end
end)

-- Coming out of the drive: the first sight of a system, or home with a loan not yet brought home. Where nothing of
-- the tug's coming out can be fought through, the scene takes its place.
ss.on("drive_exit", function(e)
  if ss.vars.get("mod.long-ebb.met_on_the_way") ~= 0 or e.system < 0 then return end
  local place = e.replaceable and "instead" or "before"
  if e.system == harbour then
    local new = false
    for _, loan in ipairs(loans) do
      if ss.hold.count(loan) > 0 and ss.vars.get("mod.long-ebb.home_with_" .. loan) == 0 then new = true end
    end
    if new and ss.play_scene3d("home_with_loan", nil, { place = place, once = false }) then
      for _, loan in ipairs(loans) do
        if ss.hold.count(loan) > 0 then ss.vars.set("home_with_" .. loan, 1) end
      end
      -- (Its scene ends at the airlock as well. Where the ship may yet be fought it comes in by itself.)
      if e.replaceable then ss.dock_ship("harbour.dock") end
    end
  elseif ss.vars.get("mod.long-ebb.sighted_" .. e.system) == 0 then
    if ss.play_scene3d("first_sight", { system = e.system, replaced = e.replaceable },
                       { place = place, once = false }) then
      ss.vars.set("sighted_" .. e.system, 1)
    end
  end
end)

ss.on("ending_reached", function(e)
  if e.outcome == "fair_wind" or e.outcome == "cast_off" then
    ss.play_scene3d("leaving_the_shoal", { outcome = e.outcome }, { place = "before" })
  end
end)
