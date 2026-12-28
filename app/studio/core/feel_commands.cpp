// The studio's commands for how fights feel (`fight.`): every number of rules/fight.json and
// rules/fight_world.json in groups, and sets of them that are kept, compared and used again. See
// commands.h.

#include "studio/core/feel_facts.h"
#include "studio/core/json_edit.h"
#include "studio/core/kept_sets.h"

#include <algorithm>

namespace starspeed::studio {

using json = nlohmann::ordered_json;
using result = core::result<json>;

namespace {

std::unexpected<core::error> refuse(std::string why) {
    return core::fail(core::errc::invalid, std::move(why));
}

/// The game as it is held, if it flies fights to be told of.
core::result<held_game> fighting_game(studio_session& on) {
    auto game = read_game(on.pack);
    if (game && !flies_fights(*game))
        return refuse(no_fights_words);
    return game;
}

std::vector<std::string> group_names() {
    std::vector<std::string> out;
    for (const auto& one : feel_values())
        if (out.empty() || out.back() != one.group)
            out.push_back(one.group);
    return out;
}

/// One value with all that is known of it.
json told(const held_game& game, const named_value& value) {
    json out = value_shown(game, value);
    const auto unit = unit_of(value.name, value.file);
    if (!unit.empty())
        out["unit"] = unit_words(unit);
    const auto flies = number_as_flown(game, value);
    if (flies)
        out["as_flown"] = *flies;
    if (const auto why = why_idle(game, value); !why.empty())
        out["note"] = why;
    else if (out.contains("value") && out["value"].is_number())
        if (const auto known = in_known_units(unit, flies ? *flies : out["value"].get<double>()))
            out["comes_to"] = known_words(*known);
    return out;
}

result show(studio_session& on, const std::string&, const json& args) {
    const auto game = fighting_game(on);
    if (!game)
        return std::unexpected(game.error());
    const auto names = group_names();
    json groups = json::object();
    if (args.contains("group")) {
        const auto wanted = args["group"].get<std::string>();
        const auto name = std::ranges::find(names, in_small_letters(wanted));
        if (name == names.end())
            return core::fail(core::errc::not_found,
                              "The numbers of the fights have no group " + wanted +
                                  ". The groups are: " + listed(names) + ".");
        json values = json::object();
        for (const auto& one : feel_values())
            if (one.group == *name)
                values[one.value.name] = told(*game, one.value);
        return json{{"pace", pace_shown(*game)}, {"group", *name}, {"values", std::move(values)}};
    }
    for (const auto& one : feel_values())
        if (const auto field = field_of(*game, one.value))
            groups[one.group][one.value.name] = field->value;
    json comes_to = json::object(), care = json::array();
    for (const auto& one : feel_comes_to(*game))
        comes_to[one.name] = known_words(one.is);
    for (const auto& one : fight_troubles(*game))
        care.push_back(one.words);
    return json{{"files", {fight_numbers_file, fight_world_file}},
                {"pace", pace_shown(*game)},
                {"comes_to", std::move(comes_to)},
                {"take_care", std::move(care)},
                {"groups", std::move(groups)},
                {"says", json::array({"fight.show group=gun tells what each value of a group "
                                      "means, its unit and what it may be. comes_to is what the "
                                      "player notices, at the pace of the fights."})}};
}

/// Says what the player notices that is another than before.
void say_felt(data_edit& to, const held_game& before, const held_game& after) {
    say_results(to, before, after);
    const auto was = feel_comes_to(before);
    for (const auto& now : feel_comes_to(after)) {
        // (Told with the results of the ship's parts.)
        if (now.name == "top_speed" || now.name == "turning")
            continue;
        const auto had = std::ranges::find(was, now.name, &felt::name);
        if (had != was.end() && had->is.amount != now.is.amount)
            to.say(felt_words(now.name) + " is now " + known_words(now.is) + ". It was " +
                   known_words(had->is) + ".");
    }
}

/// The names that have a part of `name` in them, for one that is not known.
std::string near_names(const std::string& name) {
    std::vector<std::string> near;
    const auto small = in_small_letters(name);
    const auto first = small.substr(0, small.find('_'));
    for (const auto& one : feel_values())
        if (first.size() > 2 && one.value.name.find(first) != std::string::npos)
            near.push_back(one.value.name);
    return near.empty() ? "" : " Those with a name like it are: " + listed(near) + ".";
}

result set(studio_session& on, const std::string& command, const json& args) {
    const auto game = fighting_game(on);
    if (!game)
        return std::unexpected(game.error());
    if (args["values"].empty())
        return refuse("Give at least one value, for example values={\"gun_speed\": 900}. "
                      "fight.show tells their names.");
    data_edit edit(on);
    for (const auto& [name, now] : args["values"].items()) {
        if (name == "player_top_speed")
            return refuse(no_top_speed_words(*game));
        const auto& all = feel_values();
        const auto found =
            std::ranges::find(all, name, [](const grouped_value& one) -> const std::string& {
                return one.value.name;
            });
        if (found == all.end())
            return refuse("The fights have no value named " + name + "." + near_names(name) +
                          " fight.show tells all of them.");
        if (const auto ok = set_named(edit, *game, found->value, now); !ok)
            return std::unexpected(ok.error());
    }
    return edit.finish(command, args, *game,
                       [&](data_edit& to, const held_game& after) { say_felt(to, *game, after); });
}

// ---- sets that are kept ------------------------------------------------------------------------

result keep(studio_session& on, const std::string&, const json& args) {
    const auto name = args["name"].get<std::string>();
    if (const auto ok = may_be_called(name); !ok)
        return std::unexpected(ok.error());
    const auto game = fighting_game(on);
    if (!game)
        return std::unexpected(game.error());
    const auto had = kept_set_named(on.pack, name);
    const bool there = had || had.error().code != core::errc::not_found;
    if (there && !args.value("replace", false))
        return refuse("A set of values is kept under the name " + name +
                      " already. Give another name, or replace=true to keep the values of now in "
                      "its place.");
    const auto set = numbers_of(*game, name);
    if (const auto ok = keep_set(on.pack, set); !ok)
        return std::unexpected(ok.error());
    std::size_t count = 0;
    for (const auto& [file, values] : set.files)
        count += values.size();
    return json{{"kept", name},
                {"values", count},
                {"replaced", there},
                {"says", json::array({"The set is kept in the studio's own folder on this "
                                      "computer. It is no part of the pack, and nothing in the "
                                      "pack was changed."})}};
}

result kept(studio_session& on, const std::string&, const json&) {
    const auto game = fighting_game(on);
    if (!game)
        return std::unexpected(game.error());
    std::vector<std::string> troubles;
    json sets = json::array();
    for (const auto& one : kept_sets(on.pack, &troubles))
        sets.push_back({{"name", one.name}, {"differs_in", differs_in(*game, one)}});
    json out{{"sets", std::move(sets)},
             {"says", json::array({"differs_in counts the values that the pack has otherwise "
                                   "now."})}};
    for (const auto& one : troubles)
        out["says"].push_back(one);
    return out;
}

result compare(studio_session& on, const std::string&, const json& args) {
    const auto game = fighting_game(on);
    if (!game)
        return std::unexpected(game.error());
    return sets_compared(on, *game, args["a"].get<std::string>(),
                         args.contains("b") ? std::optional(args["b"].get<std::string>())
                                            : std::nullopt);
}

result use(studio_session& on, const std::string& command, const json& args) {
    const auto game = fighting_game(on);
    if (!game)
        return std::unexpected(game.error());
    const auto set = kept_set_named(on.pack, args["name"].get<std::string>());
    if (!set)
        return std::unexpected(set.error());
    auto put = put_set(on, *game, *set);
    if (!put)
        return std::unexpected(put.error());
    return put->edit.finish(command, args, *game, [&](data_edit& to, const held_game& after) {
        say_felt(to, *game, after);
        for (const auto& one : put->notes)
            to.say(one);
    });
}

result forget(studio_session& on, const std::string&, const json& args) {
    const auto name = args["name"].get<std::string>();
    // (One that cannot be read can be taken away too.)
    const auto set = kept_set_named(on.pack, name);
    if (!set && set.error().code == core::errc::not_found)
        return std::unexpected(set.error());
    if (const auto ok = forget_set(on.pack, name); !ok)
        return std::unexpected(ok.error());
    return json{{"forgotten", set ? set->name : name},
                {"says", json::array({"The set is gone, and undo does not bring it back. Nothing "
                                      "in the pack was changed."})}};
}

} // namespace

void add_feel_commands(std::vector<command>& all) {
    static const argument name{"name", type::text, true, "the set's name, as fight.kept tells it"};
    all.push_back({"fight.show",
                   false,
                   "how the fights feel: every number of rules/fight.json and "
                   "rules/fight_world.json in groups, and what they come to; or, with group, what "
                   "each value of it means, its unit, what it may be and what is usual",
                   {{"group", type::text, false, "one group, as fight.show names it, as gun"}},
                   show});
    all.push_back({"fight.set", true, "changes numbers of the fights, whichever file each lies in",
                   with_data_arguments({{"values", type::object, true,
                                         "the values to change, by the names fight.show gives, as "
                                         "gun_speed or restitution"}}),
                   set});
    all.push_back(
        {"fight.keep",
         false,
         "keeps the numbers of the fights as they are now as a set with a name, in the "
         "studio's own folder and not in the pack",
         {{"name", type::text, true, "what to call the set, as \"heavy and slow\""},
          {"replace", type::flag, false, "true: in place of the set that has the name already"}},
         keep});
    all.push_back({"fight.kept",
                   false,
                   "the sets kept for this pack, and in how many values each differs from it",
                   {},
                   kept});
    all.push_back({"fight.compare",
                   false,
                   "two sets of the fights' numbers side by side: only the values that differ, "
                   "and what each set comes to",
                   {{"a", type::text, true, "a set, as fight.kept tells it"},
                    {"b", type::text, false, "the other set; left out: the pack as it is now"}},
                   compare});
    all.push_back({"fight.use", true,
                   "gives the pack the numbers of a set that is kept, as one change",
                   with_data_arguments({name}), use});
    all.push_back({"fight.forget",
                   false,
                   "takes a kept set away for good. The pack stays as it is",
                   {name},
                   forget});
}

} // namespace starspeed::studio
