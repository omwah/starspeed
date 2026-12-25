-- Pass through: takes part in everything a script can take part in, and changes nothing.
local ss = starspeed

-- Every rule a script can override.
local rules = {
    "travel.fuel_for",
    "travel.legs",
    "travel.roll_encounter",
    "travel.attacks",
    "trade.prices",
    "trade.acceptable",
    "trade.refuse",
    "combat.damage_unit",
    "combat.hit_amount",
    "mining.mine",
    "ending.ends_at",
    "talk.action",
    "talk.insert",
    "world.leg_flown",
    "world.arrived",
    "world.fight_won",
    "species.take_stock",
    "species.settle_tally",
}

-- Every event a script can hear.
local events = {
    "game_started",
    "game_loaded",
    "before_save",
    "leg_flown",
    "system_reached",
    "before_encounter",
    "talk_opened",
    "talk_said",
    "talk_chose",
    "talk_action",
    "talk_closed",
    "fight_started",
    "fight_ended",
    "trade_completed",
    "trade_button",
    "deposit_mined",
    "screen_opened",
    "screen_closed",
    "named:pass-through",
}

-- An override that answers as the rules underneath do.
local function as_underneath(base, args)
    return base(args)
end

-- A handler that hears an event and does nothing about it.
local function hear() end

-- A species' functions that leave everything to the species underneath.
local flying = {
    -- Sets a fight up as the species underneath does.
    spawn = function(base)
        base()
    end,
    -- Decides for a ship as the species underneath does.
    think = function(base)
        base()
    end,
}

for _, rule in ipairs(rules) do
    ss.override(rule, as_underneath)
end
for _, event in ipairs(events) do
    ss.on(event, hear)
end
for _, species in ipairs(ss.game.species_list) do
    if species.number >= 2 then -- (the numbers below are no aliens')
        ss.species(species.number, flying)
    end
end
