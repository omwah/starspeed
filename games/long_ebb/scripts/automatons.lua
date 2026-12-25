-- The ark's two automatons at their work, in any of her rooms whose set file has the actors `porter`, `part` and
-- `fitter`: the fitter at a panel, and the porter who carries it a part and takes it away again. They say nothing.
--
-- `automatons(r, places, ground)`: `places.spares` and `places.panel` are where the porter carries its part between,
-- each `{ at = { x, y }, face = way }`, before the case the part is set down on; `ground`, what each keeps about its feet.
return function(r, places, ground)
  local part, porter, fitter = r.actor("part"), r.actor("porter"), r.actor("fitter")
  porter:keep_ground(ground[1], ground[2])
  fitter:keep_ground(ground[1], ground[2])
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
    local spares, panel = places.spares, places.panel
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
end
