-- Quiet space: half of the meetings in deep space come to nothing.
local ss = starspeed

-- Asked after each stretch of a journey who, if anyone, the ship meets. `base` gives the game's own answer; where
-- that is a meeting at level 3, one found out in deep space, a toss of the game's dice may call it off. A species
-- that has set out to find the ship (`journey.forced`) is left to find it: called off, it would not come again.
ss.override("travel.roll_encounter", function(base, journey)
    local met = base(journey)
    if met.species ~= -1 and met.species ~= journey.forced and met.level == 3 and ss.random(2) == 0 then
        met.species = -1 -- no one after all
    end
    return met
end)

-- Hears how each fight ended, and counts those won in the mod's own variable, kept with the saved game.
ss.on("fight_ended", function(fight)
    if fight.won then
        ss.vars.add("wins", 1)
    end
end)
