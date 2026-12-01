-- Statistics of a game being played. For each species met it counts the fights and the trades, and
-- it counts the deposits mined; keeps the counts with the saved game; shows them on a page opened
-- from the Pause menu; and writes them to the log at each save.
--
-- This file runs once, when the program loads the mod. It makes two helper functions, asks to hear
-- four events, and registers a page and its menu line; from then on the program calls these
-- functions as those things happen.
--
-- What it keeps in the saved game:
--   ss.store.species[name]   a table of counts for each species fought or traded with
--   ss.store.deposits        how many deposits have been mined
--   mod.play-stats.fights_won   a variable of the game: how many fights have been won

-- `starspeed` is the table of everything the program offers a mod.
local ss = starspeed

-- The name of a species, for the number an event gives. `ss.game.species_list` holds the species
-- of the game being run, each with its `number` and `name`; a number that is not there is shown
-- as "species <number>".
local function name_of(number)
    for _, species in ipairs(ss.game.species_list) do
        if species.number == number then
            return species.name
        end
    end
    return "species " .. number
end

-- The counts for one species, by its number: the table kept for it in `ss.store`, made
-- with every count at nothing the first time. The caller changes the table it is given, and the
-- change is saved with the game. (`ss.store` is read where it is needed, not kept in a local, so
-- that a loaded game's counts are the ones that go on.)
local function counts_of(number)
    local species = ss.store.species or {}
    ss.store.species = species
    local name = name_of(number)
    species[name] = species[name] or { fights = 0, won = 0, trades = 0, given = 0, received = 0 }
    return species[name]
end

-- A fight is over: the ships have been beaten or left behind. `e.species` says whose they were and
-- `e.won` whether the player won. Counts the fight, and a win both for that species and in a variable
-- of the game, which other mods can read.
ss.on("fight_ended", function(e)
    local entry = counts_of(e.species)
    entry.fights = entry.fights + 1
    if e.won then
        entry.won = entry.won + 1
        ss.vars.add("fights_won", 1) -- this mod's variable `mod.play-stats.fights_won`
    end
end)

-- A trade has been made with `e.species`. `e.given` and `e.received` are lists with one entry for
-- each unit handed over and taken, so their lengths are how many units went each way.
ss.on("trade_completed", function(e)
    local entry = counts_of(e.species)
    entry.trades = entry.trades + 1
    entry.given = entry.given + #e.given
    entry.received = entry.received + #e.received
end)

-- A deposit has been mined. Only the number of them is kept.
ss.on("deposit_mined", function()
    ss.store.deposits = (ss.store.deposits or 0) + 1
end)

-- The game is about to be saved: writes the statistics to the log, one line for each species in the
-- order of their names, then the deposits. `print` writes to the log, and `ss.sorted_pairs` visits
-- a table in order, which `pairs` does not promise.
ss.on("before_save", function()
    for name, entry in ss.sorted_pairs(ss.store.species or {}) do
        print(string.format("%s: fights %d (won %d), trades %d (given %d, received %d)",
            name, entry.fights, entry.won, entry.trades, entry.given, entry.received))
    end
    print("deposits mined: " .. (ss.store.deposits or 0))
end)

-- The page of the statistics, made each time it is shown: a table with a row for each species met, in
-- the order of their names, and under them the deposits mined. `kind = "table"` has the program lay
-- out `rows` under the headings of `columns`, whose widths are in letters.
ss.page("statistics", function()
    local rows = {}
    for name, entry in ss.sorted_pairs(ss.store.species or {}) do
        rows[#rows + 1] = { name, entry.fights, entry.won, entry.trades }
    end
    if #rows == 0 then
        rows[1] = { { text = "Nothing yet", colour = "grey" } }
    end
    rows[#rows + 1] = {}
    rows[#rows + 1] = { { text = "Deposits mined", colour = "yellow" }, ss.store.deposits or 0 }
    return {
        title = "Play statistics",
        kind = "table",
        columns = {
            { title = "Species", width = 18 },
            { title = "Fights", width = 8 },
            { title = "Won", width = 6 },
            { title = "Trades", width = 8 },
        },
        rows = rows,
    }
end)

-- The line under the Pause menu that opens the page.
ss.menu_line("pause_menu", { label = "Statistics", opens = "statistics" })

