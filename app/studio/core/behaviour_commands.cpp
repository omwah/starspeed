// The studio's commands that tell of the behaviours a pack's ships can have. A ship is given one by
// `fleet.set_behaviour` (fleet_commands.cpp). See commands.h.

#include "studio/core/behaviours.h"
#include "studio/core/built_behaviours.h"
#include "studio/core/command_table.h"
#include "studio/core/held_game.h"
#include "studio/core/json_edit.h"

#include <algorithm>
#include <optional>
#include <string>
#include <utility>

namespace starspeed::studio {

using json = nlohmann::ordered_json;
using result = core::result<json>;

namespace {

/// The ships that have the behaviour, as "orrow/hammer".
json ships_with(const json& reading, const json& behaviour) {
    json out = json::array();
    for (const auto& [people, its] : reading["peoples"].items())
        for (const auto& [kind, ship] : its["ships"].items())
            if (ship["name"] == behaviour["name"] && ship["version"] == behaviour["version"])
                out.push_back(people + "/" + kind);
    return out;
}

/// What the ships of the game say themselves of what they do.
json written_in_scripts(const held_game& game) {
    json out = json::array();
    for (const auto& [name, people] : game.data().fleet_ships.peoples)
        for (const auto& [kind, ship] : people.ships)
            if (!ship.behaviour)
                out.push_back(name + "/" + kind);
    return out;
}

json shown(const json& reading, const json& behaviour) {
    json out{{"name", behaviour["name"]},
             {"version", behaviour["version"]},
             {"title", behaviour["title"]}};
    if (behaviour.contains("about"))
        out["about"] = behaviour["about"];
    out["needs"] = needs_words(behaviour);
    out["ships"] = ships_with(reading, behaviour);
    return out;
}

result list_behaviours(studio_session& on, const std::string&, const json&) {
    const auto game = read_game(on.pack);
    if (!game)
        return std::unexpected(game.error());
    const auto reading = read_behaviours(on.pack, *game, game->data().fleet_ships);
    if (!reading)
        return std::unexpected(reading.error());
    json all = json::array(), says = (*reading)["unread"];
    for (const auto& one : (*reading)["behaviours"])
        all.push_back(shown(*reading, one));
    const auto own = written_in_scripts(*game);
    if (all.empty() && says.empty())
        says.push_back("The pack has no behaviours in scripts/behaviours/. What its ships do is "
                       "written in its script, or is the program's.");
    else if (!own.empty())
        says.push_back("What the ships under written_in_scripts do is written in the pack's "
                       "script, so the studio does not change it.");
    json out{{"behaviours", std::move(all)}};
    if (!own.empty())
        out["written_in_scripts"] = own;
    out["says"] = std::move(says);
    return out;
}

result show_behaviour(studio_session& on, const std::string&, const json& args) {
    const auto game = read_game(on.pack);
    if (!game)
        return std::unexpected(game.error());
    const auto reading = read_behaviours(on.pack, *game, game->data().fleet_ships);
    if (!reading)
        return std::unexpected(reading.error());
    const auto name = args["behaviour"].get<std::string>();
    const int version = args.value("version", 0);
    const auto* const one = behaviour_of((*reading)["behaviours"], name, version);
    if (!one) {
        std::string names;
        for (const auto& each : (*reading)["behaviours"])
            names += (names.empty() ? "" : ", ") + each["name"].get<std::string>() + " (version " +
                     each["version"].dump() + ")";
        return core::fail(
            core::errc::not_found,
            "The pack has no behaviour named " + name +
                (version ? " of version " + std::to_string(version) : "") + ". " +
                (names.empty() ? "It has none in scripts/behaviours/." : "It has: " + names + ".") +
                unread_words(*reading));
    }
    json out = shown(*reading, *one);
    out["values"] = json::array();
    for (const auto& param : (*one)["params"])
        out["values"].push_back(param);
    json cannot = json::object();
    for (const auto& [people, its] : (*reading)["peoples"].items())
        for (const auto& [kind, can] : its["can"].items())
            for (const auto& each : can)
                if (each["name"] == (*one)["name"] && each["version"] == (*one)["version"] &&
                    each.contains("why"))
                    cannot[people + "/" + kind] = each["why"];
    if (!cannot.empty())
        out["ships_that_cannot"] = std::move(cannot);
    // (One made of phases is told as the file has it, and in words.)
    if (one->contains("odd")) {
        const auto called = built_name(name);
        const auto text = text_of(on.pack, "rules/fleet_ships.json");
        const auto held = text ? json_at(*text, "behaviours/" + place_part(called))
                               : std::unexpected(text.error());
        if (!held)
            return std::unexpected(held.error());
        out["phases"] = held->at("phases");
        out["always"] = held->value("always", json::array());
        out["in_words"] = built_in_words(game->data().fleet_ships.behaviours.at(called));
        out["notes"] = (*one)["odd"];
    }
    out["says"] = json::array(
        {"fleet.set_behaviour gives a ship this behaviour or changes its values. A distance is "
         "taken at the pace of the fights, as the ships' own numbers are; fleet.show tells it as "
         "it is flown. An angle is 65536 to the whole turn, and 15 frames are a second."});
    return out;
}

} // namespace

void add_behaviour_commands(std::vector<command>& all) {
    all.push_back(
        {"behaviour.list",
         false,
         "the behaviours the pack's scripts have for the ships it fights, what each needs "
         "of a ship, and which ships have it",
         {},
         list_behaviours});
    all.push_back({"behaviour.show",
                   false,
                   "one behaviour: what it does, its values with what each may be, and why a ship "
                   "cannot have it",
                   {{"behaviour", type::text, true, "its name, as behaviour.list tells it"},
                    {"version", type::whole, false, "which version (left out: the newest)"}},
                   show_behaviour});
}

} // namespace starspeed::studio
