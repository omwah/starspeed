-- Trade from the second asking: a species turns down the first request to trade, and trades from then on.

-- Asked for each action a conversation takes. Only "trade", which opens the trade table, is changed: the first one a
-- species hears is answered with no table. How often each species has been asked is kept with the saved game, in the
-- mod's variable asked.<species number>.
starspeed.override("talk.action", function(base, call)
    if call.name == "trade" and starspeed.vars.add("asked." .. call.species, 1) == 1 then
        return { handled = true, follow_up = "" } -- heard, and no table follows
    end
    return base(call)
end)
