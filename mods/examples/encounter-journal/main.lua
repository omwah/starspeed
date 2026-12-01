-- A journal of the conversations of a game: who you spoke with, where and when, what they said and what you chose.
-- You read it in the game, with the L key or from the Pause menu.
--
-- This file runs once, when the program loads the mod. It makes some helper functions, asks to hear the events of a
-- conversation, and registers the journal's pages, its key and its menu line; from then on the program calls these
-- functions as things happen.
--
-- What it keeps in the saved game:
--   ss.store.visits   a list of the conversations, oldest first, each a table of
--                       time, cluster, system, system_name, species, species_name, graph,
--                       lines (in order: what was said and chosen, see `line_of`),
--                       ended (true once the conversation has been talked to its end)
--   ss.store.texts    each different piece of text once: texts[graph][key] is a list of the wordings seen
--   ss.store.open     the number of the visit going on, if any
--
-- `ss.store` is read where it is needed, never kept in a local, so that the journal of a loaded game is the one that
-- goes on. The words are the game's own, from your copy: they are kept in your saved games and nowhere else.

-- `starspeed` is the table of everything the program offers a mod.
local ss = starspeed

-- Which visits the first page shows: those of one species, those at one system, or (both empty) all of them. It is
-- only a way of looking, so it is not saved.
local filter = {}

-- Text as the saved game can keep it: any byte beyond plain ASCII becomes "?".
local function plain(text)
    return (text:gsub("[\128-\255]", "?"))
end

-- The visit going on, or nil.
local function open_visit()
    local number = ss.store.open
    return number and ss.store.visits and ss.store.visits[number] or nil
end

-- Keeps `text` under its conversation and key, once, and returns which of the wordings kept there it is. The same
-- node of a conversation can say other words on another visit (a count, a name), and each wording is kept.
local function wording_of(graph, key, text)
    ss.store.texts = ss.store.texts or {}
    local of_graph = ss.store.texts[graph] or {}
    ss.store.texts[graph] = of_graph
    local wordings = of_graph[key] or {}
    of_graph[key] = wordings
    for i, kept in ipairs(wordings) do
        if kept == text then
            return i
        end
    end
    wordings[#wordings + 1] = text
    return #wordings
end

-- One line of a visit, as it is kept: a short string such as "said n12 1 menu" (what the node n12 said, in its first
-- wording, in the state "menu") or "chose t40 1 menu" (the choice whose text is number 40).
local function line_of(what, key, wording, state)
    return string.format("%s %s %d %s", what, key, wording, state)
end

-- Adds a line to the visit going on.
local function note(what, key, e)
    local visit = open_visit()
    if visit and e.graph == visit.graph then
        local text = plain(e.text)
        visit.lines[#visit.lines + 1] = line_of(what, key, wording_of(e.graph, key, text), e.state)
    end
end

-- A conversation has opened: starts a new visit. A visit still going on was broken off.
ss.on("talk_opened", function(e)
    ss.store.visits = ss.store.visits or {}
    local number = #ss.store.visits + 1
    ss.store.visits[number] = {
        time = e.time,
        cluster = e.cluster,
        system = e.system,
        system_name = plain(e.system_name),
        species = e.species,
        species_name = plain(e.species_name),
        graph = e.graph,
        lines = {},
        ended = false,
    }
    ss.store.open = number
end)

-- The one you are talking with has said something: `e.node` is the place in the conversation, or -1 where there is
-- only the state's name to go by.
ss.on("talk_said", function(e)
    note("said", e.node >= 0 and "n" .. e.node or "s" .. e.state, e)
end)

-- You have chosen a line. Going on from something only read has no words, and is not noted.
ss.on("talk_chose", function(e)
    if e.text ~= "" then
        note("chose", "t" .. e.text_id, e)
    end
end)

-- The conversation has been talked to its end.
ss.on("talk_closed", function()
    local visit = open_visit()
    if visit then
        visit.ended = true
    end
    ss.store.open = nil
end)

-- A game has been loaded. A conversation does not survive that, so a visit saved as going on was broken off. The
-- pages show everything again.
ss.on("game_loaded", function()
    ss.store.open = nil
    filter = {}
end)

-- A new game starts with an empty journal (the program has put the store back as it was).
ss.on("game_started", function()
    filter = {}
end)

-- The expedition's time as years, months and days. `time` counts quarters of a day; a month has 30 days and a year
-- 12 months.
local function when(time)
    local days = time // 4
    local months = days // 30
    local years = months // 12
    local out = {}
    if years > 0 then
        out[#out + 1] = years .. "y"
    end
    if months % 12 > 0 then
        out[#out + 1] = months % 12 .. "m"
    end
    if days % 30 > 0 or #out == 0 then
        out[#out + 1] = days % 30 .. "d"
    end
    return table.concat(out, " ")
end

-- Whether the first page shows a visit, under the filter.
local function shown(visit)
    return (not filter.species or visit.species_name == filter.species)
        and (not filter.system or visit.system_name == filter.system)
end

-- The journal's first page: the two filters, then the visits, the newest first. Taking a visit opens its page.
ss.page("visits", function()
    local lines = {
        {
            text = "Species: " .. (filter.species or "all"),
            colour = "yellow",
            choose = function()
                return { open = "pick", arg = { field = "species_name", filter = "species" } }
            end,
        },
        {
            text = "System: " .. (filter.system or "all"),
            colour = "yellow",
            choose = function()
                return { open = "pick", arg = { field = "system_name", filter = "system" } }
            end,
        },
    }
    local visits = ss.store.visits or {}
    for number = #visits, 1, -1 do
        local visit = visits[number]
        if shown(visit) then
            lines[#lines + 1] = {
                text = string.format("%s, %d: %s, %s", when(visit.time), visit.cluster, visit.system_name,
                    visit.species_name),
                choose = function()
                    return { open = "visit", arg = number }
                end,
            }
        end
    end
    if #lines == 2 then
        lines[3] = { text = "Nothing yet.", colour = "grey" }
    end
    return { title = "Encounter journal", kind = "list", lines = lines }
end)

-- The page that sets a filter. `arg.field` is the field of a visit to choose among, and `arg.filter` the part of the
-- filter to set. It lists each different value once, in order; taking one goes back to the first page.
ss.page("pick", function(arg)
    local found = {}
    for _, visit in ipairs(ss.store.visits or {}) do
        found[visit[arg.field]] = true
    end
    -- A line that sets the filter to `value` (nil: everything) and closes this page.
    local function line(text, value)
        return {
            text = text,
            choose = function()
                filter[arg.filter] = value
                return "close"
            end,
        }
    end
    local lines = { line("All", nil) }
    for value in ss.sorted_pairs(found) do
        lines[#lines + 1] = line(value, value)
    end
    return { title = "Show which " .. arg.filter, kind = "list", lines = lines }
end)

-- One visit, whose number is `arg`: where and when, then its lines in order, with your choices in white behind ">".
ss.page("visit", function(arg)
    local visit = (ss.store.visits or {})[arg]
    if not visit then
        return { title = "Encounter journal", lines = { "That visit is not in this game." } }
    end
    local lines = {
        {
            text = string.format("%s, cluster %d, %s", when(visit.time), visit.cluster, visit.system_name),
            colour = "yellow",
        },
    }
    for _, kept in ipairs(visit.lines) do
        local what, key, wording = kept:match("^(%a+) (%S+) (%d+)")
        local text = ss.store.texts[visit.graph][key][tonumber(wording)]
        if what == "chose" then
            lines[#lines + 1] = { text = "> " .. text, colour = "white" }
        else
            lines[#lines + 1] = text
        end
    end
    -- (No page opens while a conversation is on the screen, so one without its end was broken off.)
    if not visit.ended then
        lines[#lines + 1] = { text = "(broken off)", colour = "grey" }
    end
    return { title = visit.species_name, lines = lines }
end)

-- The L key opens the journal over the cockpit or the chart (the player can give it another key; Alt-L still loads
-- a game), and so does a line of the Pause menu.
ss.register_action("mod.encounter-journal.open", { "key:l" }, "fight", "visits")
ss.menu_line("pause_menu", { label = "Journal", opens = "visits" })
