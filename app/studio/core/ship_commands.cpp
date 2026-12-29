// The studio's commands for the player's ship (`ship.`: rules/ship.json, rules/fight.json,
// rules/fight_world.json and rules/numbers.json) and for the craft it launches (`craft.`:
// rules/fight_shape.json). See commands.h.

#include "games/common/campaign/encounters.h"
#include "games/common/combat/ship_engines.h"
#include "games/common/combat/ship_model.h"
#include "games/common/hooks/ship_rules.h"
#include "studio/core/data_edit.h"
#include "studio/core/data_fields.h"
#include "studio/core/fight_values.h"
#include "studio/core/json_edit.h"
#include "studio/core/ship_facts.h"
#include "studio/core/strings.h"
#include "studio/core/system_journeys.h"
#include "studio/core/value_units.h"

#include <algorithm>
#include <optional>

namespace starspeed::studio {

using json = nlohmann::ordered_json;
using result = core::result<json>;

namespace {

constexpr const char* ship_file = "rules/ship.json";
constexpr const char* fight_file = "rules/fight.json";
constexpr const char* world_file = "rules/fight_world.json";
constexpr const char* store_file = "rules/numbers.json";
constexpr const char* craft_file = "rules/fight_shape.json";

std::unexpected<core::error> refuse(std::string why) {
    return core::fail(core::errc::invalid, std::move(why));
}

/// Some values of one file that are called by their own names there.
struct value_group {
    const char* name;
    const char* file;
    std::vector<const char*> values;
};

const std::vector<value_group>& groups() {
    static const std::vector<value_group> all{
        {"stores", store_file, {"tank", "craft_store", "starting_pods"}},
        {"body", fight_file, {"player_radius", "player_hull", "player_struck_radius"}},
        {"body", world_file, {"player_mass"}},
        {"flight",
         world_file,
         {"player_speed_percent", "thrust_accel", "thrust_power_ref", "reverse_fraction",
          "throttle_spool", "throttle_catch_up", "thrust_cancel", "drift_decay",
          "unpowered_drift_decay"}},
        {"turning", fight_file, {"player_turn_rate", "cockpit_turn_rate"}},
        {"turning", world_file, {"hold_torque", "hold_mass_ref", "hold_power_ref"}},
        {"thrusters",
         world_file,
         {"thruster_sway", "thruster_heave", "thruster_surge", "thruster_roll", "thruster_top",
          "thruster_ramp", "thruster_settle"}},
        {"gun",
         fight_file,
         {"gun_ahead", "gun_speed", "gun_radius", "gun_life_ticks", "gun_alarm_ticks"}},
        {"turret",
         fight_file,
         {"cannon_damage", "heavy_cannon_damage", "cannon_life_extra", "bolt_speed",
          "bolt_turn_rate", "bolt_radius", "bolt_side", "bolt_range", "turret_sight_range"}},
        {"gunner",
         world_file,
         {"gunner_reach", "gunner_turn", "gunner_error", "gunner_error_frames",
          "gunner_settle_frames", "gunner_fire_within", "gunner_lead", "gunner_wait_frames"}},
        {"probe",
         fight_file,
         {"probe_drop", "probe_ahead", "probe_speed", "probe_radius", "probe_ticks"}},
        {"pod", fight_file, {"pod_speed", "pod_radius", "pod_ticks"}},
        {"sight", fight_file, {"sight_range", "sight_cone", "hull_sight_range"}},
        {"flown craft",
         fight_file,
         {"launched_limit", "unguided_limit", "launch_drop", "homing_drop", "missile_radius",
          "missile_turn_rate", "come_home_distance", "blaster_damage", "blaster_delay",
          "blaster_least", "blaster_cost", "blaster_full", "blaster_rise", "blaster_life_extra",
          "blaster_sight_range"}},
        {"flown craft",
         world_file,
         {"missile_mass", "craft_station", "craft_thruster_sway", "craft_thruster_heave",
          "craft_thruster_surge", "craft_thruster_roll", "craft_thruster_top", "recall_frames",
          "recall_speed", "recall_close_speed", "recall_tolerance", "recall_standoff"}},
        {"wingman",
         world_file,
         {"wingman_range", "wingman_guard", "wingman_fire_range", "wingman_clear", "wingman_speed",
          "wingman_turn", "wingman_error", "wingman_error_frames", "wingman_settle_frames",
          "wingman_fire_within", "wingman_lead", "wingman_wait_frames"}},
        {"wingman holds ship",
         world_file,
         {"wingman_tug_look", "wingman_tug_room", "wingman_tug_react", "wingman_tug_turn",
          "wingman_tug_error", "wingman_tug_speed", "wingman_tug_home", "wingman_tug_near",
          "wingman_tug_weave_frames", "wingman_tug_loop"}}};
    return all;
}

/// The values of rules/ship.json, whose places are deeper.
std::vector<grouped_value> ship_values(const held_game& game) {
    std::vector<grouped_value> out;
    const auto& shape = game.data().ship;
    // (What the game's own rules read, by the names the file has.)
    for (const auto& [name, number] : shape.numbers)
        out.push_back({"parts", {name, ship_file, "numbers/" + place_part(name)}});
    if (shape.hull)
        for (const char* const name : {"points_per_percent", "low", "plating_percent"})
            out.push_back(
                {"hull", {std::string("hull_") + name, ship_file, std::string("hull/") + name}});
    const auto& above = shape.above;
    for (const auto& [name, extra] :
         {std::pair{"gun_rate", &above.gun_rate}, std::pair{"drive", &above.drive},
          std::pair{"turn", &above.turn}, std::pair{"shield_front", &above.shield_front},
          std::pair{"shield_back", &above.shield_back}})
        if (!extra->part.empty())
            for (const char* const part : {"above", "percent"})
                out.push_back({"extra parts",
                               {std::string("extra_") + name + "_" + part, ship_file,
                                std::string("above_count/") + name + "/" + part}});
    return out;
}

/// Every value of the player's ship by its plain name, with its group.
std::vector<grouped_value> all_values(const held_game& game) {
    std::vector<grouped_value> out = ship_values(game);
    const auto taken = out.size();
    for (const auto& group : groups())
        for (const char* const name : group.values)
            if (std::ranges::none_of(out.begin(), out.begin() + static_cast<std::ptrdiff_t>(taken),
                                     [&](const auto& one) { return one.value.name == name; }))
                out.push_back({group.name, {name, group.file, name}});
    return out;
}

/// What the parts of a new game's ship come to.
json comes_to(const held_game& game) {
    const auto ship = new_ship(game);
    return ship ? ship_comes_to(game, *ship) : json::object();
}

/// What a value of `comes_to` is called in a sentence.
std::string words_of_result(const std::string& name) {
    static const std::vector<std::pair<std::string_view, std::string_view>> words{
        {"power", "power"},
        {"top_speed", tr("ship.top_speed_flown")},
        {"thrust", tr("ship.thrust_flown")},
        {"turn_rate", tr("ship.turn_rate")},
        {"gun_damage", tr("ship.damage_shot_gun")},
        {"gun_wait_ticks", tr("ship.wait_between_shots_gun_ticks")},
        {"shield_front", tr("ship.shield_ahead")},
        {"shield_back", tr("ship.shield_astern")},
        {"shield_front_extra_percent", tr("ship.percent_hits_from_ahead_turned")},
        {"shield_back_extra_percent", tr("ship.percent_hits_from_astern_turned")},
        {"radar_percent", tr("ship.reach_radar_percent")},
        {"drive_parts_working", tr("ship.number_working_drive_parts")},
        {"fuel_for_a_whole_leg", tr("ship.fuel_whole_leg")}};
    const auto found =
        std::ranges::find(words, name, &std::pair<std::string_view, std::string_view>::first);
    return std::string(found == words.end() ? std::string_view(name) : found->second);
}

json shown_bays(const held_game& game) {
    const auto& layout = *game.data().ship_layout;
    const auto id = [&](int item) -> json {
        return item < 0 ? json(nullptr) : json(layout.item_ids[static_cast<std::size_t>(item)]);
    };
    json bays = json::array();
    for (std::size_t b = 0; b < layout.bays.size(); ++b) {
        json sockets = json::array();
        for (std::size_t s = 0; s < layout.bays[b].sockets.size(); ++s) {
            json takes = json::array();
            for (const int item : layout.bays[b].sockets[s].takes)
                takes.push_back(id(item));
            const auto& fitted = layout.new_fitted;
            sockets.push_back(
                {{"takes", takes},
                 {"new_ship",
                  b < fitted.size() && s < fitted[b].size() ? id(fitted[b][s]) : json(nullptr)}});
        }
        bays.push_back({{"bay", layout.bays[b].name}, {"sockets", std::move(sockets)}});
    }
    return bays;
}

const char* const no_ship_of_its_own = "ship.no_ship_of_its_own";

result ship_told(const held_game& game) {
    if (!game.data().ship_layout)
        return refuse(tr(no_ship_of_its_own));
    json values = json::object();
    for (const auto& one : all_values(game))
        values[one.group][one.value.name] = value_shown(game, one.value);
    const auto& layout = *game.data().ship_layout;
    json spares = json::object();
    for (std::size_t item = 0; item < layout.new_spares.size(); ++item)
        if (layout.new_spares[item] > 0)
            spares[layout.item_ids[item]] = layout.new_spares[item];
    json out{{"file", ship_file},
             {"pace", pace_shown(game)},
             {"comes_to", comes_to(game)},
             {"bays", shown_bays(game)},
             {"new_ship_spares", std::move(spares)},
             {"new_ship_plating", layout.plating}};
    if (!layout.hit_table.empty()) {
        json hits = json::object();
        for (const int bay : layout.hit_table) {
            const auto name =
                bay < 0 ? std::string("hull") : layout.bays[static_cast<std::size_t>(bay)].name;
            hits[name] = hits.value(name, 0) + 1;
        }
        out["hits_land_on"] = std::move(hits);
        out["hits_out_of"] = layout.hit_table.size();
    }
    out["values"] = std::move(values);
    out["says"] = json::array({tr("ship.comes_what_parts_new_games")});
    return out;
}

result show_ship(studio_session& on, const std::string&, const json&) {
    const auto game = read_game(on.pack);
    return game ? ship_told(*game) : result(std::unexpected(game.error()));
}

result set_ship(studio_session& on, const std::string& command, const json& args) {
    const auto game = read_game(on.pack);
    if (!game)
        return std::unexpected(game.error());
    if (!game->data().ship_layout)
        return refuse(tr(no_ship_of_its_own));
    std::vector<named_value> values;
    for (auto& one : all_values(*game))
        values.push_back(std::move(one.value));
    if (args["values"].empty())
        return refuse(tr("ship.give_least_one_value_values", {listed(value_names(values))}));
    data_edit edit(on);
    for (const auto& [name, now] : args["values"].items()) {
        if (name == "player_top_speed")
            return refuse(no_top_speed_words(*game));
        const auto found = std::ranges::find(values, name, &named_value::name);
        if (found == values.end())
            return refuse(tr("ship.ship_has_no_value_named", {name, listed(value_names(values))}));
        if (const auto ok = set_named(edit, *game, *found, now); !ok)
            return std::unexpected(ok.error());
    }
    return edit.finish(command, args, *game, [&](data_edit& to, const held_game& after) {
        say_results(to, *game, after);
        tell_tank(to, *game, after);
        if (args["values"].contains("bolt_speed"))
            to.say(tr("ship.bolt_speed_also_speed_every"));
    });
}

result fit_ship(studio_session& on, const std::string& command, const json& args) {
    const auto game = read_game(on.pack);
    if (!game)
        return std::unexpected(game.error());
    if (!game->data().ship_layout)
        return refuse(tr(no_ship_of_its_own));
    const auto& bays = game->data().ship.bays;
    const auto name = args["bay"].get<std::string>();
    const auto bay = std::ranges::find(bays, name, &games::combat::ship_shape::bay::name);
    if (bay == bays.end()) {
        std::vector<std::string> known;
        for (const auto& one : bays)
            known.push_back(one.name);
        return core::fail(core::errc::not_found,
                          tr("ship.ship_has_no_bay_named", {name, listed(known)}));
    }
    const auto& parts = args["parts"];
    if (parts.size() > bay->sockets.size())
        return refuse(tr("ship.bay_has_sockets_parts_were",
                         {name, std::to_string(bay->sockets.size()), std::to_string(parts.size()),
                          bay->sockets.front().takes.front()}));
    for (std::size_t s = 0; s < parts.size(); ++s) {
        const auto& takes = bay->sockets[s].takes;
        if (parts[s].is_null() ||
            (parts[s].is_string() &&
             std::ranges::find(takes, parts[s].get<std::string>()) != takes.end()))
            continue;
        return refuse(tr("ship.socket_bay_takes_null_nothing",
                         {std::to_string(s + 1), name, listed(takes), one_line(parts[s])}));
    }
    const auto b = static_cast<std::size_t>(bay - bays.begin());
    data_edit edit(on);
    if (from_program(*game, ship_file))
        return refuse(copy_it_first(*game, ship_file));
    // (The same parts in another way of writing them are no change.)
    json was = json::array(), now = json::array();
    const auto& fitted = game->data().ship.fitted;
    for (std::size_t s = 0; s < bay->sockets.size(); ++s) {
        const auto held = b < fitted.size() && s < fitted[b].size() ? fitted[b][s] : std::string();
        was.push_back(held.empty() ? json(nullptr) : json(held));
        now.push_back(s < parts.size() ? parts[s] : json(nullptr));
    }
    if (was != now)
        if (const auto ok = edit.set(ship_file, "new_ship/fitted/" + place_part(name), now); !ok)
            return std::unexpected(ok.error());
    return edit.finish(command, args, *game, [&](data_edit& to, const held_game& after) {
        say_results(to, *game, after);
    });
}

/// What a kind of launched craft is called: the item that it is, else its number from 1.
std::string craft_name(const held_game& game, std::size_t index) {
    const auto& item = game.data().fight_shape.launch_types[index].item;
    return item.empty() ? std::to_string(index + 1) : item;
}

const std::vector<const char*>& craft_values() {
    static const std::vector<const char*> all{
        "damage", "parts",     "guidance",    "speed",        "top_speed",
        "accel",  "turn_rate", "turn_gain",   "steer_after",  "missile_mass",
        "model",  "launch_at", "eject_speed", "eject_frames", "eject_release_frames"};
    return all;
}

const char* const no_craft_of_its_own = "ship.no_craft_of_its_own";

/// The values of the craft `index`, by plain name.
std::vector<named_value> values_of_craft(std::size_t index) {
    std::vector<named_value> out;
    for (const char* const name : craft_values())
        out.push_back({name, craft_file, "launch_types/" + std::to_string(index) + "/" + name});
    return out;
}

result craft_told(const held_game& game) {
    if (game.data().fight_shape.launch_types.empty())
        return refuse(tr(no_craft_of_its_own));
    const auto fight = flown(game);
    json all = json::array();
    for (std::size_t i = 0; i < fight.shape.launch_types.size(); ++i) {
        const auto& craft = fight.shape.launch_types[i];
        json values = json::object();
        for (const auto& one : values_of_craft(i))
            values[one.name] = value_shown(game, one);
        json as_flown{{"speed", craft.speed}};
        if (craft.top_speed > 0) {
            as_flown["top_speed"] = craft.top_speed;
            as_flown["accel"] = craft.accel;
        }
        all.push_back({{"craft", craft_name(game, i)},
                       {"number", i + 1},
                       {"as_flown", std::move(as_flown)},
                       {"values", std::move(values)}});
    }
    return json{{"file", craft_file}, {"pace", pace_shown(game)}, {"craft", std::move(all)}};
}

result show_craft(studio_session& on, const std::string&, const json&) {
    const auto game = read_game(on.pack);
    return game ? craft_told(*game) : result(std::unexpected(game.error()));
}

result set_craft(studio_session& on, const std::string& command, const json& args) {
    const auto game = read_game(on.pack);
    if (!game)
        return std::unexpected(game.error());
    const auto count = game->data().fight_shape.launch_types.size();
    if (count == 0)
        return refuse(tr(no_craft_of_its_own));
    std::optional<std::size_t> index;
    std::vector<std::string> known;
    for (std::size_t i = 0; i < count; ++i) {
        known.push_back(craft_name(*game, i));
        if (args["craft"] == known.back() ||
            whole_from(args["craft"], static_cast<long long>(i) + 1, static_cast<long long>(i) + 1))
            index = i;
    }
    if (!index)
        return core::fail(core::errc::not_found, tr("ship.ship_launches_no_craft_called",
                                                    {one_line(args["craft"]), listed(known)}));
    const auto values = values_of_craft(*index);
    if (args["values"].empty())
        return refuse(tr("ship.give_least_one_value_values_damage", {listed(value_names(values))}));
    data_edit edit(on);
    for (const auto& [name, now] : args["values"].items()) {
        const auto found = std::ranges::find(values, name, &named_value::name);
        if (found == values.end())
            return refuse(tr("ship.craft_has_no_value_named",
                             {known[*index], name, listed(value_names(values))}));
        if (const auto ok = set_named(edit, *game, *found, now); !ok)
            return std::unexpected(ok.error());
    }
    return edit.finish(command, args, *game, [&](data_edit& to, const held_game& after) {
        const auto& written = after.data().fight_shape.launch_types[*index];
        const auto craft = flown(after).shape.launch_types[*index];
        const auto say = [&](const char* name, const std::string& what, int is, int flies) {
            if (args["values"].contains(name) && is != flies)
                to.say(tr("ship.craft_which_pace_fights",
                          {what, known[*index], std::to_string(is), std::to_string(flies)}));
        };
        say("speed", "speed", written.speed, craft.speed);
        say("top_speed", tr("ship.top_speed"), written.top_speed, craft.top_speed);
        say("accel", "acceleration", written.accel, craft.accel);
    });
}

} // namespace

std::optional<games::combat::declared_ship_model> new_ship(const held_game& game) {
    const auto& layout = game.data().ship_layout;
    auto& services = game.host->services();
    if (!layout || !services.has<games::hooks::ship_rules>())
        return std::nullopt;
    return games::combat::declared_ship_model(
        layout, *ext::service_ref<games::hooks::ship_rules>(services));
}

json ship_comes_to(const held_game& game, const games::combat::declared_ship_model& ship) {
    const auto fight = flown(game);
    const int power = ship.power_capacity(), drive = ship.drive_percent();
    const int top =
        games::combat::engines_top_speed(power, fight.world.player_speed_percent, drive);
    json out{{"power", power}, {"top_speed", top}};
    if (fight.world.thrust_accel > 0)
        out["thrust"] = games::combat::engines_thrust(fight.world, top, drive);
    out["turn_rate"] =
        std::min(static_cast<long long>(fight.numbers.player_turn_rate) * ship.turn_percent() / 100,
                 0xFFFFLL);
    out["gun_damage"] = ship.main_gun_damage();
    out["gun_wait_ticks"] = ship.main_gun_delay();
    out["shield_front"] = ship.shield_front();
    out["shield_back"] = ship.shield_back();
    out["shield_front_extra_percent"] = ship.shield_front_extra();
    out["shield_back_extra_percent"] = ship.shield_back_extra();
    out["radar_percent"] = ship.radar_reach();
    out["drive_parts_working"] = ship.drive_working();
    for (const auto& [number, cluster] : game.clusters)
        if (const auto* const table = game.data().encounters_of(number)) {
            if (const auto fuel = ship.fuel_for(table->leg_length))
                out["fuel_for_a_whole_leg"] = *fuel;
            break;
        }
    return out;
}

void say_results(data_edit& to, const held_game& before, const held_game& after) {
    const auto was = comes_to(before), is = comes_to(after);
    // (What a player knows it by, where the game's own unit is another.)
    const auto known = [](const std::string& name, const json& value) {
        const std::string unit = name == "top_speed"        ? "speed"
                                 : name == "turn_rate"      ? "turn_rate"
                                 : name == "gun_wait_ticks" ? "ticks"
                                                            : "";
        return in_known_units(unit, value.get<double>());
    };
    for (const auto& [name, now] : is.items()) {
        if (!was.contains(name) || was[name] == now)
            continue;
        std::string words = tr("ship.new_games_ship_now",
                               {words_of_result(name), one_line(now), one_line(was[name])});
        if (const auto here = known(name, now), before_it = known(name, was[name]);
            here && before_it)
            words += tr("ship.that_is_and_was",
                        {known_words(*here), whole_or_not(before_it->amount).dump()});
        to.say(words);
    }
    // (Told only where the ship flies by thrust.)
    if (was.contains("thrust") && !is.contains("thrust"))
        to.say(tr("ship.new_games_ship_no_longer", {one_line(was["thrust"])}));
    else if (is.contains("thrust") && !was.contains("thrust"))
        to.say(tr("ship.new_games_ship_now_flies", {one_line(is["thrust"])}));
}

std::string no_top_speed_words(const held_game& game) {
    return tr("ship.player_top_speed_rules_fight",
              {std::to_string(game.data().fight_world.player_speed_percent)});
}

result player_ship_shown(const held_game& game) {
    return ship_told(game);
}
result craft_shown(const held_game& game) {
    return craft_told(game);
}
std::vector<grouped_value> player_ship_values(const held_game& game) {
    return all_values(game);
}
std::vector<grouped_value> player_fight_values() {
    std::vector<grouped_value> out;
    for (const auto& group : groups())
        for (const char* const name : group.values)
            if (group.file != std::string_view(store_file))
                out.push_back({group.name, {name, group.file, name}});
    return out;
}
std::vector<named_value> craft_values_of(const held_game& game, std::size_t index) {
    return index < game.data().fight_shape.launch_types.size() ? values_of_craft(index)
                                                               : std::vector<named_value>();
}

void add_ship_commands(std::vector<command>& all) {
    all.push_back({"ship.show", false, tr("ship.players_ship_bays_what_new"), {}, show_ship});
    all.push_back({"ship.set", true, tr("ship.changes_numbers_players_ship_whichever"),
                   with_data_arguments(
                       {{"values", type::object, true, tr("ship.values_change_names_ship_show")}}),
                   set_ship});
    all.push_back({"ship.fit", true, tr("ship.says_which_parts_new_games"),
                   with_data_arguments(
                       {{"bay", type::text, true, tr("ship.bays_name_ship_show_tells")},
                        {"parts", type::list, true, tr("ship.part_each_socket_order_items")}}),
                   fit_ship});
    all.push_back(
        {"craft.show", false, tr("ship.craft_ship_launches_every_value"), {}, show_craft});
    all.push_back({"craft.set", true, tr("ship.changes_one_kind_craft_ship"),
                   with_data_arguments(
                       {{"craft", type::any, true, tr("ship.crafts_item_number_from_1")},
                        {"values", type::object, true, tr("ship.values_change_names_craft_show")}}),
                   set_craft});
}

} // namespace starspeed::studio
