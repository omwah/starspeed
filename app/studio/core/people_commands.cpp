// The studio's commands for the peoples of a pack (`people.`: species.json) and for whom a journey
// meets (`journey.`: encounters.json). See commands.h.

#include "games/common/campaign/encounters.h"
#include "studio/core/data_edit.h"
#include "studio/core/json_edit.h"
#include "studio/core/system_file.h"

#include <algorithm>
#include <array>
#include <optional>

namespace starspeed::studio {

using json = nlohmann::ordered_json;
using result = core::result<json>;

namespace {

using games::common::attack_rule;

constexpr const char* species_file = "species.json";
constexpr const char* encounters_file = "encounters.json";

std::unexpected<core::error> refuse(std::string why) {
    return core::fail(core::errc::invalid, std::move(why));
}

/// A rule of attack in words.
std::string rule_words(const attack_rule& rule, const games::hooks::species_layout& layout) {
    std::string chance;
    if (rule.chance.percent > 0)
        chance = std::to_string(rule.chance.percent) + " times in a hundred";
    else if (rule.chance.mask != 0) {
        // (Of the numbers the mask leaves, those that pass.)
        int all = 0;
        for (int n = 0; n <= rule.chance.mask; ++n)
            all += (n & rule.chance.mask) == n ? 1 : 0;
        chance = std::to_string(rule.chance.accept.size()) + " times in " + std::to_string(all);
    }
    switch (rule.what) {
    case attack_rule::kind::always:
        return "always";
    case attack_rule::kind::never:
        return "never";
    case attack_rule::kind::chance:
        return chance;
    case attack_rule::kind::standing:
        break;
    }
    const auto* const field = layout.field_at(rule.offset);
    const char* const test = rule.test == attack_rule::compare::at_least ? " is at least "
                             : rule.test == attack_rule::compare::above  ? " is above "
                             : rule.test == attack_rule::compare::equals ? " is "
                                                                         : " is not ";
    return "where " + (field ? field->name : "byte " + std::to_string(rule.offset)) + test +
           std::to_string(rule.value) + (chance.empty() ? "" : ", " + chance);
}

/// The place of the people `number` in the list of species.json, or none where the pack's file has
/// it not.
std::optional<std::string> place_of(const data_edit& edit, int number) {
    const auto list = edit.value(species_file, "species");
    if (list.is_array())
        for (std::size_t i = 0; i < list.size(); ++i)
            if (list[i].is_object() && list[i].value("number", json(nullptr)) == number)
                return "species/" + std::to_string(i);
    return std::nullopt;
}

std::vector<int> clusters_of(const held_game& game) {
    std::vector<int> out;
    for (const auto& [number, cluster] : game.clusters)
        out.push_back(number);
    return out;
}

/// The cluster the argument `cluster` names, one of the pack's.
core::result<int> cluster_named(const held_game& game, const json& args) {
    std::vector<std::string> known;
    for (const int number : clusters_of(game)) {
        if (whole_from(args["cluster"], number, number))
            return number;
        known.push_back(std::to_string(number));
    }
    return core::fail(core::errc::not_found, "The pack has no cluster " +
                                                 one_line(args["cluster"]) +
                                                 ". Its clusters are: " + listed(known) + ".");
}

json shown_people(const held_game& game, const games::hooks::species_traits& people) {
    json out{{"people", people.name},
             {"called", people_words(game, people.number)},
             {"number", people.number},
             {"file", species_file}};
    tell_source(out, game, species_file);
    json attacks = json::object();
    for (const int cluster : clusters_of(game))
        attacks[std::to_string(cluster)] =
            rule_words(game.data().attack_rule_of(cluster, people.number), game.data().layout);
    out["attacks"] = std::move(attacks);
    json starting = json::object();
    for (const auto& field : game.data().layout.fields) {
        const auto given = people.starting_record.find(static_cast<int>(field.offset));
        starting[field.name] = {
            {"value", given == people.starting_record.end() ? 0 : given->second},
            {"least", field.least},
            {"most", field.most}};
    }
    out["starting"] = std::move(starting);
    out["hailable"] = people.hailable;
    out["never_met_on_journeys"] = people.never_met_on_journeys;
    out["warrior"] = people.warrior;
    out["takes_no_system"] = people.takes_no_system;
    std::vector<std::string> holds;
    for (const auto& one : systems_of(game))
        if (one.in(game).species == people.number)
            holds.push_back(one.in(game).name);
    out["holds"] = holds;
    out["trades"] = game.data().prices.contains(people.name);
    return out;
}

result show_people(studio_session& on, const std::string&, const json& args) {
    const auto game = read_game(on.pack);
    if (!game)
        return std::unexpected(game.error());
    if (!args.contains("people")) {
        json all = json::array();
        for (const auto& one : game->data().species_list)
            all.push_back(shown_people(*game, one));
        return json{{"peoples", all}};
    }
    const auto number = people_called(*game, args["people"]);
    if (!number)
        return std::unexpected(number.error());
    const auto* const people = game->data().traits(*number);
    if (!people)
        return refuse("Nobody and the player are not peoples of species.json, so there is nothing "
                      "to show.");
    auto out = shown_people(*game, *people);
    const auto entry = game->data().species_entries.find(*number);
    if (entry != game->data().species_entries.end())
        out["as_written"] = json::parse(entry->second, nullptr, false);
    return out;
}

result set_people(studio_session& on, const std::string& command, const json& args) {
    const auto game = read_game(on.pack);
    if (!game)
        return std::unexpected(game.error());
    const auto number = people_called(*game, args["people"]);
    if (!number)
        return std::unexpected(number.error());
    const auto* const people = game->data().traits(*number);
    if (!people)
        return refuse("Nobody and the player are not peoples of species.json, so there is nothing "
                      "to change.");
    std::optional<int> named;
    if (args.contains("cluster")) {
        const auto found = cluster_named(*game, args);
        if (!found)
            return std::unexpected(found.error());
        named = *found;
    }
    data_edit edit(on);
    const auto place = place_of(edit, *number);
    if (from_program(*game, species_file))
        return refuse(copy_it_first(*game, species_file));
    if (!place)
        return refuse("The pack has no species.json with the " + people_words(*game, *number) +
                      " in it, so the studio cannot change them.");
    const auto& layout = game->data().layout;
    std::vector<std::string> fields;
    for (const auto& field : layout.fields)
        fields.push_back(field.name);
    constexpr std::array<std::string_view, 4> flags{"hailable", "never_met_on_journeys", "warrior",
                                                    "takes_no_system"};
    const std::string takes =
        "attacks, hailable, never_met_on_journeys, warrior, takes_no_system" +
        (fields.empty() ? std::string() : ", and what a new game begins with: " + listed(fields));
    if (args["values"].empty())
        return refuse("Give at least one value, for example values={\"attacks\": \"never\"}. The "
                      "values are: " +
                      takes + ".");
    for (const auto& [name, value] : args["values"].items()) {
        core::result<void> ok;
        if (name == "attacks") {
            json rule = value;
            if (value == "always" || value == "never")
                rule = {{"what", value}};
            if (!rule.is_object())
                return refuse(
                    "The value of attacks must be always, never or a rule, for example "
                    "values={\"attacks\": {\"what\": \"chance\", \"chance\": {\"percent\": 30}}}" +
                    (fields.empty()
                         ? std::string(".")
                         : ", or values={\"attacks\": {\"what\": \"standing\", "
                           "\"field\": \"" +
                               fields.front() + "\", \"test\": \"at_least\", \"value\": 10}}."));
            const auto clusters = named ? std::vector<int>{*named} : clusters_of(*game);
            for (const int cluster : clusters)
                if (ok)
                    ok = edit.set(species_file, *place + "/attacks/" + std::to_string(cluster),
                                  rule);
        } else if (std::ranges::find(flags, name) != flags.end()) {
            if (!value.is_boolean())
                return refuse("The value of " + name + " must be true or false.");
            const bool is = name == "hailable"                ? people->hailable
                            : name == "never_met_on_journeys" ? people->never_met_on_journeys
                            : name == "warrior"               ? people->warrior
                                                              : people->takes_no_system;
            if (value.get<bool>() != is)
                ok = edit.set(species_file, *place + "/" + name, value);
        } else if (const auto* const field = layout.field(name)) {
            if (!whole_from(value, field->least, field->most))
                return refuse("The value of " + name + " must be a whole number from " +
                              std::to_string(field->least) + " to " + std::to_string(field->most) +
                              ", as rules/species_fields.json says.");
            ok = edit.set(species_file, *place + "/starting_record/" + place_part(name), value);
        } else {
            return refuse("The studio changes no value named " + name +
                          " of a people here. The values are: " + takes +
                          ". Others are changed with data.set file=species.json.");
        }
        if (!ok)
            return std::unexpected(ok.error());
    }
    return edit.finish(command, args, *game, [&](data_edit& to, const held_game& after) {
        if (args["values"].contains("attacks"))
            for (const int cluster : clusters_of(after))
                to.say(
                    "The " + people_words(after, *number) + " attack " +
                    (clusters_of(after).size() > 1 ? "in cluster " + std::to_string(cluster) + ": "
                                                   : "") +
                    rule_words(after.data().attack_rule_of(cluster, *number), after.data().layout) +
                    ".");
    });
}

/// Says that a script of the pack has a rule of its own for whom a journey meets.
std::vector<std::string> scripts_with_a_rule(const project& pack) {
    std::vector<std::string> out;
    for (const auto& path : pack.files())
        if (path.ends_with(".lua") && !path.starts_with("tools/"))
            if (const auto text = pack.read(path);
                text && *text && (*text)->find("travel.roll_encounter") != std::string::npos)
                out.push_back(path);
    return out;
}

result show_journeys(studio_session& on, const std::string&, const json&) {
    const auto game = read_game(on.pack);
    if (!game)
        return std::unexpected(game.error());
    json clusters = json::array();
    for (const auto& [number, cluster] : game->clusters) {
        json one{{"cluster", number}, {"file", encounters_file}};
        tell_source(one, *game, encounters_file);
        if (const auto* const table = game->data().encounters_of(number)) {
            if (table->meet_percent > 0)
                one["meet_percent"] = table->meet_percent;
            else
                one["meet_one_in"] = table->meet_one_in;
            one["leg_length"] = table->leg_length;
            one["meeting_seconds"] = table->meeting_seconds;
            one["pick_modulus"] = table->pick_modulus;
            json ranges = json::array();
            for (const auto& range : table->ranges) {
                json shown{{"low", range.low},
                           {"high", range.high},
                           {"people", game->species_name(range.species)}};
                if (range.when)
                    shown["when"] = rule_words(*range.when, game->data().layout);
                ranges.push_back(std::move(shown));
            }
            one["ranges"] = std::move(ranges);
            one["near_from"] = table->near_from;
            one["near_radius"] = table->near_radius;
            // (What the picks come to: each from 0 up to `pick_modulus`, a later range over an
            // earlier one.)
            json picks = json::object();
            const auto count = [&](const std::string& who) {
                picks[who] = picks.value(who, 0) + 1;
            };
            for (int pick = 0; pick < std::min(table->pick_modulus, 100000); ++pick) {
                if (pick >= table->near_from) {
                    count("the holder of the nearest system");
                    continue;
                }
                std::string who = "nobody";
                if (table->default_species && pick >= table->default_species->from)
                    who = game->species_name(table->default_species->species);
                for (const auto& range : table->ranges)
                    if (pick >= range.low && pick < range.high)
                        who = game->species_name(range.species);
                count(who);
            }
            one["met_in_picks"] = std::move(picks);
        } else {
            one["says"] = "Nobody is met here, because encounters.json has no table for the "
                          "cluster.";
        }
        json journeys = json::array();
        for (std::size_t i = 0; i < cluster.systems.size(); ++i)
            for (std::size_t j = i + 1; j < cluster.systems.size(); ++j) {
                const auto &a = cluster.systems[i], &b = cluster.systems[j];
                if (a.retired || b.retired)
                    continue;
                journeys.push_back({{"from", a.name},
                                    {"to", b.name},
                                    {"length", journey_length(a, b)},
                                    {"legs", journey_legs_between(*game, number, a, b)}});
            }
        one["journeys"] = std::move(journeys);
        clusters.push_back(std::move(one));
    }
    return json{{"clusters", clusters}, {"rules_in_scripts", scripts_with_a_rule(on.pack)}};
}

result set_journeys(studio_session& on, const std::string& command, const json& args) {
    const auto game = read_game(on.pack);
    if (!game)
        return std::unexpected(game.error());
    int cluster = game->clusters.empty() ? 1 : game->clusters.begin()->first;
    if (args.contains("cluster")) {
        const auto named = cluster_named(*game, args);
        if (!named)
            return std::unexpected(named.error());
        cluster = *named;
    }
    if (from_program(*game, encounters_file))
        return refuse(copy_it_first(*game, encounters_file));
    data_edit edit(on);
    const std::string table = "clusters/" + std::to_string(cluster);
    if (!edit.value(encounters_file, table).is_object())
        return refuse("The pack's encounters.json has no table for cluster " +
                      std::to_string(cluster) + ", so there is nothing to change.");
    struct number {
        const char* name;
        int least, most;
    };
    constexpr std::array<number, 7> numbers{{{"meet_one_in", 1, 32767},
                                             {"meet_percent", 1, 100},
                                             {"leg_length", 1, 32767},
                                             {"meeting_seconds", 1, 600},
                                             {"pick_modulus", 1, 32767},
                                             {"near_from", 0, 32767},
                                             {"near_radius", 0, 32767}}};
    const std::string takes = "meet_one_in, meet_percent, leg_length, meeting_seconds, "
                              "pick_modulus, near_from, near_radius, ranges";
    if (args["values"].empty() ||
        (args["values"].contains("meet_one_in") && args["values"].contains("meet_percent")))
        return refuse("Give at least one value, and meet_one_in or meet_percent and not both, for "
                      "example values={\"meet_one_in\": 4}. The values are: " +
                      takes + ".");
    for (const auto& [name, value] : args["values"].items()) {
        const auto found =
            std::ranges::find_if(numbers, [&](const number& one) { return name == one.name; });
        core::result<void> ok;
        if (found != numbers.end()) {
            if (!whole_from(value, found->least, found->most))
                return refuse("The value of " + name + " must be a whole number from " +
                              std::to_string(found->least) + " to " + std::to_string(found->most) +
                              ".");
            // (A leg meets someone one time in so many, or so many times in a hundred.)
            const std::string other = name == "meet_one_in"    ? "meet_percent"
                                      : name == "meet_percent" ? "meet_one_in"
                                                               : "";
            ok = edit.set(encounters_file, table + "/" + name, value);
            if (ok && !other.empty())
                ok = edit.remove(encounters_file, table + "/" + other);
        } else if (name == "ranges") {
            const std::string how =
                "The value of ranges must be a list of ranges of picks, each "
                "with low, high and people, for example [{\"low\": 0, "
                "\"high\": 4, \"people\": \"" +
                (game->data().species_list.empty() ? std::string("raiders")
                                                   : game->data().species_list.front().name) +
                "\"}].";
            if (!value.is_array())
                return refuse(how);
            json ranges = json::array();
            for (const auto& one : value) {
                if (!one.is_object() || one.contains("people") == one.contains("species"))
                    return refuse(how);
                json range = json::object();
                for (const auto& [key, part] : one.items()) {
                    if (key != "people" && key != "species") {
                        range[key] = part;
                        continue;
                    }
                    const auto who = people_called(*game, part);
                    if (!who)
                        return std::unexpected(who.error());
                    range["species"] = *who;
                }
                ranges.push_back(std::move(range));
            }
            ok = edit.set(encounters_file, table + "/ranges", ranges);
        } else {
            return refuse("Journeys have no value named " + name + ". The values are: " + takes +
                          ".");
        }
        if (!ok)
            return std::unexpected(ok.error());
    }
    return edit.finish(command, args, *game, [&](data_edit& to, const held_game& after) {
        for (const auto& line : journeys_changed(*game, after))
            to.say(line);
        const auto& values = args["values"];
        const bool who_is_met = values.contains("ranges") || values.contains("pick_modulus") ||
                                values.contains("near_from") || values.contains("near_radius") ||
                                values.contains("meet_one_in") || values.contains("meet_percent");
        if (const auto scripts = scripts_with_a_rule(on.pack); who_is_met && !scripts.empty())
            to.say("The script " + listed(scripts) +
                   " also decides who is met, and the studio does not change it.");
    });
}

} // namespace

void add_people_commands(std::vector<command>& all) {
    all.push_back({"people.show",
                   false,
                   "the peoples of the game: when each attacks, what a new game begins with, the "
                   "systems it holds. With people, one of them",
                   {{"people", type::text, false, "one people's name"}},
                   show_people});
    all.push_back({"people.set", true,
                   "changes when a people attacks and what a new game begins with for it",
                   with_data_arguments(
                       {{"people", type::text, true, "the people's name"},
                        {"values", type::object, true,
                         "the values to change: attacks (always, never or a rule), the fields a "
                         "new game begins with, as standing, and hailable, warrior, "
                         "never_met_on_journeys, takes_no_system"},
                        {"cluster", type::whole, false,
                         "the cluster the rule of attack is for (all where left out)"}}),
                   set_people});
    all.push_back({"journey.show",
                   false,
                   "how often and whom a journey meets, and the legs of every journey",
                   {},
                   show_journeys});
    all.push_back(
        {"journey.set", true, "changes how often and whom a journey meets, and how long a leg is",
         with_data_arguments(
             {{"values", type::object, true,
               "the values to change: meet_one_in or meet_percent, leg_length, "
               "meeting_seconds, pick_modulus, near_from, near_radius, ranges"},
              {"cluster", type::whole, false, "which cluster (the first where left out)"}}),
         set_journeys});
}

} // namespace starspeed::studio
