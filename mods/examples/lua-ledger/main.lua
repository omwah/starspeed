-- A ledger of the voyage. It counts, for each species met, the fights and the trades, and the
-- deposits mined; keeps the counts with the saved game; and writes them to the log at each save.
local ss = starspeed

local function name_of(number)
    for _, species in ipairs(ss.game.species_list) do
        if species.number == number then
            return species.name
        end
    end
    return "species " .. number
end

-- The line of the ledger kept for a species. (`ss.store` is saved with the game: it is read where
-- it is needed, not kept in a local, so that a loaded game's counts are the ones that go on.)
local function line(number)
    local species = ss.store.species or {}
    ss.store.species = species
    local name = name_of(number)
    species[name] = species[name] or { fights = 0, won = 0, trades = 0, given = 0, received = 0 }
    return species[name]
end

ss.on("fight_ended", function(e)
    local entry = line(e.species)
    entry.fights = entry.fights + 1
    if e.won then
        entry.won = entry.won + 1
        ss.vars.add("fights_won", 1) -- this mod's variable `mod.lua-ledger.fights_won`
    end
end)

ss.on("trade_completed", function(e)
    local entry = line(e.species)
    entry.trades = entry.trades + 1
    entry.given = entry.given + #e.given
    entry.received = entry.received + #e.received
end)

ss.on("deposit_mined", function()
    ss.store.deposits = (ss.store.deposits or 0) + 1
end)

ss.on("before_save", function()
    for name, entry in ss.sorted_pairs(ss.store.species or {}) do
        print(string.format("%s: fights %d (won %d), trades %d (given %d, received %d)",
            name, entry.fights, entry.won, entry.trades, entry.given, entry.received))
    end
    print("deposits mined: " .. (ss.store.deposits or 0))
end)
