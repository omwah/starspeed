// The studio's commands for what ship parts do, all named `part.`: see commands.h. A part is an
// item of `rules/items.json`; which sockets take it, what it adds and what a new game has of it
// lie in `rules/ship.json` and beside it.

#include "studio/core/data_edit.h"
#include "studio/core/json_edit.h"
#include "studio/core/made_files.h"
#include "studio/core/part_facts.h"
#include "studio/core/socket_edit.h"
#include "studio/core/strings.h"

#include <algorithm>

namespace starspeed::studio {

using json = nlohmann::ordered_json;
using result = core::result<json>;

namespace {

std::unexpected<core::error> refuse(std::string why) {
    return core::fail(core::errc::invalid, std::move(why));
}

struct about {
    held_game game;
    int item = 0;
};

core::result<about> read_part(studio_session& on, const json& args) {
    auto game = read_game(on.pack);
    if (!game)
        return std::unexpected(game.error());
    if (const auto why = no_parts_of_its_own(*game); !why.empty())
        return refuse(why);
    const auto item = part_called(*game, args["part"].get<std::string>());
    if (!item)
        return std::unexpected(item.error());
    return about{std::move(*game), *item};
}

/// Says that the words the player reads of the part are as they were.
void say_words(data_edit& to, const project& pack, const held_game& game, int item) {
    std::vector<std::string> files;
    bool made = false;
    const auto makers = makers_of(pack);
    for (const auto& one : words_about(game, item)) {
        files.push_back(one.file);
        made = made || (makers && !tool_that_writes(*makers, one.file, {}).empty());
    }
    if (!files.empty())
        to.say(tr("part.words_player_reads_not_changed",
                  {part_name(game, item), listed(files),
                   (made ? tr("part.tool_pack_writes_them_change") : "")}));
}

result list(studio_session& on, const std::string&, const json&) {
    const auto game = read_game(on.pack);
    return game ? parts_listed(*game) : result(std::unexpected(game.error()));
}

result show(studio_session& on, const std::string&, const json& args) {
    const auto what = read_part(on, args);
    return what ? part_shown(what->game, what->item) : result(std::unexpected(what.error()));
}

result set(studio_session& on, const std::string& command, const json& args) {
    const auto what = read_part(on, args);
    if (!what)
        return std::unexpected(what.error());
    const auto& [game, item] = *what;
    std::vector<named_value> values;
    for (auto& one : part_values(game, item))
        values.push_back(std::move(one.value));
    const auto& id = part_id(game, item);
    if (args["values"].empty())
        return refuse(tr("part.give_least_one_value_values",
                         {values.front().name, id, listed(value_names(values))}));
    data_edit edit(on);
    for (const auto& [name, now] : args["values"].items()) {
        const auto found = std::ranges::find(values, name, &named_value::name);
        if (found == values.end())
            return refuse(
                tr("part.part_has_no_value_named", {id, name, listed(value_names(values))}));
        if (const auto ok = set_named(edit, game, *found, now); !ok)
            return std::unexpected(ok.error());
    }
    return edit.finish(command, args, game, [&](data_edit& to, const held_game& after) {
        say_results(to, game, after);
        say_words(to, on.pack, game, item);
    });
}

/// The sockets of the bay as they are to be, and what is to be said of them.
result change_sockets(studio_session& on, const std::string& command, const json& args) {
    const auto what = read_part(on, args);
    if (!what)
        return std::unexpected(what.error());
    const auto& [game, item] = *what;
    if (from_program(game, ship_rules_file))
        return refuse(copy_it_first(game, ship_rules_file));
    const auto& id = part_id(game, item);
    const auto& bays = game.data().ship.bays;
    const auto found_bay = bay_called(game, args["bay"].get<std::string>());
    if (!found_bay)
        return std::unexpected(found_bay.error());
    const auto b = *found_bay;
    const auto* const bay = &bays[b];
    const auto& name = bay->name;
    const auto count = bay->sockets.size();
    const auto named = sockets_named(game, b, args["sockets"]);
    if (!named)
        return std::unexpected(named.error());
    const auto& wanted = *named;
    for (std::size_t s = 0; s < count; ++s)
        if (!wanted.contains(s) && bay->sockets[s].takes == std::vector<std::string>{id})
            return refuse(
                tr("part.socket_bay_takes_only_socket", {std::to_string(s + 1), name, id}));
    // (Such an encounter could not be played any more.)
    std::vector<std::string> fitted_by;
    for (const auto& one : encounters_fitting(game, id))
        // (One that never took the part does not lose it here: the encounter is wrong already.)
        if (one.bay == name && !wanted.contains(one.socket) && one.socket < count &&
            std::ranges::find(bay->sockets[one.socket].takes, id) !=
                bay->sockets[one.socket].takes.end())
            fitted_by.push_back(tr("part.socket", {one.encounter, std::to_string(one.socket + 1)}));
    if (!fitted_by.empty())
        return refuse(tr("part.these_encounters_fit_players_ship", {id, name, listed(fitted_by)}));
    data_edit edit(on);
    if (const auto ok = take_in_sockets(edit, b, id, wanted); !ok)
        return std::unexpected(ok.error());
    sockets_as_before(edit);
    const auto& fitted = game.data().ship.fitted;
    if (b < fitted.size())
        for (std::size_t s = 0; s < fitted[b].size(); ++s)
            if (fitted[b][s] == id && !wanted.contains(s)) {
                if (const auto ok = edit.set(
                        ship_rules_file,
                        "new_ship/fitted/" + place_part(name) + "/" + std::to_string(s), nullptr);
                    !ok)
                    return std::unexpected(ok.error());
                edit.say(tr("part.socket_bay_now_empty_new", {std::to_string(s + 1), name, id}));
            }
    return edit.finish(command, args, game, [&](data_edit& to, const held_game& after) {
        // (Where they no longer load, begun games take nothing.)
        if (after.data().ship.bays != bays && what_saves_lack(game, after).empty())
            to.say(tr("part.which_sockets_take_part_read"));
        say_results(to, game, after);
    });
}

result bonus(studio_session& on, const std::string& command, const json& args) {
    const auto game = read_game(on.pack);
    if (!game)
        return std::unexpected(game.error());
    if (const auto why = no_parts_of_its_own(*game); !why.empty())
        return refuse(why);
    if (from_program(*game, ship_rules_file))
        return refuse(copy_it_first(*game, ship_rules_file));
    const auto name = args["adds_to"].get<std::string>();
    const auto role =
        std::ranges::find(extra_roles(), std::string_view(name),
                          [](const extra_role& one) { return std::string_view(one.name); });
    if (role == extra_roles().end()) {
        std::vector<std::string> known;
        for (const auto& one : extra_roles())
            known.push_back(std::string(one.name) + " (" + one.words + ")");
        return refuse(tr("part.parts_above_count_cannot_add", {name, listed(known)}));
    }
    const std::string at = std::string("above_count/") + role->name;
    data_edit edit(on);
    const auto held = edit.value(ship_rules_file, at);
    if (!args.contains("part")) {
        if (args.contains("above") || args.contains("percent"))
            return refuse(tr("part.say_which_part_adds_part",
                             {(held.is_object() ? held.value("part", std::string("eye"))
                                                : part_id(*game, parts_of(*game).front()))}));
        if (held.is_null())
            return refuse(tr("part.no_part_above_count_adds", {std::string(role->words)}));
        if (const auto ok = edit.remove(ship_rules_file, at, true); !ok)
            return std::unexpected(ok.error());
    } else {
        const auto item = part_called(*game, args["part"].get<std::string>());
        if (!item)
            return std::unexpected(item.error());
        const auto& id = part_id(*game, *item);
        const int sockets = sockets_taking(*game, *item);
        if (sockets == 0)
            return refuse(tr("part.no_socket_ship_takes_none", {id}));
        json now = held.is_object() ? held : json::object();
        now["part"] = id;
        const auto number = [&](const char* key, int usual, int least,
                                int most) -> core::result<void> {
            if (args.contains(key)) {
                if (!whole_from(args[key], least, most))
                    return refuse(tr("part.must_whole_number_from_not",
                                     {std::string(key), std::to_string(least), std::to_string(most),
                                      key, std::to_string(usual), one_line(args[key])}));
                now[key] = args[key];
            } else if (!now.contains(key)) {
                now[key] = usual;
            }
            return {};
        };
        if (const auto ok = number("above", fitted_in_new_ship(*game, *item), 0,
                                   games::combat::ship_shape::most_sockets);
            !ok)
            return std::unexpected(ok.error());
        if (const auto ok =
                number("percent", 15, 0, games::combat::ship_shape::most_surplus_percent);
            !ok)
            return std::unexpected(ok.error());
        if (held.is_object()) {
            for (const auto& [key, value] : now.items())
                if (!held.contains(key) || held[key] != value)
                    if (const auto ok = edit.set(ship_rules_file, at + "/" + key, value); !ok)
                        return std::unexpected(ok.error());
        } else if (const auto ok = edit.set(ship_rules_file, at, now); !ok) {
            return std::unexpected(ok.error());
        }
        if (now["above"].get<int>() >= sockets)
            edit.say(tr("part.ship_has_sockets_take_no",
                        {std::to_string(sockets), id, std::to_string(now["above"].get<int>())}));
        if (held.is_object() && held.value("part", std::string()) != id)
            edit.say(tr("part.no_longer_adds_because_only",
                        {held.value("part", std::string()), role->words}));
    }
    return edit.finish(command, args, *game, [&](data_edit& to, const held_game& after) {
        say_results(to, *game, after);
    });
}

} // namespace

void add_part_commands(std::vector<command>& all) {
    static const argument part{"part", type::text, true, tr("part.parts_id_name")};
    all.push_back({"part.list", false, tr("part.every_part_ship_fits_id"), {}, list});
    all.push_back({"part.show", false, tr("part.what_part_does_what_ship"), {part}, show});
    all.push_back(
        {"part.set", true, tr("part.changes_values_part_part_show"),
         with_data_arguments(
             {part, {"values", type::object, true, tr("part.values_name_power_per_cell")}}),
         set});
    all.push_back({"part.sockets", true, tr("part.says_which_sockets_bay_take"),
                   with_data_arguments(
                       {part,
                        {"bay", type::text, true, tr("part.bays_name")},
                        {"sockets", type::list, true, tr("part.numbers_from_1_all_sockets")}}),
                   change_sockets});
    all.push_back({"part.bonus", true, tr("part.says_which_part_adds_something"),
                   with_data_arguments(
                       {{"adds_to", type::text, true, tr("part.gun_rate_drive_turn_shield")},
                        {"part", type::text, false, tr("part.part_adds_left_out_none")},
                        {"above", type::whole, false, tr("part.how_many_part_add_nothing")},
                        {"percent", type::whole, false, tr("part.what_each_one_above_adds")}}),
                   bonus});
}

} // namespace starspeed::studio
