#include "studio/core/socket_edit.h"

#include "studio/core/hold_slots.h"
#include "studio/core/json_edit.h"
#include "studio/core/part_facts.h"

#include <algorithm>

namespace starspeed::studio {

using json = nlohmann::ordered_json;

namespace {

std::unexpected<core::error> refuse(std::string why) {
    return core::fail(core::errc::invalid, std::move(why));
}

std::string sockets_at(std::size_t bay) {
    return "bays/" + std::to_string(bay) + "/sockets";
}

/// The entry `was` for `count` sockets that take `takes`. One that stood for several keeps its
/// `repeat`, by which `join_sockets` knows it.
json entry_with(const json& was, std::size_t count, const json& takes) {
    json out = was;
    out["takes"] = takes;
    if (count > 1 || was.contains("repeat"))
        out["repeat"] = count;
    return out;
}

} // namespace

std::string bay_words(const held_game& game, std::size_t bay) {
    const auto& own = game.data().ship.bays[bay].name;
    const auto text = game.texts->find(engine_room_file);
    if (text == game.texts->end())
        return own;
    // (The room names its parts by their places: a bay's is the one its first socket lies in.)
    const auto area = json_at(text->second, "picks/" + std::to_string(bay) + "/0/area");
    const auto zones = json_at(text->second, "zones");
    if (!area || !zones || !zones->is_array())
        return own;
    const auto x = (*area)[0].get<int>(), y = (*area)[1].get<int>();
    for (const auto& zone : *zones) {
        const auto& at = zone["area"];
        if (x >= at[0].get<int>() && y >= at[1].get<int>() && x <= at[2].get<int>() &&
            y <= at[3].get<int>())
            return zone["name"].get<std::string>();
    }
    return own;
}

core::result<std::size_t> bay_called(const held_game& game, const std::string& name) {
    const auto& bays = game.data().ship.bays;
    for (std::size_t b = 0; b < bays.size(); ++b)
        if (bays[b].name == name)
            return b;
    std::vector<std::string> known;
    for (std::size_t b = 0; b < bays.size(); ++b) {
        if (in_small_letters(bay_words(game, b)) == in_small_letters(name))
            return b;
        known.push_back(bays[b].name);
    }
    return core::fail(core::errc::not_found, "The ship has no bay named " + name +
                                                 ". Its bays are: " + listed(known) + ".");
}

socket_choice sockets_that_take(const held_game& game, int item) {
    const auto& bays = game.data().ship_layout->bays;
    socket_choice out(bays.size());
    for (std::size_t b = 0; b < bays.size(); ++b)
        for (std::size_t s = 0; s < bays[b].sockets.size(); ++s)
            if (std::ranges::find(bays[b].sockets[s].takes, item) != bays[b].sockets[s].takes.end())
                out[b].insert(s);
    return out;
}

core::result<std::set<std::size_t>> sockets_named(const held_game& game, std::size_t bay,
                                                  const json& numbers, bool by_bay) {
    const auto& one = game.data().ship.bays[bay];
    const auto count = one.sockets.size();
    const auto wrong = [&](const json& what) {
        return refuse("The bay " + one.name + " has the sockets 1 to " + std::to_string(count) +
                      ", and not " + one_line(what) +
                      ". Give the numbers of all its sockets that are to take the part, for "
                      "example sockets=" +
                      (by_bay ? "{\"" + one.name + "\": [1, 2]}."
                              : std::string("[1, 2], or sockets=[] for none.")));
    };
    std::set<std::size_t> out;
    if (!numbers.is_array())
        return wrong(numbers);
    for (const auto& number : numbers) {
        if (!whole_from(number, 1, static_cast<long long>(count)))
            return wrong(number);
        out.insert(number.get<std::size_t>() - 1);
    }
    return out;
}

core::result<socket_choice> sockets_chosen(const held_game& game, const json& value) {
    socket_choice out(game.data().ship.bays.size());
    for (const auto& [name, numbers] : value.items()) {
        const auto bay = bay_called(game, name);
        if (!bay)
            return std::unexpected(bay.error());
        const auto named = sockets_named(game, *bay, numbers, true);
        if (!named)
            return std::unexpected(named.error());
        out[*bay].insert(named->begin(), named->end());
    }
    return out;
}

std::string sockets_in_words(const held_game& game, const socket_choice& chosen) {
    std::vector<std::string> out;
    for (std::size_t b = 0; b < chosen.size(); ++b) {
        std::vector<std::string> numbers;
        for (const auto socket : chosen[b])
            numbers.push_back(std::to_string(socket + 1));
        if (!numbers.empty())
            out.push_back(bay_words(game, b) + " " + listed(numbers));
    }
    std::string words;
    for (const auto& one : out)
        words += (words.empty() ? "" : "; ") + one;
    return words;
}

core::result<void> take_in_sockets(data_edit& edit, std::size_t bay, const std::string& id,
                                   const std::set<std::size_t>& wanted) {
    const auto place = sockets_at(bay);
    const auto before = edit.value(ship_rules_file, place);
    core::result<void> ok;
    std::size_t first = 0; // (the number of the entry's first socket)
    std::size_t at = 0;    // (the entry's place in the list as it is by now)
    for (const auto& entry : before) {
        const auto count = entry.value("repeat", std::size_t{1});
        const auto& was = entry["takes"];
        const auto held = std::ranges::find(was, json(id));
        const auto takes_it = [&](std::size_t socket) { return wanted.contains(first + socket); };
        // (The first of a socket's parts is the one a refit puts there, so a new one goes last.)
        std::vector<json> pieces;
        for (std::size_t s = 0; s < count;) {
            std::size_t next = s + 1;
            while (next < count && takes_it(next) == takes_it(s))
                ++next;
            json takes = was;
            if (takes_it(s) && held == was.end())
                takes.push_back(id);
            else if (!takes_it(s) && held != was.end())
                takes.erase(static_cast<std::size_t>(held - was.begin()));
            pieces.push_back(entry_with(entry, next - s, takes));
            s = next;
        }
        const auto takes_at = place + "/" + std::to_string(at) + "/takes";
        if (pieces.size() > 1)
            ok = edit.replace(ship_rules_file, place, at, 1, pieces);
        else if (pieces.front()["takes"].size() > was.size())
            ok = edit.append(ship_rules_file, takes_at, id);
        else if (pieces.front()["takes"].size() < was.size())
            ok = edit.remove(ship_rules_file, takes_at + "/" + std::to_string(held - was.begin()));
        if (!ok)
            return ok;
        first += count;
        at += pieces.size();
    }
    return join_sockets(edit, bay, before);
}

core::result<void> join_sockets(data_edit& edit, std::size_t bay, const json& before) {
    const auto place = sockets_at(bay);
    // (What each socket took, to know which entries differed.)
    std::vector<json> took;
    for (const auto& entry : before)
        for (std::size_t s = 0; s < entry.value("repeat", std::size_t{1}); ++s)
            took.push_back(entry["takes"]);
    const auto now = edit.value(ship_rules_file, place);
    const auto alike = [&](std::size_t a, std::size_t b) {
        json one = now[a], other = now[b];
        if (!one.contains("repeat") || !other.contains("repeat"))
            return false;
        one.erase("repeat");
        other.erase("repeat");
        return one == other;
    };
    std::vector<std::size_t> starts{0}; // (the number of each entry's first socket)
    for (const auto& entry : now)
        starts.push_back(starts.back() + entry.value("repeat", std::size_t{1}));
    if (starts.back() != took.size())
        return {};
    // (From the last to the first, so that the places of the others stay as they are.)
    for (std::size_t end = now.size(); end > 0;) {
        std::size_t from = end - 1;
        while (from > 0 && alike(from - 1, from) && took[starts[from] - 1] != took[starts[from]])
            --from;
        if (end - from > 1) {
            json joined = now[from];
            joined["repeat"] = starts[end] - starts[from];
            if (const auto ok = edit.replace(ship_rules_file, place, from, end - from, {joined});
                !ok)
                return ok;
        }
        end = from;
    }
    return {};
}

void sockets_as_before(data_edit& edit) {
    // (An entry for several sockets comes to as many for one each.)
    const auto one_by_one = [](const nlohmann::json& sockets) {
        auto out = nlohmann::json::array();
        for (auto entry : sockets) {
            const auto count = entry.is_object() ? entry.value("repeat", std::size_t{1}) : 1;
            if (entry.is_object())
                entry.erase("repeat");
            for (std::size_t s = 0; s < count; ++s)
                out.push_back(entry);
        }
        return out;
    };
    const auto bays = edit.value(ship_rules_file, "bays").size();
    for (std::size_t b = 0; b < bays; ++b)
        edit.spell_as_before(ship_rules_file, sockets_at(b), one_by_one);
}

} // namespace starspeed::studio
