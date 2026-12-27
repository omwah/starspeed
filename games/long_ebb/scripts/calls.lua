-- Calls made to the tug, and what a call hung up on leaves behind.
--
-- The Warden calls when the tug arrives at Harbour with a tide chart, a keel weld or a wake line it has not called
-- about before: three times at most, the last when all three are aboard, when it offers to have the pilot come
-- aboard. What it says is in its own conversation (dialog/warden.json, by `mod.long-ebb.hail`).
--
-- A captain who hangs up, or lets a waiting caller drop, costs nothing in standing: the caller sends one line of
-- text, which the Log keeps, and says so once the next time they talk (`mod.long-ebb.cut_<people>`, cleared by the
-- conversation that says it).
local ss = starspeed
local words = require("log_words")

local HARBOUR = ss.system("harbour")
local WARDEN = 5 -- the Warden's number among the species
local MOST_HAILS = 3
local loans = { "tide_chart", "keel_weld", "wake_line" }
local peoples = { [2] = "vellid", [3] = "orrow", [4] = "sesh", [WARDEN] = "warden" }
local ABOARD = "I'll come aboard." -- the answer's words in dialog/warden.json

ss.on("arrived", function(e)
  if e.system ~= HARBOUR or ss.vars.get("ebb.handed_over") ~= 0 then return end
  local aboard, new = 0, false
  for _, loan in ipairs(loans) do
    if ss.hold.count(loan) > 0 then
      aboard = aboard + 1
      if ss.vars.get("mod.long-ebb.hailed_" .. loan) == 0 then new = true end
    end
  end
  if not new or ss.vars.get("mod.long-ebb.hails") >= MOST_HAILS then return end
  for _, loan in ipairs(loans) do
    if ss.hold.count(loan) > 0 then ss.vars.set("hailed_" .. loan, 1) end
  end
  ss.vars.add("hails", 1)
  ss.vars.set("hail", aboard)
  ss.offer_call(WARDEN, { story = true, system = HARBOUR })
end)

-- On the bridge the Warden is met in person: a call still waiting to ring is not made, and the last call's "come
-- aboard" has been done.
ss.on("room_entered", function(e)
  if e.name ~= "bridge" then return end
  ss.cancel_call()
  if ss.vars.get("mod.long-ebb.hail") >= #loans then ss.vars.set("hail", 0) end
end)

-- "I'll come aboard.": the bridge opens as the call ends, as the system page's "Go aboard" opens it. Only while the
-- tug is still at Harbour with no fight on: otherwise the request is dropped, not kept to open somewhere else.
local coming = false
ss.on("talk_chose", function(e)
  if e.species == WARDEN and e.text == ABOARD then coming = true end
end)
ss.on("talk_opened", function() coming = false end)
ss.on("talk_closed", function(e)
  if e.species == WARDEN and coming then
    coming = false
    if ss.ship_system() == HARBOUR then
      ss.room_open("bridge", nil, { entry = "hatch", here = true })
    end
  end
end)

ss.on("call_hung_up", function(e)
  local people = peoples[e.species]
  if not people then return end
  coming = false
  ss.vars.set("cut_" .. people, 1)
  ss.notice(words.calls[people])
end)
