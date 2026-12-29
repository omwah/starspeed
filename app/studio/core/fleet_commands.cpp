// The studio's commands for the ships of the peoples a game fights and for their fleets, all named
// `fleet.`: rules/fleet_ships.json. See commands.h.

#include "games/common/campaign/fleet_models.h"
#include "games/common/combat/fight_pace.h"
#include "games/common/combat/placed_ship.h"
#include "games/common/hooks/fight_rules.h"
#include "games/wide/combat/wide_species.h"
#include "studio/core/behaviours.h"
#include "studio/core/data_edit.h"
#include "studio/core/fight_values.h"
#include "studio/core/json_edit.h"
#include "studio/core/ship_facts.h"
#include "studio/core/strings.h"
#include "studio/core/system_file.h"

#include <algorithm>
#include <array>
#include <optional>

namespace starspeed::studio {

using json = nlohmann::ordered_json;
using result = core::result<json>;

namespace {

using games::combat::at_pace;
using games::combat::fleet_people;
using games::combat::fleet_ship_kind;
using games::combat::fleet_start;
using games::combat::fleet_weapon;

constexpr const char* ships_file = "rules/fleet_ships.json";
constexpr int fastest = 32767;
constexpr int most_fleets = 4;
/// A fleet met on a journey is of level 0 or 1.
constexpr std::size_t journey_fleets = 2;
constexpr const char* journeys_words = "fleet.journeys_words";

std::unexpected<core::error> refuse(std::string why) {
    return core::fail(core::errc::invalid, std::move(why));
}

/// How a people's numbers are flown.
struct pace_of_people {
    int ships = 100, pace = 100;

    pace_of_people(const held_game& game, const fleet_people& people) {
        if (!people.paced)
            return;
        ships = game.data().fight_world.ship_speed_percent;
        pace = game.data().fight_world.pace_percent;
    }
    games::combat::flown_engines engines(const fleet_ship_kind& ship) const {
        return games::combat::engines_at(ship, ships, pace);
    }
    int distance(int value) const { return at_pace(value, pace); }
    /// How fast a weapon's shot flies: its own speed, or the fights'.
    int shot_speed(const held_game& game, const fleet_weapon& weapon) const {
        if (weapon.speed > 0)
            return std::min(distance(weapon.speed), fastest);
        return flown(game).numbers.bolt_speed;
    }
};

/// The people the argument `people` names, with its ships in the file.
struct people_asked {
    int number = 0;
    std::string name;
    const fleet_people* ships = nullptr;
};

std::string not_in_file(const held_game& game, int number) {
    return tr("fleet.ships_not_they_set_script", {people_words(game, number), ships_file});
}

core::result<people_asked> asked_for(const held_game& game, const json& name) {
    const auto number = people_called(game, name);
    if (!number)
        return std::unexpected(number.error());
    const auto* const traits = game.data().traits(*number);
    if (!traits)
        return refuse(tr("fleet.nobody_player_not_peoples_species"));
    const auto& peoples = game.data().fleet_ships.peoples;
    const auto found = peoples.find(traits->name);
    if (found == peoples.end())
        return refuse(not_in_file(game, *number));
    return people_asked{*number, traits->name, &found->second};
}

/// That the people have no ship of the kind, and which they have (none: they have it).
std::optional<std::string> no_such_kind(const held_game& game, const people_asked& people,
                                        const std::string& kind) {
    if (people.ships->ships.contains(kind))
        return std::nullopt;
    std::vector<std::string> kinds;
    for (const auto& [name, ship] : people.ships->ships)
        kinds.push_back(name);
    return tr("fleet.have_no_ship_kind_their",
              {people_words(game, people.number), kind, listed(kinds)});
}

/// The kinds of ship the people's script says it can set up (empty: it does not say).
std::vector<games::combat::fleet_kind> kinds_of_script(const held_game& game, int number) {
    auto& services = game.host->services();
    if (!services.has<games::hooks::fight_rules>())
        return {};
    const auto rules = ext::service_ref<games::hooks::fight_rules>(services);
    const std::map<std::string, core::byte_vector> no_files;
    const auto made = rules->species(
        number, {game.host->species_maker_catalog().stats(), no_files,
                 [&game](games::hooks::species_number n) { return game.data().traits(n); }});
    const auto* const wide = made ? made->wide() : nullptr;
    if (!wide || !wide->places())
        return {};
    const auto kinds = wide->kinds();
    return {kinds.begin(), kinds.end()};
}

json shown_weapon(const held_game& game, const pace_of_people& pace, const fleet_weapon& weapon) {
    return {{"damage", weapon.damage},
            {"reach", weapon.reach},
            {"cooldown", weapon.cooldown},
            {"speed", weapon.speed},
            {"life", weapon.life},
            {"model", weapon.model},
            {"as_flown",
             {{"reach", pace.distance(weapon.reach)}, {"speed", pace.shot_speed(game, weapon)}}}};
}

/// What the reading of the behaviours (null: none was made) tells of the ship: its behaviour, all
/// its values, those that are flown at the pace of the fights as they are then, and what of them
/// does not go together; or why it cannot behave so.
json shown_behaviour(const held_game& game, const fleet_people& people, const std::string& name,
                     const std::string& kind, const json* reading) {
    const auto& own = people.ships.at(kind).behaviour;
    if (!own)
        return tr("fleet.written_packs_script");
    json out{{"name", own->name}, {"version", own->version}};
    if (!reading || !(*reading)["peoples"].contains(name))
        return out;
    const auto& told = (*reading)["peoples"][name];
    const auto* const def = behaviour_of((*reading)["behaviours"], own->name, own->version);
    if (told["wrong"].contains(kind))
        out["wrong"] =
            told["wrong"][kind].get<std::string>() + (def ? std::string() : unread_words(*reading));
    if (!def || !told["ships"].contains(kind))
        return out;
    const auto& ship = told["ships"][kind];
    out["title"] = (*def)["title"];
    out["values"] = json::object();
    json as_flown = json::object();
    for (const auto& param : (*def)["params"]) {
        const auto called = param["name"].get<std::string>();
        const auto& value = ship["values"][called];
        out["values"][called] = value;
        if (const auto flies = behaviour_value_flown(game, people, param, value);
            flies && *flies != value)
            as_flown[called] = *flies;
    }
    if (!as_flown.empty())
        out["as_flown"] = std::move(as_flown);
    if (!ship["notes"].empty())
        out["notes"] = ship["notes"];
    return out;
}

json shown_ship(const held_game& game, const fleet_people& people, const fleet_ship_kind& ship) {
    const pace_of_people pace(game, people);
    const auto [top, accel] = pace.engines(ship);
    json as_flown{{"top_speed", top}, {"accel", accel}};
    if (accel > 0)
        as_flown["frames_to_top_speed"] = (top + accel - 1) / accel;
    json weapons = json::object();
    for (const auto& [name, weapon] : ship.weapons)
        weapons[name] = shown_weapon(game, pace, weapon);
    return {{"hull", ship.hull},
            {"gone_after_damage", ship.hull * game.data().fight_numbers.damage_per_hull},
            {"radius", ship.radius},
            {"top_speed", ship.top_speed},
            {"accel", ship.accel},
            {"turn_rate", ship.turn_rate},
            {"model", ship.model},
            {"mass", ship.mass},
            {"hold_mass", ship.hold_mass},
            {"as_flown", std::move(as_flown)},
            {"weapons", std::move(weapons)}};
}

json shown_fleet(const held_game& game, const fleet_people& people, std::size_t index) {
    const pace_of_people pace(game, people);
    json ships = json::array();
    for (const auto& one : people.fleets[index])
        ships.push_back({{"kind", one.kind},
                         {"place", one.place},
                         {"heading", one.heading},
                         {"pitch", one.pitch},
                         {"place_as_flown",
                          {pace.distance(one.place[0]), pace.distance(one.place[1]),
                           pace.distance(one.place[2])}}});
    return {{"size", index + 1}, {"ships", std::move(ships)}};
}

/// "2 sparks and 1 hammer" as `{"spark": 2, "hammer": 1}`.
json counted(const std::vector<fleet_start>& fleet) {
    json out = json::object();
    for (const auto& one : fleet)
        out[one.kind] = out.value(one.kind, 0) + 1;
    return out;
}

json fleets_told(const held_game& game) {
    json all = json::array();
    for (const auto& traits : game.data().species_list) {
        json one{{"people", traits.name}, {"called", people_words(game, traits.number)}};
        const auto found = game.data().fleet_ships.peoples.find(traits.name);
        if (found == game.data().fleet_ships.peoples.end()) {
            one["editable"] = false;
            one["why"] = traits.fight.empty()
                             ? tr("fleet.have_no_ships_fight", {people_words(game, traits.number)})
                             : not_in_file(game, traits.number);
        } else {
            one["editable"] = true;
            json kinds = json::array(), fleets = json::array();
            for (const auto& [kind, ship] : found->second.ships)
                kinds.push_back(kind);
            for (const auto& fleet : found->second.fleets)
                fleets.push_back({{"size", fleets.size() + 1}, {"ships", counted(fleet)}});
            one["kinds"] = std::move(kinds);
            one["fleets"] = std::move(fleets);
        }
        all.push_back(std::move(one));
    }
    return json{{"file", ships_file}, {"pace", pace_shown(game)}, {"peoples", std::move(all)}};
}

result fleet_told(const held_game& game, const json& name, const json* reading) {
    const auto people = asked_for(game, name);
    if (!people)
        return std::unexpected(people.error());
    json ships = json::object(), fleets = json::array(), most = json::object();
    for (const auto& [kind, ship] : people->ships->ships) {
        ships[kind] = shown_ship(game, *people->ships, ship);
        ships[kind]["behaviour"] =
            shown_behaviour(game, *people->ships, people->name, kind, reading);
    }
    for (std::size_t i = 0; i < people->ships->fleets.size(); ++i)
        fleets.push_back(shown_fleet(game, *people->ships, i));
    for (const auto& kind : kinds_of_script(game, people->number))
        if (kind.most > 0)
            most[kind.name] = kind.most;
    json out{{"people", people->name},
             {"called", people_words(game, people->number)},
             {"file", ships_file},
             {"pace", pace_shown(game)},
             {"paced", people->ships->paced},
             {"ships", std::move(ships)},
             {"fleets", std::move(fleets)}};
    if (!most.empty())
        out["most_in_a_fleet"] = std::move(most);
    out["says"] = json::array({people->ships->paced
                                   ? tr("fleet.script_takes_speeds_distances_starting")
                                   : tr("fleet.script_takes_speeds_distances_starting_places"),
                               tr("fleet.fight_larger_than_last_fleet")});
    if (people->ships->fleets.size() > journey_fleets)
        out["says"].push_back(tr(journeys_words));
    return out;
}

result list_fleets(studio_session& on, const std::string&, const json&) {
    const auto game = read_game(on.pack);
    return game ? result(fleets_told(*game)) : result(std::unexpected(game.error()));
}

result show_fleet(studio_session& on, const std::string&, const json& args) {
    const auto game = read_game(on.pack);
    if (!game)
        return std::unexpected(game.error());
    const auto people = asked_for(*game, args["people"]);
    if (!people || !flown_by_behaviours(*people->ships))
        return fleet_told(*game, args["people"], nullptr);
    // (The ships and fleets are told whatever becomes of the behaviours.)
    const auto reading = read_behaviours(on.pack, *game, game->data().fleet_ships);
    auto out = fleet_told(*game, args["people"], reading ? &*reading : nullptr);
    if (out && !reading)
        (*out)["says"].push_back(reading.error().message);
    else if (out)
        for (const auto& one : (*reading)["unread"])
            (*out)["says"].push_back(one);
    return out;
}

/// The values of a ship and of its weapons that the file gives or may give, by plain name: `hull`,
/// `heavy.damage`.
std::vector<named_value> values_of(const people_asked& people, const std::string& kind) {
    const std::string place = "peoples/" + place_part(people.name) + "/ships/" + place_part(kind);
    std::vector<named_value> out;
    for (const char* const name :
         {"hull", "radius", "top_speed", "accel", "turn_rate", "model", "mass", "hold_mass"})
        out.push_back({name, ships_file, place + "/" + name});
    for (const auto& [called, weapon] : people.ships->ships.at(kind).weapons)
        for (const char* const name : {"damage", "reach", "cooldown", "speed", "life", "model"})
            out.push_back({called + "." + name, ships_file,
                           place + "/weapons/" + place_part(called) + "/" + name});
    return out;
}

/// Says which ships now fly or turn faster than which, where that was the other way before.
void say_who_is_faster(data_edit& to, const held_game& before, const held_game& after,
                       const std::string& people, const std::string& kind) {
    struct measure {
        const char* words; ///< their key
        int (*of)(const held_game&, const fleet_people&, const fleet_ship_kind&);
    };
    constexpr std::array<measure, 2> measures{
        {{"fleet.flies_faster",
          [](const held_game& game, const fleet_people& p, const fleet_ship_kind& ship) {
              return pace_of_people(game, p).engines(ship).top_speed;
          }},
         {"fleet.turns_faster", [](const held_game&, const fleet_people&,
                                   const fleet_ship_kind& ship) { return ship.turn_rate; }}}};
    const auto& was = before.data().fleet_ships.peoples;
    const auto& is = after.data().fleet_ships.peoples;
    for (const auto& [name, its] : is)
        for (const auto& [other, ship] : its.ships) {
            if (name == people && other == kind)
                continue;
            for (const auto& measure : measures) {
                const auto of = [&](const held_game& game, const auto& peoples,
                                    const std::string& who, const std::string& what) {
                    const auto& found = peoples.at(who);
                    return measure.of(game, found, found.ships.at(what));
                };
                const int mine_was = of(before, was, people, kind),
                          mine_is = of(after, is, people, kind),
                          its_was = of(before, was, name, other),
                          its_is = of(after, is, name, other);
                if (mine_is > its_is && mine_was <= its_was)
                    to.say(tr("fleet.now",
                              {with_article(kind, true), tr(measure.words), with_article(other)}));
                else if (mine_is < its_is && mine_was >= its_was)
                    to.say(tr("fleet.now",
                              {with_article(other, true), tr(measure.words), with_article(kind)}));
            }
        }
}

/// What is wrong with a model of `changed`, the people's ships as they are to be, that was not
/// wrong with them before.
std::optional<std::string> new_wrong_model(const held_game& game, const people_asked& people,
                                           const fleet_people& changed) {
    const auto& traits = *game.data().traits(people.number);
    const auto before = games::common::models_beyond(*people.ships, traits, *game.content);
    for (const auto& wrong : games::common::models_beyond(changed, traits, *game.content))
        if (std::ranges::find(before, wrong) == before.end())
            return wrong;
    return std::nullopt;
}

/// Says what does not go together now in the behaviour of the ship, and did not before.
void say_new_notes(data_edit& to, const json& before, const json& after, const std::string& people,
                   const std::string& kind) {
    const auto notes = [&](const json& reading) {
        const json at = reading["peoples"].value(people, json::object());
        return at.contains("ships") && at["ships"].contains(kind) ? at["ships"][kind]["notes"]
                                                                  : json::array();
    };
    const auto was = notes(before);
    for (const auto& note : notes(after))
        if (std::ranges::find(was, note) == was.end())
            to.say(tr("fleet.about", {kind, note.get<std::string>()}));
}

/// Why ships of the people cannot behave as they say, by kind, in a reading.
json wrong_ships(const core::result<json>& reading, const std::string& people) {
    return reading
               ? (*reading)["peoples"].value(people, json::object()).value("wrong", json::object())
               : json::object();
}

result set_fleet_ship(studio_session& on, const std::string& command, const json& args) {
    const auto game = read_game(on.pack);
    if (!game)
        return std::unexpected(game.error());
    const auto people = asked_for(*game, args["people"]);
    if (!people)
        return std::unexpected(people.error());
    const auto kind = args["kind"].get<std::string>();
    if (const auto why = no_such_kind(*game, *people, kind))
        return core::fail(core::errc::not_found, *why);
    const auto values = values_of(*people, kind);
    if (args["values"].empty())
        return refuse(tr("fleet.give_least_one_value_values", {listed(value_names(values))}));
    data_edit edit(on);
    std::vector<std::string> added;
    for (const auto& [name, now] : args["values"].items()) {
        const auto found = std::ranges::find(values, name, &named_value::name);
        if (found == values.end())
            return refuse(
                tr("fleet.has_no_value_named_values", {kind, name, listed(value_names(values))}));
        if (edit.value(ships_file, found->at).is_null() && !now.is_null())
            added.push_back(name);
        if (const auto ok = set_named(edit, *game, *found, now); !ok)
            return std::unexpected(ok.error());
    }
    auto changed = *people->ships;
    for (const auto& [name, now] : args["values"].items()) {
        auto& ship = changed.ships.at(kind);
        const auto dot = name.find('.');
        if (name == "model")
            ship.model = now.get<int>();
        else if (dot != std::string::npos && name.substr(dot) == ".model")
            ship.weapons.at(name.substr(0, dot)).model = now.get<int>();
        else if (name == "top_speed" && now.is_number_integer())
            ship.top_speed = now.get<int>();
        else if (name == "accel")
            ship.accel = now.is_number_integer() ? now.get<int>() : 0;
        else if (name == "turn_rate" && now.is_number_integer())
            ship.turn_rate = now.get<int>();
    }
    if (const auto wrong = new_wrong_model(*game, *people, changed))
        return refuse(tr("fleet.nothing_written", {*wrong}));
    // (What its behaviour needs of the ship it must keep. What was wrong before does not stop the
    // change, and nor does what the studio cannot read.)
    const bool behaves = flown_by_behaviours(*people->ships);
    core::result<json> reading = json{{"peoples", json::object()}};
    if (behaves) {
        reading = read_behaviours(on.pack, *game, game->data().fleet_ships);
        games::combat::fleet_ships asked;
        asked.peoples[people->name] = changed;
        asked.behaviours = game->data().fleet_ships.behaviours;
        const json before = wrong_ships(reading, people->name);
        const json wrong = wrong_ships(read_behaviours(on.pack, *game, asked), people->name);
        for (const auto& [one, why] : wrong.items())
            if (!before.contains(one))
                return refuse(tr("fleet.nothing_written", {why.get<std::string>()}));
    }
    return edit.finish(command, args, *game, [&](data_edit& to, const held_game& after) {
        const auto& its = after.data().fleet_ships.peoples.at(people->name);
        const auto& ship = its.ships.at(kind);
        const pace_of_people pace(after, its);
        const auto flown_as = [&](const std::string& what, int written, int flies) {
            if (written != flies)
                to.say(tr("fleet.which_pace_fights",
                          {what, kind, std::to_string(written), std::to_string(flies)}));
        };
        const auto& given = args["values"];
        if (given.contains("top_speed"))
            flown_as(tr("fleet.top_speed"), ship.top_speed, pace.engines(ship).top_speed);
        if (given.contains("accel"))
            flown_as("acceleration", ship.accel, pace.engines(ship).accel);
        const int pushed = people->ships->ships.at(kind).accel;
        if (pushed > 0 && ship.accel == 0)
            to.say(tr("fleet.no_longer_flies_thrust_because", {kind}));
        else if (pushed == 0 && ship.accel > 0)
            to.say(tr("fleet.now_flies_thrust_had_no", {kind}));
        for (const auto& [called, weapon] : ship.weapons) {
            if (given.contains(called + ".reach"))
                flown_as(tr("fleet.reach_weapon", {called}), weapon.reach,
                         pace.distance(weapon.reach));
            if (given.contains(called + ".speed") && weapon.speed > 0)
                flown_as(tr("fleet.speed_weapon", {called}), weapon.speed,
                         pace.shot_speed(after, weapon));
        }
        say_who_is_faster(to, *game, after, people->name, kind);
        if (behaves && !reading)
            to.say(tr("fleet.whether_ship_can_still_do", {reading.error().message}));
        else if (behaves)
            if (const auto now = read_behaviours(on.pack, after, after.data().fleet_ships))
                say_new_notes(to, *reading, *now, people->name, kind);
        for (const auto& name : added)
            to.say(tr("fleet.file_did_not_give_before", {name, kind}));
        if (given.contains("radius"))
            to.say(tr("fleet.boxes_shots_hit_not_changed"));
    });
}

/// What of the people's fleets and of the pack's encounters has more ships of a kind than the
/// scripts take of it in `after`, which they took before (none: nothing). A kind that another
/// follows may be taken once only.
std::optional<std::string> too_many_now(const studio_session& on, const held_game& before,
                                        const held_game& after, const people_asked& people) {
    const auto kinds = kinds_of_script(after, people.number);
    const auto kinds_before = kinds_of_script(before, people.number);
    const auto was = games::combat::fleets_beyond(*people.ships, kinds_before);
    for (const auto& wrong :
         games::combat::fleets_beyond(after.data().fleet_ships.peoples.at(people.name), kinds))
        if (std::ranges::find(was, wrong) == was.end())
            return tr("fleet.take_others_out_fleet_fleet", {wrong});
    for (const auto& path : on.pack.files()) {
        if (!path.starts_with("encounters/") || !path.ends_with(".json"))
            continue;
        const auto text = text_of(on.pack, path);
        const auto file = text ? json::parse(*text, nullptr, false) : json();
        if (!file.is_object() || !file.contains("ships") || !file["ships"].is_array())
            continue;
        for (const auto& kind : kinds) {
            const auto count = std::ranges::count_if(file["ships"], [&](const json& ship) {
                return ship.is_object() && ship.value("species", json()) == people.name &&
                       ship.value("kind", json()) == kind.name;
            });
            const auto same =
                std::ranges::find(kinds_before, kind.name, &games::combat::fleet_kind::name);
            const bool before_too =
                same != kinds_before.end() && same->most > 0 && count > same->most;
            if (kind.most > 0 && count > kind.most && !before_too)
                return tr("fleet.places_ships_kind_script_people",
                          {path, std::to_string(count), kind.name, std::to_string(kind.most)});
        }
    }
    return std::nullopt;
}

/// The behaviours by name, with what a person calls each.
std::string behaviours_listed(const json& behaviours) {
    std::vector<std::string> names;
    for (const auto& one : behaviours)
        names.push_back(
            tr("fleet.version", {one["name"].get<std::string>(), one["title"].get<std::string>(),
                                 one["version"].dump()}));
    return listed(names);
}

result set_behaviour(studio_session& on, const std::string& command, const json& args) {
    const auto game = read_game(on.pack);
    if (!game)
        return std::unexpected(game.error());
    const auto people = asked_for(*game, args["people"]);
    if (!people)
        return std::unexpected(people.error());
    const auto kind = args["kind"].get<std::string>();
    if (const auto why = no_such_kind(*game, *people, kind))
        return core::fail(core::errc::not_found, *why);
    const auto& own = people->ships->ships.at(kind).behaviour;
    if (!own)
        return refuse(tr("fleet.what_does_written_packs_script", {kind}));
    const auto reading = read_behaviours(on.pack, *game, game->data().fleet_ships);
    if (!reading)
        return std::unexpected(reading.error());
    const auto& all = (*reading)["behaviours"];
    if (!args.contains("behaviour") && !args.contains("version") &&
        (!args.contains("values") || args["values"].empty()))
        return refuse(
            tr("fleet.say_what_change_another_behaviour", {kind, behaviours_listed(all)}));
    const auto name = args.value("behaviour", own->name);
    // (A ship keeps the version it has, until it is asked for another behaviour or version.)
    const int version = args.value("version", name == own->name ? own->version : 0);
    const auto* const def = behaviour_of(all, name, version);
    if (!def)
        return core::fail(
            core::errc::not_found,
            tr("fleet.pack_has_no_behaviour_named",
               {name, (version ? tr("fleet.version_2", {std::to_string(version)}) : ""),
                behaviours_listed(all), unread_words(*reading)}));
    const bool swapped = name != own->name || (*def)["version"] != own->version;
    json values = json::object();
    json chosen = json::object();
    if (swapped) {
        // (Where there are several weapons to choose from, one is named to begin with.)
        const auto& can = (*reading)["peoples"][people->name]["can"][kind];
        for (const auto& one : can)
            if (one["name"] == name && one["version"] == (*def)["version"] &&
                one.contains("values"))
                values = chosen = one["values"];
    } else {
        for (const auto& [called, value] : own->values)
            std::visit([&, &at = called](const auto& v) { values[at] = v; }, value);
    }
    const json given = args.value("values", json::object());
    // (Which kind of ship another follows says how many of it a fleet may have.)
    bool follows = swapped;
    std::vector<std::string> names;
    for (const auto& param : (*def)["params"])
        names.push_back(param["name"].get<std::string>());
    for (const auto& [called, value] : given.items()) {
        const auto param = std::ranges::find((*def)["params"], json(called),
                                             [](const json& one) { return one["name"]; });
        if (param == (*def)["params"].end())
            return refuse(tr("fleet.behaviour_has_no_value_named",
                             {(*def)["title"].get<std::string>(), name, called,
                              (names.empty() ? tr("fleet.has_no_values")
                                             : tr("fleet.values", {listed(names)}))}));
        chosen.erase(called);
        follows = follows || (*param)["type"] == "ship";
        // (One that is as usual need not be in the file.)
        if (value.is_null() || value == param->value("default", json()))
            values.erase(called);
        else if (value.is_boolean() || value.is_string() ||
                 whole_from(value, -1000000000, 1000000000))
            values[called] = value;
        else
            return refuse(tr("fleet.value_must_whole_number_true", {called}));
    }
    // (The scripts' own library says whether the ship can behave so.)
    auto changed = game->data().fleet_ships;
    auto& asked = *changed.peoples.at(people->name).ships.at(kind).behaviour;
    asked = {name, (*def)["version"].get<int>(), {}};
    for (const auto& [called, value] : values.items()) {
        if (value.is_boolean())
            asked.values[called] = value.get<bool>();
        else if (value.is_string())
            asked.values[called] = value.get<std::string>();
        else
            asked.values[called] = value.get<std::int32_t>();
    }
    const auto after_it = read_behaviours(on.pack, *game, changed);
    if (!after_it)
        return std::unexpected(after_it.error());
    // (Another ship that was wrong before does not keep this one from being put right.)
    const json was_wrong = wrong_ships(reading, people->name),
               wrong = wrong_ships(after_it, people->name);
    for (const auto& [one, why] : wrong.items())
        if (one == kind || !was_wrong.contains(one))
            return refuse(tr("fleet.nothing_written", {why.get<std::string>()}));

    data_edit edit(on);
    const std::string at =
        "peoples/" + place_part(people->name) + "/ships/" + place_part(kind) + "/behaviour";
    if (from_program(*game, ships_file))
        return refuse(copy_it_first(*game, ships_file));
    core::result<void> ok;
    if (swapped) {
        json now{{"name", name}, {"version", (*def)["version"]}};
        if (!values.empty())
            now["values"] = values;
        ok = edit.set(ships_file, at, now);
    } else {
        for (const auto& [called, value] : given.items()) {
            const auto place = at + "/values/" + place_part(called);
            if (values.contains(called))
                ok = edit.set(ships_file, place, values[called]);
            else if (!edit.value(ships_file, place).is_null())
                ok = edit.remove(ships_file, place, true);
            if (!ok)
                break;
        }
    }
    if (!ok)
        return std::unexpected(ok.error());
    if (follows) {
        const auto text = edit.text(ships_file);
        if (!text)
            return std::unexpected(text.error());
        if (const auto after = read_held_game(on.pack, {{ships_file, *text}}))
            if (const auto many = too_many_now(on, *game, *after, *people))
                return refuse(tr("fleet.nothing_written", {*many}));
    }
    return edit.finish(command, args, *game, [&](data_edit& to, const held_game& after) {
        const auto called = [&](const json& one) {
            return tr("fleet.version_3", {one["title"].get<std::string>(),
                                          one["name"].get<std::string>(), one["version"].dump()});
        };
        if (swapped) {
            const auto* const was = behaviour_of(all, own->name, own->version);
            to.say(tr("fleet.now_has_behaviour",
                      {kind, called(*def), (was ? tr("fleet.had", {called(*was)}) : "")}));
            if ((*def).contains("about"))
                to.say((*def)["about"].get<std::string>());
            to.say(tr("fleet.every_fight_encounters_too_has"));
        }
        const auto& its = after.data().fleet_ships.peoples.at(people->name);
        const auto& now = (*after_it)["peoples"][people->name]["ships"][kind]["values"];
        for (const auto& param : (*def)["params"]) {
            const auto one = param["name"].get<std::string>();
            const auto title = "\"" + param["title"].get<std::string>() + "\" (" + one + ")";
            if (chosen.contains(one))
                to.say(tr("fleet.there_several_choose_from_set",
                          {title, chosen[one].get<std::string>()}));
            if (!given.contains(one))
                continue;
            if (const auto flies = behaviour_value_flown(after, its, param, now[one]);
                flies && *flies != now[one])
                to.say(tr("fleet.value_which_pace_fights",
                          {title, kind, now[one].dump(), std::to_string(*flies)}));
        }
        say_new_notes(to, swapped ? json{{"peoples", json::object()}} : *reading, *after_it,
                      people->name, kind);
    });
}

/// The fleet that the argument `size` names, from 0; one more than there are is a new one. A full
/// fleet is the second, the one a journey can meet besides the small one.
core::result<std::size_t> size_asked(const held_game& game, const people_asked& people,
                                     const json& size) {
    const auto count = people.ships->fleets.size();
    const auto most = std::min<std::size_t>(count + 1, most_fleets);
    if (size == "small")
        return std::size_t{0};
    if (size == "full" && count > 1)
        return std::size_t{1};
    if (whole_from(size, 1, static_cast<long long>(most)))
        return size.get<std::size_t>() - 1;
    std::string how = tr("fleet.size_must_small_whole_number",
                         {std::string(count > 1 ? tr("fleet.full") : ""), std::to_string(most),
                          people_words(game, people.number), std::to_string(count),
                          (count == 1 ? tr("fleet.fleet") : tr("fleet.fleets_smallest_first"))});
    if (most > count)
        how += tr("fleet.adds_one", {std::to_string(most)});
    return refuse(how + ".");
}

/// Says which ships of the fleet start inside each other or inside the player's ship.
void say_overlaps(data_edit& to, const held_game& game, const fleet_people& people,
                  const std::vector<fleet_start>& fleet) {
    const pace_of_people pace(game, people);
    struct body {
        std::array<long long, 3> at{};
        long long radius = 0;
        std::string words;
    };
    std::vector<body> bodies{
        {{}, game.data().fight_numbers.player_radius, tr("fleet.players_ship")}};
    for (const auto& one : fleet)
        bodies.push_back({{pace.distance(one.place[0]), pace.distance(one.place[1]),
                           pace.distance(one.place[2])},
                          people.ships.at(one.kind).radius,
                          tr("fleet.ship", {std::to_string(bodies.size()), one.kind})});
    for (std::size_t i = 1; i < bodies.size(); ++i)
        for (std::size_t j = 0; j < i; ++j) {
            long long apart = 0;
            for (std::size_t axis = 0; axis < 3; ++axis) {
                const auto d = bodies[i].at[axis] - bodies[j].at[axis];
                apart += d * d;
            }
            const auto room = bodies[i].radius + bodies[j].radius;
            if (apart < room * room)
                to.say(
                    tr("fleet.fleet_starts_inside_move_one", {bodies[i].words, bodies[j].words}));
        }
}

result set_fleet_ships(studio_session& on, const std::string& command, const json& args) {
    const auto game = read_game(on.pack);
    if (!game)
        return std::unexpected(game.error());
    const auto people = asked_for(*game, args["people"]);
    if (!people)
        return std::unexpected(people.error());
    const auto index = size_asked(*game, *people, args["size"]);
    if (!index)
        return std::unexpected(index.error());
    const auto& first = people->ships->ships.begin()->first;
    const std::string how = tr("fleet.each_ship_needs_kind_place", {first});
    const auto& ships = args["ships"];
    if (ships.empty() || ships.size() > games::combat::most_placed_ships)
        return refuse(
            tr("fleet.fleet_has_1_ships", {std::to_string(games::combat::most_placed_ships), how}));
    fleet_people asked;
    auto& fleet = asked.fleets.emplace_back();
    json written = json::array();
    for (const auto& one : ships) {
        if (!one.is_object() || !one.contains("kind") || !one["kind"].is_string() ||
            !one.contains("place") || !one["place"].is_array() || one["place"].size() != 3)
            return refuse(how);
        const auto kind = one["kind"].get<std::string>();
        if (const auto why = no_such_kind(*game, *people, kind))
            return refuse(*why);
        fleet.push_back({kind, {}, 0, 0});
        json ship = json::object();
        for (const auto& [name, value] : one.items())
            if (name != "place_as_flown") // (as fleet.show tells it)
                ship[name] = value;
        written.push_back(std::move(ship));
    }
    if (const auto kinds = kinds_of_script(*game, people->number); !kinds.empty())
        if (auto wrong = games::combat::fleets_beyond(asked, kinds); !wrong.empty()) {
            // (The one fleet asked for is told by its own number.)
            auto why = wrong.front();
            constexpr std::string_view first = "Fleet 1";
            if (const auto at = why.find(first); at != std::string::npos)
                why.replace(at, first.size(), "Fleet " + std::to_string(*index + 1));
            return refuse(tr("fleet.nothing_written", {why}));
        }
    {
        auto changed = *people->ships;
        if (*index == changed.fleets.size())
            changed.fleets.emplace_back();
        changed.fleets[*index] = fleet;
        if (const auto wrong = new_wrong_model(*game, *people, changed))
            return refuse(tr("fleet.nothing_written", {*wrong}));
    }
    data_edit edit(on);
    const std::string list = "peoples/" + place_part(people->name) + "/fleets";
    const bool added = *index == people->ships->fleets.size();
    // (A ship that is as the file has it keeps the words it is written in.)
    core::result<void> ok;
    const auto held = edit.value(ships_file, list + "/" + std::to_string(*index));
    if (added)
        ok = edit.append(ships_file, list, written);
    else if (held.is_array() && held.size() == written.size())
        for (std::size_t i = 0; i < written.size() && ok; ++i) {
            const auto& was = people->ships->fleets[*index][i];
            const json whole{{"kind", was.kind},
                             {"place", was.place},
                             {"heading", was.heading},
                             {"pitch", was.pitch}};
            json now = whole;
            now["heading"] = 0x8000;
            now["pitch"] = 0;
            now.update(written[i]);
            if (now != whole)
                ok = edit.set(ships_file,
                              list + "/" + std::to_string(*index) + "/" + std::to_string(i),
                              written[i]);
        }
    else
        ok = edit.set(ships_file, list + "/" + std::to_string(*index), written);
    if (!ok)
        return std::unexpected(ok.error());
    return edit.finish(command, args, *game, [&](data_edit& to, const held_game& after) {
        const auto& its = after.data().fleet_ships.peoples.at(people->name);
        if (its.fleets.size() == 1)
            to.say(tr("fleet.have_one_fleet_every_fight", {people_words(after, people->number)}));
        else if (*index + 1 == its.fleets.size())
            to.say(tr("fleet.every_fight_size_larger_has",
                      {people_words(after, people->number), std::to_string(*index + 1)}));
        if (*index >= journey_fleets)
            to.say(tr("fleet.fleet_comes_only_fight_asks",
                      {tr(journeys_words), std::to_string(*index + 1)}));
        if (its.paced && after.data().fight_world.pace_percent != 100)
            to.say(tr("fleet.places_taken_pace_fights_percent",
                      {std::to_string(after.data().fight_world.pace_percent)}));
        say_overlaps(to, after, its, its.fleets[*index]);
    });
}

} // namespace

std::optional<int> behaviour_value_flown(const held_game& game, const fleet_people& people,
                                         const json& param, const json& value) {
    const pace_of_people pace(game, people);
    const auto unit = param.value("unit", std::string());
    if (!value.is_number_integer() || (unit != "distance" && unit != "speed"))
        return std::nullopt;
    const int written = value.get<int>();
    return pace.distance(unit == "speed" ? at_pace(written, pace.ships) : written);
}

std::optional<std::string> fleets_too_large_now(const studio_session& on, const held_game& before,
                                                const held_game& after, const std::string& people) {
    const auto asked = asked_for(before, people);
    return asked ? too_many_now(on, before, after, *asked) : std::nullopt;
}

json fleets_listed(const held_game& game) {
    return fleets_told(game);
}
result fleet_shown(const held_game& game, const json& people, const json* behaviours) {
    return fleet_told(game, people, behaviours);
}
std::vector<named_value> fleet_ship_values(const held_game& game, const std::string& people,
                                           const std::string& kind) {
    const auto asked = asked_for(game, people);
    return asked && asked->ships->ships.contains(kind) ? values_of(*asked, kind)
                                                       : std::vector<named_value>();
}
std::string fleet_model_set(const held_game& game, const std::string& people) {
    for (const auto& one : game.data().species_list) {
        if (one.name != people)
            continue;
        const auto& shown = one.presentation;
        if (!shown.models_file.empty())
            return "fleet." + shown.models_file;
        return shown.fleet_files.empty() ? std::string() : "fleet." + shown.fleet_files.front();
    }
    return {};
}

void add_fleet_commands(std::vector<command>& all) {
    static const argument people{"people", type::text, true, tr("fleet.peoples_name")};
    all.push_back(
        {"fleet.list", false, tr("fleet.peoples_game_fights_their_kinds"), {}, list_fleets});
    all.push_back(
        {"fleet.show", false, tr("fleet.one_peoples_ships_weapons_written"), {people}, show_fleet});
    all.push_back({"fleet.set", true, tr("fleet.changes_numbers_one_kind_ship"),
                   with_data_arguments(
                       {people,
                        {"kind", type::text, true, tr("fleet.kind_ship_fleet_list_tells")},
                        {"values", type::object, true, tr("fleet.values_change_hull_radius_top")}}),
                   set_fleet_ship});
    all.push_back(
        {"fleet.set_behaviour", true, tr("fleet.gives_one_kind_ship_people"),
         with_data_arguments(
             {people,
              {"kind", type::text, true, tr("fleet.kind_ship_fleet_list_tells")},
              {"behaviour", type::text, false, tr("fleet.behaviours_name_behaviour_list_tells")},
              {"version", type::whole, false, tr("fleet.which_version_left_out_one")},
              {"values", type::object, false, tr("fleet.values_change_behaviour_show_tells")}}),
         set_behaviour});
    all.push_back({"fleet.set_ships", true, tr("fleet.says_which_ships_come_peoples"),
                   with_data_arguments(
                       {people,
                        {"size", type::any, true, tr("fleet.small_first_fleet_full_second")},
                        {"ships", type::list, true, tr("fleet.every_ship_fleet_kind_place")}}),
                   set_fleet_ships});
}

} // namespace starspeed::studio
