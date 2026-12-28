// The studio's commands for what ship parts do, all named `part.`: see commands.h. A part is an
// item of `rules/items.json`; which sockets take it, what it adds and what a new game has of it
// lie in `rules/ship.json` and beside it.

#include "studio/core/data_edit.h"
#include "studio/core/json_edit.h"
#include "studio/core/made_files.h"
#include "studio/core/part_facts.h"
#include "studio/core/socket_edit.h"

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
        to.say(
            "The words the player reads of " + part_name(game, item) +
            " are not changed with it. Look whether they are still true: they are in " +
            listed(files) + "." +
            (made ? " A tool of the pack writes them, so change the words the tool reads." : ""));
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
        return refuse("Give at least one value, for example values={\"" + values.front().name +
                      "\": 1}. The values of " + id + " are: " + listed(value_names(values)) + ".");
    data_edit edit(on);
    for (const auto& [name, now] : args["values"].items()) {
        const auto found = std::ranges::find(values, name, &named_value::name);
        if (found == values.end())
            return refuse("The part " + id + " has no value named " + name +
                          ". Its values are: " + listed(value_names(values)) +
                          ". Which sockets take it is changed with part.sockets, and what it adds "
                          "above a count with part.bonus.");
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
            return refuse("Socket " + std::to_string(s + 1) + " of the bay " + name +
                          " takes only " + id +
                          ", and a socket must take at least one part. Let it take another "
                          "part first, with part.sockets for that part.");
    // (Such an encounter could not be played any more.)
    std::vector<std::string> fitted_by;
    for (const auto& one : encounters_fitting(game, id))
        // (One that never took the part does not lose it here: the encounter is wrong already.)
        if (one.bay == name && !wanted.contains(one.socket) && one.socket < count &&
            std::ranges::find(bay->sockets[one.socket].takes, id) !=
                bay->sockets[one.socket].takes.end())
            fitted_by.push_back(one.encounter + " (socket " + std::to_string(one.socket + 1) + ")");
    if (!fitted_by.empty())
        return refuse(std::string("These encounters fit the player's ship with ") + id +
                      " in a socket of the bay " + name +
                      " that is not to take it any more: " + listed(fitted_by) +
                      ". Such an encounter would not start. Change the player's parts in the "
                      "encounter first, or leave the socket as it is. Nothing was written.");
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
                edit.say("Socket " + std::to_string(s + 1) + " of the bay " + name +
                         " is now empty in a new game's ship, because it held " + id + ".");
            }
    return edit.finish(command, args, game, [&](data_edit& to, const held_game& after) {
        // (Where they no longer load, begun games take nothing.)
        if (after.data().ship.bays != bays && what_saves_lack(game, after).empty())
            to.say("Which sockets take a part is read as a game starts, so games already begun "
                   "take the change too. What is fitted in them stays as it is where the socket "
                   "still takes it.");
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
        return refuse("Parts above a count cannot add to " + name +
                      ". They can add to: " + listed(known) + ".");
    }
    const std::string at = std::string("above_count/") + role->name;
    data_edit edit(on);
    const auto held = edit.value(ship_rules_file, at);
    if (!args.contains("part")) {
        if (args.contains("above") || args.contains("percent"))
            return refuse("Say which part adds it, for example part=" +
                          (held.is_object() ? held.value("part", std::string("eye"))
                                            : part_id(*game, parts_of(*game).front())) +
                          ". Without part, above and percent, the command takes the bonus away.");
        if (held.is_null())
            return refuse("No part above a count adds to " + std::string(role->words) +
                          ", so there is nothing to take away.");
        if (const auto ok = edit.remove(ship_rules_file, at, true); !ok)
            return std::unexpected(ok.error());
    } else {
        const auto item = part_called(*game, args["part"].get<std::string>());
        if (!item)
            return std::unexpected(item.error());
        const auto& id = part_id(*game, *item);
        const int sockets = sockets_taking(*game, *item);
        if (sockets == 0)
            return refuse("No socket of the ship takes " + id +
                          ", so none can be fitted above a count. Let a socket take it first, with "
                          "part.sockets.");
        json now = held.is_object() ? held : json::object();
        now["part"] = id;
        const auto number = [&](const char* key, int usual, int least,
                                int most) -> core::result<void> {
            if (args.contains(key)) {
                if (!whole_from(args[key], least, most))
                    return refuse(std::string(key) + " must be a whole number from " +
                                  std::to_string(least) + " to " + std::to_string(most) +
                                  ", for example " + key + "=" + std::to_string(usual) +
                                  ", and not " + one_line(args[key]) + ".");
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
            edit.say("The ship has " + std::to_string(sockets) + " sockets that take " + id +
                     ", so no ship has more than " + std::to_string(now["above"].get<int>()) +
                     " and nothing is added.");
        if (held.is_object() && held.value("part", std::string()) != id)
            edit.say(held.value("part", std::string()) + " no longer adds to " + role->words +
                     ", because only one part can.");
    }
    return edit.finish(command, args, *game, [&](data_edit& to, const held_game& after) {
        say_results(to, *game, after);
    });
}

} // namespace

void add_part_commands(std::vector<command>& all) {
    static const argument part{"part", type::text, true, "the part's id, or its name"};
    all.push_back({"part.list",
                   false,
                   "every part a ship fits: its id and name, the bays whose sockets take it, and "
                   "how many a new game's ship has fitted",
                   {},
                   list});
    all.push_back({"part.show",
                   false,
                   "what a part does: what the ship gives with none of it fitted, one, two and so "
                   "on, in units a player knows; which sockets take it; who uses and trades it; "
                   "and the values that can be changed",
                   {part},
                   show});
    all.push_back({"part.set", true, "changes values of a part. part.show lists them",
                   with_data_arguments({part,
                                        {"values", type::object, true,
                                         "the values by name, for example "
                                         "{\"power_per_cell\": 40}; null takes a value that may "
                                         "be left out of its file"}}),
                   set});
    all.push_back(
        {"part.sockets", true,
         "says which sockets of a bay take the part. A new game's ship has a socket empty that no "
         "longer takes what it held",
         with_data_arguments({part,
                              {"bay", type::text, true, "the bay's name"},
                              {"sockets", type::list, true,
                               "the numbers, from 1, of all sockets of the bay that are to take "
                               "it; [] for none"}}),
         change_sockets});
    all.push_back(
        {"part.bonus", true,
         "says which part adds something where more of it is fitted than a count, or takes that "
         "away where no part is given",
         with_data_arguments(
             {{"adds_to", type::text, true, "gun_rate, drive, turn, shield_front or shield_back"},
              {"part", type::text, false, "the part that adds it; left out, none does any more"},
              {"above", type::whole, false,
               "how many of the part add nothing; left out, as it is, or as many as a new game's "
               "ship has"},
              {"percent", type::whole, false,
               "what each one above that adds, in percent; left out, as it is, or 15"}}),
         bonus});
}

} // namespace starspeed::studio
