-- The moments of a game the Long Ebb's own 3D scenes are played at. Each is played once where it says so, and Escape
-- skips any of them. They use the game's own models, sounds and star systems, and put no words up.
--
-- The scenes are not in this file: each is a timeline of starspeed-studio (scripts/studio/<name>.lua, its set
-- scenes/3d/<name>.json), made by tools/scene_timelines.py and changed in the studio's window.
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
-- Watched alone: starspeed --data games/long_ebb --scene3d <name>. first_sight is given its system and view, with
-- --args '{"system": 3, "view": "middle"}', and "replaced": true as well for its arrival in a cockpit where no fight
-- may come; leaving_the_shoal is given '{"outcome": "cast_off"}' for Cast off.
local ss = starspeed

local harbour = ss.system("harbour")
-- The side a system's station stands to as the ship arrives, where it is large and the first sight's camera must turn to
-- show all of it.
local first_view = { [ss.system("lectern")] = "left", [ss.system("shepherd")] = "right" }
-- The loans the ark needs, by the item that is each.
local loans = { "tide_chart", "keel_weld", "wake_line" }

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
  -- (A cluster has at most 256 systems, and may lack a number.)
  for index = 0, 255 do
    if index ~= harbour and ss.system_visited(index) then
      ss.vars.set("sighted_" .. index, 1)
      away = true
    end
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
    if ss.play_scene3d("first_sight", { system = e.system, view = first_view[e.system] or "middle",
                                         replaced = e.replaceable },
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
