// The studio's commands that change nothing of the ships: `ship.compare` puts all of them side by
// side, and `ship.try` starts a fight in the game. See commands.h.

#include "studio/core/data_edit.h"
#include "studio/core/fight_units.h"
#include "studio/core/json_edit.h"
#include "studio/core/kept_sets.h"
#include "studio/core/ship_facts.h"
#include "studio/core/system_file.h"
#include "studio/core/trial.h"

#include <algorithm>
#include <cmath>

namespace starspeed::studio {

using json = nlohmann::ordered_json;
using result = core::result<json>;

namespace {

std::unexpected<core::error> refuse(std::string why) {
    return core::fail(core::errc::invalid, std::move(why));
}

/// `value` to one place after the point.
json tenths(double value) {
    return whole_or_not(std::round(value * 10) / 10);
}

/// How fast it flies: `top` in speed units, and `accel` what a frame adds to it (0: it does not
/// fly by thrust, so it has its speed at once).
void put_speed(json& row, double top, double accel) {
    row["top_speed"] = whole_or_not(top);
    row["metres_a_second"] = tenths(metres_a_second(top));
    if (accel > 0 && top > 0)
        row["seconds_to_top_speed"] = tenths(seconds_of_frames(top / accel));
}

json weapon(const std::string& name, int damage) {
    return {{"weapon", name}, {"damage", damage}};
}

json player_row(const held_game& game, const json& ship) {
    const auto fight = flown(game);
    const auto& comes_to = ship["comes_to"];
    json row{{"ship", "player"}, {"of", "player"}};
    if (const auto& hull = game.data().ship.hull)
        row["gone_after_damage"] = hull->points_per_percent * 100;
    row["radius_metres"] = tenths(metres(fight.numbers.player_radius));
    row["mass"] = fight.world.player_mass;
    put_speed(row, comes_to.value("top_speed", 0),
              comes_to.value("thrust", 0LL) / fine_units_to_a_speed);
    row["degrees_a_second"] = tenths(degrees_a_second(comes_to.value("turn_rate", 0LL)));
    json gun = weapon("gun", comes_to.value("gun_damage", 0));
    gun["seconds_between_shots"] = tenths(seconds_of_ticks(comes_to.value("gun_wait_ticks", 0)));
    row["weapons"] = json::array({std::move(gun)});
    return row;
}

json craft_rows(const held_game& game, const json& shown) {
    const auto fight = flown(game);
    json rows = json::array();
    for (std::size_t i = 0; i < fight.shape.launch_types.size(); ++i) {
        const auto& craft = fight.shape.launch_types[i];
        json row{{"ship", shown["craft"][i]["craft"]}, {"of", "craft"}};
        // (One that does damage by its hit has a hull of its own, another its radius.)
        row["gone_after_damage"] =
            (craft.damage != 0 ? fight.numbers.armed_missile_hull : fight.numbers.missile_radius) *
            fight.numbers.damage_per_hull;
        row["radius_metres"] = tenths(metres(fight.numbers.missile_radius));
        // (In thousandths of the ships' unit.)
        row["mass"] = tenths(
            (craft.missile_mass > 0 ? craft.missile_mass : fight.world.missile_mass) / 1000.0);
        const bool driven = craft.top_speed > 0;
        put_speed(row, driven ? craft.top_speed : craft.speed, driven ? craft.accel : 0);
        row["degrees_a_second"] = tenths(degrees_a_second(
            craft.turn_rate > 0 ? craft.turn_rate : fight.numbers.missile_turn_rate));
        row["weapons"] = json::array();
        if (craft.damage > 0)
            row["weapons"].push_back(weapon("its hit", craft.damage));
        if (craft.parts > 0) {
            json blasters = weapon("blasters", fight.numbers.blaster_damage);
            blasters["seconds_between_shots"] =
                tenths(seconds_of_ticks(fight.numbers.blaster_delay));
            row["weapons"].push_back(std::move(blasters));
        }
        rows.push_back(std::move(row));
    }
    return rows;
}

void add_fleet_rows(const held_game& game, const json& people, json& rows) {
    const auto shown = fleet_shown(game, people["people"]);
    if (!shown)
        return;
    for (const auto& [kind, ship] : (*shown)["ships"].items()) {
        const auto& flies = ship["as_flown"];
        json row{{"ship", kind}, {"of", "people"}, {"people", people["people"]}};
        row["gone_after_damage"] = ship["gone_after_damage"];
        row["radius_metres"] = tenths(metres(ship["radius"].get<double>()));
        row["mass"] = ship["mass"] == 0 ? ship["hull"] : ship["mass"];
        put_speed(row, flies["top_speed"].get<double>(), flies["accel"].get<double>());
        row["degrees_a_second"] = tenths(degrees_a_second(ship["turn_rate"].get<double>()));
        row["weapons"] = json::array();
        for (const auto& [name, its] : ship["weapons"].items()) {
            json one = weapon(name, its["damage"].get<int>());
            one["reach_metres"] = tenths(metres(its["as_flown"]["reach"].get<double>()));
            one["seconds_between_shots"] = tenths(seconds_of_frames(its["cooldown"].get<double>()));
            row["weapons"].push_back(std::move(one));
        }
        rows.push_back(std::move(row));
    }
}

result compare(studio_session& on, const std::string&, const json&) {
    const auto game = read_game(on.pack);
    return game ? result(ships_compared(*game)) : result(std::unexpected(game.error()));
}

/// The practice fight or the encounter that `args` name, judged by the game as it is held.
core::result<trial_of> trial_asked(studio_session& on, const json& args) {
    const bool against = args.contains("against"), encounter = args.contains("encounter");
    if (against == encounter)
        return refuse("Say what to fight: a people, for example against=orrow size=full, or an "
                      "encounter of the pack, for example encounter=last_copies.");
    trial_of what;
    if (encounter) {
        if (args.contains("size"))
            return refuse("An encounter has ships of its own, so size goes only with against, for "
                          "example against=orrow size=full.");
        what.encounter = args["encounter"].get<std::string>();
        const auto text = on.pack.read("encounters/" + what.encounter + ".json");
        if (!text)
            return std::unexpected(text.error());
        if (!*text)
            return core::fail(core::errc::not_found, "The pack has no encounter named " +
                                                         what.encounter +
                                                         ". encounter.list tells which it has.");
    }
    // (The game as it is held must be one the program can start.)
    const auto game = read_game(on.pack);
    if (!game)
        return std::unexpected(game.error());
    if (args.contains("set")) {
        const auto set = kept_set_named(on.pack, args["set"].get<std::string>());
        if (!set)
            return std::unexpected(set.error());
        auto put = put_set(on, *game, *set);
        if (!put)
            return std::unexpected(put.error());
        what.with = std::move(put->texts);
    }
    if (encounter)
        return what;
    const auto number = people_called(*game, args["against"]);
    if (!number)
        return std::unexpected(number.error());
    const auto* const traits = game->data().traits(*number);
    if (!traits || traits->fight.empty())
        return refuse("There is no practice fight against " + one_line(args["against"]) +
                      ", because they have no ships that fight.");
    what.people = *number;
    constexpr int most = 4;
    const json size = args.value("size", json("small"));
    if (size == "small")
        what.size = 1;
    else if (size == "full")
        what.size = 2;
    else if (whole_from(size, 1, most))
        what.size = size.get<int>();
    else
        return refuse("The size of the fleet must be small, full or a whole number from 1 to " +
                      std::to_string(most) + ", for example size=full.");
    return what;
}

result try_fight(studio_session& on, const std::string&, const json& args) {
    const auto what = trial_asked(on, args);
    if (!what)
        return std::unexpected(what.error());
    if (!on.trials)
        on.trials = std::make_shared<trials>();
    const bool waits = !on.stays || args.value("wait", false);
    if (auto ok = waits ? on.trials->play(on.pack, on.game, *what)
                        : on.trials->start(on.pack, on.game, *what);
        !ok)
        return std::unexpected(ok.error());
    json out{{"fight", what->encounter.empty()
                           ? json{{"against", args["against"]}, {"size", what->size}}
                           : json{{"encounter", what->encounter}}},
             {"state", "started"}};
    if (args.contains("set"))
        out["fight"]["set"] = args["set"];
    if (!waits) {
        out["says"] = json::array(
            {"The game plays a copy of the pack, with the changes held. The copy and its saved "
             "games are thrown away when the game ends, and the game ends with the studio."});
        return out;
    }
    out["state"] = "ended";
    out["says"] = json::array({"The fight was played on a copy of the pack, which is thrown away. "
                               "Nothing in the pack was changed."});
    return out;
}

} // namespace

json ships_compared(const held_game& game) {
    json rows = json::array(), left_out = json::array();
    if (const auto ship = player_ship_shown(game))
        rows.push_back(player_row(game, *ship));
    else
        left_out.push_back(ship.error().message);
    if (const auto craft = craft_shown(game))
        for (auto& row : craft_rows(game, *craft))
            rows.push_back(std::move(row));
    else
        left_out.push_back(craft.error().message);
    for (const auto& people : fleets_listed(game)["peoples"]) {
        if (people["editable"] == true)
            add_fleet_rows(game, people, rows);
        else
            left_out.push_back(people["why"]);
    }
    return {{"pace", pace_shown(game)},
            {"ships", std::move(rows)},
            {"left_out", std::move(left_out)},
            {"says", json::array({"Speeds, reach and turning are as in a fight, at its pace. A "
                                  "ship without seconds_to_top_speed does not fly by thrust."})}};
}

void add_ship_tool_commands(std::vector<command>& all) {
    all.push_back({"ship.compare",
                   false,
                   "all ships side by side: the player's, its craft and every people's, with what "
                   "each takes, its speed as flown, how fast it turns and its weapons",
                   {},
                   compare});
    all.push_back(
        {"ship.try",
         false,
         "starts a fight in the game for a person to play, on a temporary copy of the pack with "
         "the changes held: a practice fight against a people, or an encounter",
         {{"against", type::text, false, "the people of a practice fight, by name"},
          {"size", type::any, false,
           "how large its fleet is: small (the usual), full, or a number from 1 to 4"},
          {"encounter", type::text, false, "an encounter of the pack, in place of against"},
          {"set", type::text, false,
           "a set of the fights' numbers that fight.keep kept, flown in place of the pack's own"},
          {"wait", type::flag, false,
           "true: answers when the game has ended. A command by itself always waits"}},
         try_fight});
}

} // namespace starspeed::studio
