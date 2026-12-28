#include "studio/core/part_facts.h"

#include "games/common/hooks/ship_rules.h"
#include "studio/core/fight_units.h"
#include "studio/core/json_edit.h"
#include "studio/core/value_units.h"

#include <algorithm>
#include <cmath>
#include <set>

namespace starspeed::studio {

using json = nlohmann::ordered_json;
using games::combat::declared_ship_model;
using games::combat::ship_layout;

namespace {

/// The most sockets the table of what a part gives goes up to.
constexpr std::size_t most_counts = 16;

struct socket_at {
    std::size_t bay = 0, socket = 0;
};

/// The sockets that take the part, in the order the table fills them: those a new game's ship has
/// it in, those that are empty, and those that hold another part.
std::vector<socket_at> sockets_to_fill(const ship_layout& layout, int item) {
    std::vector<socket_at> out;
    const auto held = [&](std::size_t b, std::size_t s) {
        const auto& fitted = layout.new_fitted;
        return b < fitted.size() && s < fitted[b].size() ? fitted[b][s] : -1;
    };
    for (int turn = 0; turn < 3; ++turn)
        for (std::size_t b = 0; b < layout.bays.size(); ++b)
            for (std::size_t s = 0; s < layout.bays[b].sockets.size(); ++s) {
                const auto& takes = layout.bays[b].sockets[s].takes;
                if (std::ranges::find(takes, item) == takes.end())
                    continue;
                const int part = held(b, s);
                if ((part == item ? 0 : part < 0 ? 1 : 2) == turn)
                    out.push_back({b, s});
            }
    return out;
}

/// A new game's ship of `layout` with `count` of the part fitted and working. The other parts are
/// as they are, except those whose sockets it is put in; `alone`: the sockets that take the part
/// have no other.
declared_ship_model ship_with(const std::shared_ptr<const ship_layout>& layout,
                              const games::combat::ship_rules& rules,
                              const std::vector<socket_at>& sockets, int item, std::size_t count,
                              bool alone = false) {
    declared_ship_model ship(layout, rules);
    auto& held = *ship.declared();
    for (std::size_t i = 0; i < sockets.size(); ++i) {
        auto& socket = held.bays[sockets[i].bay][sockets[i].socket];
        if (i < count)
            socket.part = item;
        else if (alone || socket.part == item)
            socket.part = -1;
    }
    held.refresh();
    return ship;
}

const games::combat::ship_rules& rules_of(const held_game& game) {
    return *ext::service_ref<games::hooks::ship_rules>(game.host->services());
}

/// `value` to one place after the point.
json tenths(double value) {
    return whole_or_not(std::round(value * 10) / 10);
}

/// Whether the pack's fights let the turret fire, and a fighter fly, by itself at all.
bool gunner_fights(const held_game& game) {
    const auto& world = game.data().fight_world;
    return world.world == games::combat::fight_world::kind::wide && world.gunner_reach > 0;
}
bool wingman_fights(const held_game& game) {
    const auto& world = game.data().fight_world;
    return world.world == games::combat::fight_world::kind::wide && world.wingman_range > 0;
}

/// What the ship does, in a player's units.
json gives(const held_game& game, const declared_ship_model& ship) {
    const auto is = ship_comes_to(game, ship);
    json out = json::object();
    const auto aside = [&](const char* shield, const char* extra) {
        // (A shield of 8 turns aside every hit.)
        return tenths(
            std::min(100.0, is[shield].get<double>() * 100 / 8 + is[extra].get<double>()));
    };
    out["power"] = is["power"];
    const double top = is["top_speed"].get<double>();
    out["metres_a_second"] = tenths(metres_a_second(top));
    if (is.contains("thrust")) {
        const double a_frame = is["thrust"].get<double>() / fine_units_to_a_speed;
        out["seconds_to_top_speed"] =
            a_frame > 0 && top > 0 ? tenths(seconds_of_frames(top / a_frame)) : json(nullptr);
    }
    out["degrees_a_second"] = tenths(degrees_a_second(is["turn_rate"].get<double>()));
    out["gun_damage"] = is["gun_damage"];
    out["seconds_between_shots"] =
        whole_or_not(std::round(seconds_of_ticks(is["gun_wait_ticks"].get<double>()) * 100) / 100);
    out["percent_turned_aside_ahead"] = aside("shield_front", "shield_front_extra_percent");
    out["percent_turned_aside_astern"] = aside("shield_back", "shield_back_extra_percent");
    out["radar_percent"] = is["radar_percent"];
    if (is.contains("fuel_for_a_whole_leg"))
        // (More than the tank holds: the ship cannot go.)
        out["fuel_for_a_whole_leg"] = is["fuel_for_a_whole_leg"] > game.data().numbers.tank
                                          ? json(nullptr)
                                          : is["fuel_for_a_whole_leg"];
    const auto turret = ship.turret();
    out["turret_barrels"] =
        std::ranges::count(turret.barrels, true, &games::combat::turret_barrels::barrel::present);
    out["turret_fires_by_itself"] = turret.mind && gunner_fights(game);
    out["craft_fly_by_themselves"] = ship.flies_craft() && wingman_fights(game);
    out["emergency_drive_ready"] = ship.navigator() == games::combat::navigator_state::ready;
    return out;
}

/// What a part changes by itself, whatever part its sockets had before it.
struct own_results {
    std::set<std::string> numbers; ///< of the ship's file, that its results are worked out from
    bool power = false;            ///< whether the ship's power is one of its results
};

/// The numbers that count are those that change a result which the count of the part changes too.
own_results results_of(const held_game& game, int item) {
    own_results out;
    const auto& layout = game.data().ship_layout;
    const auto sockets = sockets_to_fill(*layout, item);
    const auto& rules = rules_of(game);
    auto bare = std::make_shared<ship_layout>(*layout);
    bare->above = {};
    const auto measured = [&](const std::shared_ptr<const ship_layout>& with) {
        std::vector<json> all;
        for (std::size_t n = 0; n <= std::min(sockets.size(), most_counts); ++n)
            all.push_back(ship_comes_to(game, ship_with(with, rules, sockets, item, n, true)));
        return all;
    };
    const auto usual = measured(bare);
    std::vector<std::string> varies;
    for (const auto& [name, first] : usual.front().items())
        if (std::ranges::any_of(usual, [&](const json& one) { return one[name] != first; }))
            varies.push_back(name);
    if (varies.empty())
        return out;
    out.power = std::ranges::find(varies, "power") != varies.end();
    for (const auto& [name, number] : layout->numbers)
        for (const int other : {number + 1, number * 2 + 1, number > 1 ? number / 2 : number + 2}) {
            auto changed = std::make_shared<ship_layout>(*bare);
            changed->numbers[name] = other;
            const auto now = measured(changed);
            bool any = false;
            for (std::size_t n = 0; n < usual.size() && !any; ++n)
                any = std::ranges::any_of(varies, [&](const std::string& result) {
                    return now[n][result] != usual[n][result];
                });
            if (any) {
                out.numbers.insert(name);
                break;
            }
        }
    return out;
}

/// What each number of the part fitted gives, with only the results that the number changes, and
/// the parts of a new game's ship whose sockets it is in then.
json table_of(const held_game& game, int item) {
    const auto& layout = game.data().ship_layout;
    const auto sockets = sockets_to_fill(*layout, item);
    std::vector<json> all;
    for (std::size_t n = 0; n <= std::min(sockets.size(), most_counts); ++n)
        all.push_back(gives(game, ship_with(layout, rules_of(game), sockets, item, n)));
    std::vector<std::string> varies;
    for (const auto& [name, first] : all.front().items())
        if (std::ranges::any_of(all, [&](const json& one) { return one[name] != first; }))
            varies.push_back(name);
    json rows = json::array();
    if (varies.empty())
        return rows;
    const auto usual = static_cast<std::size_t>(fitted_in_new_ship(game, item));
    for (std::size_t n = 0; n < all.size(); ++n) {
        json gives = json::object();
        for (const auto& name : varies)
            gives[name] = all[n][name];
        json row{{"fitted", n}, {"new_ship", n == usual}, {"gives", std::move(gives)}};
        json replaced = json::array();
        for (std::size_t i = 0; i < n; ++i) {
            const auto [b, s] = sockets[i];
            if (b < layout->new_fitted.size() && s < layout->new_fitted[b].size())
                if (const int held = layout->new_fitted[b][s]; held >= 0 && held != item)
                    replaced.push_back(part_id(game, held));
        }
        if (!replaced.empty())
            row["in_place_of"] = std::move(replaced);
        rows.push_back(std::move(row));
    }
    return rows;
}

/// The craft the ship launches that are this item, by their numbers from 1.
json craft_that_are(const held_game& game, const std::string& id) {
    json out = json::array();
    const auto& craft = game.data().fight_shape.launch_types;
    for (std::size_t i = 0; i < craft.size(); ++i)
        if (craft[i].item == id)
            out.push_back(i + 1);
    return out;
}

bool in_a_barrel(const held_game& game, int item) {
    const auto& layout = *game.data().ship_layout;
    const auto& turret = layout.role.turret;
    if (!turret || turret->bay < 0)
        return false;
    const auto& sockets = layout.bays[static_cast<std::size_t>(turret->bay)].sockets;
    for (std::size_t s = 0; s < sockets.size(); ++s) {
        const bool barrel =
            turret->sockets.empty()
                ? s < 4
                : std::ranges::find(turret->sockets, static_cast<int>(s)) != turret->sockets.end();
        if (barrel && std::ranges::find(sockets[s].takes, item) != sockets[s].takes.end())
            return true;
    }
    return false;
}

/// The encounters that fit the player's ship with the part.
json encounters_with(const held_game& game, const std::string& id) {
    json out = json::array();
    for (const auto& one : encounters_fitting(game, id))
        if (out.empty() || out.back() != one.encounter)
            out.push_back(one.encounter);
    return out;
}

/// Who trades the part, and at what price.
json prices_of(const held_game& game, int item) {
    json out = json::array();
    const auto& data = game.data();
    const auto at = static_cast<std::size_t>(item);
    for (const auto& [people, row] : data.prices)
        if (at < row.sells.size() && (row.sells[at] != 0 || row.buys[at] != 0))
            out.push_back({{"people", people_words(game, data.species_of(people))},
                           {"sells", row.sells[at]},
                           {"buys", row.buys[at]}});
    return out;
}

json sockets_of(const held_game& game, int item) {
    const auto& layout = *game.data().ship_layout;
    json bays = json::array();
    for (std::size_t b = 0; b < layout.bays.size(); ++b) {
        json sockets = json::array();
        for (std::size_t s = 0; s < layout.bays[b].sockets.size(); ++s) {
            const auto& takes = layout.bays[b].sockets[s].takes;
            json ids = json::array();
            for (const int one : takes)
                ids.push_back(part_id(game, one));
            const int held = b < layout.new_fitted.size() && s < layout.new_fitted[b].size()
                                 ? layout.new_fitted[b][s]
                                 : -1;
            sockets.push_back({{"socket", s + 1},
                               {"takes_it", std::ranges::find(takes, item) != takes.end()},
                               {"takes", std::move(ids)},
                               {"new_ship", held < 0 ? json(nullptr) : json(part_id(game, held))}});
        }
        bays.push_back({{"bay", layout.bays[b].name}, {"sockets", std::move(sockets)}});
    }
    return bays;
}

} // namespace

std::vector<encounter_fit> encounters_fitting(const held_game& game, const std::string& id) {
    std::vector<encounter_fit> out;
    for (const auto& [path, text] : *game.texts) {
        if (!path.starts_with("encounters/") || !path.ends_with(".json"))
            continue;
        const auto doc = json::parse(text, nullptr, false);
        if (!doc.is_object() || !doc.contains("player") || !doc["player"].is_object() ||
            !doc["player"].contains("fitted") || !doc["player"]["fitted"].is_object())
            continue;
        for (const auto& [bay, parts] : doc["player"]["fitted"].items())
            if (parts.is_array())
                for (std::size_t s = 0; s < parts.size(); ++s)
                    if (parts[s] == id)
                        out.push_back({path.substr(11, path.size() - 16), bay, s});
    }
    return out;
}

std::string no_parts_of_its_own(const held_game& game) {
    if (!game.data().ship_layout)
        return "The game has no rules/ship.json, so its ship and its parts are the original "
               "games', which the program holds and the studio does not change.";
    if (from_program(game, items_file))
        return copy_it_first(game, items_file);
    return {};
}

std::vector<int> parts_of(const held_game& game) {
    std::vector<int> out;
    const auto& items = *game.data().items;
    for (std::size_t i = 0; i < items.size(); ++i)
        if (items.at(static_cast<int>(i)).kind == games::trade::item_kind::fitted)
            out.push_back(static_cast<int>(i));
    return out;
}

const std::string& part_id(const held_game& game, int item) {
    return game.data().items->at(item).id;
}

std::string part_name(const held_game& game, int item) {
    const auto& one = game.data().items->at(item);
    return one.name.empty() ? one.id : one.name;
}

core::result<int> part_called(const held_game& game, const std::string& name) {
    const auto wanted = in_small_letters(name);
    const auto all = parts_of(game);
    for (const int item : all)
        if (part_id(game, item) == wanted)
            return item;
    for (const int item : all)
        if (in_small_letters(part_name(game, item)) == wanted)
            return item;
    std::vector<std::string> known;
    for (const int item : all)
        known.push_back(part_id(game, item));
    if (known.empty())
        return core::fail(core::errc::not_found,
                          "The pack has no parts. A part is an item of rules/items.json whose kind "
                          "is fitted.");
    return core::fail(core::errc::not_found, "The pack has no part called " + name +
                                                 ". Its parts are: " + listed(known) + ".");
}

int sockets_taking(const held_game& game, int item) {
    return static_cast<int>(sockets_to_fill(*game.data().ship_layout, item).size());
}

int fitted_in_new_ship(const held_game& game, int item) {
    int count = 0;
    for (const auto& bay : game.data().ship_layout->new_fitted)
        count += static_cast<int>(std::ranges::count(bay, item));
    return count;
}

const std::vector<extra_role>& extra_roles() {
    static const std::vector<extra_role> all{
        {"gun_rate", "the main gun's rate of fire"},
        {"drive", "the top speed and the thrust"},
        {"turn", "the turn rate"},
        {"shield_front", "the hits from ahead that are turned aside"},
        {"shield_back", "the hits from astern that are turned aside"}};
    return all;
}

std::vector<grouped_value> part_values(const held_game& game, int item) {
    std::vector<grouped_value> out;
    const auto& data = game.data();
    const auto& layout = *data.ship_layout;
    const auto& id = part_id(game, item);
    const auto own = results_of(game, item);
    const bool barrel = in_a_barrel(game, item);
    const auto extra = [&](const std::string& at) {
        const auto& above = data.ship.above;
        for (const auto& [name, one] :
             {std::pair{"gun_rate", &above.gun_rate}, std::pair{"drive", &above.drive},
              std::pair{"turn", &above.turn}, std::pair{"shield_front", &above.shield_front},
              std::pair{"shield_back", &above.shield_back}})
            if (at.starts_with(std::string("above_count/") + name + "/"))
                return one->part == id;
        return false;
    };
    const std::set<std::string_view> of_power{"player_speed_percent", "thrust_power_ref",
                                              "hold_power_ref"};
    const auto belongs = [&](const grouped_value& one) {
        const auto& [group, value] = one;
        if (group == "parts")
            return own.numbers.contains(value.name);
        if (group == "extra parts")
            return extra(value.at);
        if (group == "gunner")
            return layout.turret_mind == item;
        if (group.starts_with("wingman"))
            return layout.fighter_mind == item;
        if (group == "turret")
            return barrel;
        if (group == "probe")
            return data.fight_shape.probe_item == id;
        if (group == "hull")
            return layout.hull && layout.hull->plating == item &&
                   value.name == "hull_plating_percent";
        return own.power && of_power.contains(value.name);
    };
    for (auto& one : player_ship_values(game))
        if (belongs(one))
            out.push_back(std::move(one));
    if (barrel) {
        out.push_back({"turret", {"turret_volley", ship_rules_file, "roles/turret/volley"}});
        out.push_back({"turret", {"turret_cooled", ship_rules_file, "roles/turret/cooled"}});
    }
    out.push_back({"stores", {"spares", ship_rules_file, "new_ship/spares/" + place_part(id)}});
    if (layout.hull && layout.hull->plating == item)
        out.push_back({"stores", {"plating", ship_rules_file, "new_ship/plating"}});
    if (!from_program(game, starting_goods_file))
        out.push_back({"stores", {"loose", starting_goods_file, place_part(id)}});
    if (layout.practice)
        out.push_back(
            {"stores", {"practice_stores", ship_rules_file, "practice/stores/" + place_part(id)}});
    // (A value the file can have no such thing at is none.)
    std::erase_if(out, [&](const grouped_value& one) { return !field_of(game, one.value); });
    return out;
}

std::vector<part_words> words_about(const held_game& game, int item) {
    std::vector<part_words> out;
    const auto take = [&](const std::string& file, const std::string& at) {
        const auto text = game.texts->find(file);
        if (text == game.texts->end())
            return;
        if (const auto held = json_at(text->second, at);
            held && held->is_string() && !held->get<std::string>().empty())
            out.push_back({file, at, held->get<std::string>()});
    };
    // (The engine room's columns go by the parts of the ship, the trading page's by the items.)
    const auto& fits = game.data().ship_layout->parts;
    const auto column = std::ranges::find(fits, item) - fits.begin();
    take("layouts/engine_room.json", "columns/" + std::to_string(column) + "/about");
    take("layouts/trade.json", "words/about/" + std::to_string(item));
    return out;
}

core::result<json> parts_listed(const held_game& game) {
    if (const auto why = no_parts_of_its_own(game); !why.empty())
        return core::fail(core::errc::invalid, why);
    json parts = json::array();
    const auto& layout = *game.data().ship_layout;
    for (const int item : parts_of(game)) {
        json bays = json::array();
        for (const auto& bay : layout.bays)
            if (std::ranges::any_of(bay.sockets, [&](const ship_layout::socket& one) {
                    return std::ranges::find(one.takes, item) != one.takes.end();
                }))
                bays.push_back(bay.name);
        parts.push_back({{"part", part_id(game, item)},
                         {"name", part_name(game, item)},
                         {"number", item},
                         {"bays", std::move(bays)},
                         {"sockets", sockets_taking(game, item)},
                         {"in_new_ship", fitted_in_new_ship(game, item)}});
    }
    return json{{"file", items_file}, {"parts", std::move(parts)}};
}

core::result<json> part_shown(const held_game& game, int item) {
    if (const auto why = no_parts_of_its_own(game); !why.empty())
        return core::fail(core::errc::invalid, why);
    const auto& data = game.data();
    const auto& layout = *data.ship_layout;
    const auto& id = part_id(game, item);
    json out{{"part", id},
             {"name", part_name(game, item)},
             {"number", item},
             {"file", items_file},
             {"fits_sockets", sockets_taking(game, item)},
             {"in_new_ship", fitted_in_new_ship(game, item)},
             {"with_so_many_fitted", table_of(game, item)}};
    json jobs = json::array();
    const auto job = [&](bool has, const char* name) {
        if (has)
            jobs.push_back(name);
    };
    const auto at = [&](const std::optional<games::combat::ship_shape::place>& place) {
        if (!place || place->bay < 0)
            return false;
        const auto& takes = layout.bays[static_cast<std::size_t>(place->bay)]
                                .sockets[static_cast<std::size_t>(place->socket)]
                                .takes;
        return std::ranges::find(takes, item) != takes.end();
    };
    job(layout.turret_mind == item,
        gunner_fights(game) ? "fires_the_turret" : "could_fire_the_turret");
    job(layout.fighter_mind == item,
        wingman_fights(game) ? "flies_the_craft" : "could_fly_the_craft");
    job(in_a_barrel(game, item), "is_a_turret_barrel");
    job(std::ranges::find(layout.heavy_parts, item) != layout.heavy_parts.end(),
        "makes_a_barrel_heavy");
    job(at(layout.role.navigator), "is_the_navigator");
    job(layout.jam_part == item, "jams_weapons");
    job(layout.hull && layout.hull->plating == item, "mends_the_hull");
    job(data.fight_shape.probe_item == id, "is_the_probe");
    const auto craft = craft_that_are(game, id);
    job(!craft.empty(), "is_a_craft");
    out["jobs"] = std::move(jobs);
    if (!craft.empty())
        out["craft"] = craft;
    json extras = json::object();
    const auto& above = data.ship.above;
    for (const auto& [name, one] :
         {std::pair{"gun_rate", &above.gun_rate}, std::pair{"drive", &above.drive},
          std::pair{"turn", &above.turn}, std::pair{"shield_front", &above.shield_front},
          std::pair{"shield_back", &above.shield_back}})
        if (!one->part.empty())
            extras[name] = {{"part", one->part}, {"above", one->above}, {"percent", one->percent}};
    out["extra_parts"] = std::move(extras);
    out["bays"] = sockets_of(game, item);
    out["encounters"] = encounters_with(game, id);
    out["player_reads"] = json::array();
    for (const auto& one : words_about(game, item))
        out["player_reads"].push_back({{"file", one.file}, {"at", one.at}, {"words", one.words}});
    out["prices"] = prices_of(game, item);
    json values = json::object();
    for (const auto& one : part_values(game, item)) {
        auto shown = value_shown(game, one.value);
        if (shown.contains("value") && shown["value"].is_number()) {
            const auto flies = number_as_flown(game, one.value);
            const double number = flies ? *flies : shown["value"].get<double>();
            if (const auto known = in_known_units(unit_of(one.value.name, one.value.file), number))
                shown["comes_to"] = known_words(*known);
        }
        values[one.group][one.value.name] = std::move(shown);
    }
    out["values"] = std::move(values);
    out["says"] = json::array(
        {"with_so_many_fitted is measured by the game's own rules on a new game's ship, with that "
         "many of the part fitted and working and the other parts as they are. Where it needs the "
         "socket of another part, in_place_of names the part it replaces. How the rules work "
         "it out is in the game's code, and only the values listed here can be changed.",
         "Only the player's ship has parts. The ships of other peoples and the launched craft have "
         "values of their own, which ship.compare lists."});
    if (const auto taking = static_cast<std::size_t>(sockets_taking(game, item));
        taking > most_counts) {
        out["table_stops_at"] = most_counts;
        out["says"].push_back("with_so_many_fitted stops at " + std::to_string(most_counts) +
                              " fitted, and " + std::to_string(taking) +
                              " sockets of the ship take the part.");
    }
    return out;
}

} // namespace starspeed::studio
