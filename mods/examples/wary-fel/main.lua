-- Wary Fel: in a fight, the Fel's ships turn away when the player's ship comes near.

local close = 600     -- how near counts as near, in the game's units
local fighting = 2    -- the fight's phase once shots may be exchanged
local ship_kind = 5   -- the category of a ship, as against a shot or a part riding on a ship

-- The angle straight away from `angle`, as a turn to the left or right (-32768 to 32767).
local function away_from(angle)
    local turned = (angle + 0x8000) % 0x10000
    if turned >= 0x8000 then
        turned = turned - 0x10000
    end
    return turned
end

starspeed.species_maker("fel", {
    -- Decides for the ship or part at `i`, once a frame. The Fel's own rules go first, so the ships still fight; then
    -- a ship that finds the player near is told to turn the other way instead.
    think = function(base, i)
        base()
        local ship = fight.object(i)
        if fight.phase ~= fighting or ship.category ~= ship_kind then
            return
        end
        if fight.gap_to_player(i) < close then
            ship.want_yaw = away_from(fight.aim_at(i, 0).yaw_error)
            ship.speed = ship.top_speed
        end
    end,
})
