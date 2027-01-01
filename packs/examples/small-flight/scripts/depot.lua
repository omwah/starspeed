-- Haven's depot, where the courier berths: what a script has to do with a docking port. The port itself is data: its
-- mark is on the depot's body (content/cockpit.json, `scenery`) and its terms are in rules/ports.json, which also
-- names the room going aboard opens. Docking, holding the ship, letting it go and going aboard need no script; this
-- one has the courier berthed the first time it comes home, counts the dockings and runs the room.
local ss = starspeed

local HAVEN = ss.system("haven") -- its number, as the events give a system
local PORT = "haven.arm"         -- "<system>.<port id>", as rules/ports.json names it

-- The first time the courier comes to Haven it is berthed: its crew tows it in while the page of the system is up, and
-- it is found held at the arm in the next cockpit there ("Return to ship" on the page). No `docked` is told for this. It is
-- asked for here and not at `game_started`, so that it holds whenever the first visit is, also after a journey to
-- another system first. After this once the pilot flies in by hand.
ss.on("arrived", function(e)
  if e.system ~= HAVEN or ss.vars.get("mod.small-flight.depot_berthed") ~= 0 then return end
  local docked, why = ss.dock_ship(PORT)
  if docked then ss.vars.set("depot_berthed", 1) else print("the courier was not berthed: " .. why) end
end)

-- The three events of a port. `body` is "sys.second" for a system's second body, `port` the port's id on it.
ss.on("dock_approach", function(e) print("near the port " .. e.port .. " of system " .. e.system) end)

ss.on("docked", function(e)
  if e.system == HAVEN and e.port == "arm" then
    ss.vars.add("depot_dockings", 1)
    print("docked at the depot")
  end
end)

-- What the depot does by itself as a ship comes (the dish turns, the shutters open, the clasps take hold) is data:
-- `moves` in models/bodies.json. The clip of the clasps has a named moment, when they have come to, and there the dish
-- nods to the courier: a movement the list leaves to scripts. (As the courier leaves, the clip plays back and comes to
-- the same moment from the other side: nothing is held then.)
ss.on("flight_mark", function(e)
  if e.body == "sys.second" and e.mark == "held" and ss.docked_port() == PORT then
    ss.notice("The depot's clasps have hold.")
    ss.flight.move(e.body, "nod")
  end
end)

ss.on("undocked", function(e) print("left the port " .. e.port) end)

-- The room behind the airlock: rules/ports.json has the board key (B) open it while the port holds the courier, and
-- rooms/berth.json gives it its picture and its three things. The hatch goes back to the cockpit, still docked.
ss.room("berth", { leave_hint = "%s to go back to the cockpit." }, function(r)
  local function says(words) r.caption({ text = words, x = 320, y = 322, align = "centre", ticks = 280 }) end

  r.object("hatch").on_click = function() r.leave() end

  r.object("log").on_click = function()
    says("Dockings flown in: " .. ss.vars.get("mod.small-flight.depot_dockings") .. ".")
  end

  r.object("window").on_click = function()
    if ss.docked_port() == PORT then
      says("The courier hangs at the end of the arm.")
    else
      says("Nobody is at the arm.")
    end
  end
end)
